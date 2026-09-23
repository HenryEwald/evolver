// V09 - the visual program editor.  See programs.h.
#include "programs.h"

#include "actions.h"
#include "authoring/editordocument.h"
#include "authoring/validation.h"
#include "expressions.h"
#include "shell.h"

#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QVBoxLayout>

using namespace Authoring;

namespace {

QString severityWord(Diagnostic::Severity severity)
{
    return severity==Diagnostic::Error?"error":"warning";
}

bool writeBytes(const QString &path,const QByteArray &bytes,QString *why)
{
    QSaveFile file(path);
    if(!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit()) {
        if(why) *why="Could not write "+path;
        return false;
    }
    return true;
}

}

ProgramPanel::ProgramPanel(Shell *owner,QWidget *parent) : QWidget(parent), shell(owner)
{
    setObjectName("programPanel");
    auto layout=new QVBoxLayout(this);
    auto intro=new QLabel("A program is an ordered list of blocks. Blocks run top to bottom as one Evolver "
                          "program; Check runs it in a disposable engine and Run sends the whole emitted file "
                          "to the simulation with read. Program Undo changes only this document.");
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto top=new QHBoxLayout;
    newProgram=new QPushButton("New program"); newProgram->setObjectName("programNew");
    auto open=new QPushButton("Open..."); open->setObjectName("programOpen");
    auto save=new QPushButton("Save..."); save->setObjectName("programSave");
    undo=new QPushButton("Program Undo"); undo->setObjectName("programUndo");
    redo=new QPushButton("Program Redo"); redo->setObjectName("programRedo");
    for(auto *b: {newProgram,open,save,undo,redo}) top->addWidget(b);
    layout->addLayout(top);
    history=new QLabel; history->setObjectName("programHistory"); history->setWordWrap(true);
    layout->addWidget(history);

    blocks=new QListWidget; blocks->setObjectName("programBlocks");
    blocks->setAccessibleName("Program blocks, in execution order");
    blocks->setMinimumHeight(160);
    layout->addWidget(blocks);
    auto order=new QHBoxLayout;
    moveUp=new QPushButton("Move up"); moveUp->setObjectName("programMoveUp");
    moveDown=new QPushButton("Move down"); moveDown->setObjectName("programMoveDown");
    deleteBlock=new QPushButton("Delete block"); deleteBlock->setObjectName("programDelete");
    for(auto *b: {moveUp,moveDown,deleteBlock}) order->addWidget(b);
    layout->addLayout(order);

    // ---- the block form -----------------------------------------------------
    auto formBox=new QGroupBox("Block");
    auto form=new QFormLayout(formBox);
    blockKind=new QComboBox; blockKind->setObjectName("programBlockKind");
    blockKind->addItem("Operation (action registry)","action");
    blockKind->addItem("Assign variable","assignment");
    blockKind->addItem("Print value","print");
    blockKind->addItem("Print formatted (printf)","printf");
    form->addRow("Kind:",blockKind);

    actionChoice=new QComboBox; actionChoice->setObjectName("programAction");
    for(const auto &a: Actions::all()) {
        if(a.id=="export.graphics_menu" || a.id=="startup.load") continue;
        actionChoice->addItem(a.menu+" - "+a.title,a.id);
    }
    form->addRow("Operation:",actionChoice);
    editAction=new QPushButton("Parameters..."); editAction->setObjectName("programEditAction");
    actionPreview=new QLabel; actionPreview->setObjectName("programActionPreview"); actionPreview->setWordWrap(true);
    auto actionRow=new QHBoxLayout; actionRow->addWidget(editAction); actionRow->addWidget(actionPreview,1);
    form->addRow(QString(),actionRow);

    variableName=new QComboBox; variableName->setObjectName("programVariable");
    variableName->setEditable(true);
    variableName->setToolTip("An existing program variable, or a new name");
    assignOperator=new QComboBox; assignOperator->setObjectName("programOperator");
    assignOperator->addItems({":=","+=","-=","*=","/="});
    auto assignRow=new QHBoxLayout; assignRow->addWidget(variableName,1); assignRow->addWidget(assignOperator);
    form->addRow("Variable:",assignRow);

    expression=new QLineEdit; expression->setObjectName("programExpression");
    expression->setPlaceholderText("Evolver expression, or take it from the Expression builder");
    expressionFromBuilder=new QPushButton("From builder"); expressionFromBuilder->setObjectName("programExpressionFromBuilder");
    auto exprRow=new QHBoxLayout; exprRow->addWidget(expression,1); exprRow->addWidget(expressionFromBuilder);
    form->addRow("Value:",exprRow);

    format=new QLineEdit; format->setObjectName("programFormat");
    format->setPlaceholderText("printf format, for example Energy %.17g\\n");
    form->addRow("Format:",format);
    values=new QPlainTextEdit; values->setObjectName("programValues");
    values->setPlaceholderText("One expression per line, one per conversion");
    values->setMaximumHeight(70);
    valueFromBuilder=new QPushButton("Append builder value"); valueFromBuilder->setObjectName("programValueFromBuilder");
    auto valuesRow=new QHBoxLayout; valuesRow->addWidget(values,1); valuesRow->addWidget(valueFromBuilder);
    form->addRow("Values:",valuesRow);

    auto blockButtons=new QHBoxLayout;
    addBlock=new QPushButton("Add block"); addBlock->setObjectName("programAdd");
    addBlock->setToolTip("Insert after the selected block, or at the end");
    updateBlock=new QPushButton("Update selected"); updateBlock->setObjectName("programUpdate");
    blockButtons->addWidget(addBlock); blockButtons->addWidget(updateBlock);
    form->addRow(QString(),blockButtons);
    layout->addWidget(formBox);

    // ---- variables ----------------------------------------------------------
    auto varBox=new QGroupBox("Variables");
    auto varLayout=new QVBoxLayout(varBox);
    variables=new QTableWidget; variables->setObjectName("programVariables");
    variables->setColumnCount(3);
    variables->setHorizontalHeaderLabels({"Name","Assigned by block","Read by block"});
    variables->horizontalHeader()->setStretchLastSection(true);
    variables->setSelectionBehavior(QAbstractItemView::SelectRows);
    variables->setEditTriggers(QAbstractItemView::NoEditTriggers);
    variables->setMaximumHeight(120);
    varLayout->addWidget(variables);
    auto renameRow=new QHBoxLayout;
    renameTo=new QLineEdit; renameTo->setObjectName("programRenameTo"); renameTo->setPlaceholderText("New name");
    renameVariable=new QPushButton("Rename"); renameVariable->setObjectName("programRename");
    renameRow->addWidget(renameTo,1); renameRow->addWidget(renameVariable);
    varLayout->addLayout(renameRow);
    layout->addWidget(varBox);

    status=new QLabel; status->setObjectName("programStatus"); status->setWordWrap(true);
    layout->addWidget(status);
    problems=new QListWidget; problems->setObjectName("programProblems");
    problems->setAccessibleName("Program problems and engine diagnostics");
    problems->setMaximumHeight(110);
    layout->addWidget(problems);

    // ---- source, check and run ---------------------------------------------------
    auto runBox=new QGroupBox("Emitted program and execution");
    auto runLayout=new QVBoxLayout(runBox);
    sourceView=new QPlainTextEdit; sourceView->setObjectName("programSource"); sourceView->setReadOnly(true);
    sourceView->setMinimumHeight(140);
    runLayout->addWidget(sourceView);
    sourceMap=new QListWidget; sourceMap->setObjectName("programSourceMap"); sourceMap->setMaximumHeight(90);
    runLayout->addWidget(sourceMap);
    auto exportRow=new QHBoxLayout;
    auto exportCmd=new QPushButton("Export .cmd..."); exportCmd->setObjectName("programExportCmd");
    auto exportFe=new QPushButton("Export datafile + read section..."); exportFe->setObjectName("programExportDatafile");
    exportRow->addWidget(exportCmd); exportRow->addWidget(exportFe);
    runLayout->addLayout(exportRow);
    auto runRow=new QHBoxLayout;
    checkModel=new QComboBox; checkModel->setObjectName("programCheckModel");
    checkModel->addItem("Loaded datafile","loaded");
    checkModel->addItem("Author model document","author");
    check=new QPushButton("Check in disposable engine"); check->setObjectName("programCheck");
    run=new QPushButton("Run in simulation"); run->setObjectName("programRun");
    runRow->addWidget(new QLabel("Model:")); runRow->addWidget(checkModel,1);
    runRow->addWidget(check); runRow->addWidget(run);
    runLayout->addLayout(runRow);
    runStatus=new QLabel; runStatus->setObjectName("programRunStatus"); runStatus->setWordWrap(true);
    runLayout->addWidget(runStatus);
    layout->addWidget(runBox);
    layout->addStretch(1);

    // ---- behaviour -------------------------------------------------------------
    connect(blockKind,&QComboBox::currentIndexChanged,this,[this] { updateFormVisibility(); });
    connect(actionChoice,&QComboBox::currentIndexChanged,this,[this] {
        if(refreshing) return;
        if(const auto *spec=Actions::find(actionChoice->currentData().toString()))
            actionArguments=Actions::defaults(*spec);
        updateActionPreview();
    });
    connect(editAction,&QPushButton::clicked,this,[this] { editActionArguments(); });
    connect(blocks,&QListWidget::currentRowChanged,this,[this](int row) {
        if(refreshing || row<0 || row>=editor.program().statements.size()) return;
        loadForm(editor.program().statements[row]);
    });
    connect(addBlock,&QPushButton::clicked,this,[this] {
        QString why;
        auto statement=formStatement(&why);
        if(!statement) { status->setText("Not added: "+why); return; }
        const int at=blocks->currentRow()>=0?blocks->currentRow()+1:-1;
        statement->authorId=newAuthorId();
        const auto id=statement->authorId;
        // One entry: the block and, for a first assignment, its variable.
        if(!editor.insertStatement(*statement,at,"Add block",&why,
                                   statement->kind==Statement::Kind::Assignment?
                                       variableName->currentText().trimmed():QString())) {
            status->setText("Not added: "+why); return;
        }
        status->setText("Added block "+QString::number(editor.program().statementIndex(id)+1)+
                        " as one Program history entry.");
        refresh(); selectBlock(id);
    });
    connect(updateBlock,&QPushButton::clicked,this,[this] {
        const auto id=selectedBlock();
        if(id.isEmpty()) { status->setText("Not updated: select a block"); return; }
        QString why;
        auto statement=formStatement(&why);
        if(!statement) { status->setText("Not updated: "+why); return; }
        if(!editor.replaceStatement(id,*statement,"Edit block "+
                                    QString::number(editor.program().statementIndex(id)+1),&why,
                                    statement->kind==Statement::Kind::Assignment?
                                        variableName->currentText().trimmed():QString())) {
            status->setText("Not updated: "+why); return;
        }
        status->setText("Updated block "+QString::number(editor.program().statementIndex(id)+1)+
                        " as one Program history entry.");
        refresh(); selectBlock(id);
    });
    connect(deleteBlock,&QPushButton::clicked,this,[this] {
        QString why;
        if(!editor.removeStatement(selectedBlock(),&why)) { status->setText("Not deleted: "+why); return; }
        status->setText("Deleted the block."); refresh();
    });
    auto move=[this](int delta) {
        const auto id=selectedBlock();
        QString why;
        if(!editor.moveStatement(id,delta,&why)) { status->setText("Not moved: "+why); return; }
        status->setText("Moved the block; execution order is list order."); refresh(); selectBlock(id);
    };
    connect(moveUp,&QPushButton::clicked,this,[move] { move(-1); });
    connect(moveDown,&QPushButton::clicked,this,[move] { move(1); });
    connect(undo,&QPushButton::clicked,this,[this] {
        const auto id=selectedBlock();
        if(editor.undo()) { status->setText("Program Undo: the program document only."); refresh(); selectBlock(id); }
    });
    connect(redo,&QPushButton::clicked,this,[this] {
        const auto id=selectedBlock();
        if(editor.redo()) { status->setText("Program Redo: the program document only."); refresh(); selectBlock(id); }
    });
    connect(newProgram,&QPushButton::clicked,this,[this] {
        editor.newProgram(); status->setText("New empty program."); refresh();
    });
    connect(expressionFromBuilder,&QPushButton::clicked,this,[this] {
        QString why; const auto text=builderSource(&why);
        if(text.isEmpty()) { status->setText("Not taken: "+why); return; }
        expression->setText(text);
    });
    connect(valueFromBuilder,&QPushButton::clicked,this,[this] {
        QString why; const auto text=builderSource(&why);
        if(text.isEmpty()) { status->setText("Not taken: "+why); return; }
        auto current=values->toPlainText();
        if(!current.isEmpty() && !current.endsWith('\n')) current+='\n';
        values->setPlainText(current+text);
    });
    connect(renameVariable,&QPushButton::clicked,this,[this] {
        const int row=variables->currentRow();
        const auto &vars=editor.program().variables;
        if(row<0 || row>=vars.size()) { status->setText("Not renamed: select a variable"); return; }
        QString why;
        if(!editor.renameVariable(vars[row].authorId,renameTo->text().trimmed(),&why)) {
            status->setText("Not renamed: "+why); return;
        }
        status->setText("Renamed; every block that assigns or reads it follows the variable.");
        refresh();
    });
    connect(problems,&QListWidget::currentRowChanged,this,[this](int row) {
        if(row<0) return;
        const auto id=problems->item(row)->data(Qt::UserRole).toString();
        if(!id.isEmpty()) selectBlock(id);
    });
    connect(open,&QPushButton::clicked,this,[this] {
        const auto path=QFileDialog::getOpenFileName(this,"Open program document",QString(),
                                                     "Evolver program documents (*.evprogram.json);;All files (*)");
        QString why;
        if(!path.isEmpty() && !openProgram(path,&why)) status->setText("Not opened: "+why);
    });
    connect(save,&QPushButton::clicked,this,[this] {
        const auto path=QFileDialog::getSaveFileName(this,"Save program document","program.evprogram.json",
                                                     "Evolver program documents (*.evprogram.json)");
        QString why;
        if(!path.isEmpty() && !saveProgram(path,&why)) status->setText("Not saved: "+why);
    });
    connect(exportCmd,&QPushButton::clicked,this,[this] {
        const auto path=QFileDialog::getSaveFileName(this,"Export command file","program.cmd",
                                                     "Evolver command files (*.cmd)");
        QString why;
        if(!path.isEmpty() && !exportCommandFile(path,&why)) status->setText("Not exported: "+why);
    });
    connect(exportFe,&QPushButton::clicked,this,[this] {
        const auto path=QFileDialog::getSaveFileName(this,"Export datafile with read section","program.fe",
                                                     "Evolver datafiles (*.fe)");
        QString why;
        if(!path.isEmpty() && !exportDatafile(path,&why)) status->setText("Not exported: "+why);
    });
    connect(check,&QPushButton::clicked,this,[this] { checkProgram(); });
    connect(run,&QPushButton::clicked,this,[this] {
        QString why;
        if(!runProgram(&why)) runStatus->setText("Not run: "+why);
    });

    if(const auto *spec=Actions::find(actionChoice->currentData().toString()))
        actionArguments=Actions::defaults(*spec);
    updateFormVisibility();
    refresh();
}

