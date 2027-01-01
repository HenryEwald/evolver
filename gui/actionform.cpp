#include "responsive.h"
// Phase 11 - forms generated from the shared action registry, and the action
// search that offers the same actions.
//
// A form is built from an ActionSpec's parameter schema: one field per
// parameter, its help text beneath it, live validation, and the exact command
// the form will send shown before it is sent. The command goes out through
// `Shell::runAction`, which is `Shell::dispatch` (D-031), so a form, a toolbar
// button and a typed line are the same thing to the engine.
#include "actions.h"
#include "theme.h"
#include "engine.h"
#include "help/controlhelp.h"
#include "help/controllocator.h"
#include "learn/index.h"
#include "learn/levelbadge.h"
#include "shell.h"
#include "feedback.h"
#include "motionstyle.h"
#include "settings/settingssearch.h"
#include "settings/settingsstore.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTimer>
#include <memory>
#include <QSpinBox>
#include <QUrl>
#include <QVBoxLayout>

namespace {

QString availabilityWord(Actions::Availability state)
{
    switch(state) {
    case Actions::Availability::Available: return "Available";
    case Actions::Availability::NeedsModel: return "No model";
    case Actions::Availability::Disabled: return "Unavailable";
    case Actions::Availability::Unknown: return "Unknown";
    }
    return "Unknown";
}

QLabel *helpLabel(const QString &text)
{
    auto label=new QLabel(text);
    label->setWordWrap(true);
    label->setEnabled(false);
    return label;
}

}

