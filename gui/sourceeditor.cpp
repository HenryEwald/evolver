// Phase 18 - source documents and procedure forms.
//
// Syntax colour and completion are assistance only. Evolver's lexer/parser is
// the sole execution authority: saved files travel through LOAD/READ and a
// selected snippet travels through the same Shell::dispatch as the console.
#include "shell.h"
#include "actions.h"
#include "engine.h"
#include <QAction>
#include <QComboBox>
#include <QCoreApplication>
#include <QColor>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QSplitter>
#include <QSyntaxHighlighter>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextBrowser>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>

namespace {
QString quoted(const QString &value)
{
    QString out=value; out.replace("\\","\\\\"); out.replace("\"","\\\"");
    return "\""+QDir::fromNativeSeparators(out)+"\"";
}

QStringList languageWords()
{
    return {
        "read","load","permload","addload","procedure","function","define",
        "local","return","if","then","else","while","do","for","foreach",
        "where","set","unset","print","printf","list","show","help","quit",
        "vertex","edge","facet","body","facetedge","vertices","edges","facets",
        "bodies","constraint","boundary","quantity","method_instance","parameter",
        "real","integer","string","element_id","fixed","energy","content",
        "linear","quadratic","lagrange","soapfilm","torus","symmetric_content",
        "on","off","and","or","not","sin","cos","tan","asin","acos","atan",
        "atan2","sqrt","exp","log","abs","floor","ceil","min","max","pi","e"
    };
}

class SourceHighlighter : public QSyntaxHighlighter
{
public:
    explicit SourceHighlighter(QTextDocument *document) : QSyntaxHighlighter(document) {}
protected:
    void highlightBlock(const QString &text) override
    {
        QTextCharFormat keyword; keyword.setForeground(QColor(30,80,180));
        keyword.setFontWeight(QFont::Bold);
        static const QRegularExpression words("\\b("+
            languageWords().join('|')+")\\b",QRegularExpression::CaseInsensitiveOption);
        auto it=words.globalMatch(text);
        while(it.hasNext()) { const auto m=it.next(); setFormat(m.capturedStart(),m.capturedLength(),keyword); }
        QTextCharFormat number; number.setForeground(QColor(125,45,145));
        static const QRegularExpression numbers("\\b(?:[0-9]+(?:\\.[0-9]*)?|\\.[0-9]+)(?:[eE][+-]?[0-9]+)?\\b");
        it=numbers.globalMatch(text);
        while(it.hasNext()) { const auto m=it.next(); setFormat(m.capturedStart(),m.capturedLength(),number); }
        QTextCharFormat string; string.setForeground(QColor(20,125,75));
        static const QRegularExpression strings("\"(?:\\\\.|[^\"\\\\])*\"");
        it=strings.globalMatch(text);
        while(it.hasNext()) { const auto m=it.next(); setFormat(m.capturedStart(),m.capturedLength(),string); }
        QTextCharFormat comment; comment.setForeground(QColor(100,110,115)); comment.setFontItalic(true);
        const int slash=text.indexOf("//");
        const int hash=text.indexOf('#');
        int start=slash<0?hash:(hash<0?slash:qMin(slash,hash));
        if(start>=0) setFormat(start,text.size()-start,comment);
    }
};

class SourceEdit : public QPlainTextEdit
{
public:
    using QPlainTextEdit::QPlainTextEdit;
protected:
    void keyPressEvent(QKeyEvent *event) override
    {
        if(event->key()==Qt::Key_Space && event->modifiers().testFlag(Qt::ControlModifier)) {
            QTextCursor word=textCursor(); word.select(QTextCursor::WordUnderCursor);
            const auto prefix=word.selectedText();
            auto choices=property("completionWords").toStringList();
            choices.removeDuplicates(); choices.sort(Qt::CaseInsensitive);
            QMenu menu;
            int shown=0;
            for(const auto &choice:choices) {
                if(!prefix.isEmpty() && !choice.startsWith(prefix,Qt::CaseInsensitive)) continue;
                auto action=menu.addAction(choice);
                connect(action,&QAction::triggered,this,[this,word,choice]() mutable {
                    auto replace=word; replace.insertText(choice); setTextCursor(replace);
                });
                if(++shown==20) break;
            }
            if(shown) menu.exec(mapToGlobal(cursorRect().bottomLeft()));
            return;
        }
        QPlainTextEdit::keyPressEvent(event);
    }
};

QString tabName(QPlainTextEdit *edit)
{
    const auto path=edit->property("sourcePath").toString();
    QString name=path.isEmpty()?edit->property("sourceKind").toString()+" source":
                                QFileInfo(path).fileName();
    if(edit->document()->isModified()) name.prepend('*');
    return name;
}
}

