// 21ad - Startup options: the engine restart dialog that composes the launch
// profile of phase 19 from named controls.
//
// Every statement below about what an option does was measured on the GUI
// engine (`evolver-engine --bridge`) and on the plain CLI with the same option
// list, on fe/cube.fe; see planning/gui/sessions/21ad.md.
#include "theme.h"
#include "startup.h"
#include "actions.h"
#include "engine.h"
#include "shell.h"
#include "saveprompt.h"
#include "settings/settingsstore.h"
#include "settings/settingswindow.h"
#include "settings/settingspec.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QTimer>
#include <QToolButton>
#include <QUrl>

static QVariantMap startupValues(const StartupProfile &profile);

// The engine is given an absolute path, so its working directory cannot
// change which file runs. Empty, with `why` set, when the file is missing.
static QString commandFilePath(const Shell &shell,const QString &file,QString *why)
{
    const QDir base(shell.engine && !shell.engine->workingDirectory().isEmpty()?
                    shell.engine->workingDirectory():QDir::currentPath());
    const QFileInfo resolved(QFileInfo(file).isAbsolute()?file:base.filePath(file));
    if(!resolved.isFile()) {
        if(why) *why="The command file "+QDir::toNativeSeparators(resolved.absoluteFilePath())+
                     " does not exist.";
        return QString();
    }
    return QDir::fromNativeSeparators(resolved.absoluteFilePath());
}

#include <QVBoxLayout>

StartupProfile StartupProfile::parse(const QStringList &options)
{
    StartupProfile profile;
    for(int i=0;i<options.size();++i) {
        const auto &option=options.at(i);
        if(option.size()<2 || option.at(0)!='-') { profile.kept<<option; continue; }
        const auto rest=option.mid(2);
        switch(option.at(1).toLatin1()) {
        case 'f':
            // `-ffile` or `-f file`, as src/tmain.c reads it.
            if(!rest.isEmpty()) profile.commandFile=rest;
            else if(i+1<options.size()) profile.commandFile=options.at(++i);
            else profile.kept<<option;
            break;
        case 'x': if(rest.isEmpty()) profile.exitOnError=true; else profile.kept<<option; break;
        case 'w':
            if(rest.isEmpty()) profile.exitOnWarning=profile.exitOnError=true;
            else profile.kept<<option;
            break;
        case 'e': if(rest.isEmpty()) profile.echo=true; else profile.kept<<option; break;
        case 'q':
            if(rest.isEmpty()) profile.quantities="-q"; else profile.kept<<option; break;
        case 'a':
            if(rest.isEmpty()) profile.quantities="-a";
            else if(rest=="-") profile.quantities="-a-";
            else profile.kept<<option;
            break;
        case 'd': if(rest.isEmpty()) profile.parserDebug=true; else profile.kept<<option; break;
        case 'm': if(rest.isEmpty()) profile.memoryDebug=true; else profile.kept<<option; break;
        case 'E': if(rest.isEmpty()) profile.errorToken=true; else profile.kept<<option; break;
        case 'l': if(rest.isEmpty()) profile.lexFlag=true; else profile.kept<<option; break;
        case 'Z': if(rest.isEmpty()) profile.pause=true; else profile.kept<<option; break;
        case 'i': if(rest.isEmpty()) profile.preserveIds=true; else profile.kept<<option; break;
        case 'p': {
            bool ok=false; const int n=rest.toInt(&ok);
            if(ok && n>0) profile.threads=n; else profile.kept<<option;
            break;
        }
        default: profile.kept<<option;
        }
    }
    return profile;
}

QStringList StartupProfile::options() const
{
    QStringList list;
    if(threads>0) list<<"-p"+QString::number(threads);
    if(preserveIds) list<<"-i";
    if(!quantities.isEmpty()) list<<quantities;
    // -w sets exit_after_error too, so it is the whole of both choices.
    if(exitOnWarning) list<<"-w"; else if(exitOnError) list<<"-x";
    if(echo) list<<"-e";
    if(parserDebug) list<<"-d";
    if(memoryDebug) list<<"-m";
    if(errorToken) list<<"-E";
    if(lexFlag) list<<"-l";
    if(pause) list<<"-Z";
    list<<kept;
    if(!commandFile.isEmpty()) list<<"-f"<<commandFile;
    return list;
}