ActionForm::ActionForm(const ActionSpec &action,Shell *owner,QWidget *parent)
    : QDialog(parent), spec(action), shell(owner)
{
    setObjectName("actionForm_"+action.id);
    if((action.id=="display.text_delete" || action.id=="display.transform_color") && shell && shell->engine) {
        setProperty("annotationGeneration",shell->engine->stateGeneration);
        setProperty("annotationSession",shell->engine->session);
    }
    setWindowTitle(action.title);
    if(!action.icon.isEmpty()){setProperty("themeIcon",action.icon);setWindowIcon(Theme::icon(action.icon));}
    auto layout=new QVBoxLayout(this);
    auto summary=new QLabel(action.summary);
    summary->setObjectName("actionSummary");
    summary->setWordWrap(true);
    layout->addWidget(summary);

    availabilityLabel=new QLabel;
    availabilityLabel->setObjectName("actionAvailability");
    availabilityLabel->setWordWrap(true);
    layout->addWidget(availabilityLabel);

    auto form=new QFormLayout;
    layout->addLayout(form);
    for(const auto &parameter : action.parameters) {
        QWidget *field=nullptr;
        switch(parameter.kind) {
        case ParamSpec::SelectedElement: {
            auto row=new QWidget;
            auto rowLayout=new QHBoxLayout(row); rowLayout->setContentsMargins(0,0,0,0);
            auto edit=new QLineEdit; edit->setProperty(Help::HelpObjectProperty,"actionFormField"); edit->setReadOnly(true);
            edit->setObjectName("edit_"+parameter.id);
            auto capture=new QPushButton("Capture current selection");
            capture->setObjectName("capture_"+parameter.id);
            Theme::setRole(capture,"command","focus");
            const auto p=parameter;
            connect(capture,&QPushButton::clicked,this,[this,edit,p] {
                QString value;
                const auto token=shell?shell->captureMeshOperand(p,&value):QString();
                edit->setProperty("meshIdentity",token);
                edit->setText(value);
                refresh();
            });
            rowLayout->addWidget(edit); rowLayout->addWidget(capture);
            fields.insert(parameter.id+".edit",edit); field=row;
            break;
        }
        case ParamSpec::Enum: {
            auto box=new QComboBox; box->setProperty(Help::HelpObjectProperty,"actionFormField");
            box->addItems(parameter.choices);
            box->setCurrentText(parameter.defaultValue);
            connect(box,&QComboBox::currentTextChanged,this,[this] { refresh(); });
            field=box;
            break;
        }
        case ParamSpec::FilePath: {
            auto row=new QWidget;
            auto rowLayout=new QHBoxLayout(row);
            rowLayout->setContentsMargins(0,0,0,0);
            auto edit=new QLineEdit(parameter.defaultValue); edit->setProperty(Help::HelpObjectProperty,"actionFormField");
            edit->setObjectName("edit_"+parameter.id);
            connect(edit,&QLineEdit::textChanged,this,[this] { refresh(); });
            auto browse=new QPushButton("Browse...");
            browse->setObjectName("browse_"+parameter.id);
            Theme::setRole(browse,"command","folder-open");
            const bool mustExist=parameter.mustExist;
            connect(browse,&QPushButton::clicked,this,[this,edit,mustExist] {
                const auto path=mustExist?
                    QFileDialog::getOpenFileName(this,"Choose a file",
                        edit->text().isEmpty()?QDir::currentPath():edit->text(),
                        "Evolver datafiles (*.fe);;All files (*)"):
                    QFileDialog::getSaveFileName(this,"Choose a file",
                        edit->text().isEmpty()?
                            QDir(QDir::currentPath()).filePath("snapshot.dmp"):
                            edit->text(),
                        "Evolver datafiles (*.fe *.dmp);;All files (*)");
                if(!path.isEmpty()) edit->setText(path);
            });
            rowLayout->addWidget(edit,1);
            rowLayout->addWidget(browse);
            field=row;
            fields.insert(parameter.id+".edit",edit);
            break;
        }
        case ParamSpec::Count: {
            // A spin box cannot produce a value outside the schema's range, so
            // the range is a property of the control as well as of validation.
            auto spin=new QSpinBox; spin->setProperty(Help::HelpObjectProperty,"actionFormField");
            spin->setAlignment(Qt::AlignRight);
            spin->setRange(int(qMin<qlonglong>(parameter.minimum,INT_MAX)),
                           int(qMin<qlonglong>(parameter.maximum,INT_MAX)));
            spin->setValue(parameter.defaultValue.toInt());
            connect(spin,&QSpinBox::valueChanged,this,[this] { refresh(); });
            field=spin;
            break;
        }
        case ParamSpec::Selector: {
            // Phase 12: the current selection fills this field rather than
            // opening a second selection path. The typed generator stays, and
            // stays the fallback (D-038, D-040).
            auto row=new QWidget;
            auto rowLayout=new QHBoxLayout(row);
            rowLayout->setContentsMargins(0,0,0,0);
            auto edit=new QLineEdit(parameter.defaultValue); edit->setProperty(Help::HelpObjectProperty,"actionFormField");
            edit->setObjectName("edit_"+parameter.id);
            connect(edit,&QLineEdit::textChanged,this,[this] { refresh(); });
            auto use=new QPushButton("Use selection");
            use->setObjectName("useSelection_"+parameter.id);
            Theme::setRole(use,"command","focus");
            const bool selected=shell && shell->selection.isSet() &&
                                !shell->selectionStale;
            use->setEnabled(selected);
            use->setToolTip(selected?
                "Fill this field with "+shell->selection.reference():
                "No confirmed selection; pick an element in the viewport or the "
                "element browser");
            connect(use,&QPushButton::clicked,this,[this,edit] {
                if(!shell || !shell->selection.isSet()) return;
                edit->setText(shell->selection.reference());
            });
            rowLayout->addWidget(edit,1);
            rowLayout->addWidget(use);
            field=row;
            fields.insert(parameter.id+".edit",edit);
            break;
        }
        default: {
            if(parameter.multiline) {
                auto edit=new QPlainTextEdit(parameter.defaultValue); edit->setProperty(Help::HelpObjectProperty,"actionFormField");
                edit->setMaximumHeight(110);
                connect(edit,&QPlainTextEdit::textChanged,this,[this] { refresh(); });
                field=edit;
                break;
            }
            auto edit=new QLineEdit(parameter.defaultValue); edit->setProperty(Help::HelpObjectProperty,"actionFormField");
            connect(edit,&QLineEdit::textChanged,this,[this] { refresh(); });
            if(parameter.kind==ParamSpec::Number) Responsive::alignNumericInput(edit);
            field=edit;
            break;
        }
        }
        field->setObjectName("field_"+parameter.id);
        field->setAccessibleName(parameter.label);
        field->setToolTip(parameter.help);
        auto caption=new QLabel(parameter.label+":");
        caption->setObjectName("label_"+parameter.id);
        form->addRow(caption,field);
        auto help=helpLabel(parameter.help);
        help->setObjectName("help_"+parameter.id);
        form->addRow(QString(),help);
        fields.insert(parameter.id,field);
        rowLabels.insert(parameter.id,caption);
        rowLabels.insert(parameter.id+".help",help);
    }

    if(!action.letterTemplate.isEmpty()) {
        useDefinition=new QCheckBox(
            QString("Run my current definition of \"%1\" instead").arg(action.letter));
        useDefinition->setObjectName("useCurrentDefinition");
        connect(useDefinition,&QCheckBox::toggled,this,[this] { refresh(); });
        layout->addWidget(useDefinition);
    }
    disclosureLabel=new QLabel;
    disclosureLabel->setObjectName("letterDisclosure");
    disclosureLabel->setWordWrap(true);
    layout->addWidget(disclosureLabel);

    // 21an: the captured element's current published value, where the
    // action changes one.
    // 21ao: and the published quantity, instance or quantity mode a quantity
    // tool reports on.
    if(action.coverageRow=="model.orientation_and_wrap" || action.id=="analysis.list_quantity" ||
       action.id=="analysis.list_method_instance" || action.id=="analysis.on_quantity" ||
       action.id=="analysis.on_method_instance" || action.id=="model.convert_to_quantities" ||
       action.id=="hessian.metric_convert" || action.id=="hessian_menu.project_constraints") {
        currentLabel=new QLabel;
        currentLabel->setObjectName("currentValue");
        currentLabel->setWordWrap(true);
        layout->addWidget(currentLabel);
    }
    previewLabel=new QLabel;
    previewLabel->setObjectName("commandPreview");
    previewLabel->setWordWrap(true);
    previewLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(previewLabel);
    errorLabel=new QLabel;
    errorLabel->setObjectName("commandProblem");
    errorLabel->setWordWrap(true);
    layout->addWidget(errorLabel);

    const auto manual=Actions::manualUrl(action,Actions::documentationRoot());
    auto manualRow=new QWidget;
    auto manualLayout=new QHBoxLayout(manualRow);
    manualLayout->setContentsMargins(0,0,0,0);
    auto manualButton=new QPushButton("Manual page");
    manualButton->setObjectName("manualButton");
    Theme::setRole(manualButton,"help","book-open");
    manualButton->setEnabled(!manual.isEmpty());
    connect(manualButton,&QPushButton::clicked,this,[manual] {
        if(!manual.isEmpty()) QDesktopServices::openUrl(QUrl(manual));
    });
    auto manualText=new QLabel(manual.isEmpty()?
        QString("No local manual page found for %1").arg(action.manualFile):
        QString("%1#%2").arg(action.manualFile,action.manualAnchor));
    manualText->setObjectName("manualReference");
    manualText->setEnabled(!manual.isEmpty());
    manualLayout->addWidget(manualButton);
    manualLayout->addWidget(manualText,1);
    layout->addWidget(manualRow);

    buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);
    buttons->setObjectName("actionButtons");
    auto run=buttons->addButton("Send command",QDialogButtonBox::AcceptRole);
    run->setObjectName("runButton");
    Theme::styleButtonBox(buttons);
    Theme::setRole(run,"primary","play");
    connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
    connect(run,&QPushButton::clicked,this,[this] {
        if(spec.id=="display.text_delete" && !blockUse) {
            refresh();
            if(!findChild<QPushButton *>("runButton")->isEnabled()) return;
        }
        if(blockUse) {
            if(previewText.isEmpty()) return;
            blockUse(currentValues());
            accept();
            return;
        }
        if(shell && shell->runAction(spec,currentValues(),"Form: "+spec.title,
                                     useDefinition && useDefinition->isChecked()))
            accept();
    });
    layout->addWidget(buttons);
    refresh();
}