QPlainTextEdit *Shell::currentSourceEditor() const
{
    return sourceTabs?qobject_cast<QPlainTextEdit *>(sourceTabs->currentWidget()):nullptr;
}

void Shell::buildSourcePanel()
{
    auto root=new QWidget;
    auto outer=new QVBoxLayout(root);
    auto tools=new QToolBar;
    tools->setObjectName("sourceToolbar");
    outer->addWidget(tools);
    auto split=new QSplitter;
    outer->addWidget(split,1);
    sourceTabs=new QTabWidget;
    sourceTabs->setObjectName("sourceTabs");
    sourceTabs->setTabsClosable(true);
    sourceTabs->setDocumentMode(true);
    split->addWidget(sourceTabs);
    auto assistance=new QWidget;
    auto side=new QVBoxLayout(assistance);
    sourceStatus=new QLabel("Editor text is separate from engine state");
    sourceStatus->setObjectName("sourceStatus"); sourceStatus->setWordWrap(true);
    side->addWidget(sourceStatus);
    side->addWidget(new QLabel("Engine symbols and callables"));
    sourceSymbols=new QListWidget;
    sourceSymbols->setObjectName("sourceSymbols");
    sourceSymbols->setToolTip("Published by the engine symbol table; double-click to insert");
    side->addWidget(sourceSymbols,1);
    sourceProcedures=new QComboBox;
    sourceProcedures->setObjectName("sourceProcedures");
    side->addWidget(new QLabel("Procedure form")); side->addWidget(sourceProcedures);
    procedureFields=new QWidget; procedureFields->setObjectName("procedureFields");
    procedureFields->setLayout(new QFormLayout);
    side->addWidget(procedureFields);
    procedurePreview=new QLabel;
    procedurePreview->setObjectName("procedurePreview");
    procedurePreview->setTextInteractionFlags(Qt::TextSelectableByMouse);
    side->addWidget(procedurePreview);
    auto invoke=new QPushButton("Run procedure"); invoke->setObjectName("invokeProcedure");
    connect(invoke,&QPushButton::clicked,this,&Shell::invokeCurrentProcedure);
    side->addWidget(invoke);
    side->addWidget(new QLabel("Source diagnostics"));
    sourceDiagnostics=new QListWidget;
    sourceDiagnostics->setObjectName("sourceDiagnostics");
    side->addWidget(sourceDiagnostics,1);
    sourceHelpTarget=new QLabel("Local help: select a word and press F1");
    sourceHelpTarget->setObjectName("sourceHelpTarget"); sourceHelpTarget->setWordWrap(true);
    side->addWidget(sourceHelpTarget);
    split->addWidget(assistance); split->setStretchFactor(0,3); split->setStretchFactor(1,1);

    sourceDock=new QDockWidget("Source",this);
    sourceDock->setObjectName("source"); sourceDock->setWidget(root);
    addDockWidget(Qt::RightDockWidgetArea,sourceDock);
    tabifyDockWidget(inspectorDock,sourceDock);
    for(auto action:menuBar()->actions()) if(action->menu() && action->text()=="&Window")
        action->menu()->addAction(sourceDock->toggleViewAction());

    auto addEditor=[this](const QString &kind,const QString &path,const QString &text) {
        auto edit=new SourceEdit;
        edit->setObjectName("sourceEditor"); edit->setLineWrapMode(QPlainTextEdit::NoWrap);
        edit->setTabStopDistance(edit->fontMetrics().horizontalAdvance(' ')*4);
        edit->setProperty("sourceKind",kind); edit->setProperty("sourcePath",path);
        edit->setPlainText(text); edit->document()->setModified(false);
        new SourceHighlighter(edit->document());
        const int index=sourceTabs->addTab(edit,tabName(edit)); sourceTabs->setCurrentIndex(index);
        connect(edit->document(),&QTextDocument::modificationChanged,this,[this,edit](bool modified) {
            const int at=sourceTabs->indexOf(edit); if(at>=0) sourceTabs->setTabText(at,tabName(edit));
            sourceStatus->setText(modified?
                "Unsaved editor text - engine state and the saved file are unchanged":
                "Saved source on disk - it is not necessarily the source loaded in the engine");
        });
        connect(edit,&QPlainTextEdit::cursorPositionChanged,this,[this,edit] {
            const auto cursor=edit->textCursor();
            sourceStatus->setToolTip(QString("Line %1, column %2").arg(cursor.blockNumber()+1)
                                      .arg(cursor.positionInBlock()+1));
        });
        renderSourceAssistance();
        return edit;
    };
    tools->addAction("New .fe",this,[addEditor] { addEditor(".fe",QString(),QString()); });
    tools->addAction("New .cmd",this,[addEditor] { addEditor(".cmd",QString(),QString()); });
    tools->addAction("Open...",this,[this] {
        const auto path=QFileDialog::getOpenFileName(this,"Open Evolver source",QDir::currentPath(),
            "Evolver source (*.fe *.cmd);;All files (*)");
        if(!path.isEmpty()) openSourceFile(path);
    });
    tools->addAction("Save",this,[this] { saveCurrentSource(); });
    tools->addSeparator();
    tools->addAction("Run selection",this,&Shell::runSourceSelection);
    tools->addAction("Run file",this,&Shell::runCurrentSourceFile);
    tools->addAction("Local help",this,[this] {
        auto edit=currentSourceEditor(); if(!edit) return;
        auto cursor=edit->textCursor(); cursor.select(QTextCursor::WordUnderCursor);
        showSourceHelp(cursor.selectedText());
    });
    connect(sourceTabs,&QTabWidget::tabCloseRequested,this,[this](int index) {
        auto edit=qobject_cast<QPlainTextEdit *>(sourceTabs->widget(index));
        if(edit && edit->document()->isModified()) {
            sourceStatus->setText("Unsaved editor text retained; save it before closing the tab"); return;
        }
        delete sourceTabs->widget(index);
    });
    connect(sourceTabs,&QTabWidget::currentChanged,this,[this] { renderSourceAssistance(); });
    connect(sourceSymbols,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem *item) {
        if(auto edit=currentSourceEditor()) edit->insertPlainText(item->data(Qt::UserRole).toString());
    });
    connect(sourceDiagnostics,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem *item) {
        navigateSource(item->data(Qt::UserRole).toString(),item->data(Qt::UserRole+1).toInt());
    });
    connect(sourceProcedures,qOverload<int>(&QComboBox::currentIndexChanged),this,
            [this](int) { renderSourceAssistance(); });

    auto scripts=menuBar()->actions().value(6)->menu();
    if(scripts) {
        scripts->clear();
        scripts->addAction("Open source...",this,[this] { sourceDock->show(); sourceDock->raise(); });
        scripts->addAction("Run selection",this,&Shell::runSourceSelection);
        scripts->addAction("Run file",this,&Shell::runCurrentSourceFile);
    }
}