ProgramPanel::~ProgramPanel()=default;

QString ProgramPanel::builderSource(QString *why) const
{
    if(!shell || !shell->expressionPanel) { if(why) *why="the Expression builder is not open"; return QString(); }
    const auto &builder=shell->expressionPanel->builder;
    Expressions::Context context;
    context.where=Expressions::Context::Command;
    context.allowUnknownSymbols=true;
    const auto found=Expressions::validate(builder.root(),context);
    if(Expressions::hasErrors(found)) { if(why) *why="the builder expression is not complete: "+found.first().message; return QString(); }
    return builder.source();
}

void ProgramPanel::updateFormVisibility()
{
    const auto kind=blockKind->currentData().toString();
    auto show=[](QWidget *w,bool on) {
        w->setVisible(on);
        if(auto *form=qobject_cast<QFormLayout *>(w->parentWidget()?w->parentWidget()->layout():nullptr))
            if(auto *label=form->labelForField(w)) label->setVisible(on);
    };
    show(actionChoice,kind=="action");
    editAction->setVisible(kind=="action"); actionPreview->setVisible(kind=="action");
    variableName->setVisible(kind=="assignment"); assignOperator->setVisible(kind=="assignment");
    expression->setVisible(kind=="assignment" || kind=="print");
    expressionFromBuilder->setVisible(kind=="assignment" || kind=="print");
    show(format,kind=="printf");
    values->setVisible(kind=="printf"); valueFromBuilder->setVisible(kind=="printf");
    updateActionPreview();
}