const QList<StartupFlag> &startupFlags()
{
    static const QList<StartupFlag> flags={
        {"command_file","-f","Command file",
         "Runs this file's commands after the datafile is read and before the "
         "console takes input, echoing each line after an Enter command: prompt. "
         "An error stops the file and returns input to the console.",
         "file option"},
        {"exit_on_error","-x","Exit on error",
         "The first error ends the engine process; its exit code is the error "
         "number (measured: ERROR 1200 exits with code 1200). Restart engine "
         "starts a new engine with this same profile.",
         "exit error option"},
        {"exit_on_warning","-w","Exit on warning",
         "The first warning or error ends the engine process (-w sets -x too); "
         "the exit code is the warning number (measured: WARNING 3455 exits "
         "with code 3455). Any warning from any control counts.",
         "exit warning option"},
        {"echo","-e","Echo input",
         "The engine prints every line it reads from the console back into the "
         "transcript, including this window's own automatic autodisplay on.",
         "echo option"},
        {"quantities_default","","Default: convert when needed",
         "No option. The engine converts to named quantities on its own when a "
         "feature needs them (measured: lagrange 1 prints Converting to all "
         "named quantities...Done.).",
         "named quantities option"},
        {"quantities_auto","-a","Auto convert when needed (-a)",
         "The default made explicit: sets automatic conversion on.",
         "autoconvert option"},
        {"quantities_never","-a-","Never auto convert (-a-)",
         "The engine does not convert on its own (measured: lagrange 1 is then "
         "ERROR 1797: Must do convert_to_quantities for Lagrange model).",
         "no autoconvert option"},
        {"quantities_all","-q","Convert everything at load (-q)",
         "Every energy and constraint becomes a named quantity as the datafile "
         "loads; show_all_quantities on then Q lists default_area, body_1_vol "
         "and the others.",
         "named quantities option"},
        {"threads","-p","Worker threads",
         "The number of worker threads (-pN). Energies are compared at the same "
         "count; this window starts engines with -p8, or one for each processor "
         "if there are fewer.",
         "multiprocessor option"},
        {"preserve_ids","-i","Keep datafile element numbers",
         "Elements keep the numbers the datafile gives them instead of being "
         "renumbered consecutively.",
         "no renumbering option"},
        {"parser_debug","-d","Parser trace (developer)",
         "Writes the parser's trace for every command and expression to "
         "standard error. Very long: thousands of lines per command.",
         "debug option"},
        {"memory_debug","-m","Memory debugging (developer)",
         "Writes every allocation and free, with its address, to standard "
         "error and checks the heap on each one. Addresses differ from run to "
         "run.",
         "memory debug option"},
        {"error_token","-E","Generated error token (developer)",
         "Replaces the first token of the datafile with a generated error "
         "token, to test error recovery: the load fails with SYNTAX ERROR 1106 "
         "and ERROR 1325 and the engine asks for a datafile name.",
         "error token option"},
        {"lex_flag","-l","Lexer flag (developer)",
         "Sets just_lex_flag, which nothing in this Evolver reads: measured, "
         "the transcript is the same as without it.",
         "lex option"},
        {"pause","-Z","Pause for a debugger (developer)",
         "Before loading the datafile the engine asks Hit ENTER to continue. "
         "The prompt appears in this console; attach a debugger to the engine "
         "process id shown in the Files dock, then answer it.",
         "pause option"}};
    return flags;
}

const StartupFlag *startupFlag(const QString &id)
{
    for(const auto &flag : startupFlags()) if(flag.id==id) return &flag;
    return nullptr;
}