void ActionForm::setBlockMode(std::function<void(const QMap<QString,QString> &)> use)
{
    blockUse=std::move(use);
    setWindowTitle(spec.title+" - program block");
    if(useDefinition) { useDefinition->setChecked(false); useDefinition->setVisible(false); }
    if(auto run=findChild<QPushButton *>("runButton")) run->setText("Use in block");
    refresh();
}

QMap<QString,QString> ActionForm::currentValues() const
{
    QMap<QString,QString> values;
    for(const auto &parameter : spec.parameters) {
        auto widget=fields.value(parameter.id);
        if(auto box=qobject_cast<QComboBox *>(widget))
            values.insert(parameter.id,box->currentText());
        else if(auto spin=qobject_cast<QSpinBox *>(widget))
            values.insert(parameter.id,QString::number(spin->value()));
        else if(auto caption=qobject_cast<QPlainTextEdit *>(widget))
            values.insert(parameter.id,caption->toPlainText());
        else if(auto edit=qobject_cast<QLineEdit *>(widget))
            values.insert(parameter.id,edit->text());
        else if(auto edit2=qobject_cast<QLineEdit *>(fields.value(parameter.id+".edit")))
            values.insert(parameter.id,edit2->text());
    }
    for(const auto &parameter : spec.parameters)
        if(parameter.kind==ParamSpec::SelectedElement)
            values.insert(parameter.id+".identity",fields.value(parameter.id+".edit")->property("meshIdentity").toString());
    return values;
}