void ProgramPanel::updateActionPreview()
{
    const auto *spec=Actions::find(actionChoice->currentData().toString());
    if(!spec) { actionPreview->setText(QString()); return; }
    QString problem;
    const auto text=Actions::preview(*spec,actionArguments,&problem);
    actionPreview->setText(text.isEmpty()?"Not complete: "+problem:"Block emits: "+text);
}

ActionForm *ProgramPanel::editActionArguments()
{
    const auto *spec=Actions::find(actionChoice->currentData().toString());
    if(!spec) return nullptr;
    delete actionForm;
    actionForm=new ActionForm(*spec,shell,this);
    for(auto it=actionArguments.cbegin();it!=actionArguments.cend();++it) actionForm->setValue(it.key(),it.value());
    actionForm->setBlockMode([this](const QMap<QString,QString> &chosen) {
        actionArguments=chosen;
        updateActionPreview();
        status->setText("Parameters set from the registry form; Add block or Update selected commits them.");
    });
    actionForm->open();
    return actionForm;
}

std::optional<Statement> ProgramPanel::formStatement(QString *why)
{
    Statement s;
    const auto kind=blockKind->currentData().toString();
    if(kind=="action") {
        s.kind=Statement::Kind::Action;
        s.actionId=actionChoice->currentData().toString();
        const auto *spec=Actions::find(s.actionId);
        if(!spec) { if(why) *why="choose an operation"; return std::nullopt; }
        s.arguments=actionArguments;
        QString problem;
        if(Actions::preview(*spec,s.arguments,&problem).isEmpty()) {
            if(why) *why=spec->title+": "+problem;
            return std::nullopt;
        }
    } else if(kind=="assignment") {
        s.kind=Statement::Kind::Assignment;
        const auto name=variableName->currentText().trimmed();
        const auto problem=ProgramDocument::variableNameProblem(name);
        if(!problem.isEmpty()) { if(why) *why=problem; return std::nullopt; }
        const auto *existing=editor.program().variableNamed(name);
        s.variable=existing?existing->authorId:QString();
        s.assignOperator=assignOperator->currentText();
        s.expression=expression->text().trimmed();
        if(s.expression.isEmpty()) { if(why) *why="enter the value"; return std::nullopt; }
    } else if(kind=="print") {
        s.kind=Statement::Kind::Print;
        s.expression=expression->text().trimmed();
        if(s.expression.isEmpty()) { if(why) *why="enter the value to print"; return std::nullopt; }
    } else {
        s.kind=Statement::Kind::Printf;
        s.format=format->text();
        for(const auto &line: values->toPlainText().split('\n'))
            if(!line.trimmed().isEmpty()) s.values.append(line.trimmed());
    }
    return s;
}