bool Shell::openSourceFile(const QString &path)
{
    QFile file(path); if(!file.open(QIODevice::ReadOnly)) return false;
    const auto absolute=QFileInfo(path).absoluteFilePath();
    for(int i=0;i<sourceTabs->count();++i) {
        auto edit=qobject_cast<QPlainTextEdit *>(sourceTabs->widget(i));
        if(edit && QFileInfo(edit->property("sourcePath").toString()).absoluteFilePath()==absolute) {
            sourceTabs->setCurrentIndex(i); return true;
        }
    }
    auto edit=new SourceEdit;
    edit->setObjectName("sourceEditor"); edit->setLineWrapMode(QPlainTextEdit::NoWrap);
    edit->setProperty("sourcePath",absolute);
    edit->setProperty("sourceKind","."+QFileInfo(absolute).suffix().toLower());
    edit->setPlainText(QString::fromUtf8(file.readAll())); edit->document()->setModified(false);
    new SourceHighlighter(edit->document());
    const int index=sourceTabs->addTab(edit,tabName(edit)); sourceTabs->setCurrentIndex(index);
    connect(edit->document(),&QTextDocument::modificationChanged,this,[this,edit](bool modified) {
        const int at=sourceTabs->indexOf(edit); if(at>=0) sourceTabs->setTabText(at,tabName(edit));
        sourceStatus->setText(modified?
            "Unsaved editor text - engine state and the saved file are unchanged":
            "Saved source on disk - it is not necessarily the source loaded in the engine");
    });
    renderSourceAssistance();
    return true;
}

bool Shell::saveCurrentSource(const QString &requested)
{
    auto edit=currentSourceEditor(); if(!edit) return false;
    QString path=requested.isEmpty()?edit->property("sourcePath").toString():requested;
    if(path.isEmpty()) path=QFileDialog::getSaveFileName(this,"Save Evolver source",QDir::currentPath(),
        edit->property("sourceKind").toString()==".fe"?"Evolver datafile (*.fe)":"Evolver commands (*.cmd)");
    if(path.isEmpty()) return false;
    QFile file(path); if(!file.open(QIODevice::WriteOnly|QIODevice::Truncate)) return false;
    if(file.write(edit->toPlainText().toUtf8())<0) return false;
    edit->setProperty("sourcePath",QFileInfo(path).absoluteFilePath());
    edit->document()->setModified(false);
    sourceTabs->setTabText(sourceTabs->indexOf(edit),tabName(edit));
    sourceStatus->setText("Saved source on disk - engine state is unchanged until it is run");
    return true;
}