void ActionForm::setValue(const QString &id,const QString &value)
{
    auto widget=fields.value(id);
    if(auto box=qobject_cast<QComboBox *>(widget)) box->setCurrentText(value);
    else if(auto spin=qobject_cast<QSpinBox *>(widget)) spin->setValue(value.toInt());
    else if(auto caption=qobject_cast<QPlainTextEdit *>(widget)) caption->setPlainText(value);
    else if(auto edit=qobject_cast<QLineEdit *>(widget)) edit->setText(value);
    else if(auto edit2=qobject_cast<QLineEdit *>(fields.value(id+".edit")))
        edit2->setText(value);
    refresh();
}

QString ActionForm::value(const QString &id) const
{
    return currentValues().value(id);
}

void ActionForm::refresh()
{
    const auto values=currentValues();
    // A parameter that does not apply to the chosen value is hidden rather
    // than left to be filled in and silently ignored.
    for(const auto &parameter : spec.parameters) {
        const bool on=Actions::applies(parameter,values);
        if(auto widget=fields.value(parameter.id)) widget->setVisible(on);
        if(auto caption=rowLabels.value(parameter.id)) caption->setVisible(on);
        if(auto help=rowLabels.value(parameter.id+".help")) help->setVisible(on);
    }

    const auto published=shell?shell->publishedValues():QJsonObject();
    const bool haveState=shell && shell->haveEngineState();
    auto status=Actions::availability(spec,published,haveState);
    if(!blockUse && (spec.id=="display.text_delete" || spec.id=="display.transform_color") && shell && shell->engine &&
       (property("annotationGeneration").toULongLong()!=shell->engine->stateGeneration ||
        property("annotationSession").toString()!=shell->engine->session)) {
        status.state=Actions::Availability::Disabled;
        status.explanation=spec.id=="display.text_delete"?
            "Annotation IDs belong to the previous model or engine session. Reopen Delete positioned text and choose a current published ID.":
            "Transform indexes belong to the previous model or engine session. Reopen Set transform color swap.";
    }
    if(!blockUse && spec.id=="display.transform_color" && status.usable() && shell && shell->engine &&
       values.value("index").toLongLong()>shell->engine->stateValues.value("display").toObject().value("transform_color_count").toString().toLongLong()) {
        status.state=Actions::Availability::Disabled;
        status.explanation="Index exceeds the engine's current transform color array.";
    }
    if(!blockUse && spec.id=="mesh.torus_duplicate" && status.usable() &&
       values.value("period").toLongLong()>published.value("space_dimension").toString().toLongLong()) {
        status.state=Actions::Availability::Disabled;
        status.explanation="Period exceeds the engine's published space dimension.";
    }
    if(!blockUse && spec.id=="model.order_prompt" && status.usable() &&
       published.value("model_type").toString()=="linear" &&
       published.value("space_dimension").toString().toLongLong()>3) {
        status.state=Actions::Availability::Disabled;
        status.explanation="The engine supports space dimension > 3 only in the linear model (model.c).";
    }
    availabilityLabel->setText(availabilityWord(status.state)+
        (status.explanation.isEmpty()?QString():" - "+status.explanation));

    const bool definition=useDefinition && useDefinition->isChecked();
    ActionSpec effective=spec;
    if(definition) effective.commandTemplate=spec.letterTemplate;
    QString problem;
    previewText=Actions::preview(effective,values,&problem);
    for(const auto &parameter : spec.parameters) {
        if(parameter.kind!=ParamSpec::SelectedElement || !Actions::applies(parameter,values)) continue;
        if(auto capture=findChild<QPushButton *>("capture_"+parameter.id))
            capture->setEnabled(!blockUse && shell && shell->engine && !shell->selectionStale &&
                shell->selection.revision==shell->engine->stateRevision &&
                parameter.choices.contains(shell->selection.typeWord()));
        const auto why=blockUse?QString("Captured runtime selections cannot be emitted as program blocks."):
            shell?shell->meshOperandProblem(spec,values):QString("No selection owner.");
        if(!why.isEmpty()) { previewText.clear(); problem=why; }
    }
    if(!blockUse && shell && !previewText.isEmpty()) {
        auto why=shell->elementCreationProblem(spec,values);
        if(why.isEmpty()) why=shell->elementFlagProblem(spec,values);
        if(why.isEmpty()) why=shell->quantityToolProblem(spec,values);
        if(!why.isEmpty()) { previewText.clear(); problem=why; }
    }
    if(currentLabel) currentLabel->setText(shell?shell->operandCurrentValue(spec,values):QString());
    const QString verb=blockUse?"Block emits":"Command to send";
    previewLabel->setText(previewText.isEmpty()?
        verb+": (not valid yet)":verb+":  "+previewText);
    if(spec.id=="evolve.jiggle_once" || spec.id=="evolve.longj" || spec.id=="evolve.gravity_prompt" || spec.id=="mesh.torus_duplicate" || spec.id=="model.order_prompt" || spec.id=="analysis.force_dump" || spec.id=="flow.deturck" || spec.id=="flow.homothety" || spec.id=="debug.alice") {
        QStringList replies;
        for(const auto &p : spec.parameters) if(Actions::applies(p,values))
            replies << p.label+": "+(values.value(p.id).isEmpty()?"<empty reply>":
                p.kind==ParamSpec::FilePath?QFileInfo(values.value(p.id).trimmed()).absoluteFilePath():values.value(p.id));
        previewLabel->setText("Command to send: "+previewText+"\nPrompt replies in order:\n"+replies.join("\n"));
        if(blockUse) { previewText.clear(); problem="Prompted operations run from their guided forms; they cannot be emitted as a single program block."; }
    }
    if(spec.id.startsWith("hessian_menu.")) {
        QStringList replies;
        for(const auto &reply : Actions::hessianMenuReplies(spec,values))
            replies << reply.first.trimmed()+" -> "+reply.second;
        previewLabel->setText(previewText.isEmpty()?verb+": (not valid yet)":
            "Command to send: "+previewText+"\nPrompt replies in order:\n"+replies.join("\n"));
        if(blockUse) { previewText.clear(); problem="Prompted operations run from their guided forms; they cannot be emitted as a single program block."; }
    }
    if(spec.id=="display.navigate" && !previewText.isEmpty()) {
        QString visible=previewText;
        for(int code=28;code<=31;++code)
            visible.replace(QChar(code),QString("<0x%1>").arg(code,2,16,QChar('0')));
        if(visible!=previewText)
            previewLabel->setText(verb+" (one engine control byte shown in hex):  "+visible);
    }
    errorLabel->setText(problem);
    // D-252 S13: the field a problem names gets an error ring and the
    // problem as its accessible description; the message stays in
    // commandProblem under the form. Verification routes keep the old form.
    if(Feedback::overlaysEnabled())
        for(const auto &parameter : spec.parameters)
            if(auto field=fields.value(parameter.id)) {
                const bool named=!problem.isEmpty() && field->isVisible()
                    && ((!parameter.label.isEmpty() && problem.contains(parameter.label,Qt::CaseInsensitive))
                        || problem.contains("'"+parameter.id+"'") || problem.contains("“"+parameter.id+"”"));
                MotionStyle::setInvalid(field,named?problem:QString());
            }

    if(definition)
        disclosureLabel->setText(QString(
            "This sends the bare letter %1, so it runs whatever %1 currently "
            "means in this model, which may be a datafile's redefinition and "
            "not the built-in command.").arg(spec.letter));
    else
        disclosureLabel->setText(Actions::letterDisclosure(spec,published,haveState));
    disclosureLabel->setVisible(!disclosureLabel->text().isEmpty());

    if(auto run=findChild<QPushButton *>("runButton")) {
        if(blockUse) {
            run->setEnabled(!previewText.isEmpty());
            run->setToolTip(previewText.isEmpty()?problem:"The block will emit: "+previewText);
            return;
        }
        run->setEnabled(!previewText.isEmpty() && status.usable());
        run->setToolTip(previewText.isEmpty()?problem:
            status.usable()?"Sends: "+previewText:status.explanation);
    }
}