void ProgramPanel::loadForm(const Statement &s)
{
    refreshing=true;
    switch(s.kind) {
    case Statement::Kind::Action:
        blockKind->setCurrentIndex(0);
        actionChoice->setCurrentIndex(actionChoice->findData(s.actionId));
        actionArguments=s.arguments;
        break;
    case Statement::Kind::Assignment:
        blockKind->setCurrentIndex(1);
        if(const auto *v=editor.program().variable(s.variable)) variableName->setCurrentText(v->name);
        assignOperator->setCurrentText(s.assignOperator);
        expression->setText(s.expression);
        break;
    case Statement::Kind::Print:
        blockKind->setCurrentIndex(2);
        expression->setText(s.expression);
        break;
    case Statement::Kind::Printf:
        blockKind->setCurrentIndex(3);
        format->setText(s.format);
        values->setPlainText(QStringList(s.values.begin(),s.values.end()).join('\n'));
        break;
    }
    refreshing=false;
    updateFormVisibility();
}

AuthorId ProgramPanel::selectedBlock() const
{
    const int row=blocks->currentRow();
    const auto &list=editor.program().statements;
    return row>=0 && row<list.size()?list[row].authorId:AuthorId();
}

void ProgramPanel::selectBlock(const AuthorId &id)
{
    const int index=editor.program().statementIndex(id);
    if(index>=0) blocks->setCurrentRow(index);
}