StartupDialog::StartupDialog(Shell *owner) : QDialog(owner), shell(owner)
{
    setObjectName("startupOptionsDialog");
    setWindowTitle("Startup options");
    auto outer=new QVBoxLayout(this);
    auto page=new QWidget;
    auto layout=new QVBoxLayout(page);

    current=new QLabel; current->setObjectName("startupCurrent");
    current->setWordWrap(true); current->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(current);
    auto intro=new QLabel("The engine reads these options once, when it starts. "
        "Restarting ends the running engine process and loads the model file "
        "again, so the live surface is not kept: save a checkpoint or snapshot "
        "first if you need it.");
    intro->setWordWrap(true);
    layout->addWidget(intro);

    // One control row: the control, its Manual button (<name>Manual) and the
    // measured effect under it (<name>Effect).
    auto row=[&](QFormLayout *form,const QString &id,QWidget *control,QString name=QString()) {
        const auto *flag=startupFlag(id);
        if(name.isEmpty()) name=control->objectName();
        auto box=new QWidget; auto h=new QHBoxLayout(box); h->setContentsMargins(0,0,0,0);
        h->addWidget(control,1);
        auto manual=new QPushButton("Manual");
        manual->setObjectName(name+"Manual");
        Theme::setRole(manual,"help","book-open");
        const auto url=manualUrl(id);
        manual->setProperty("manualUrl",url);
        manual->setEnabled(!url.isEmpty());
        manual->setToolTip(url.isEmpty()?QString("No local manual page found for general.htm"):url);
        connect(manual,&QPushButton::clicked,this,[url] {
            if(!url.isEmpty()) QDesktopServices::openUrl(QUrl(url));
        });
        h->addWidget(manual);
        form->addRow(flag?flag->spelling:QString(),box);
        if(flag) {
            auto effect=new QLabel(flag->effect); effect->setWordWrap(true);
            effect->setObjectName(name+"Effect");
            form->addRow(QString(),effect);
        }
    };
    auto check=[&](const QString &name,const QString &id) {
        auto box=new QCheckBox(startupFlag(id)->title); box->setObjectName(name);
        connect(box,&QCheckBox::toggled,this,[this] { refresh(); });
        return box;
    };

    auto session=new QGroupBox("Session");
    auto sessionForm=new QFormLayout(session);
    auto fileBox=new QWidget; auto fileRow=new QHBoxLayout(fileBox);
    fileRow->setContentsMargins(0,0,0,0);
    commandFile=new QLineEdit; commandFile->setObjectName("startupCommandFile");
    commandFile->setPlaceholderText("no command file");
    commandFile->setAccessibleName("Command file run at startup");
    connect(commandFile,&QLineEdit::textChanged,this,[this] { refresh(); });
    auto browse=new QPushButton("Browse..."); browse->setObjectName("startupCommandFileBrowse");
    Theme::setRole(browse,"command","folder-open");
    connect(browse,&QPushButton::clicked,this,[this] {
        const auto path=QFileDialog::getOpenFileName(this,"Command file run at startup",
            commandFile->text().isEmpty()?QDir::currentPath():commandFile->text(),
            "Evolver command files (*.cmd);;All files (*)");
        if(!path.isEmpty()) commandFile->setText(QDir::toNativeSeparators(path));
    });
    fileRow->addWidget(commandFile,1); fileRow->addWidget(browse);
    row(sessionForm,"command_file",fileBox,"startupCommandFile");
    exitOnError=check("startupExitOnError","exit_on_error");
    row(sessionForm,"exit_on_error",exitOnError);
    exitOnWarning=check("startupExitOnWarning","exit_on_warning");
    row(sessionForm,"exit_on_warning",exitOnWarning);
    echo=check("startupEcho","echo");
    row(sessionForm,"echo",echo);
    layout->addWidget(session);

    auto model=new QGroupBox("Model");
    auto modelForm=new QFormLayout(model);
    quantities=new QComboBox; quantities->setObjectName("startupQuantities");
    quantities->setAccessibleName("Named quantities");
    for(const auto &id : {"quantities_default","quantities_auto","quantities_never","quantities_all"}) {
        const auto *flag=startupFlag(id);
        quantities->addItem(flag->title,flag->spelling);
        quantities->setItemData(quantities->count()-1,flag->id,Qt::UserRole+1);
    }
    auto quantityBox=new QWidget; auto qh=new QHBoxLayout(quantityBox);
    qh->setContentsMargins(0,0,0,0); qh->addWidget(quantities,1);
    auto quantityManual=new QPushButton("Manual");
    quantityManual->setObjectName("startupQuantitiesManual");
    Theme::setRole(quantityManual,"help","book-open");
    qh->addWidget(quantityManual);
    auto quantityEffect=new QLabel; quantityEffect->setWordWrap(true);
    quantityEffect->setObjectName("startupQuantitiesEffect");
    modelForm->addRow("-q / -a",quantityBox);
    modelForm->addRow(QString(),quantityEffect);
    auto describeQuantities=[this,quantityManual,quantityEffect] {
        const auto id=quantities->currentData(Qt::UserRole+1).toString();
        const auto url=manualUrl(id);
        quantityManual->setProperty("manualUrl",url);
        quantityManual->setEnabled(!url.isEmpty());
        quantityManual->setToolTip(url);
        if(const auto *flag=startupFlag(id)) quantityEffect->setText(flag->effect);
        refresh();
    };
    connect(quantities,&QComboBox::currentIndexChanged,this,describeQuantities);
    connect(quantityManual,&QPushButton::clicked,this,[quantityManual] {
        const auto url=quantityManual->property("manualUrl").toString();
        if(!url.isEmpty()) QDesktopServices::openUrl(QUrl(url));
    });
    preserveIds=check("startupPreserveIds","preserve_ids");
    row(modelForm,"preserve_ids",preserveIds);
    threads=new QSpinBox; threads->setObjectName("startupThreads");
    threads->setRange(0,256); threads->setSpecialValueText("no -p option");
    threads->setAccessibleName("Worker threads");
    connect(threads,&QSpinBox::valueChanged,this,[this] { refresh(); });
    row(modelForm,"threads",threads);
    layout->addWidget(model);

    auto developer=new QGroupBox("Developer");
    auto developerForm=new QFormLayout(developer);
    parserDebug=check("startupParserDebug","parser_debug");
    row(developerForm,"parser_debug",parserDebug);
    memoryDebug=check("startupMemoryDebug","memory_debug");
    row(developerForm,"memory_debug",memoryDebug);
    errorToken=check("startupErrorToken","error_token");
    row(developerForm,"error_token",errorToken);
    lexFlag=check("startupLexFlag","lex_flag");
    row(developerForm,"lex_flag",lexFlag);
    pause=check("startupPause","pause");
    row(developerForm,"pause",pause);
    layout->addWidget(developer);

    kept=new QLabel; kept->setObjectName("startupKept"); kept->setWordWrap(true);
    layout->addWidget(kept);
    preview=new QLabel; preview->setObjectName("startupPreview"); preview->setWordWrap(true);
    preview->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(preview);
    status=new QLabel; status->setObjectName("startupStatus"); status->setWordWrap(true);
    layout->addWidget(status);

    auto scroll=new QScrollArea; scroll->setWidgetResizable(true); scroll->setWidget(page);
    outer->addWidget(scroll);
    auto buttons=new QDialogButtonBox;
    restartButton=buttons->addButton("Restart engine with these options",QDialogButtonBox::AcceptRole);
    restartButton->setObjectName("startupRestart");
    auto close=buttons->addButton(QDialogButtonBox::Close);
    close->setObjectName("startupClose");
    Theme::styleButtonBox(buttons);
    connect(restartButton,&QPushButton::clicked,this,[this] { restart(); });
    connect(close,&QPushButton::clicked,this,&QDialog::hide);
    outer->addWidget(buttons);
    resize(640,720);
    describeQuantities();
}