// ---- action search --------------------------------------------------------

ActionSearch::ActionSearch(Shell *owner,QWidget *parent)
    : QDialog(parent), shell(owner)
{
    setObjectName("actionSearch");
    setWindowTitle("Search actions");
    resize(620,440);
    auto layout=new QVBoxLayout(this);
    auto filter=new QLineEdit;
    filter->setObjectName("actionSearchFilter");
    filter->setPlaceholderText("Search by name, command or keyword");
    filter->setAccessibleName("Search actions");
    layout->addWidget(filter);
    auto results=new QListWidget;
    results->setObjectName("actionSearchResults");
    results->setAccessibleName("Matching actions");
    layout->addWidget(results,1);
    auto detail=new QLabel;
    detail->setObjectName("actionSearchDetail");
    detail->setWordWrap(true);
    layout->addWidget(detail);

    auto describe=[this](const ActionSpec &action) {
        const auto published=shell?shell->publishedValues():QJsonObject();
        const bool haveState=shell && shell->haveEngineState();
        const auto status=Actions::availability(action,published,haveState);
        if(action.id.startsWith("viewport."))
            return QString("%1 - %2\n%3").arg(action.title,availabilityWord(status.state),action.summary);
        QString error;
        const auto preview=Actions::preview(action,Actions::defaults(action),&error);
        return QString("%1  -  %2\n%3\n%4")
            .arg(action.title,availabilityWord(status.state),
                 preview.isEmpty()?QString("needs values: ")+error:
                     "sends: "+preview,
                 status.explanation.isEmpty()?action.summary:status.explanation);
    };

    auto rebuild=[this,results,filter,describe] {
        results->clear();
        for(auto action : Actions::search(filter->text())) {
            const auto published=shell?shell->publishedValues():QJsonObject();
            const bool haveState=shell && shell->haveEngineState();
            const auto status=Actions::availability(*action,published,haveState);
            QString error;
            const auto preview=Actions::preview(*action,Actions::defaults(*action),&error);
            auto item=new QListWidgetItem(QString("%1   [%2]   %3")
                .arg(action->title,availabilityWord(status.state),
                     action->id.startsWith("viewport.")?action->summary:preview.isEmpty()?action->commandTemplate:preview));
            if(!action->icon.isEmpty())Theme::themed(item,action->icon);
            item->setData(Qt::UserRole,action->id);
            item->setToolTip(describe(*action));
            results->addItem(item);
        }
        // Guided tutorials are GUI-local, not engine operations, so they are
        // not registry actions. They come after the registry hits, from the
        // index behind Learn, then the other Help > Tutorials rows.
        auto menu=shell?shell->findChild<QMenu *>("tutorialMenu"):nullptr;
        const auto terms=filter->text().simplified().toLower().split(' ',Qt::SkipEmptyParts);
        auto tutorialRow=[&](const QString &name,const QString &title,const QString &tip,
                             const QString &kind,const QString &place) {
            const auto haystack=(title+' '+tip+' '+kind+" tutorial lesson learn help").toLower();
            for(const auto &term : terms) if(!haystack.contains(term)) return;
            auto item=new QListWidgetItem(QString("%1   [%2]   %3").arg(title,kind,place));
            item->setData(Qt::UserRole,"tutorial:"+name);
            item->setToolTip(tip.isEmpty()?title:tip);
            results->addItem(item);
        };
        for(const auto &entry : Learn::bundled().entries()) {
            const int level=Learn::levelNumber(entry.level);
            tutorialRow(Learn::openActionName(entry),entry.title,entry.summary,
                        level?Learn::levelWord(level)+" tutorial":QString("Tutorial"),"Learn");
        }
        for(auto entry : menu?menu->actions():QList<QAction *>()) {
            const auto name=entry->objectName();
            if(name.startsWith("tutorial") && !name.startsWith("tutorialOpen."))
                tutorialRow(name,QString(entry->text()).remove('&'),entry->toolTip(),"Tutorial","Help > Tutorials");
        }
        // D-275 Task 25: settings after the operations, under a "Settings"
        // header, ranked by the Settings window's search. A Bool row toggles
        // in place, a Choice row lists its choices, other rows open the
        // Settings window at the row.
        auto *store=shell?shell->settingsStore:nullptr;
        if(store && !terms.isEmpty()) {
            // Initial flags and check states emit itemChanged too. Only edits
            // after construction may write settings or dispatch to the engine.
            const QSignalBlocker quiet(results);
            const auto matches=Settings::search(filter->text(),*store,shell->publishedValues());
            if(!matches.isEmpty()) {
                auto header=new QListWidgetItem("Settings");
                header->setFlags(Qt::NoItemFlags);
                header->setData(Qt::UserRole,"settingsHeader");
                auto bold=header->font();
                bold.setBold(true);
                header->setFont(bold);
                results->addItem(header);
            }
            for(const auto &match : matches) {
                const auto &spec=*match.spec;
                const auto value=store->value(spec.key);
                const auto badge=Settings::scopeBadge(spec.scope);
                auto add=[&](const QString &text,const QString &choice) {
                    auto item=new QListWidgetItem(text);
                    item->setData(Qt::UserRole,"setting:"+spec.key);
                    item->setData(Qt::UserRole+1,choice);
                    if(!spec.icon.isEmpty()) Theme::themed(item,spec.icon);
                    item->setToolTip(spec.summary);
                    results->addItem(item);
                    return item;
                };
                if(spec.type==Settings::Type::Bool) {
                    auto item=add(QString("%1   [Setting]   %2").arg(spec.title,badge),QString());
                    item->setFlags(item->flags()|Qt::ItemIsUserCheckable);
                    item->setCheckState(value.toBool()?Qt::Checked:Qt::Unchecked);
                } else if(spec.type==Settings::Type::Choice) {
                    for(const auto &choice : spec.choices) {
                        auto item=add(QString("%1: %2   [Setting]   %3").arg(spec.title,choice.label,badge),choice.value);
                        if(!choice.icon.isEmpty()) Theme::themed(item,choice.icon);
                        if(value.toString()==choice.value) {
                            auto font=item->font();
                            font.setBold(true);
                            item->setFont(font);
                        }
                    }
                } else {
                    add(QString("%1   [Setting]   %2").arg(spec.title,badge),QString());
                }
            }
        }
        for(int row=0;row<results->count();++row)
            if(results->item(row)->flags()&Qt::ItemIsSelectable) { results->setCurrentRow(row); break; }
    };
    connect(filter,&QLineEdit::textChanged,this,rebuild);
    auto *store=shell?shell->settingsStore:nullptr;
    auto settingDetail=[this,store](QListWidgetItem *item) {
        const auto key=item->data(Qt::UserRole).toString().mid(8);
        const auto *spec=Settings::find(key);
        if(!spec || !store) return QString();
        QString text=QString("%1  -  %2\n%3").arg(spec->title,Settings::scopeBadge(spec->scope),spec->summary);
        if(spec->type==Settings::Type::Bool)
            text+=QString("\nNow %1. Enter or click switches it here.").arg(store->value(key).toBool()?"on":"off");
        else if(spec->type!=Settings::Type::Choice)
            text+="\nEnter opens the Settings window at this setting.";
        if(property("settingNoteKey").toString()==key && !property("settingNote").toString().isEmpty())
            text+="\n"+property("settingNote").toString();
        return text;
    };
    // Shows each setting item's value from the store: the check of a Bool,
    // the bold choice of a Choice.
    auto refreshSettings=[results,store] {
        if(!store) return;
        const QSignalBlocker quiet(results);
        for(int row=0;row<results->count();++row) {
            auto item=results->item(row);
            const auto id=item->data(Qt::UserRole).toString();
            if(!id.startsWith("setting:")) continue;
            const auto *spec=Settings::find(id.mid(8));
            if(!spec) continue;
            const auto value=store->value(spec->key);
            if(spec->type==Settings::Type::Bool) item->setCheckState(value.toBool()?Qt::Checked:Qt::Unchecked);
            else if(spec->type==Settings::Type::Choice) {
                auto font=item->font();
                font.setBold(value.toString()==item->data(Qt::UserRole+1).toString());
                item->setFont(font);
            }
        }
    };
    connect(results,&QListWidget::currentItemChanged,this,
            [this,detail,describe,settingDetail](QListWidgetItem *item) {
        if(!item) { detail->clear(); return; }
        const auto id=item->data(Qt::UserRole).toString();
        if(id.startsWith("tutorial:")) { detail->setText(item->toolTip()); return; }
        if(id.startsWith("setting:")) { detail->setText(settingDetail(item)); return; }
        if(auto action=Actions::find(id))
            detail->setText(describe(*action));
    });
    // Sets a setting from its item. Engine rows go through the store's
    // engine sender (EngineSettings::send), whose refusal is shown and the
    // item reverts; a sent change shows once the engine publishes it.
    auto applySetting=[this,results,detail,store,settingDetail,refreshSettings](QListWidgetItem *item,const QVariant &value) {
        const auto key=item->data(Qt::UserRole).toString().mid(8);
        const auto *spec=Settings::find(key);
        if(!spec || !store) return;
        store->setValue(key,value,"you");
        QString note;
        if(spec->scope==Settings::Scope::Engine)
            note=store->lastRefused()?"Not sent: "+store->lastNote():"Sent: "+store->lastNote();
        setProperty("settingNoteKey",key);
        setProperty("settingNote",note);
        if(spec->scope!=Settings::Scope::Engine || store->lastRefused()) refreshSettings();
        if(results->currentItem()==item) detail->setText(settingDetail(item));
    };
    connect(results,&QListWidget::itemChanged,this,[applySetting](QListWidgetItem *item) {
        if(!item->data(Qt::UserRole).toString().startsWith("setting:")) return;
        if(!(item->flags()&Qt::ItemIsUserCheckable)) return;
        applySetting(item,item->checkState()==Qt::Checked);
    });
    if(store) connect(store,&SettingsStore::changed,this,[results,detail,refreshSettings,settingDetail] {
        refreshSettings();
        if(auto item=results->currentItem(); item && item->data(Qt::UserRole).toString().startsWith("setting:"))
            detail->setText(settingDetail(item));
    });
    // One Enter can reach open twice: the filter's returnPressed or the
    // list's itemActivated, then the dialog's default Open button (the line
    // edit and the list pass Enter on). A second call in the same event-loop
    // turn would switch a Bool setting back, so it is skipped.
    auto opening=std::make_shared<bool>(false);
    auto open=[this,results,applySetting,opening] {
        if(*opening) return;
        *opening=true;
        QTimer::singleShot(0,this,[opening] { *opening=false; });
        auto item=results->currentItem();
        if(!item || !shell) return;
        const auto id=item->data(Qt::UserRole).toString();
        if(id.startsWith("setting:")) {
            const auto *spec=Settings::find(id.mid(8));
            if(!spec) return;
            if(spec->type==Settings::Type::Bool) {
                item->setCheckState(item->checkState()==Qt::Checked?Qt::Unchecked:Qt::Checked);
                return;
            }
            if(spec->type==Settings::Type::Choice) {
                applySetting(item,item->data(Qt::UserRole+1));
                return;
            }
            accept();
            shell->showSettingInWindow(spec->key);
            return;
        }
        accept();
        if(id.startsWith("tutorial:")) {
            Help::needTutorialActions(shell);
            if(auto entry=shell->findChild<QAction *>(id.mid(9))) entry->trigger();
            return;
        }
        shell->openActionForm(id);
    };
    connect(results,&QListWidget::itemActivated,this,open);
    connect(filter,&QLineEdit::returnPressed,this,open);
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Close);
    auto openButton=buttons->addButton("Open",QDialogButtonBox::AcceptRole);
    openButton->setObjectName("actionSearchOpen");
    Theme::styleButtonBox(buttons);
    connect(openButton,&QPushButton::clicked,this,open);
    connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
    layout->addWidget(buttons);
    rebuild();
    filter->setFocus();
}