void ProgramPanel::refresh()
{
    refreshing=true;
    const auto &program=editor.program();
    const auto previous=blocks->currentRow();
    const auto parameters=shell && shell->authorDocument?[&] {
        QStringList names;
        for(const auto &p: shell->authorDocument->model().parameters) names<<p.name;
        return names;
    }():QStringList();
    editor.modelParameters=parameters;
    const auto diagnostics=program.validate(parameters);
    QHash<AuthorId,QString> worst;
    for(const auto &d: diagnostics)
        if(!d.authorId.isEmpty() && (d.severity==Diagnostic::Error || !worst.contains(d.authorId)))
            worst.insert(d.authorId,severityWord(d.severity));

    blocks->clear();
    for(int i=0;i<program.statements.size();++i) {
        const auto &s=program.statements[i];
        const auto mark=worst.contains(s.authorId)?" ["+worst.value(s.authorId)+"]":QString();
        auto *item=new QListWidgetItem(QString("%1. %2%3").arg(i+1).arg(program.describe(s),mark));
        item->setData(Qt::UserRole,s.authorId);
        blocks->addItem(item);
    }
    if(previous>=0 && previous<blocks->count()) blocks->setCurrentRow(previous);

    const auto currentName=variableName->currentText();
    variableName->clear();
    for(const auto &v: program.variables) variableName->addItem(v.name);
    variableName->setCurrentText(currentName);
    variables->setRowCount(program.variables.size());
    for(int r=0;r<program.variables.size();++r) {
        const auto &v=program.variables[r];
        QStringList assigns,reads;
        for(int i=0;i<program.statements.size();++i) {
            const auto &s=program.statements[i];
            if(s.kind==Statement::Kind::Assignment && s.variable==v.authorId) assigns<<QString::number(i+1);
            QStringList texts{s.expression}; for(const auto &x: s.values) texts<<x;
            const QRegularExpression word("\\b"+QRegularExpression::escape(v.name)+"\\b",
                                          QRegularExpression::CaseInsensitiveOption);
            for(const auto &t: texts) if(word.match(t).hasMatch()) { reads<<QString::number(i+1); break; }
        }
        variables->setItem(r,0,new QTableWidgetItem(v.name));
        variables->setItem(r,1,new QTableWidgetItem(assigns.join(", ")));
        variables->setItem(r,2,new QTableWidgetItem(reads.join(", ")));
    }

    problems->clear();
    for(const auto &d: diagnostics) {
        const int index=program.statementIndex(d.authorId);
        auto *item=new QListWidgetItem((index>=0?QString("Block %1: ").arg(index+1):QString())+
                                       severityWord(d.severity)+" - "+d.message);
        item->setData(Qt::UserRole,index>=0?d.authorId:QString());
        problems->addItem(item);
    }
    for(const auto &m: mapped) {
        auto *item=new QListWidgetItem(QString("%1 engine error %2, %3 line %4 -> %5: %6")
            .arg(m.origin,m.code,QFileInfo(m.file).fileName()).arg(m.line)
            .arg(m.location.index>=0?QString("block %1").arg(m.location.index+1):QString("no block"),m.text.trimmed()));
        item->setData(Qt::UserRole,m.location.statement);
        item->setToolTip(m.location.explanation);
        problems->addItem(item);
    }

    const auto emission=program.emitCommandFile();
    sourceView->setPlainText(QString::fromUtf8(emission.source));
    sourceMap->clear();
    for(const auto &span: emission.spans) {
        const int index=program.statementIndex(span.authorId);
        if(index<0) continue;
        sourceMap->addItem(QString("line %1 %2 -> block %3").arg(span.line).arg(span.role).arg(index+1));
    }
    for(const auto &span: emission.fields) {
        const int index=program.statementIndex(span.authorId);
        sourceMap->addItem(QString("line %1 bytes %2-%3 block %4 %5 = %6").arg(span.line).arg(span.byteBegin)
            .arg(span.byteEnd).arg(index+1).arg(span.role,
                QString::fromUtf8(emission.source.mid(span.byteBegin,span.byteEnd-span.byteBegin))));
    }

    const bool blocked=ProgramDocument::hasErrors(diagnostics);
    const bool haveBlocks=!program.statements.isEmpty();
    check->setEnabled(haveBlocks && !blocked && !validation);
    run->setEnabled(haveBlocks && !blocked && shell && shell->engine);
    undo->setEnabled(editor.canUndo()); redo->setEnabled(editor.canRedo());
    const int row=blocks->currentRow();
    moveUp->setEnabled(row>0); moveDown->setEnabled(row>=0 && row+1<blocks->count());
    deleteBlock->setEnabled(row>=0); updateBlock->setEnabled(row>=0);
    const auto actions=editor.historyActions();
    history->setText(QString("Program history %1/%2: %3").arg(editor.historyCursor()+1).arg(actions.size())
                     .arg(actions.value(editor.historyCursor())));
    refreshing=false;
}