QString StartupDialog::manualUrl(const QString &id) const
{
    const auto *flag=startupFlag(id);
    if(!flag) return QString();
    ActionSpec spec; spec.manualFile="general.htm"; spec.manualAnchor=flag->manualAnchor;
    return Actions::manualUrl(spec,Actions::documentationRoot());
}

void StartupDialog::load(const QStringList &options)
{
    const auto profile=StartupProfile::parse(options);
    const QSignalBlocker b1(commandFile),b2(exitOnError),b3(exitOnWarning),b4(echo),
        b5(quantities),b6(threads),b7(preserveIds),b8(parserDebug),b9(memoryDebug),
        b10(errorToken),b11(lexFlag),b12(pause);
    commandFile->setText(profile.commandFile.isEmpty()?QString():
                         QDir::toNativeSeparators(profile.commandFile));
    exitOnWarning->setChecked(profile.exitOnWarning);
    exitOnError->setChecked(profile.exitOnError);
    echo->setChecked(profile.echo);
    const int index=quantities->findData(profile.quantities);
    quantities->setCurrentIndex(index<0?0:index);
    threads->setValue(profile.threads);
    preserveIds->setChecked(profile.preserveIds);
    parserDebug->setChecked(profile.parserDebug);
    memoryDebug->setChecked(profile.memoryDebug);
    errorToken->setChecked(profile.errorToken);
    lexFlag->setChecked(profile.lexFlag);
    pause->setChecked(profile.pause);
    keptOptions=profile.kept;
    // the quantity row's Manual link and effect follow the selection
    emit quantities->currentIndexChanged(quantities->currentIndex());
    refresh();
}