bool Shell::runCurrentSourceFile()
{
    auto edit=currentSourceEditor(); if(!edit || !engine) return false;
    const auto path=edit->property("sourcePath").toString();
    if(path.isEmpty()) { sourceStatus->setText("Run file needs a saved source path"); return false; }
    activeSourcePath=path; activeSourceLine=1; activeSourcePrefixLines=0; activeSourceSelection=false;
    if(edit->document()->isModified()) sourceStatus->setText(
        "Running the saved file; unsaved editor text remains separate and is not sent");
    else sourceStatus->setText("Running the saved file through the Evolver interpreter");
    if(edit->property("sourceKind").toString()==".fe") return openModel(path);
    return runAction("session.read",{{"path",path}},"Source: Run file");
}

bool Shell::runSourceSelection()
{
    auto edit=currentSourceEditor(); if(!edit || !engine) return false;
    auto cursor=edit->textCursor(); if(!cursor.hasSelection()) {
        sourceStatus->setText("Select Evolver source before using Run selection"); return false;
    }
    const auto path=edit->property("sourcePath").toString();
    QString command=cursor.selectedText(); command.replace(QChar(0x2029),'\n');
    activeSourcePath=path; activeSourceLine=cursor.document()->findBlock(cursor.selectionStart()).blockNumber()+1;
    activeSourceSelection=true; activeSourcePrefixLines=0;
    if(!path.isEmpty()) {
        command="chdir "+quoted(QFileInfo(path).absolutePath())+";\n"+command;
        activeSourcePrefixLines=1;
    }
    sourceStatus->setText("Running the selected editor text; the rest of the buffer is not sent");
    return dispatch(command,"Source: Run selection");
}

void Shell::renderSourceAssistance()
{
    if(!sourceSymbols || !sourceProcedures) return;
    const auto keep=sourceProcedures->currentData().toString();
    sourceSymbols->clear(); procedureMetadata.clear();
    QStringList completions=languageWords();
    const auto symbols=engine?engine->stateValues.value("symbols").toArray():QJsonArray();
    for(const auto &value:symbols) {
        const auto symbol=value.toObject();
        const auto name=symbol.value("name").toString();
        if(name.isEmpty()) continue;
        completions<<name;
        auto item=new QListWidgetItem(name+"  ["+symbol.value("kind").toString()+
            (symbol.value("type").toString().isEmpty()?QString():", "+symbol.value("type").toString())+"]");
        item->setData(Qt::UserRole,name); sourceSymbols->addItem(item);
        if(symbol.value("kind").toString()=="procedure") procedureMetadata.insert(name,symbol);
    }
    for(int i=0;i<sourceTabs->count();++i)
        sourceTabs->widget(i)->setProperty("completionWords",completions);
    QSignalBlocker blocker(sourceProcedures);
    sourceProcedures->clear();
    for(auto it=procedureMetadata.cbegin();it!=procedureMetadata.cend();++it)
        sourceProcedures->addItem(it.key(),it.key());
    int selected=sourceProcedures->findData(keep); if(selected<0) selected=0;
    if(sourceProcedures->count()) sourceProcedures->setCurrentIndex(selected);
    auto form=qobject_cast<QFormLayout *>(procedureFields->layout());
    while(auto item=form->takeAt(0)) { delete item->widget(); delete item; }
    if(!sourceProcedures->count()) { procedurePreview->setText("No procedure published by the engine"); return; }
    const auto name=sourceProcedures->currentData().toString();
    const auto arguments=procedureMetadata.value(name).value("arguments").toArray();
    auto update=[this,name] {
        QStringList values;
        const auto fields=procedureFields->findChildren<QLineEdit *>(QString(),Qt::FindDirectChildrenOnly);
        for(auto field:fields) values<<field->text();
        procedurePreview->setText(name+"("+values.join(", ")+")");
    };
    for(const auto &value:arguments) {
        const auto arg=value.toObject(); auto field=new QLineEdit(procedureFields);
        field->setObjectName("procedureArg_"+arg.value("name").toString());
        field->setPlaceholderText(arg.value("type").toString());
        form->addRow(arg.value("name").toString()+" ("+arg.value("type").toString()+"):",field);
        connect(field,&QLineEdit::textChanged,this,[update](const QString &) { update(); });
    }
    update();
}