bool ProgramPanel::saveProgram(const QString &path,QString *why)
{
    if(!writeBytes(path,editor.program().serialize(),why)) return false;
    status->setText("Saved program document "+QFileInfo(path).fileName()+" (JSON; the .cmd is exported separately).");
    return true;
}

bool ProgramPanel::openProgram(const QString &path,QString *why)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)) { if(why) *why="Could not read "+path; return false; }
    if(!editor.load(file.readAll(),why)) return false;
    mapped.clear();
    status->setText("Opened program document "+QFileInfo(path).fileName()+"; history starts here.");
    refresh();
    return true;
}

bool ProgramPanel::exportCommandFile(const QString &path,QString *why)
{
    if(ProgramDocument::hasErrors(editor.program().validate(editor.modelParameters))) {
        if(why) *why="the program has errors";
        return false;
    }
    if(!writeBytes(path,editor.program().emitCommandFile().source,why)) return false;
    status->setText("Exported "+QFileInfo(path).fileName()+"; the plain CLI runs it with read \""+
                    QFileInfo(path).fileName()+"\".");
    return true;
}

QByteArray ProgramPanel::checkModelSource(QString *why) const
{
    if(checkModel->currentData().toString()=="author") {
        if(!shell || !shell->authorDocument) { if(why) *why="there is no author document"; return QByteArray(); }
        if(ModelDocument::hasErrors(shell->authorDocument->model().validate())) {
            if(why) *why="the author model document has errors";
            return QByteArray();
        }
        return shell->authorDocument->source();
    }
    if(!shell || shell->loadedModelPath.isEmpty()) { if(why) *why="no datafile is loaded"; return QByteArray(); }
    QFile file(shell->loadedModelPath);
    if(!file.open(QIODevice::ReadOnly)) { if(why) *why="could not read "+shell->loadedModelPath; return QByteArray(); }
    return file.readAll();
}