QStringList StartupDialog::composed(QString *why) const
{
    StartupProfile profile;
    const auto file=commandFile->text().trimmed();
    if(!file.isEmpty()) {
        profile.commandFile=commandFilePath(*shell,file,why);
        if(profile.commandFile.isEmpty()) return {};
    }
    profile.exitOnWarning=exitOnWarning->isChecked();
    profile.exitOnError=exitOnError->isChecked() || profile.exitOnWarning;
    profile.echo=echo->isChecked();
    profile.quantities=quantities->currentData().toString();
    profile.threads=threads->value();
    profile.preserveIds=preserveIds->isChecked();
    profile.parserDebug=parserDebug->isChecked();
    profile.memoryDebug=memoryDebug->isChecked();
    profile.errorToken=errorToken->isChecked();
    profile.lexFlag=lexFlag->isChecked();
    profile.pause=pause->isChecked();
    profile.kept=keptOptions;
    if(why) why->clear();
    return profile.options();
}

void StartupDialog::refresh()
{
    // -w sets exit_after_error in the engine as well, so the -x box follows.
    if(exitOnWarning->isChecked()) {
        const QSignalBlocker block(exitOnError);
        exitOnError->setChecked(true);
    }
    exitOnError->setEnabled(!exitOnWarning->isChecked());
    const auto running=shell->engine?shell->engine->options:QStringList();
    current->setText("Running engine options: "+
        (running.isEmpty()?QString("(none)"):running.join(' '))+
        (shell->engine && shell->engine->childProcessId()>0?
         "   (engine process id "+QString::number(shell->engine->childProcessId())+")":QString()));
    kept->setText(keptOptions.isEmpty()?QString():
        "Kept as recorded (no control here): "+keptOptions.join(' '));
    kept->setVisible(!keptOptions.isEmpty());
    QString why;
    const auto options=composed(&why);
    restartButton->setEnabled(why.isEmpty());
    status->setText(why);
    if(!why.isEmpty()) { preview->setText("Engine options: (not valid)"); return; }
    QStringList cli{"evolver"};
    for(const auto &option : options)
        cli<<(option.contains(' ')?"\""+option+"\"":option);
    const auto model=shell->loadedModelPath;
    if(!model.isEmpty()) cli<<"\""+QDir::toNativeSeparators(model)+"\"";
    preview->setText("Engine options: "+(options.isEmpty()?QString("(none)"):options.join(' '))+
                     "\nPlain CLI equivalent: "+cli.join(' '));
}