bool Shell::invokeCurrentProcedure()
{
    if(!sourceProcedures || !sourceProcedures->count()) return false;
    QStringList values;
    for(auto field:procedureFields->findChildren<QLineEdit *>(QString(),Qt::FindDirectChildrenOnly)) {
        if(field->text().trimmed().isEmpty()) { sourceStatus->setText("Every procedure argument needs a value"); return false; }
        values<<field->text().trimmed();
    }
    const auto command=sourceProcedures->currentData().toString()+"("+values.join(", ")+")";
    procedurePreview->setText(command);
    return dispatch(command,"Source: Procedure form");
}

void Shell::addSourceDiagnostic(const QString &severity,const QString &code,
    const QString &text,const QString &file,int line,const QString &kind)
{
    if(!sourceDiagnostics) return;
    QString resolved=file;
    if(resolved.isEmpty() && activeSourceSelection) resolved=activeSourcePath;
    if(!resolved.isEmpty() && QFileInfo(resolved).isRelative()) {
        const auto base=activeSourcePath.isEmpty()?(engine?engine->workingDirectory():QDir::currentPath()):
                                                  QFileInfo(activeSourcePath).absolutePath();
        const auto candidate=QDir(base).absoluteFilePath(resolved);
        if(QFileInfo::exists(candidate)) resolved=candidate;
    }
    int mapped=line;
    if(activeSourceSelection && (file.isEmpty() || file=="stdin"))
        mapped=qMax(1,activeSourceLine+line-activeSourcePrefixLines-1);
    auto item=new QListWidgetItem(severity.toUpper()+" "+code+"  "+
        (resolved.isEmpty()?QString():QFileInfo(resolved).fileName()+":"+QString::number(mapped)+"  ")+
        text.trimmed());
    item->setData(Qt::UserRole,resolved); item->setData(Qt::UserRole+1,mapped);
    item->setToolTip(kind+" | "+resolved); sourceDiagnostics->addItem(item);
    sourceDiagnostics->scrollToBottom();
    if(!resolved.isEmpty() && mapped>0) navigateSource(resolved,mapped);
}

bool Shell::navigateSource(const QString &file,int line)
{
    QString path=file;
    if(path.isEmpty()) path=activeSourcePath;
    if(!path.isEmpty() && QFileInfo(path).isRelative()) {
        const auto base=activeSourcePath.isEmpty()?(engine?engine->workingDirectory():QDir::currentPath()):
                                                  QFileInfo(activeSourcePath).absolutePath();
        path=QDir(base).absoluteFilePath(path);
    }
    if(path.isEmpty() || !openSourceFile(path)) return false;
    auto edit=currentSourceEditor(); auto block=edit->document()->findBlockByNumber(qMax(0,line-1));
    if(!block.isValid()) return false;
    QTextCursor cursor(block); cursor.select(QTextCursor::LineUnderCursor);
    edit->setTextCursor(cursor); edit->centerCursor(); edit->setFocus();
    sourceDock->show(); sourceDock->raise(); return true;
}

QString Shell::sourceHelpPath(const QString &word) const
{
    const auto key=word.toLower();
    QString page="syntax.htm";
    if(QStringList{"read","load","procedure","function","define","list","set","unset","print","printf"}.contains(key))
        page="commands.htm";
    else if(QStringList{"constraint","boundary","vertices","edges","facets","bodies","quantity","method_instance","parameter"}.contains(key))
        page="datafile.htm";
    QStringList roots;
    if(engine) roots<<engine->workingDirectory();
    roots<<QDir::currentPath()
         <<QCoreApplication::applicationDirPath()
         <<QDir(QCoreApplication::applicationDirPath()).absoluteFilePath("../../..");
    for(const auto &root:roots) {
        const auto path=QDir(root).filePath("doc/"+page);
        if(QFileInfo(path).isFile()) return QFileInfo(path).absoluteFilePath();
    }
    return QString();
}

bool Shell::showSourceHelp(const QString &word)
{
    const auto path=sourceHelpPath(word);
    sourceHelpTarget->setText(path.isEmpty()?"Local manual unavailable":"Local help for '"+word+"': "+path);
    if(path.isEmpty()) return false;
    auto dialog=new QDialog(this); dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("Surface Evolver local help - "+word); dialog->resize(780,620);
    auto layout=new QVBoxLayout(dialog); auto browser=new QTextBrowser;
    browser->setSource(QUrl::fromLocalFile(path)); layout->addWidget(browser); dialog->show();
    return true;
}