bool ProgramPanel::exportDatafile(const QString &path,QString *why)
{
    if(ProgramDocument::hasErrors(editor.program().validate(editor.modelParameters))) {
        if(why) *why="the program has errors";
        return false;
    }
    const auto model=checkModelSource(why);
    if(model.isEmpty()) return false;
    if(!writeBytes(path,editor.program().emitDatafile(model,nullptr),why)) return false;
    status->setText("Exported "+QFileInfo(path).fileName()+": the model with this program as its read section.");
    return true;
}

void ProgramPanel::checkProgram()
{
    if(validation) return;
    QString why;
    if(ProgramDocument::hasErrors(editor.program().validate(editor.modelParameters))) {
        runStatus->setText("Not checked: the program has errors"); return;
    }
    const auto model=checkModelSource(&why);
    if(model.isEmpty()) { runStatus->setText("Not checked: "+why); return; }
    if(!shell || !shell->engine) { runStatus->setText("Not checked: no engine executable"); return; }
    checkDatafile=editor.program().emitDatafile(model,&checkEmission);
    checkFinished=false; checkAccepted=false; checkStdout.clear(); checkFailure.clear();
    mapped.erase(std::remove_if(mapped.begin(),mapped.end(),[](const MappedDiagnostic &m) {
        return m.origin=="check"; }),mapped.end());
    validation=new DisposableValidation(this);
    validation->completed=[this](const ValidationResult &result) { checkFinishedWith(result); };
    runStatus->setText("Checking: the model with this program as its read section, in a disposable engine. "
                       "The program runs there in full; the simulation is not touched.");
    refresh();
    validation->startDatafile(checkDatafile,shell->engine->executablePath(),shell->engine->workingDirectory());
}

void ProgramPanel::checkFinishedWith(const ValidationResult &result)
{
    checkFinished=true;
    checkAccepted=result.accepted;
    checkStdout=result.stdoutBytes;
    checkFailure=result.failure;
    const int errorsBefore=int(mapped.size());
    for(const auto &d: result.engineDiagnostics) {
        if(d.severity!="error") continue;
        MappedDiagnostic m;
        m.origin="check"; m.code=d.code; m.text=d.message; m.file=d.sourceFile; m.line=d.line;
        const bool inCandidate=!d.sourceFile.isEmpty() &&
            QFileInfo(d.sourceFile).fileName().compare(QFileInfo(result.candidatePath).fileName(),Qt::CaseInsensitive)==0;
        if(inCandidate) m.location=editor.program().locate(checkEmission,d.line);
        else if(mapped.size()>errorsBefore && mapped.last().code=="2408") {
            // The second part of a syntax error, published after the parser
            // left the file (see engineDiagnostic).
            m.location=mapped.last().location;
            m.location.explanation=QString("continues the syntax error 2408 at line %1").arg(mapped.last().line);
        } else m.location.explanation="the engine names "+(d.sourceFile.isEmpty()?QString("no file"):d.sourceFile)+
                                      ", not the checked datafile";
        mapped.append(m);
    }
    validation->deleteLater();
    validation=nullptr;
    if(result.accepted)
        runStatus->setText("Check passed: the disposable engine loaded the model and ran every block.");
    else if(mapped.size()>errorsBefore && mapped.last().location.index>=0) {
        runStatus->setText(QString("Check failed at block %1: %2").arg(mapped.last().location.index+1)
                           .arg(mapped.last().text.trimmed()));
    } else runStatus->setText("Check failed: "+result.failure);
    refresh();
    if(mapped.size()>errorsBefore && !mapped.last().location.statement.isEmpty())
        selectBlock(mapped.last().location.statement);
}