bool StartupDialog::restart()
{
    QString why;
    const auto options=composed(&why);
    if(!why.isEmpty()) { status->setText(why); return false; }
    if(!shell->relaunchRequested) { status->setText("This window cannot start an engine."); return false; }
    if(!SavePrompt::surface(*shell)) return false;
    shell->transcript->appendPlainText("[Restarting the engine with startup options: "+
        (options.isEmpty()?QString("(none)"):options.join(' '))+"]");
    const auto previous=shell->engine;
    shell->relaunchRequested(options,shell->loadedModelPath);
    if(shell->engine==previous) {
        status->setText("Restart refused. Check the engine executable and the loaded file.");
        return false;
    }
    shell->workspaceNote="Engine restarted from Startup options with "+
        (options.isEmpty()?QString("no options"):options.join(' '))+".";
    // The engine now runs these values, so none waits for a restart.
    syncStartupSettings(shell->settingsStore,options);
    shell->renderFiles();
    refresh();
    // The new process id is known once the process has started; -Z users
    // attach a debugger to it.
    QTimer::singleShot(1000,this,[this] { refresh(); shell->renderFiles(); });
    return true;
}

void Shell::showStartupOptions()
{
    if(!startupDialog) startupDialog=new StartupDialog(this);
    startupDialog->load(engine?engine->options:QStringList());
    startupDialog->show();
    startupDialog->raise();
}

// D-275 Task 18: Engine startup rows hold values waiting for a restart; these
// read the running options in the same terms and open the dialog with both.
static QVariantMap startupValues(const StartupProfile &profile)
{
    return {{"engineStartup/commandFile",profile.commandFile},
            {"engineStartup/quantities",profile.quantities.isEmpty()?QString("default"):profile.quantities},
            {"engineStartup/threads",profile.threads}};
}

QVariantMap Shell::startupRunningValues() const
{
    return startupValues(StartupProfile::parse(engine?engine->options:QStringList()));
}

// The running engine's profile with only the waiting settings replaced.
static StartupProfile pendingProfile(const Shell &shell,const QStringList &keys)
{
    auto profile=StartupProfile::parse(shell.engine?shell.engine->options:QStringList());
    const auto *store=shell.settingsStore;
    if(keys.contains("engineStartup/commandFile"))
        profile.commandFile=store->value("engineStartup/commandFile").toString();
    if(keys.contains("engineStartup/quantities")) {
        const auto quantities=store->value("engineStartup/quantities").toString();
        profile.quantities=quantities=="default"?QString():quantities;
    }
    if(keys.contains("engineStartup/threads"))
        profile.threads=store->value("engineStartup/threads").toInt();
    return profile;
}

QStringList pendingStartupOptions(const Shell &shell,QString *why)
{
    const auto running=shell.engine?shell.engine->options:QStringList();
    const auto keys=SettingsWindow::pendingRestartKeys(shell.settingsStore,shell.startupRunningValues());
    if(keys.isEmpty()) return running;
    auto profile=pendingProfile(shell,keys);
    if(keys.contains("engineStartup/commandFile") && !profile.commandFile.isEmpty()) {
        profile.commandFile=commandFilePath(shell,profile.commandFile,why);
        if(profile.commandFile.isEmpty()) return running;
    }
    return profile.options();
}

void syncStartupSettings(SettingsStore *store,const QStringList &options)
{
    if(!store) return;
    const auto values=startupValues(StartupProfile::parse(options));
    for(auto it=values.cbegin();it!=values.cend();++it) store->sync(it.key(),it.value());
}

void Shell::showPendingStartupOptions()
{
    showStartupOptions();
    if(!settingsStore) return;
    startupDialog->load(pendingProfile(*this,
        SettingsWindow::pendingRestartKeys(settingsStore,startupRunningValues())).options());
}

void Shell::refreshRestartPending()
{
    auto *chip=findChild<QToolButton *>("restartPendingChip");
    if(!chip) return;
    const auto keys=SettingsWindow::pendingRestartKeys(settingsStore,startupRunningValues());
    QStringList titles;
    for(const auto &key : keys) if(const auto *spec=Settings::find(key)) titles<<spec->title;
    chip->setText(keys.size()==1?QString("1 change waits for restart"):QString("%1 changes wait for restart").arg(keys.size()));
    chip->setToolTip(keys.isEmpty()?QString():QString("Waiting for an engine restart: %1").arg(titles.join(", ")));
    chip->setVisible(!keys.isEmpty());
}