bool ProgramPanel::runProgram(QString *why)
{
    if(!shell || !shell->engine) { if(why) *why="there is no simulation"; return false; }
    if(ProgramDocument::hasErrors(editor.program().validate(editor.modelParameters))) {
        if(why) *why="the program has errors";
        return false;
    }
    if(!runDirectory) runDirectory=std::make_unique<QTemporaryDir>();
    if(!runDirectory->isValid()) { if(why) *why="could not create a private directory"; return false; }
    runEmission=editor.program().emitCommandFile();
    runPath=QDir(runDirectory->path()).filePath("program.cmd");
    if(!writeBytes(runPath,runEmission.source,why)) return false;
    mapped.erase(std::remove_if(mapped.begin(),mapped.end(),[](const MappedDiagnostic &m) {
        return m.origin=="run"; }),mapped.end());
    runStdoutStart=shell->engine->stdoutBytes.size();
    if(!shell->runAction("session.read",{{"path",runPath}},"Program: Run")) {
        runStdoutStart=-1;
        if(why) *why="the simulation did not accept the read command (busy, or no model)";
        return false;
    }
    runStatus->setText("Running the whole program in the simulation: read \""+runPath+"\".");
    refresh();
    return true;
}

void ProgramPanel::engineDiagnostic(const Engine::Diagnostic &diagnostic)
{
    if(runPath.isEmpty() || diagnostic.severity!="error" || diagnostic.sourceFile.isEmpty()) return;
    const QFileInfo named(diagnostic.sourceFile),ours(runPath);
    const bool same=named.absoluteFilePath().compare(ours.absoluteFilePath(),Qt::CaseInsensitive)==0 ||
                    QDir::cleanPath(diagnostic.sourceFile).compare(QDir::cleanPath(runPath),Qt::CaseInsensitive)==0;
    if(!same) {
        // The parser reports a syntax error in two parts: 2408 "syntax error"
        // while the command file is open, then the rule's own explanation
        // (2381, 2385, ...) after the file has been closed, so the engine names
        // the outer input for the second part (measured: "stdin line 5").  In
        // the same execution it is the same error and stays with its block.
        if(!mapped.isEmpty() && mapped.last().origin=="run" && mapped.last().code=="2408" &&
                runExecution==diagnostic.execution) {
            MappedDiagnostic m=mapped.last();
            m.code=diagnostic.code; m.text=diagnostic.text; m.file=diagnostic.sourceFile; m.line=diagnostic.line;
            m.location.explanation=QString("continues the syntax error 2408 at line %1 of the program; the engine "
                                           "had already closed the program file").arg(mapped.last().line);
            mapped.append(m);
            refresh();
        }
        return;
    }
    runExecution=diagnostic.execution;
    MappedDiagnostic m;
    m.origin="run"; m.code=diagnostic.code; m.text=diagnostic.text; m.file=diagnostic.sourceFile;
    m.line=diagnostic.line;
    m.location=editor.program().locate(runEmission,diagnostic.line);
    mapped.append(m);
    runStatus->setText(QString("The simulation stopped the program at block %1 (line %2): %3")
                       .arg(m.location.index+1).arg(m.line).arg(m.text.trimmed()));
    refresh();
    if(!m.location.statement.isEmpty()) selectBlock(m.location.statement);
}

void Shell::buildProgramPanel()
{
    if(programDock) return;
    programPanel=new ProgramPanel(this);
    auto scroll=new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setWidget(programPanel);
    programDock=new QDockWidget("Program - author document",this);
    programDock->setObjectName("program");
    programDock->setWidget(scroll);
    addDockWidget(Qt::LeftDockWidgetArea,programDock);
    if(authorDock) tabifyDockWidget(authorDock,programDock);
    for(auto action:menuBar()->actions()) if(action->menu() && action->text()=="&Window")
        action->menu()->insertAction(action->menu()->actions().isEmpty()?nullptr:
                                     action->menu()->actions().first(),programDock->toggleViewAction());
    programDock->setVisible(false);
}
