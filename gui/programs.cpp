// V09/V10/V11 - the visual program editor.  See programs.h.
#include "programs.h"

#include "actions.h"
#include "authoring/editordocument.h"
#include "authoring/programsource.h"
#include "authoring/validation.h"
#include "expressions.h"
#include "shell.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QDateTime>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <algorithm>
#include <QTimer>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <tuple>

using namespace Authoring;

namespace {

QString severityWord(Diagnostic::Severity severity)
{
    return severity==Diagnostic::Error?"error":"warning";
}

// The text pane shows lines; a file's CRLF newlines are kept in the
// program's text and restored from the pane by typedText().
QString paneText(const QByteArray &bytes)
{
    return QString::fromUtf8(bytes).replace(QStringLiteral("\r\n"),QStringLiteral("\n"));
}

// V13: the text line to show for a diagnostic in a block.  The engine's line
// is kept when it falls on the block's own lines; otherwise (a node's line can
// be the line the parser had read ahead to, measured for 2073) the block's
// first line.
int lineInBlock(const ProgramEmission &emission,const AuthorId &block,int line)
{
    int first=0,last=0;
    for(const auto &span: emission.spans) {
        // Separator and comment lines a block owns are not its code.
        if(span.authorId!=block || span.role=="separator" || span.role=="comment") continue;
        if(!first || span.line<first) first=span.line;
        if(span.line>last) last=span.line;
    }
    if(!first) return line;
    return line>=first && line<=last?line:first;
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
    openText=new QPushButton("Open .cmd text..."); openText->setObjectName("programOpenText");
    openText->setToolTip("Read a command file into blocks; its exact text is kept");
    readSectionButton=new QPushButton("Import read section"); readSectionButton->setObjectName("programImportReadSection");
    readSectionButton->setToolTip("Read the loaded datafile's read section into blocks as a new program");
    auto save=new QPushButton("Save..."); save->setObjectName("programSave");
    undo=new QPushButton("Program Undo"); undo->setObjectName("programUndo");
    redo=new QPushButton("Program Redo"); redo->setObjectName("programRedo");
    for(auto *b: {newProgram,open,openText,readSectionButton,save,undo,redo}) top->addWidget(b);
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
    indentBlock=new QPushButton("Into block above"); indentBlock->setObjectName("programIndent");
    indentBlock->setToolTip("Move the selected block to the end of the compound block above it (its else branch "
                            "when it has one)");
    outdentBlock=new QPushButton("Out of block"); outdentBlock->setObjectName("programOutdent");
    outdentBlock->setToolTip("Move the selected block out of its enclosing block, to just after it");
    for(auto *b: {moveUp,moveDown,indentBlock,outdentBlock,deleteBlock}) order->addWidget(b);
    layout->addLayout(order);
    nestingHelp=new QLabel("Rows are in execution order. A label 3.2 is the second block inside block 3; "
                           "3.else.1 is in its else branch; 4.init and 4.step are a for loop's own commands; "
                           "5.init.1 runs before assignment 5's value (backquotes).");
    nestingHelp->setObjectName("programNestingHelp"); nestingHelp->setWordWrap(true);
    layout->addWidget(nestingHelp);

    // ---- the block form -----------------------------------------------------
    auto *blockBox=new QGroupBox("Block");
    formBox=blockBox;
    auto form=new QFormLayout(blockBox);
    blockKind=new QComboBox; blockKind->setObjectName("programBlockKind");
    blockKind->addItem("Operation (action registry)","action");
    blockKind->addItem("Assign variable","assignment");
    blockKind->addItem("Print value","print");
    blockKind->addItem("Print formatted (printf)","printf");
    // 21z: printf's variants (src/command.yac ERRPRINTF_, BINARY_PRINTF_).
    blockKind->addItem("Print formatted to standard error (errprintf)","errprintf");
    blockKind->addItem("Print binary bytes (binary_printf)","binary_printf");
    // V10 control flow and element blocks (src/command.yac).
    blockKind->addItem("Block { } / repeat N times","block");
    blockKind->addItem("If ... then ... else","if");
    blockKind->addItem("While ... do","while");
    blockKind->addItem("Do ... while","do_while");
    blockKind->addItem("For ( init ; test ; step )","for");
    blockKind->addItem("For each element (foreach)","foreach");
    blockKind->addItem("Set / unset element attribute","set_attribute");
    blockKind->addItem("Assign one element's attribute","element_assign");
    blockKind->addItem("Element operation (refine, fix, ...)","element_verb");
    // 21w: fix/unfix a named quantity or optimizing parameter.
    blockKind->addItem("Fix, unfix or set the role of a named quantity or parameter","fix_named");
    blockKind->addItem("Break out of loops","break");
    blockKind->addItem("Continue with next iteration","continue");
    // 21z: abort and quit (src/command.yac ABORT_, QUIT_).
    blockKind->addItem("Abort the program (abort)","abort");
    blockKind->addItem("Quit: end the model (quit, exit or bye)","quit");
    // V11 definitions, declarations, calls and return (src/command.yac).
    blockKind->addItem("Define procedure (name, parameters, body)","procedure");
    blockKind->addItem("Define function (name, parameters, return type, body)","function");
    blockKind->addItem("Declare procedure prototype (name, parameters)","procedure_prototype");
    blockKind->addItem("Declare function prototype (name, parameters, return type)","function_prototype");
    blockKind->addItem("Local variable","local");
    blockKind->addItem("Define variable or array","define_array");
    blockKind->addItem("Define element extra attribute","define_attribute");
    blockKind->addItem("Define constraint in read program","define_constraint");
    blockKind->addItem("Return","return");
    blockKind->addItem("Call procedure or run command","call");
    // V12 command definitions (src/command.yac `name := { }`, `x :::= { }`).
    blockKind->addItem("Define command (name := { ... }) or redefine a single letter","command");
    blockKind->addItem("Define permanent command (name ::= { ... })","permanent_command");
    // 21ac3: `name := command` without braces, holding one view command.
    blockKind->addItem("Define command without braces (name := show, transform_expr or transforms)","bare_command");
    // 21aa: file and system commands, exec, reports, the graphics menu and
    // the subcommand prompt (src/command.yac READ_, LOAD_, ..., EXEC_,
    // LIST_ TOPINFO_, 'P', SUBCOMMAND_).
    blockKind->addItem("File or system command (read, load, dump, log, system, chdir, ...)","file");
    blockKind->addItem("Run command text (exec)","exec");
    blockKind->addItem("Run command on every MPI task (parallel_exec)","parallel_exec");
    blockKind->addItem("Run command on one MPI task (task_exec)","task_exec");
    blockKind->addItem("Whole-model report (list topinfo, bottominfo, ...)","report");
    blockKind->addItem("Graphics output menu (P) with its answers","graphics_menu");
    blockKind->addItem("Subcommand prompt (its commands, then q)","subcommand");
    // 21ac1: built-in runtime command forms with no registry operation.
    blockKind->addItem("Runtime command (g, U, r N, recalc, quiet, ...)","runtime");
    form->addRow("Kind:",blockKind);
    auto *definitionRule=new QLabel("Load clears ordinary commands and single-letter overrides. "
                                    "A permanent command (::=) survives load; run the program again "
                                    "to define ordinary commands for the new model.");
    definitionRule->setWordWrap(true);
    form->addRow(definitionRule);

    // V11 definition fields.
    callableName=new QLineEdit; callableName->setObjectName("programCallableName");
    callableName->setPlaceholderText("procedure or function name");
    form->addRow("Name:",callableName);
    dataType=new QComboBox; dataType->setObjectName("programDataType");
    dataType->addItem("real","real"); dataType->addItem("integer","integer");
    dataType->addItem("string","string");
    form->addRow("Type:",dataType);
    declarationElement=new QComboBox; declarationElement->setObjectName("programDeclarationElement");
    for(const auto &element: {"vertex","edge","facet","body","facetedge"})
        declarationElement->addItem(element,element);
    form->addRow("Element:",declarationElement);
    auto parametersRow=new QWidget; auto parametersLayout=new QVBoxLayout(parametersRow);
    parametersLayout->setContentsMargins(0,0,0,0);
    parameterList=new QListWidget; parameterList->setObjectName("programParameters");
    parameterList->setMaximumHeight(70);
    parameterList->setAccessibleName("Parameters, in order");
    auto parameterEdit=new QHBoxLayout;
    parameterType=new QComboBox; parameterType->setObjectName("programParameterType");
    parameterType->addItem("real","real"); parameterType->addItem("integer","integer");
    parameterName=new QLineEdit; parameterName->setObjectName("programParameterName");
    parameterName->setPlaceholderText("parameter name");
    addParameter=new QPushButton("Add parameter"); addParameter->setObjectName("programAddParameter");
    removeParameter=new QPushButton("Remove"); removeParameter->setObjectName("programRemoveParameter");
    parameterEdit->addWidget(parameterType); parameterEdit->addWidget(parameterName,1);
    parameterEdit->addWidget(addParameter); parameterEdit->addWidget(removeParameter);
    parametersLayout->addWidget(parameterList); parametersLayout->addLayout(parameterEdit);
    form->addRow("Parameters:",parametersRow);
    dimensions=new QPlainTextEdit; dimensions->setObjectName("programDimensions");
    dimensions->setPlaceholderText("One size expression per line, one line per dimension");
    dimensions->setMaximumHeight(50);
    form->addRow("Dimensions:",dimensions);
    localNames=new QPlainTextEdit; localNames->setObjectName("programLocalNames");
    localNames->setPlaceholderText("Additional local names, one per line");
    localNames->setMaximumHeight(60);
    form->addRow("More locals:",localNames);
    callTarget=new QComboBox; callTarget->setObjectName("programCallTarget");
    callTarget->setToolTip("A procedure of this program (bound by AuthorId) or one the engine publishes");
    form->addRow("Procedure:",callTarget);
    callArguments=new QPlainTextEdit; callArguments->setObjectName("programCallArguments");
    callArguments->setPlaceholderText("One argument expression per line, in parameter order");
    callArguments->setMaximumHeight(60);
    argumentFromBuilder=new QPushButton("Append builder value"); argumentFromBuilder->setObjectName("programArgumentFromBuilder");
    auto argumentsRow=new QWidget; auto argumentsLayout=new QHBoxLayout(argumentsRow);
    argumentsLayout->setContentsMargins(0,0,0,0);
    argumentsLayout->addWidget(callArguments,1); argumentsLayout->addWidget(argumentFromBuilder);
    form->addRow("Arguments:",argumentsRow);

    // Control flow fields.
    condition=new QLineEdit; condition->setObjectName("programCondition");
    conditionFromBuilder=new QPushButton("From builder"); conditionFromBuilder->setObjectName("programConditionFromBuilder");
    auto conditionRow=new QWidget; auto conditionLayout=new QHBoxLayout(conditionRow);
    conditionLayout->setContentsMargins(0,0,0,0);
    conditionLayout->addWidget(condition,1); conditionLayout->addWidget(conditionFromBuilder);
    conditionLabel=new QLabel("Test:");
    form->addRow(conditionLabel,conditionRow);
    hasElse=new QCheckBox("Has an else branch"); hasElse->setObjectName("programHasElse");
    form->addRow(QString(),hasElse);
    forInit=new QLineEdit; forInit->setObjectName("programForInit");
    forInit->setPlaceholderText("initializer, for example k := 0 (may be empty)");
    form->addRow("Initializer:",forInit);
    forStep=new QLineEdit; forStep->setObjectName("programForStep");
    forStep->setPlaceholderText("increment, for example k += 1 (may be empty)");
    form->addRow("Increment:",forStep);
    levels=new QSpinBox; levels->setObjectName("programLevels"); levels->setRange(0,9); levels->setValue(1);
    form->addRow("Loops to leave:",levels);

    // Element generator (element_gen).
    selectorElement=new QComboBox; selectorElement->setObjectName("programSelectorElement");
    for(const auto &e: {"vertex","edge","facet","body","facetedge"}) selectorElement->addItem(e,e);
    selectorSource=new QComboBox; selectorSource->setObjectName("programSelectorSource");
    selectorSource->addItem("every element of the type","all");
    selectorSource->addItem("one element by number: type[index]","index");
    selectorSource->addItem("of an enclosing element: name.type","relative");
    selectorSource->addItem("the enclosing element itself: name","bound");
    // 21v: a chain of subelements, each step an element type and an index
    // (the last index optional), from an enclosing element or from the
    // first step's element by number.
    selectorSource->addItem("through subelements: edge[1].vertex[2].facet","path");
    auto selectorRow=new QWidget; auto selectorLayout=new QHBoxLayout(selectorRow);
    selectorLayout->setContentsMargins(0,0,0,0);
    selectorLayout->addWidget(selectorElement); selectorLayout->addWidget(selectorSource,1);
    // 21v: the manual's element generator section (a histogram block: its own).
    selectorManual=new QPushButton("Manual"); selectorManual->setObjectName("programSelectorManual");
    selectorManual->setToolTip("Open the local manual section on element generators (for a histogram block, on "
                               "HISTOGRAM and LOGHISTOGRAM)");
    selectorLayout->addWidget(selectorManual);
    form->addRow("Elements:",selectorRow);
    selectorIndex=new QLineEdit; selectorIndex->setObjectName("programSelectorIndex");
    selectorIndex->setPlaceholderText("element number expression");
    form->addRow("Index:",selectorIndex);
    selectorParent=new QComboBox; selectorParent->setObjectName("programSelectorParent");
    selectorParent->setToolTip("A foreach block that names its element; bound by the block's AuthorId");
    form->addRow("Enclosing element:",selectorParent);
    selectorSteps=new QTableWidget(0,2); selectorSteps->setObjectName("programSelectorSteps");
    selectorSteps->setHorizontalHeaderLabels({"Element","Index (empty on the last step: every one)"});
    selectorSteps->horizontalHeader()->setStretchLastSection(true);
    selectorSteps->verticalHeader()->setVisible(false);
    selectorSteps->setMaximumHeight(110);
    selectorSteps->setToolTip("Each step goes to the subelements of the element before it; every step but the "
                              "last names one of them by its index. Without an enclosing element the path starts "
                              "at the first step's element by number");
    addStep=new QPushButton("Add step"); addStep->setObjectName("programAddStep");
    removeStep=new QPushButton("Remove step"); removeStep->setObjectName("programRemoveStep");
    auto stepsRow=new QWidget; auto stepsLayout=new QHBoxLayout(stepsRow);
    stepsLayout->setContentsMargins(0,0,0,0);
    auto stepButtons=new QVBoxLayout; stepButtons->addWidget(addStep); stepButtons->addWidget(removeStep);
    stepButtons->addStretch();
    stepsLayout->addWidget(selectorSteps,1); stepsLayout->addLayout(stepButtons);
    form->addRow("Path:",stepsRow);
    selectorBinding=new QLineEdit; selectorBinding->setObjectName("programSelectorBinding");
    selectorBinding->setPlaceholderText("optional name for the element inside the block");
    form->addRow("Name:",selectorBinding);
    selectorWhere=new QLineEdit; selectorWhere->setObjectName("programSelectorWhere");
    selectorWhere->setPlaceholderText("optional predicate, for example z > 0.5");
    whereFromBuilder=new QPushButton("From builder"); whereFromBuilder->setObjectName("programWhereFromBuilder");
    auto whereRow=new QWidget; auto whereLayout=new QHBoxLayout(whereRow);
    whereLayout->setContentsMargins(0,0,0,0);
    whereLayout->addWidget(selectorWhere,1); whereLayout->addWidget(whereFromBuilder);
    form->addRow("Where:",whereRow);
    elementVerb=new QComboBox; elementVerb->setObjectName("programElementVerb");
    for(const auto &v: elementVerbs())
        elementVerb->addItem(v.verb+" ("+v.elements.join(", ")+")",v.verb);
    form->addRow("Operation:",elementVerb);
    setMode=new QComboBox; setMode->setObjectName("programSetMode");
    setMode->addItem("set","set"); setMode->addItem("unset","unset");
    // 21w: every set/unset keyword with the element types set accepts, the
    // named quantity and method instance membership, and a user extra
    // attribute by name.
    elementAttribute=new QComboBox; elementAttribute->setObjectName("programElementAttribute");
    for(const auto &a: elementAttributes())
        elementAttribute->addItem(a.name+" ("+(a.elements.isEmpty()?QString("unset only"):a.elements.join(", "))+")",
                                  a.name);
    elementAttribute->addItem("quantity: add to a named quantity (unset: remove)","quantity");
    elementAttribute->addItem("method_instance: add to a method instance (unset: remove)","method_instance");
    elementAttribute->addItem("extra attribute (define ... attribute) by name","@extra");
    extraAttribute=new QComboBox; extraAttribute->setObjectName("programExtraAttribute");
    extraAttribute->setEditable(true);
    extraAttribute->setToolTip("A user extra attribute of the model (define vertex attribute newx real[3]); the "
                               "engine publishes the model's extra attributes");
    attributeManual=new QPushButton("Manual"); attributeManual->setObjectName("programAttributeManual");
    attributeManual->setToolTip("Open the local manual section on SET, UNSET, FIX or extra attributes");
    auto attributeRow=new QWidget; auto attributeLayout=new QHBoxLayout(attributeRow);
    attributeLayout->setContentsMargins(0,0,0,0);
    attributeLayout->addWidget(setMode); attributeLayout->addWidget(elementAttribute,1);
    attributeLayout->addWidget(extraAttribute,1); attributeLayout->addWidget(attributeManual);
    form->addRow("Attribute:",attributeRow);
    attributeIndexes=new QPlainTextEdit; attributeIndexes->setObjectName("programAttributeIndexes");
    attributeIndexes->setPlaceholderText("Array attribute: one index expression per line (x[2], newx[k]); empty: "
                                         "no index");
    attributeIndexes->setMaximumHeight(46);
    form->addRow("Attribute indexes:",attributeIndexes);
    fixMode=new QComboBox; fixMode->setObjectName("programFixMode");
    fixMode->addItem("fix","fix"); fixMode->addItem("unfix","unfix");
    // Task 52a: set a named quantity's role.
    for(const auto &role: {"energy","fixed","conserved","info_only"})
        fixMode->addItem(QString("set role ")+role,QString("set:")+role);
    memberName=new QComboBox; memberName->setObjectName("programMemberName");
    memberName->setEditable(true);
    memberName->setToolTip("A named quantity, method instance or optimizing parameter the engine publishes");
    auto memberRow=new QWidget; auto memberLayout=new QHBoxLayout(memberRow);
    memberLayout->setContentsMargins(0,0,0,0);
    memberLayout->addWidget(fixMode); memberLayout->addWidget(memberName,1);
    form->addRow("Named:",memberRow);

    actionChoice=new QComboBox; actionChoice->setObjectName("programAction");
    for(const auto &a: Actions::all()) {
        // VP2 window controls need the current camera/selection; an engine
        // program uses the concrete view_matrix commands recorded in History.
        if(a.id.startsWith("viewport.")||a.id.startsWith("design.")) continue;
        if(a.id=="export.graphics_menu" || a.id=="startup.load") continue;
        bool prompted=false;
        for(const auto &p : a.parameters) prompted |= !p.prompt.isEmpty();
        if(prompted) continue;
        actionChoice->addItem(a.menu+" - "+a.title,a.id);
    }
    form->addRow("Operation:",actionChoice);
    editAction=new QPushButton("Parameters..."); editAction->setObjectName("programEditAction");
    actionPreview=new QLabel; actionPreview->setObjectName("programActionPreview"); actionPreview->setWordWrap(true);
    auto actionRow=new QHBoxLayout; actionRow->addWidget(editAction); actionRow->addWidget(actionPreview,1);
    form->addRow(QString(),actionRow);

    // 21x-targets: what an assignment sets, and for a named attribute the
    // owner and attribute from pickers.
    assignTarget=new QComboBox; assignTarget->setObjectName("programAssignTarget");
    assignTarget->addItem("Program variable","variable");
    assignTarget->addItem("Quantity, method instance or variable attribute","attribute");
    targetOwner=new QComboBox; targetOwner->setObjectName("programTargetOwner");
    targetOwner->setToolTip("A named quantity, method instance or variable the model or engine declares");
    targetAttribute=new QComboBox; targetAttribute->setObjectName("programTargetAttribute");
    auto targetRow=new QWidget; auto targetLayout=new QHBoxLayout(targetRow);
    targetLayout->setContentsMargins(0,0,0,0);
    targetLayout->addWidget(assignTarget); targetLayout->addWidget(targetOwner,1); targetLayout->addWidget(targetAttribute);
    form->addRow("Target:",targetRow);
    variableName=new QComboBox; variableName->setObjectName("programVariable");
    variableName->setEditable(true);
    variableName->setToolTip("An existing program variable, or a new name");
    assignOperator=new QComboBox; assignOperator->setObjectName("programOperator");
    assignOperator->addItems({":=","::=","+=","-=","*=","/="});
    auto assignRow=new QHBoxLayout; assignRow->addWidget(variableName,1); assignRow->addWidget(assignOperator);
    variableManual=new QPushButton("Manual"); variableManual->setObjectName("programVariableManual");
    assignRow->addWidget(variableManual);
    form->addRow("Variable:",assignRow);
    indices=new QPlainTextEdit; indices->setObjectName("programIndices");
    indices->setPlaceholderText("Array element: one index expression per line (empty: the whole variable)");
    indices->setMaximumHeight(50);
    form->addRow("Indexes:",indices);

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
    // 21z: where the output goes, quit's spelling, and the block's manual.
    outputTo=new QComboBox; outputTo->setObjectName("programOutputTo");
    outputTo->addItem("the transcript (standard output)",QString());
    outputTo->addItem("append to a file (>>)",">>");
    outputTo->addItem("overwrite a file (>>>)",">>>");
    outputTo->addItem("pipe to a shell command (|)","|");
    outputTo->setToolTip("errprintf always writes to standard error; a redirection only creates the file");
    outputTargetKind=new QComboBox; outputTargetKind->setObjectName("programOutputTargetKind");
    outputTargetKind->addItem("named as text","text");
    outputTargetKind->addItem("named by a string expression","expression");
    outputTarget=new QLineEdit; outputTarget->setObjectName("programOutputTarget");
    outputTarget->setPlaceholderText("file name, for example results.txt");
    outputTargetFromBuilder=new QPushButton("From builder");
    outputTargetFromBuilder->setObjectName("programOutputTargetFromBuilder");
    auto outputRow=new QWidget; auto outputLayout=new QHBoxLayout(outputRow);
    outputLayout->setContentsMargins(0,0,0,0);
    outputLayout->addWidget(outputTo); outputLayout->addWidget(outputTargetKind);
    outputLayout->addWidget(outputTarget,1); outputLayout->addWidget(outputTargetFromBuilder);
    form->addRow("Output to:",outputRow);
    quitSpelling=new QComboBox; quitSpelling->setObjectName("programQuitSpelling");
    for(const auto &w: {"quit","exit","bye"}) quitSpelling->addItem(w,w);
    form->addRow("Spelled:",quitSpelling);
    flowRule=new QLabel; flowRule->setObjectName("programFlowRule"); flowRule->setWordWrap(true);
    outputManual=new QPushButton("Manual"); outputManual->setObjectName("programOutputManual");
    outputManual->setToolTip("Open the local manual section on this output or flow command");
    auto ruleRow=new QWidget; auto ruleLayout=new QHBoxLayout(ruleRow);
    ruleLayout->setContentsMargins(0,0,0,0);
    ruleLayout->addWidget(flowRule,1); ruleLayout->addWidget(outputManual);
    form->addRow("Effect:",ruleRow);
    // 21aa: the file command, its file, directory or command text (plain
    // text written as a quoted literal, or a string expression), the report,
    // the graphics menu's choice and answers, and the block's measured effect
    // and manual section.
    fileVerb=new QComboBox; fileVerb->setObjectName("programFileVerb");
    const QList<QPair<QString,QString>> verbs={
        {"read: run a command file","read"},{"load: load a datafile, ending the program","load"},
        {"permload: load and continue (refused, see Effect)","permload"},
        {"addload: add a datafile's elements","addload"},{"dump: write the surface as a datafile","dump"},
        {"logfile: start a transcript log","logfile"},{"logfile off: stop it","logfile|off"},
        {"logfile on: resume it","logfile|on"},{"keylogfile: start a keystroke log","keylogfile"},
        {"keylogfile off: stop it","keylogfile|off"},{"system: run a system command","system"},
        {"chdir: change directory","chdir"},{"postscript: write PostScript","postscript"},
        {"ooglfile: write OOGL","ooglfile"},{"binary_off_file: write binary OFF","binary_off_file"}};
    for(const auto &v: verbs) fileVerb->addItem(v.first,v.second);
    form->addRow("Command:",fileVerb);
    fileArgumentKind=new QComboBox; fileArgumentKind->setObjectName("programFileArgumentKind");
    fileArgumentKind->addItem("named as text","text");
    fileArgumentKind->addItem("by a string expression","expression");
    fileArgument=new QLineEdit; fileArgument->setObjectName("programFileArgument");
    fileArgumentFromBuilder=new QPushButton("From builder");
    fileArgumentFromBuilder->setObjectName("programFileArgumentFromBuilder");
    auto argumentRow=new QWidget; auto argumentLayout=new QHBoxLayout(argumentRow);
    argumentLayout->setContentsMargins(0,0,0,0);
    argumentLayout->addWidget(fileArgumentKind); argumentLayout->addWidget(fileArgument,1);
    argumentLayout->addWidget(fileArgumentFromBuilder);
    form->addRow("File or text:",argumentRow);
    reportVerb=new QComboBox; reportVerb->setObjectName("programReportVerb");
    for(const auto &r: Authoring::ProgramDocument::reportVerbs()) reportVerb->addItem("list "+r,r);
    reportArgument=new QLineEdit; reportArgument->setObjectName("programReportArgument");
    auto reportRow=new QWidget; auto reportLayout=new QHBoxLayout(reportRow);
    reportLayout->setContentsMargins(0,0,0,0);
    reportLayout->addWidget(reportVerb); reportLayout->addWidget(reportArgument,1);
    form->addRow("Report:",reportRow);
    menuChoice=new QComboBox; menuChoice->setObjectName("programMenuChoice");
    for(const auto &c: QList<QPair<QString,QString>>{{"6. OFF file","6"},{"4. Triangle file","4"},
                                                     {"5. Softimage file","5"},{"3. PostScript file","3"},
                                                     {"1. Pixar file","1"},{"2. OOGL file","2"},
                                                     {"7. binary OFF file","7"},{"0. cancel","0"}})
        menuChoice->addItem(c.first,c.second);
    menuFile=new QLineEdit; menuFile->setObjectName("programMenuFile");
    menuFile->setPlaceholderText("file name, for example picture.off (use / between folders)");
    menuGrid=new QComboBox; menuGrid->setObjectName("programMenuGrid");
    menuColors=new QComboBox; menuColors->setObjectName("programMenuColors");
    for(auto *c: {menuGrid,menuColors}) { c->addItem("no","n"); c->addItem("yes","y"); }
    menuLabels=new QComboBox; menuLabels->setObjectName("programMenuLabels");
    menuLabels->addItem("no labels","n"); menuLabels->addItem("element ids","i"); menuLabels->addItem("original ids","o");
    auto menuRow=new QWidget; auto menuLayout=new QHBoxLayout(menuRow);
    menuLayout->setContentsMargins(0,0,0,0);
    menuLayout->addWidget(menuChoice); menuLayout->addWidget(menuGrid); menuLayout->addWidget(menuColors);
    menuLayout->addWidget(menuLabels); menuLayout->addWidget(menuFile,1);
    form->addRow("Menu answers:",menuRow);
    // 21ac1: the runtime command, spelled as the engine reads it.
    runtimeVerb=new QComboBox; runtimeVerb->setObjectName("programRuntimeVerb");
    for(const auto &c: Authoring::ProgramDocument::runtimeCommands()) runtimeVerb->addItem(c.title,c.verb);
    runtimeState=new QComboBox; runtimeState->setObjectName("programRuntimeState");
    runtimeState->addItem("on (bare)",QString()); runtimeState->addItem("on","on"); runtimeState->addItem("off","off");
    auto runtimeRow=new QWidget; auto runtimeLayout=new QHBoxLayout(runtimeRow);
    runtimeLayout->setContentsMargins(0,0,0,0);
    runtimeLayout->addWidget(runtimeVerb,1); runtimeLayout->addWidget(runtimeState);
    form->addRow("Runtime:",runtimeRow);
    fileRule=new QLabel; fileRule->setObjectName("programFileRule"); fileRule->setWordWrap(true);
    fileManual=new QPushButton("Manual"); fileManual->setObjectName("programFileManual");
    fileManual->setToolTip("Open the local manual section on this command");
    auto fileRuleRow=new QWidget; auto fileRuleLayout=new QHBoxLayout(fileRuleRow);
    fileRuleLayout->setContentsMargins(0,0,0,0);
    fileRuleLayout->addWidget(fileRule,1); fileRuleLayout->addWidget(fileManual);
    form->addRow("Measured:",fileRuleRow);

    auto blockButtons=new QHBoxLayout;
    insertWhere=new QComboBox; insertWhere->setObjectName("programInsertWhere");
    insertWhere->addItem("after the selected block","after");
    insertWhere->addItem("inside the selected block (body / then)","body");
    insertWhere->addItem("inside the selected block's else branch","else");
    // 21aa: commands run before an assignment's value (backquotes).
    insertWhere->addItem("before the selected assignment's value (backquoted)","init");
    blockButtons->addWidget(insertWhere,1);
    addBlock=new QPushButton("Add block"); addBlock->setObjectName("programAdd");
    addBlock->setToolTip("Insert after the selected block (or at the end), or inside it");
    updateBlock=new QPushButton("Update selected"); updateBlock->setObjectName("programUpdate");
    blockButtons->addWidget(addBlock); blockButtons->addWidget(updateBlock);
    form->addRow(QString(),blockButtons);
    layout->addWidget(blockBox);

    // ---- variables ----------------------------------------------------------
    auto varBox=new QGroupBox("Variables");
    auto varLayout=new QVBoxLayout(varBox);
    variables=new QTableWidget; variables->setObjectName("programVariables");
    variables->setColumnCount(4);
    variables->setHorizontalHeaderLabels({"Name","Assigned or declared by block","Read by block","Kind and scope"});
    variables->horizontalHeader()->setStretchLastSection(true);
    variables->setSelectionBehavior(QAbstractItemView::SelectRows);
    variables->setEditTriggers(QAbstractItemView::NoEditTriggers);
    variables->setMaximumHeight(120);
    varLayout->addWidget(variables);
    auto renameRow=new QHBoxLayout;
    renameTo=new QLineEdit; renameTo->setObjectName("programRenameTo"); renameTo->setPlaceholderText("New name");
    renameVariable=new QPushButton("Rename"); renameVariable->setObjectName("programRename");
    renameElement=new QPushButton("Rename element of selected foreach");
    renameElement->setObjectName("programRenameElement");
    renameElement->setToolTip("Rename the element a foreach block names; every name.attr inside it and every "
                              "inner selector follow");
    renameRow->addWidget(renameTo,1); renameRow->addWidget(renameVariable); renameRow->addWidget(renameElement);
    varLayout->addLayout(renameRow);
    layout->addWidget(varBox);

    // ---- callable browser (V11) ---------------------------------------------------
    auto callBox=new QGroupBox("Callables and arrays");
    auto callLayout=new QVBoxLayout(callBox);
    callables=new QTreeWidget; callables->setObjectName("programCallables");
    callables->setColumnCount(2);
    callables->setHeaderLabels({"Callable","Where"});
    callables->header()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
    callables->setAccessibleName("Procedures, functions and arrays the program can call or index");
    callables->setMinimumHeight(120);
    callLayout->addWidget(callables);
    auto callButtons=new QHBoxLayout;
    callSelected=new QPushButton("Call in a new block"); callSelected->setObjectName("programCallSelected");
    callSelected->setToolTip("Fill the block form with a call of the selected procedure");
    useInBuilder=new QPushButton("Use in expression builder"); useInBuilder->setObjectName("programUseInBuilder");
    useInBuilder->setToolTip("Wrap the builder's selection in a call of the selected function, or index the "
                             "selected array with it");
    goToDefinition=new QPushButton("Go to definition"); goToDefinition->setObjectName("programGoToDefinition");
    for(auto *b: {callSelected,useInBuilder,goToDefinition}) callButtons->addWidget(b);
    callLayout->addLayout(callButtons);
    layout->addWidget(callBox);

    status=new QLabel; status->setObjectName("programStatus"); status->setWordWrap(true);
    layout->addWidget(status);
    problems=new QListWidget; problems->setObjectName("programProblems");
    problems->setAccessibleName("Program problems and engine diagnostics");
    problems->setMaximumHeight(110);
    layout->addWidget(problems);

    // ---- source, check and run ---------------------------------------------------
    auto runBox=new QGroupBox("Program text and execution");
    auto runLayout=new QVBoxLayout(runBox);
    auto textHelp=new QLabel("The program's text. Edit it and Apply to update the blocks; a block edit rewrites only "
                             "that block's text. Text that is not applied, or invalid, stays exactly as typed while "
                             "the blocks show the last valid program.");
    textHelp->setWordWrap(true);
    runLayout->addWidget(textHelp);
    sourceView=new QPlainTextEdit; sourceView->setObjectName("programSource");
    sourceView->setAccessibleName("Program text");
    sourceView->setLineWrapMode(QPlainTextEdit::NoWrap);
    sourceView->setMinimumHeight(160);
    runLayout->addWidget(sourceView);
    textState=new QLabel; textState->setObjectName("programTextState"); textState->setWordWrap(true);
    runLayout->addWidget(textState);
    auto textRow=new QHBoxLayout;
    applyTextButton=new QPushButton("Apply text"); applyTextButton->setObjectName("programApplyText");
    discardTextButton=new QPushButton("Discard text edits"); discardTextButton->setObjectName("programDiscardText");
    formatButton=new QPushButton("Format"); formatButton->setObjectName("programFormat");
    formatButton->setToolTip("Replace the text with the canonical form (one Program history entry)");
    for(auto *b: {applyTextButton,discardTextButton,formatButton}) textRow->addWidget(b);
    runLayout->addLayout(textRow);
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

    // ---- 21ax: breakpoints on the blocks of the last Run ---------------------------
    auto debugBox=new QGroupBox("Debugging");
    debugBox->setObjectName("programDebugging");
    auto debugLayout=new QVBoxLayout(debugBox);
    debugStatus=new QLabel; debugStatus->setObjectName("programDebugStatus"); debugStatus->setWordWrap(true);
    debugLayout->addWidget(debugStatus);
    auto debugRow=new QHBoxLayout;
    breakpointButton=new QPushButton("Breakpoint on selected block..."); breakpointButton->setObjectName("programBreakpoint");
    breakpointButton->setToolTip("Set a breakpoint on the selected block's line in the file the last Run read");
    unsetBreakpointButton=new QPushButton("Unset its breakpoint..."); unsetBreakpointButton->setObjectName("programUnsetBreakpoint");
    unsetAllBreakpoints=new QPushButton("Unset all"); unsetAllBreakpoints->setObjectName("programUnsetBreakpoints");
    exprintButton=new QPushButton("Print procedure source..."); exprintButton->setObjectName("programExprint");
    debugRow->addWidget(breakpointButton); debugRow->addWidget(unsetBreakpointButton);
    debugRow->addWidget(unsetAllBreakpoints); debugRow->addWidget(exprintButton);
    // Reading the program again redefines its procedures, which clears their
    // breakpoints (measured), so a breakpoint is hit by calling the procedure.
    debugCall=new QPushButton("Call procedure..."); debugCall->setObjectName("programDebugCall");
    debugCall->setToolTip("Call the selected procedure or command with exec, keeping its breakpoints");
    debugRow->addWidget(debugCall);
    debugLayout->addLayout(debugRow);
    auto promptRow=new QHBoxLayout;
    debugStep=new QPushButton("Step (n)"); debugStep->setObjectName("programDebugStep");
    debugContinue=new QPushButton("Continue (q)"); debugContinue->setObjectName("programDebugContinue");
    debugAbort=new QPushButton("Abort command"); debugAbort->setObjectName("programDebugAbort");
    debugWhereami=new QPushButton("Where am I"); debugWhereami->setObjectName("programDebugWhereami");
    promptRow->addWidget(debugStep); promptRow->addWidget(debugContinue);
    promptRow->addWidget(debugAbort); promptRow->addWidget(debugWhereami);
    debugLayout->addLayout(promptRow);
    auto debugManual=new QLabel("<a href=\""+Actions::manualUrl(*Actions::find("debug.breakpoint"),Actions::documentationRoot())+"\">Manual: breakpoints</a>");
    debugManual->setOpenExternalLinks(true); debugLayout->addWidget(debugManual);
    layout->addWidget(debugBox);
    auto breakpointForm=[this](const QString &id) {
        QString procedure,why; int line=0;
        if(!breakpointTarget(&procedure,&line,&why)) { debugNote="Not prepared: "+why; updateDebugStatus(); return; }
        debugNote.clear(); updateDebugStatus();
        if(auto form=shell->openActionForm(id)) {
            form->setValue("procedure",procedure); form->setValue("line",QString::number(line));
        }
    };
    connect(breakpointButton,&QPushButton::clicked,this,[breakpointForm] { breakpointForm("debug.breakpoint"); });
    connect(unsetBreakpointButton,&QPushButton::clicked,this,[breakpointForm] { breakpointForm("debug.unset_breakpoint"); });
    connect(unsetAllBreakpoints,&QPushButton::clicked,this,[this] { shell->runAction("debug.unset_breakpoints",{},"Program: Debugging"); });
    connect(exprintButton,&QPushButton::clicked,this,[this] {
        QString procedure,why; int line=0;
        if(!breakpointTarget(&procedure,&line,&why)) {
            // A selected procedure block itself names the procedure too.
            const auto *st=editor.program().find(selectedBlock());
            const auto *v=st && (st->kind==Statement::Kind::Procedure || st->kind==Statement::Kind::Function ||
                                 st->kind==Statement::Kind::Command)?
                editor.program().variable(st->variable):nullptr;
            if(!v) { debugNote="Not prepared: select a procedure or a block inside one"; updateDebugStatus(); return; }
            procedure=v->name;
        }
        if(auto form=shell->openActionForm("debug.exprint")) form->setValue("procedure",procedure);
    });
    connect(debugCall,&QPushButton::clicked,this,[this] {
        const auto *st=editor.program().find(selectedBlock());
        const Statement *owner=st && (st->kind==Statement::Kind::Procedure || st->kind==Statement::Kind::Command)?st:nullptr;
        if(!owner) for(const auto *a : editor.program().ancestors(selectedBlock()))
            if(a->kind==Statement::Kind::Procedure || a->kind==Statement::Kind::Command) owner=a;
        const auto *v=owner?editor.program().variable(owner->variable):nullptr;
        if(!v) { debugNote="Not prepared: select a procedure or command, or a block inside one"; updateDebugStatus(); return; }
        if(auto form=shell->openActionForm("program.exec")) form->setValue("command",v->name);
    });
    for(const auto &pair : {std::make_pair(debugStep,"debug.step"),std::make_pair(debugContinue,"debug.continue"),
                            std::make_pair(debugAbort,"debug.abort"),std::make_pair(debugWhereami,"debug.whereami")}) {
        const QString id=pair.second;
        connect(pair.first,&QPushButton::clicked,this,[this,id] { shell->runAction(id,{},"Program: Debug prompt"); refresh(); });
    }

    // ---- V13: author -> apply -> run, history, checkpoints, CLI ------------------
    auto sessionBox=new QGroupBox("Model, program and session");
    auto sessionLayout=new QVBoxLayout(sessionBox);
    transitions=new QLabel; transitions->setObjectName("programTransitions"); transitions->setWordWrap(true);
    transitions->setAccessibleName("Author, apply and run state");
    sessionLayout->addWidget(transitions);
    auto sessionRow=new QHBoxLayout;
    applyModel=new QPushButton("Apply Author model"); applyModel->setObjectName("programApplyModel");
    applyModel->setToolTip("Validate the Author model document in a disposable engine, then load it into the "
                           "simulation (the Author dock's Apply)");
    stop=new QPushButton("Stop program"); stop->setObjectName("programStop");
    stop->setToolTip("Cooperative Stop: the engine ends the program at its next iteration boundary and does not "
                     "run the rest of it");
    checkpointFirst=new QCheckBox("Checkpoint before Run"); checkpointFirst->setObjectName("programCheckpointFirst");
    restoreCheckpoint=new QPushButton("Restore pre-run checkpoint"); restoreCheckpoint->setObjectName("programRestore");
    restoreCheckpoint->setToolTip("Load the checkpoint taken before the last Run. It restores the surface only.");
    for(auto *w: std::initializer_list<QWidget *>{applyModel,stop,checkpointFirst,restoreCheckpoint})
        sessionRow->addWidget(w);
    sessionLayout->addLayout(sessionRow);
    auto historyRow=new QHBoxLayout;
    importHistoryButton=new QPushButton("Import history since model load");
    importHistoryButton->setObjectName("programImportHistory");
    importHistoryButton->setToolTip("Append the commands sent since the model was loaded (typed or from the "
                                    "docks) to this program as blocks");
    importSelectedHistory=new QPushButton("Import selected history");
    importSelectedHistory->setObjectName("programImportSelectedHistory");
    saveCli=new QPushButton("Save .fe + .cmd for CLI..."); saveCli->setObjectName("programSaveCli");
    saveCli->setToolTip("Write the loaded model, this program and the session's commands so the plain CLI "
                        "reproduces them");
    for(auto *w: {importHistoryButton,importSelectedHistory,saveCli}) historyRow->addWidget(w);
    sessionLayout->addLayout(historyRow);
    layout->addWidget(sessionBox);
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
        if(refreshing || row<0 || row>=rowIds.size()) return;
        if(const auto *s=editor.program().find(rowIds[row])) loadForm(*s);
        updateButtons();
    });
    connect(addBlock,&QPushButton::clicked,this,[this] {
        QString why;
        AuthorId id;
        if(!insertFromForm("Add block",&why,&id)) { status->setText("Not added: "+why); return; }
        status->setText("Added block "+editor.program().label(id)+" as one Program history entry.");
        refresh(); selectBlock(id);
    });
    connect(indentBlock,&QPushButton::clicked,this,[this] {
        const auto id=selectedBlock();
        QString why;
        if(!editor.indentStatement(id,&why)) { status->setText("Not moved: "+why); return; }
        status->setText("Moved the block into the block above; it is now block "+editor.program().label(id)+".");
        refresh(); selectBlock(id);
    });
    connect(outdentBlock,&QPushButton::clicked,this,[this] {
        const auto id=selectedBlock();
        QString why;
        if(!editor.outdentStatement(id,&why)) { status->setText("Not moved: "+why); return; }
        status->setText("Moved the block out; it is now block "+editor.program().label(id)+".");
        refresh(); selectBlock(id);
    });
    connect(conditionFromBuilder,&QPushButton::clicked,this,[this] {
        QString why; const auto text=builderSource(&why);
        if(text.isEmpty()) { status->setText("Not taken: "+why); return; }
        condition->setText(text);
    });
    connect(whereFromBuilder,&QPushButton::clicked,this,[this] {
        QString why; const auto text=builderSource(&why);
        if(text.isEmpty()) { status->setText("Not taken: "+why); return; }
        selectorWhere->setText(text);
    });
    connect(selectorSource,&QComboBox::currentIndexChanged,this,[this] { updateFormVisibility(); });
    connect(addStep,&QPushButton::clicked,this,[this] { addPathStep(); });
    connect(selectorManual,&QPushButton::clicked,this,[this] {
        const auto url=selectorManualUrl();
        if(!url.isEmpty()) QDesktopServices::openUrl(QUrl(url));
    });
    connect(elementVerb,&QComboBox::currentIndexChanged,this,[this] { updateFormVisibility(); });
    connect(removeStep,&QPushButton::clicked,this,[this] {
        const int row=selectorSteps->currentRow()>=0?selectorSteps->currentRow():selectorSteps->rowCount()-1;
        if(row>=0) selectorSteps->removeRow(row);
    });
    connect(setMode,&QComboBox::currentIndexChanged,this,[this] { updateFormVisibility(); });
    connect(elementAttribute,&QComboBox::currentIndexChanged,this,[this] { updateFormVisibility(); });
    connect(assignTarget,&QComboBox::currentIndexChanged,this,[this] { refreshTargetOwners(); updateFormVisibility(); });
    connect(targetOwner,&QComboBox::currentIndexChanged,this,[this] { refreshTargetAttributes(); });
    connect(attributeManual,&QPushButton::clicked,this,[this] {
        const auto url=attributeManualUrl();
        if(!url.isEmpty()) QDesktopServices::openUrl(QUrl(url));
    });
    connect(variableManual,&QPushButton::clicked,this,[this] {
        const auto url=variableManualUrl();
        if(!url.isEmpty()) QDesktopServices::openUrl(QUrl(url));
    });
    connect(outputManual,&QPushButton::clicked,this,[this] {
        const auto url=outputManualUrl();
        if(!url.isEmpty()) QDesktopServices::openUrl(QUrl(url));
    });
    connect(outputTo,&QComboBox::currentIndexChanged,this,[this] { updateFormVisibility(); });
    connect(outputTargetKind,&QComboBox::currentIndexChanged,this,[this] { updateFormVisibility(); });
    connect(quitSpelling,&QComboBox::currentIndexChanged,this,[this] { updateFormVisibility(); });
    connect(outputTargetFromBuilder,&QPushButton::clicked,this,[this] {
        QString why; const auto text=builderSource(&why);
        if(text.isEmpty()) { status->setText("Not taken: "+why); return; }
        outputTargetKind->setCurrentIndex(outputTargetKind->findData("expression"));
        outputTarget->setText(text);
    });
    // 21aa
    connect(fileManual,&QPushButton::clicked,this,[this] {
        const auto url=fileManualUrl();
        if(!url.isEmpty()) QDesktopServices::openUrl(QUrl(url));
    });
    for(auto *combo: {fileVerb,fileArgumentKind,reportVerb,menuChoice,runtimeVerb,runtimeState})
        connect(combo,&QComboBox::currentIndexChanged,this,[this] { updateFormVisibility(); });
    connect(fileArgumentFromBuilder,&QPushButton::clicked,this,[this] {
        QString why; const auto text=builderSource(&why);
        if(text.isEmpty()) { status->setText("Not taken: "+why); return; }
        fileArgumentKind->setCurrentIndex(fileArgumentKind->findData("expression"));
        fileArgument->setText(text);
    });
    connect(elementAttribute,&QComboBox::currentIndexChanged,this,[this] { updateFormVisibility(); });
    connect(updateBlock,&QPushButton::clicked,this,[this] {
        const auto id=selectedBlock();
        if(id.isEmpty()) { status->setText("Not updated: select a block"); return; }
        QString why;
        auto statement=formStatement(&why);
        if(!statement) { status->setText("Not updated: "+why); return; }
        if(!editor.replaceStatement(id,*statement,"Edit block "+editor.program().label(id),&why,formName(),
                                    formParameters)) {
            status->setText("Not updated: "+why); return;
        }
        status->setText("Updated block "+editor.program().label(id)+" as one Program history entry.");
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
        if(keepUnsavedProgram("a new program")) return;
        editor.newProgram(); mapped.clear(); status->setText("New empty program."); refresh();
    });
    connect(applyModel,&QPushButton::clicked,this,[this] {
        if(!shell || !shell->authorDocument) return;
        shell->previewAuthor(true);
        runStatus->setText("Applying the Author model: it is validated in a disposable engine first.");
    });
    connect(stop,&QPushButton::clicked,this,[this] {
        QString why;
        if(!stopProgram(&why)) runStatus->setText("Not stopped: "+why);
    });
    connect(restoreCheckpoint,&QPushButton::clicked,this,[this] {
        QString why;
        if(!restorePreRun(&why)) runStatus->setText("Not restored: "+why);
    });
    connect(importHistoryButton,&QPushButton::clicked,this,[this] {
        QString why; QStringList skipped;
        if(!importHistory(historySinceModel(),&why,&skipped)) status->setText("Not imported: "+why);
    });
    connect(importSelectedHistory,&QPushButton::clicked,this,[this] {
        QList<int> records;
        if(shell && shell->historyList)
            for(auto *item: shell->historyList->selectedItems()) {
                const auto record=item->data(Shell::historyRecordRole);
                if(record.isValid()) records<<record.toInt();
            }
        std::sort(records.begin(),records.end());
        QString why; QStringList skipped;
        if(!importHistory(records,&why,&skipped)) status->setText("Not imported: "+why);
    });
    connect(saveCli,&QPushButton::clicked,this,[this] {
        const auto path=QFileDialog::getSaveFileName(this,"Save model and program for the CLI","session.fe",
                                                     "Evolver datafiles (*.fe)");
        if(path.isEmpty()) return;
        const QFileInfo info(path);
        QString why;
        if(!saveForCli(info.absolutePath(),info.completeBaseName(),false,&why)) {
            if(!why.contains("exists") ||
               !shell->askDiscard("Saving for the CLI replaces existing files: "+why) ||
               !saveForCli(info.absolutePath(),info.completeBaseName(),true,&why))
                status->setText("Not saved: "+why);
        }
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
    connect(renameElement,&QPushButton::clicked,this,[this] {
        const auto id=selectedBlock();
        QString why;
        if(!editor.renameBinding(id,renameTo->text().trimmed(),&why)) { status->setText("Not renamed: "+why); return; }
        status->setText("Renamed the element; every reference inside block "+editor.program().label(id)+" follows.");
        refresh(); selectBlock(id);
    });
    // Only the user's choice of a problem selects its block (a click, or
    // Enter).  The list's own current-row changes, such as the first row
    // becoming current when focus passes to it after a field is hidden, must
    // not move the block selection.
    auto choose=[this](QListWidgetItem *item) {
        if(refreshing || !item) return;
        // V13: an engine diagnostic also shows its line in the text pane.
        const auto engineRow=item->data(Qt::UserRole+1);
        if(engineRow.isValid() && engineRow.toInt()>=0 && engineRow.toInt()<mapped.size()) {
            navigate(mapped[engineRow.toInt()]); return;
        }
        const auto id=item->data(Qt::UserRole).toString();
        if(!id.isEmpty()) selectBlock(id);
    };
    connect(problems,&QListWidget::itemClicked,this,choose);
    connect(problems,&QListWidget::itemActivated,this,choose);
    connect(open,&QPushButton::clicked,this,[this] {
        if(keepUnsavedProgram("another program document")) return;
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
    parseTimer=new QTimer(this);
    parseTimer->setSingleShot(true);
    parseTimer->setInterval(300);
    connect(parseTimer,&QTimer::timeout,this,[this] { parseTypedText(); refresh(); });
    connect(sourceView,&QPlainTextEdit::textChanged,this,[this] {
        if(refreshing) return;
        parseTimer->start();
        updateButtons();
    });
    connect(applyTextButton,&QPushButton::clicked,this,[this] {
        QString why;
        if(!applyText(&why)) status->setText("Not applied: "+why);
    });
    connect(discardTextButton,&QPushButton::clicked,this,[this] { discardText(); });
    connect(formatButton,&QPushButton::clicked,this,[this] {
        QString why;
        if(!formatText(&why)) status->setText("Not formatted: "+why);
    });
    connect(openText,&QPushButton::clicked,this,[this] {
        if(keepUnsavedProgram("a command file's text")) return;
        const auto path=QFileDialog::getOpenFileName(this,"Open command file text",QString(),
                                                     "Evolver command files (*.cmd);;All files (*)");
        QString why;
        if(!path.isEmpty() && !openCommandFile(path,&why)) status->setText("Not opened: "+why);
    });
    connect(readSectionButton,&QPushButton::clicked,this,[this] {
        if(keepUnsavedProgram("the loaded datafile's read section")) return;
        QString why;
        if(!importReadSection(&why)) status->setText("Not imported: "+why);
    });
    connect(run,&QPushButton::clicked,this,[this] {
        QString why;
        if(!runProgram(&why)) runStatus->setText("Not run: "+why);
    });

    connect(addParameter,&QPushButton::clicked,this,[this] {
        const auto name=parameterName->text().trimmed();
        const auto problem=ProgramDocument::declarationNameProblem(name,"parameter");
        if(!problem.isEmpty()) { status->setText("Parameter not added: "+problem); return; }
        for(const auto &p: formParameters)
            if(p.first.compare(name,Qt::CaseInsensitive)==0) {
                status->setText("Parameter not added: another parameter is named '"+name+"' (engine error 2613)");
                return;
            }
        formParameters.append({name,parameterType->currentData().toString()});
        parameterName->clear();
        showParameters();
        status->setText("Parameter "+name+" added to the form; Add block or Update selected commits it.");
    });
    connect(removeParameter,&QPushButton::clicked,this,[this] {
        const int row=parameterList->currentRow();
        if(row<0 || row>=formParameters.size()) { status->setText("Select a parameter to remove"); return; }
        formParameters.removeAt(row);
        showParameters();
    });
    connect(argumentFromBuilder,&QPushButton::clicked,this,[this] {
        QString why; const auto text=builderSource(&why);
        if(text.isEmpty()) { status->setText("Not taken: "+why); return; }
        auto current=callArguments->toPlainText();
        if(!current.isEmpty() && !current.endsWith('\n')) current+='\n';
        callArguments->setPlainText(current+text);
    });
    connect(callTarget,&QComboBox::currentIndexChanged,this,[this] { updateFormVisibility(); });
    connect(callSelected,&QPushButton::clicked,this,[this] {
        QString why;
        if(!callSelectedCallable(&why)) status->setText("Not prepared: "+why);
    });
    connect(useInBuilder,&QPushButton::clicked,this,[this] {
        QString why;
        if(!useSelectedInBuilder(&why)) status->setText("Not placed: "+why);
    });
    connect(goToDefinition,&QPushButton::clicked,this,[this] {
        auto *item=callables->currentItem();
        const auto key=item?item->data(0,Qt::UserRole).toString():QString();
        if(!key.startsWith("program:")) { status->setText("Select a procedure or function of this program"); return; }
        if(const auto *v=editor.program().variable(key.mid(8))) selectBlock(v->owner);
    });

    if(const auto *spec=Actions::find(actionChoice->currentData().toString()))
        actionArguments=Actions::defaults(*spec);
    updateFormVisibility();
    refresh();
}

QString ProgramPanel::formName() const
{
    const auto kind=blockKind->currentData().toString();
    if(kind=="procedure" || kind=="function" || kind=="procedure_prototype" ||
       kind=="function_prototype" || kind=="command" || kind=="permanent_command" || kind=="bare_command")
        return callableName->text().trimmed();
    if(kind=="assignment" && assignTarget->currentData().toString()=="attribute") return QString();
    if(kind=="assignment" || kind=="local" || kind=="define_array" || kind=="define_attribute" || kind=="define_constraint") return variableName->currentText().trimmed();
    return QString();
}

QString ProgramPanel::targetOwnerKind() const
{
    return targetOwner->currentData().toString();
}

void ProgramPanel::refreshTargetOwners()
{
    // The owners the engine publishes and the Author model declares, then
    // this program's globals; each item carries its kind.
    const auto current=targetOwner->currentText();
    const QSignalBlocker block(targetOwner);
    targetOwner->clear();
    auto add=[&](const QString &name,const QString &kind,const QString &what) {
        if(name.isEmpty() || targetOwner->findData(name,Qt::UserRole+1,Qt::MatchFixedString)>=0) return;
        targetOwner->addItem(name+"  ("+what+")",kind);
        targetOwner->setItemData(targetOwner->count()-1,name,Qt::UserRole+1);
    };
    const auto symbols=engineSymbols();
    for(const auto &s: symbols) if(s.kind=="quantity") add(s.name,"quantity","quantity");
    for(const auto &s: symbols) if(s.kind=="method_instance") add(s.name,"method_instance","method instance");
    for(const auto &s: symbols) if(s.kind=="variable") add(s.name,"variable","variable");
    if(shell && shell->authorDocument)
        for(const auto &p: shell->authorDocument->model().parameters) add(p.name,"variable","parameter");
    for(const auto &v: editor.program().variables) if(v.role=="global") add(v.name,"variable","program variable");
    for(int i=0;i<targetOwner->count();++i)
        if(targetOwner->itemData(i,Qt::UserRole+1).toString()==current || targetOwner->itemText(i)==current) {
            targetOwner->setCurrentIndex(i); break;
        }
    refreshTargetAttributes();
}

void ProgramPanel::refreshTargetAttributes()
{
    const auto current=targetAttribute->currentText();
    const QSignalBlocker block(targetAttribute);
    targetAttribute->clear();
    targetAttribute->addItems(ProgramDocument::attributeTargets(targetOwnerKind()));
    const int at=targetAttribute->findText(current,Qt::MatchFixedString);
    if(at>=0) targetAttribute->setCurrentIndex(at);
}

void ProgramPanel::showParameters()
{
    parameterList->clear();
    for(const auto &p: formParameters) parameterList->addItem(p.second+" "+p.first);
}

QVector<EngineSymbol> ProgramPanel::engineSymbols() const
{
    QVector<EngineSymbol> list;
    if(!shell || !shell->engine) return list;
    for(const auto &value: shell->engine->stateValues.value("symbols").toArray()) {
        const auto o=value.toObject();
        EngineSymbol symbol;
        symbol.name=o.value("name").toString();
        symbol.kind=o.value("kind").toString();
        // Counts are decimal strings on the wire (protocol v1 add_count).
        const auto count=o.value("arg_count");
        symbol.argumentCount=!o.contains("arg_count")?-1:count.isString()?count.toString().toInt():count.toInt();
        for(const auto &a: o.value("arguments").toArray()) {
            symbol.argumentNames<<a.toObject().value("name").toString();
            symbol.argumentTypes<<a.toObject().value("type").toString();
        }
        if(!symbol.name.isEmpty()) list.append(symbol);
    }
    // 21i: the engine's named quantities and their method instances, as
    // guidance for name.value and element quantity values.
    for(const auto &value: shell->engine->stateValues.value("quantities").toArray()) {
        const auto o=value.toObject();
        EngineSymbol quantity; quantity.name=o.value("name").toString(); quantity.kind="quantity";
        if(!quantity.name.isEmpty()) list.append(quantity);
        for(const auto &m: o.value("methods").toArray()) {
            EngineSymbol instance; instance.name=m.toObject().value("name").toString(); instance.kind="method_instance";
            if(!instance.name.isEmpty()) list.append(instance);
        }
    }
    // The Author model's quantities, named method instances and extra
    // attributes (a standalone method instance is not in the engine's list).
    if(shell->authorDocument) {
        const auto &model=shell->authorDocument->model();
        for(const auto &q: model.quantities) { EngineSymbol s; s.name=q.name; s.kind="quantity"; if(!s.name.isEmpty()) list.append(s); }
        for(const auto &m: model.methodInstances) {
            EngineSymbol s; s.name=m.name; s.kind="method_instance"; if(!s.name.isEmpty()) list.append(s);
        }
        for(const auto &x: Expressions::extraAttributesIn(QString::fromUtf8(shell->authorDocument->source()))) {
            EngineSymbol s; s.name=x.name; s.kind="extra_attribute"; s.argumentCount=x.dimensions;
            s.argumentTypes={x.element,x.type};
            list.append(s);
        }
    }
    return list;
}

void ProgramPanel::refreshCallables()
{
    const auto &program=editor.program();
    const auto targetChoice=callTarget->currentData().toString();
    callTarget->clear();
    QString selectedKey;
    if(auto *item=callables->currentItem()) selectedKey=item->data(0,Qt::UserRole).toString();
    callables->clear();
    auto group=[&](const QString &title) {
        auto *item=new QTreeWidgetItem(callables,{title});
        item->setFirstColumnSpanned(true);
        item->setExpanded(true);
        return item;
    };
    auto *own=group("This program");
    for(const auto &v: program.variables) {
        if(v.role!="procedure" && v.role!="function" && v.role!="command") continue;
        auto *item=new QTreeWidgetItem(own,{program.signature(v.authorId),
                                            program.find(v.owner)?"block "+program.label(v.owner):QString("no definition")});
        item->setData(0,Qt::UserRole,"program:"+v.authorId);
        if(v.role=="procedure") callTarget->addItem(v.name+" (this program, block "+program.label(v.owner)+")",v.authorId);
        if(v.role=="command") callTarget->addItem(v.name+" (command of this program, block "+program.label(v.owner)+")",
                                                  v.authorId);
    }
    for(const auto &v: program.variables) {
        const int dims=program.arrayDimensions(v.authorId);
        if(dims==0) continue;
        QString shape;
        for(int i=0;i<dims;++i) shape+="[ ]";
        auto *item=new QTreeWidgetItem(own,{"array "+v.name+shape,program.scopeDescription(v)});
        item->setData(0,Qt::UserRole,QString("array:%1:%2").arg(v.name).arg(dims));
    }
    auto *engine=group("Engine (published symbols)");
    for(const auto &symbol: editor.engineSymbols) {
        if(symbol.kind!="procedure" && symbol.kind!="function" && symbol.kind!="array") continue;
        if(program.variableNamed(symbol.name)) continue;   // the program's own, after a Run
        QStringList arguments;
        for(int i=0;i<symbol.argumentNames.size();++i)
            arguments<<symbol.argumentTypes.value(i)+" "+symbol.argumentNames[i];
        const auto text=symbol.kind=="array"?"array "+symbol.name:
                        symbol.kind+" "+symbol.name+" ( "+(arguments.isEmpty()?QString():arguments.join(", ")+" ")+")";
        auto *item=new QTreeWidgetItem(engine,{text,"engine"});
        item->setData(0,Qt::UserRole,QString("engine:%1:%2:%3").arg(symbol.kind,symbol.name).arg(symbol.argumentCount));
        if(symbol.kind=="procedure") {
            callTarget->addItem(symbol.name+" (engine procedure: name())","engine:"+symbol.name);
            if(symbol.argumentCount==0)
                callTarget->addItem(symbol.name+" (engine command: name)","engine-command:"+symbol.name);
        }
    }
    // 21g: matrix_multiply is a built-in command with three whole arrays.
    callTarget->addItem("matrix_multiply (built in: first x second stored in result)","builtin:matrix_multiply");
    // 21ac2: the geometry commands of two numbers.
    for(const auto &c: ProgramDocument::geometryCommands())
        callTarget->addItem(c.verb+" (built in: "+c.first.toLower()+", "+c.second.toLower()+")","builtin:"+c.verb);
    auto *math=group("Math functions");
    for(const auto &f: Expressions::unaryFunctions()+Expressions::binaryFunctions()) {
        auto *item=new QTreeWidgetItem(math,{f.name+(f.arity==1?"(x)":"(a, b)"),f.summary});
        item->setData(0,Qt::UserRole,"math:"+f.name);
    }
    math->setExpanded(false);
    const int target=callTarget->findData(targetChoice);
    callTarget->setCurrentIndex(target>=0?target:0);
    if(!selectedKey.isEmpty()) selectCallable(selectedKey);
}

bool ProgramPanel::selectCallable(const QString &key)
{
    for(int g=0;g<callables->topLevelItemCount();++g) {
        auto *group=callables->topLevelItem(g);
        for(int i=0;i<group->childCount();++i)
            if(group->child(i)->data(0,Qt::UserRole).toString()==key) {
                callables->setCurrentItem(group->child(i));
                return true;
            }
    }
    return false;
}

bool ProgramPanel::callSelectedCallable(QString *why)
{
    auto *item=callables->currentItem();
    const auto key=item?item->data(0,Qt::UserRole).toString():QString();
    QString data;
    int count=-1;
    if(key.startsWith("program:")) {
        const auto *v=editor.program().variable(key.mid(8));
        if(!v || (v->role!="procedure" && v->role!="command")) {
            if(why) *why="a function is used in an expression; use it in the builder";
            return false;
        }
        data=v->authorId;
        if(const auto *def=editor.program().definitionOf(v->authorId)) count=int(def->parameters.size());
    } else if(key.startsWith("engine:procedure:")) {
        data="engine:"+key.section(':',2,2);
        count=key.section(':',3,3).toInt();
    } else {
        if(why) *why="select a procedure";
        return false;
    }
    blockKind->setCurrentIndex(blockKind->findData("call"));
    callTarget->setCurrentIndex(callTarget->findData(data));
    status->setText(QString("Call block prepared: enter %1 argument(s), one per line, then Add block.").arg(count));
    return true;
}

bool ProgramPanel::useSelectedInBuilder(QString *why)
{
    if(!shell || !shell->expressionPanel) { if(why) *why="the Expression builder is not open"; return false; }
    auto *item=callables->currentItem();
    const auto key=item?item->data(0,Qt::UserRole).toString():QString();
    auto &builder=shell->expressionPanel->builder;
    bool ok=false;
    if(key.startsWith("program:")) {
        const auto *v=editor.program().variable(key.mid(8));
        const auto *def=v?editor.program().definitionOf(v->authorId):nullptr;
        if(!v || v->role!="function" || !def) { if(why) *why="a procedure is called with a call block"; return false; }
        ok=builder.wrapFunctionCall(v->name,int(def->parameters.size()));
    } else if(key.startsWith("engine:function:")) {
        ok=builder.wrapFunctionCall(key.section(':',2,2),qMax(0,key.section(':',3,3).toInt()));
    } else if(key.startsWith("array:")) {
        ok=builder.wrapArrayElement(key.section(':',1,1),key.section(':',2,2).toInt());
    } else if(key.startsWith("math:")) {
        ok=builder.wrapCall(key.mid(5));
    } else {
        if(why) *why="select a function, an array or a math function";
        return false;
    }
    shell->expressionPanel->refresh();
    if(!ok) { if(why) *why="the builder has no selected operand"; return false; }
    status->setText("Placed in the Expression builder: "+builder.source());
    return true;
}

ProgramPanel::~ProgramPanel()=default;

QString ProgramPanel::builderSource(QString *why) const
{
    if(!shell || !shell->expressionPanel) { if(why) *why="the Expression builder is not open"; return QString(); }
    const auto &builder=shell->expressionPanel->builder;
    // 21g: a whole array is a matrix_multiply argument; the program's
    // validator judges it there.
    if(builder.root().kind==Expressions::Kind::ArrayName) return builder.source();
    Expressions::Context context;
    context.where=Expressions::Context::Command;
    context.allowUnknownSymbols=true;
    // 21i: element names of the insertion point, and the quantities and
    // extra attributes the builder knows.
    context.elements=builderScopes();
    const auto known=shell->expressionPanel->context();
    context.quantities=known.quantities;
    context.methodInstances=known.methodInstances;
    context.extraAttributes=known.extraAttributes;
    const auto found=Expressions::validate(builder.root(),context);
    if(Expressions::hasErrors(found)) { if(why) *why="the builder expression is not complete: "+found.first().message; return QString(); }
    return builder.source();
}

void ProgramPanel::addPathStep(const QString &element,const QString &index)
{
    const int row=selectorSteps->rowCount();
    selectorSteps->insertRow(row);
    auto *type=new QComboBox;
    type->setObjectName(QString("programStepElement%1").arg(row));
    for(const auto &e: {"vertex","edge","facet","body","facetedge"}) type->addItem(e,e);
    if(!element.isEmpty()) type->setCurrentIndex(qMax(0,type->findData(element)));
    selectorSteps->setCellWidget(row,0,type);
    selectorSteps->setItem(row,1,new QTableWidgetItem(index));
}

QString ProgramPanel::selectorManualUrl() const
{
    ActionSpec spec;
    spec.manualFile="commands.htm";
    const auto verb=elementVerb->currentData().toString();
    spec.manualAnchor=blockKind->currentData().toString()=="element_verb" &&
                      verb.endsWith("histogram")?"histogram":"generators";
    // 21ac3: show has its own section (show_expr keeps the generators one;
    // the file Manual next to the measured effect opens #show_expr).
    if(blockKind->currentData().toString()=="element_verb" && verb=="show") spec.manualAnchor="show";
    return Actions::manualUrl(spec,Actions::documentationRoot());
}

QString ProgramPanel::variableManualUrl() const
{
    ActionSpec spec;
    const auto kind=blockKind->currentData().toString();
    if(kind.startsWith("procedure")) { spec.manualFile="commands.htm"; spec.manualAnchor="procedure definition"; }
    else if(kind.startsWith("function")) { spec.manualFile="commands.htm"; spec.manualAnchor="function definition"; }
    else if(kind=="bare_command") { spec.manualFile="commands.htm"; spec.manualAnchor="command definition"; }   // 21ac3
    else if(kind=="command" || kind=="permanent_command") {
        spec.manualFile=callableName->text().trimmed().size()==1?"single.htm":"commands.htm";
        spec.manualAnchor=spec.manualFile=="single.htm"?"redefinition":
                          kind=="permanent_command"?"permload":"command definition";
    }
    else if(kind=="define_constraint") { spec.manualFile="datafile.htm"; spec.manualAnchor="constraint decl"; }
    else if(kind=="define_attribute") { spec.manualFile="datafile.htm"; spec.manualAnchor="extra decl"; }
    else if(kind=="define_array") { spec.manualFile="syntax.htm";
        spec.manualAnchor=dimensions->toPlainText().trimmed().isEmpty()?"variables":"arrays"; }
    else if(kind=="local") { spec.manualFile="commands.htm"; spec.manualAnchor="local"; }
    else if(kind=="assignment" && assignTarget->currentData().toString()=="attribute") {
        const auto page=ProgramDocument::attributeTargetManual(targetOwnerKind(),targetAttribute->currentText());
        spec.manualFile=page.section('#',0,0); spec.manualAnchor=page.section('#',1);
    } else if(kind=="assignment" && assignOperator->currentText()=="::=") {
        spec.manualFile="commands.htm"; spec.manualAnchor="permanent assignment";
    } else { spec.manualFile="syntax.htm"; spec.manualAnchor="variables"; }
    return Actions::manualUrl(spec,Actions::documentationRoot());
}

QString ProgramPanel::outputManualUrl()
{
    // 21z: the form's block, or the kind chosen, names its manual section.
    QString why;
    auto statement=formStatement(&why);
    Statement chosen;
    if(statement) chosen=*statement;
    else {
        const auto kind=blockKind->currentData().toString();
        chosen.kind=kind=="abort"?Statement::Kind::Abort:kind=="quit"?Statement::Kind::Quit:
                    kind=="print"?Statement::Kind::Print:Statement::Kind::Printf;
        if(kind=="errprintf" || kind=="binary_printf") chosen.verb=kind;
        chosen.redirect=outputTo->currentData().toString();
    }
    const auto page=ProgramDocument::outputManual(chosen);
    ActionSpec spec;
    spec.manualFile=page.section('#',0,0); spec.manualAnchor=page.section('#',1);
    return Actions::manualUrl(spec,Actions::documentationRoot());
}

QString ProgramPanel::attributeManualUrl() const
{
    ActionSpec spec;
    spec.manualFile="commands.htm";
    const auto kind=blockKind->currentData().toString();
    if(kind=="fix_named") spec.manualAnchor=fixMode->currentData().toString().startsWith("set:")?QString("set"):
                                             fixMode->currentData().toString();
    else if(elementAttribute->currentData().toString()=="@extra") {
        spec.manualFile="elements.htm"; spec.manualAnchor="extra attributes";
    } else if(kind=="element_assign") { spec.manualFile="elements.htm"; spec.manualAnchor="element attributes"; }
    else spec.manualAnchor=setMode->currentData().toString()=="unset"?"unset":"set";
    return Actions::manualUrl(spec,Actions::documentationRoot());
}

QString ProgramPanel::chosenAttribute() const
{
    const auto data=elementAttribute->currentData().toString();
    return data=="@extra"?extraAttribute->currentText().trimmed():data;
}

QVector<SelectorStep> ProgramPanel::pathSteps() const
{
    QVector<SelectorStep> steps;
    for(int row=0;row<selectorSteps->rowCount();++row) {
        const auto *type=qobject_cast<QComboBox *>(selectorSteps->cellWidget(row,0));
        const auto *index=selectorSteps->item(row,1);
        steps.append({type?type->currentData().toString():QString(),index?index->text().trimmed():QString()});
    }
    return steps;
}

void ProgramPanel::updateFormVisibility()
{
    const auto kind=blockKind->currentData().toString();
    auto show=[](QWidget *w,bool on) {
        w->setVisible(on);
        if(auto *form=qobject_cast<QFormLayout *>(w->parentWidget()?w->parentWidget()->layout():nullptr))
            if(auto *label=form->labelForField(w)) label->setVisible(on);
    };
    // A row of the form is a field widget or a container of several.
    auto showRow=[&](QWidget *field,bool on) {
        QWidget *row=field;
        while(row->parentWidget() && !qobject_cast<QGroupBox *>(row->parentWidget())) row=row->parentWidget();
        show(row,on);
    };
    const auto attributeData=elementAttribute->currentData().toString();
    const auto attribute=findElementAttribute(attributeData);
    const bool selectorKind=kind=="foreach" || kind=="set_attribute" || kind=="element_assign" || kind=="element_verb";
    const auto source=selectorSource->currentData().toString();
    const bool unsetting=setMode->currentData().toString()=="unset";
    const bool member=kind=="set_attribute" && (attributeData=="quantity" || attributeData=="method_instance");
    // 21w: set takes a value for a valued keyword or an extra attribute,
    // unset for constraint N and boundary N.
    const bool valued=(kind=="set_attribute" && !member &&
                       (attribute?(unsetting?attribute->unsetValue:attribute->takesValue):!unsetting)) ||
                      kind=="element_assign" ||
                      (kind=="element_verb" && elementVerb->currentData().toString().endsWith("histogram"));
    show(actionChoice,kind=="action");
    editAction->setVisible(kind=="action"); actionPreview->setVisible(kind=="action");
    const bool attributeAssign=kind=="assignment" && assignTarget->currentData().toString()=="attribute";
    showRow(assignTarget,kind=="assignment");
    targetOwner->setVisible(attributeAssign); targetAttribute->setVisible(attributeAssign);
    variableName->setVisible(kind=="assignment" && !attributeAssign); assignOperator->setVisible(kind=="assignment" || kind=="element_assign");
    variableManual->setVisible(kind=="assignment" || kind=="local" || kind=="define_array" ||
                               kind=="define_attribute" || kind=="define_constraint" ||
                               kind=="procedure" || kind=="function" || kind=="procedure_prototype" ||
                               kind=="function_prototype" || kind=="command" || kind=="permanent_command" ||
                               kind=="bare_command");
    expression->setVisible(kind=="assignment" || kind=="print" || valued || kind=="define_constraint");
    expressionFromBuilder->setVisible(kind=="assignment" || kind=="print" || valued || kind=="define_constraint");
    const bool formatted=kind=="printf" || kind=="errprintf" || kind=="binary_printf";   // 21z
    show(format,formatted);
    format->setPlaceholderText(kind=="binary_printf"?QString("binary format, for example %d%lf (bytes, not text)"):
                               QString("%1 format, for example Energy %.17g\\n").arg(kind));
    const bool output=kind=="print" || formatted;
    // 21aa: any simple command and a braced block can be redirected.
    const bool parallel=kind=="parallel_exec" || kind=="task_exec";
    const bool redirectable=output || kind=="call" || kind=="file" || kind=="exec" || parallel || kind=="report" ||
                            kind=="graphics_menu" || kind=="subcommand" || kind=="block" || kind=="action" ||
                            kind=="element_verb" || kind=="set_attribute" || kind=="assignment" ||
                            kind=="runtime";
    const bool redirected=redirectable && !outputTo->currentData().toString().isEmpty();
    showRow(outputTo,redirectable);
    outputTargetKind->setVisible(redirected); outputTarget->setVisible(redirected);
    outputTargetFromBuilder->setVisible(redirected);
    outputTarget->setPlaceholderText(outputTo->currentData().toString()=="|"?
                                     "shell command, for example sort > sorted.txt":"file name, for example results.txt");
    show(quitSpelling,kind=="quit");
    showRow(flowRule,output || kind=="abort" || kind=="quit");
    {
        Statement shown;
        shown.kind=kind=="abort"?Statement::Kind::Abort:Statement::Kind::Quit;
        shown.verb=quitSpelling->currentData().toString();
        flowRule->setText(kind=="abort" || kind=="quit"?ProgramDocument::flowEffect(shown):
                          kind=="errprintf"?QString("errprintf writes to standard error, which the transcript "
                                                    "keeps apart from standard output; a redirection does not "
                                                    "take it"):
                          kind=="binary_printf"?QString("binary_printf writes bytes, not text: %c one byte, %d two "
                                                        "(%ld four), %f four (%lf eight), %s a text; redirect it to "
                                                        "a file"):
                          redirected?QString(">> appends to the file, >>> replaces it, | pipes to the command"):
                          QString("print and printf write to standard output, in order"));
    }
    // V11 fields.
    const bool definition=kind=="procedure" || kind=="function" ||
                          kind=="procedure_prototype" || kind=="function_prototype";
    show(callableName,definition || kind=="command" || kind=="permanent_command" || kind=="bare_command");
    show(dataType,kind=="function" || kind=="function_prototype" || kind=="define_array" || kind=="define_attribute");
    show(declarationElement,kind=="define_attribute");
    showRow(parameterList,definition);
    show(dimensions,kind=="define_array" || kind=="define_attribute");
    show(localNames,kind=="local");
    show(callTarget,kind=="call");
    showRow(callArguments,kind=="call");
    show(indices,kind=="assignment" && !attributeAssign);
    if(kind=="local" || kind=="define_array" || kind=="define_attribute" || kind=="define_constraint") { variableName->setVisible(true); assignOperator->setVisible(false); }
    if(kind=="return") { expression->setVisible(true); expressionFromBuilder->setVisible(true); }
    values->setVisible(formatted); valueFromBuilder->setVisible(formatted);
    // V10 fields.
    const auto *called=kind=="call"?editor.program().variable(callTarget->currentData().toString()):nullptr;
    const bool commandCall=(called && called->role=="command") ||
                           callTarget->currentData().toString().startsWith("engine-command:");
    // 21ac1: the repeat count of U and r.
    const auto *runtime=kind=="runtime"?ProgramDocument::runtimeCommand(runtimeVerb->currentData().toString()):nullptr;
    const bool repeated=runtime && (runtime->argument=="count" || runtime->argument=="repeat");
    const bool tested=kind=="block" || kind=="if" || kind=="while" || kind=="do_while" || kind=="for" ||
                      kind=="task_exec" || commandCall || repeated;
    condition->setVisible(tested); conditionFromBuilder->setVisible(tested); conditionLabel->setVisible(tested);
    conditionLabel->setText(kind=="task_exec"?"Task number:":kind=="block" || commandCall || repeated?"Repeat count:":
                            "Test:");
    condition->setPlaceholderText(commandCall?"empty: run the command once":
                                  repeated && runtime->argument=="count"?"how many times, for example 2":
                                  repeated?"empty: once":
                                  kind=="task_exec"?"task number (0 in this non-MPI build)":
                                  kind=="block"?"empty: run once as a compound block { }":
                                  kind=="for"?"empty: loop until a break":"condition, for example total_energy > 5");
    show(hasElse,kind=="if");
    show(forInit,kind=="for"); show(forStep,kind=="for");
    show(levels,kind=="break" || kind=="continue");
    showRow(selectorElement,selectorKind);
    // 21v: a path's steps give its element types.
    selectorElement->setVisible(selectorKind && source!="path");
    showRow(selectorSteps,selectorKind && source=="path");
    show(selectorIndex,selectorKind && source=="index");
    show(selectorParent,selectorKind && (source=="relative" || source=="bound" || source=="path"));
    show(selectorBinding,selectorKind && kind!="element_assign" && source!="bound");
    showRow(selectorWhere,selectorKind && kind!="element_assign");
    show(elementVerb,kind=="element_verb");
    showRow(elementAttribute,kind=="set_attribute" || kind=="element_assign");
    setMode->setVisible(kind=="set_attribute");
    extraAttribute->setVisible((kind=="set_attribute" || kind=="element_assign") && attributeData=="@extra");
    show(attributeIndexes,(kind=="set_attribute" || kind=="element_assign") && !member &&
                          (attributeData=="@extra" || (attribute && attribute->indexes>0)));
    showRow(memberName,member || kind=="fix_named");
    fixMode->setVisible(kind=="fix_named");
    if(kind=="fix_named") {
        // Only the Manual button of the attribute row.
        showRow(attributeManual,true);
        elementAttribute->setVisible(false); setMode->setVisible(false); extraAttribute->setVisible(false);
    } else attributeManual->setVisible(kind=="set_attribute" || kind=="element_assign");
    // 21aa fields.
    {
        const auto verbData=fileVerb->currentData().toString();
        const bool toggle=verbData.contains('|');
        show(fileVerb,kind=="file");
        showRow(fileArgument,(kind=="file" && !toggle) || kind=="exec" || parallel);
        fileArgumentFromBuilder->setVisible(fileArgumentKind->currentData().toString()=="expression");
        fileArgument->setPlaceholderText((kind=="exec" || parallel)?QString("command text, for example print 5"):
                                         verbData=="system"?QString("shell command, for example echo done > done.txt"):
                                         verbData=="chdir"?QString("directory, for example results (use /)"):
                                         verbData=="dump"?QString("file name (empty: the datafile name + .dmp)"):
                                         QString("file name, for example more.cmd (use / between folders)"));
        showRow(reportVerb,kind=="report");
        const auto report=reportVerb->currentData().toString();
        const bool named=report=="constraint" || report=="boundary" || report=="quantity" || report=="method_instance";
        reportArgument->setVisible(kind=="report" && named);
        reportArgument->setPlaceholderText(report=="constraint" || report=="boundary"?
                                           QString("number or name"):QString("name"));
        showRow(menuChoice,kind=="graphics_menu");
        const auto choice=menuChoice->currentData().toString();
        for(auto *w: std::initializer_list<QWidget *>{menuGrid,menuColors,menuLabels})
            w->setVisible(kind=="graphics_menu" && choice=="3");
        menuFile->setVisible(kind=="graphics_menu" && choice!="0");
        showRow(runtimeVerb,kind=="runtime");
        runtimeState->setVisible(runtime && runtime->argument=="state");
        // 21ac2: a geometry command call shows its measured effect too.
        const auto *geometry=kind=="call" && callTarget->currentData().toString().startsWith("builtin:")?
                             ProgramDocument::geometryCommand(callTarget->currentData().toString().mid(8)):nullptr;
        callArguments->setPlaceholderText(geometry?geometry->first+"\n"+geometry->second+" (one per line)":
                                          QString("One argument expression per line, in parameter order"));
        const bool measured=kind=="file" || kind=="exec" || parallel || kind=="report" || kind=="graphics_menu" ||
                            kind=="subcommand" || kind=="runtime" || geometry;
        // An assignment with backquoted commands, or the slot for them.
        const auto *selected=editor.program().find(selectedBlock());
        const bool backquote=(selected && selected->backquoted() && kind=="assignment") ||
                             (insertWhere && insertWhere->currentData().toString()=="init");
        showRow(fileRule,measured || backquote);
        if(backquote && !measured) {
            Statement shown; shown.kind=Statement::Kind::Assignment; shown.init.append(Statement());
            fileRule->setText(ProgramDocument::fileEffect(shown));
        }
        if(measured) {
            Statement shown;
            shown.kind=kind=="file"?Statement::Kind::File:kind=="exec" || parallel?Statement::Kind::Exec:
                       kind=="report"?Statement::Kind::Report:kind=="graphics_menu"?Statement::Kind::GraphicsMenu:
                       kind=="runtime"?Statement::Kind::Runtime:kind=="call"?Statement::Kind::Call:
                       Statement::Kind::Subcommand;
            shown.verb=kind=="file"?verbData.section('|',0,0):kind=="report"?report:choice;
            if(kind=="exec" || parallel) shown.verb=kind;
            if(kind=="runtime") shown.verb=runtimeVerb->currentData().toString();
            if(geometry) { shown.verb="builtin"; shown.callee=geometry->verb; }
            shown.spelling=verbData.section('|',1);
            fileRule->setText(ProgramDocument::fileEffect(shown));
        }
        // 21ac3: a definition without braces and the view commands it holds.
        const auto verb=elementVerb->currentData().toString();
        const auto actionId=actionChoice->currentData().toString();
        const bool view=kind=="bare_command" || (kind=="element_verb" && (verb=="show" || verb=="show_expr")) ||
                        (kind=="action" && (actionId=="display.transform_expr" || actionId=="display.transforms"));
        if(view && !measured && !backquote) {
            showRow(fileRule,true);
            Statement shown;
            if(kind=="bare_command") {
                shown.kind=Statement::Kind::Command; shown.spelling="bare";
                if(selected && selected->bareCommand()) shown.body=selected->body;
            } else if(kind=="element_verb") {
                shown.kind=Statement::Kind::ElementVerb; shown.verb=verb;
                shown.selector.element=selectorElement->currentData().toString();
            } else {
                shown.kind=Statement::Kind::Action; shown.actionId=actionId; shown.arguments=actionArguments;
            }
            fileRule->setText(ProgramDocument::fileEffect(shown));
        }
    }
    updateActionPreview();
}

QString ProgramPanel::fileManualUrl()
{
    // 21aa: the form's block, or the kind chosen, names its manual section.
    QString why;
    auto statement=formStatement(&why);
    Statement chosen;
    if(statement) chosen=*statement;
    else {
        const auto kind=blockKind->currentData().toString();
        chosen.kind=kind=="file"?Statement::Kind::File:kind=="exec" || kind=="parallel_exec" ||
                    kind=="task_exec"?Statement::Kind::Exec:
                    kind=="report"?Statement::Kind::Report:kind=="graphics_menu"?Statement::Kind::GraphicsMenu:
                    kind=="subcommand"?Statement::Kind::Subcommand:
                    kind=="runtime"?Statement::Kind::Runtime:Statement::Kind::Assignment;        chosen.verb=kind=="file"?fileVerb->currentData().toString().section('|',0,0):
                    kind=="report"?reportVerb->currentData().toString():menuChoice->currentData().toString();
        if(kind=="exec" || kind=="parallel_exec" || kind=="task_exec") chosen.verb=kind;
        if(kind=="runtime") chosen.verb=runtimeVerb->currentData().toString();
        // 21ac3: a definition without braces chosen before its name, and the
        // view commands it holds.
        if(kind=="bare_command") { chosen.kind=Statement::Kind::Command; chosen.spelling="bare"; }
        if(kind=="element_verb") { chosen.kind=Statement::Kind::ElementVerb; chosen.verb=elementVerb->currentData().toString(); }
        if(kind=="action") { chosen.kind=Statement::Kind::Action; chosen.actionId=actionChoice->currentData().toString(); }
        // 21ac2: a geometry command chosen before its arguments.
        if(kind=="call" && callTarget->currentData().toString().startsWith("builtin:")) {
            chosen.kind=Statement::Kind::Call; chosen.verb="builtin";
            chosen.callee=callTarget->currentData().toString().mid(8);
        }
    }
    const auto page=ProgramDocument::fileManual(chosen);
    ActionSpec spec;
    spec.manualFile=page.section('#',0,0); spec.manualAnchor=page.section('#',1);
    return Actions::manualUrl(spec,Actions::documentationRoot());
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
    } else if(kind=="assignment" && assignTarget->currentData().toString()=="attribute") {
        // 21x-targets: owner and attribute from the pickers; refused here
        // with the engine's measured error.
        s.kind=Statement::Kind::Assignment;
        s.callee=targetOwner->currentData(Qt::UserRole+1).toString();
        s.attribute=targetAttribute->currentText();
        s.assignOperator=assignOperator->currentText();
        s.expression=expression->text().trimmed();
        if(s.callee.isEmpty() || s.attribute.isEmpty()) {
            if(why) *why="choose a quantity, method instance or variable and its attribute"; return std::nullopt;
        }
        const auto problem=ProgramDocument::attributeTargetProblem(s.callee,targetOwnerKind(),s.attribute,
                                                                   s.assignOperator);
        if(!problem.isEmpty()) { if(why) *why=problem; return std::nullopt; }
        if(s.expression.isEmpty()) { if(why) *why="enter the value"; return std::nullopt; }
        return s;
    } else if(kind=="assignment") {
        s.kind=Statement::Kind::Assignment;
        const auto name=variableName->currentText().trimmed();
        // 21f: an internal variable is assigned by name; the validator names
        // a read-only one with the engine's error.
        if(const auto *info=Expressions::findInternalVariable(name)) {
            const auto problem=Expressions::internalAssignmentProblem(*info,name);
            if(!problem.isEmpty()) { if(why) *why=problem; return std::nullopt; }
            s.internal=name;
            s.assignOperator=assignOperator->currentText();
            s.expression=expression->text().trimmed();
            if(s.expression.isEmpty()) { if(why) *why="enter the value"; return std::nullopt; }
            if(!indices->toPlainText().trimmed().isEmpty()) {
                if(why) *why="'"+name+"' is an internal variable, not an array"; return std::nullopt;
            }
            return s;
        }
        const auto problem=ProgramDocument::variableNameProblem(name);
        if(!problem.isEmpty()) { if(why) *why=problem; return std::nullopt; }
        const auto *existing=editor.program().variableNamed(name);
        s.variable=existing?existing->authorId:QString();
        s.assignOperator=assignOperator->currentText();
        s.expression=expression->text().trimmed();
        if(s.expression.isEmpty()) { if(why) *why="enter the value"; return std::nullopt; }
        for(const auto &line: indices->toPlainText().split('\n'))
            if(!line.trimmed().isEmpty()) s.indices.append(line.trimmed());
    } else if(kind=="procedure" || kind=="function" || kind=="procedure_prototype" || kind=="function_prototype") {
        s.kind=kind.startsWith("procedure")?Statement::Kind::Procedure:Statement::Kind::Function;
        s.prototype=kind.endsWith("_prototype");
        const auto name=callableName->text().trimmed();
        const auto problem=ProgramDocument::declarationNameProblem(name,s.kind==Statement::Kind::Procedure?"procedure":"function");
        if(!problem.isEmpty()) { if(why) *why=problem; return std::nullopt; }
        if(s.kind==Statement::Kind::Function) s.dataType=dataType->currentData().toString();
    } else if(kind=="command" || kind=="permanent_command") {
        s.kind=Statement::Kind::Command;
        if(kind=="permanent_command") s.spelling="permanent";
        if(s.spelling=="permanent" && callableName->text().trimmed().size()==1) {
            if(why) *why="a permanent command needs a multi-character name; single-letter :::= is cleared by load";
            return std::nullopt;
        }
        const auto problem=ProgramDocument::declarationNameProblem(callableName->text().trimmed(),"command");
        if(!problem.isEmpty()) { if(why) *why=problem; return std::nullopt; }
    } else if(kind=="bare_command") {
        // 21ac3: its one view command is added inside it.
        s.kind=Statement::Kind::Command;
        s.spelling="bare";
        if(callableName->text().trimmed().size()==1) {
            if(why) *why="a single letter is redefined with :::= and braces (engine error 3660)";
            return std::nullopt;
        }
        const auto problem=ProgramDocument::declarationNameProblem(callableName->text().trimmed(),"command");
        if(!problem.isEmpty()) { if(why) *why=problem; return std::nullopt; }
    } else if(kind=="local") {
        s.kind=Statement::Kind::Local;
        const auto problem=ProgramDocument::declarationNameProblem(variableName->currentText().trimmed(),"local");
        if(!problem.isEmpty()) { if(why) *why=problem; return std::nullopt; }
        for(const auto &line: localNames->toPlainText().split('\n'))
            if(!line.trimmed().isEmpty()) s.values.append(line.trimmed());
    } else if(kind=="define_array") {
        s.kind=Statement::Kind::DefineArray;
        if(variableName->currentText().trimmed().isEmpty()) { if(why) *why="enter the variable or array name"; return std::nullopt; }
        s.dataType=dataType->currentData().toString();
        for(const auto &line: dimensions->toPlainText().split('\n'))
            if(!line.trimmed().isEmpty()) s.values.append(line.trimmed());
    } else if(kind=="define_attribute") {
        s.kind=Statement::Kind::DefineAttribute;
        s.verb=declarationElement->currentData().toString();
        s.attribute=variableName->currentText().trimmed();
        s.dataType=dataType->currentData().toString();
        if(s.attribute.isEmpty()) { if(why) *why="enter the attribute name"; return std::nullopt; }
        for(const auto &line: dimensions->toPlainText().split('\n'))
            if(!line.trimmed().isEmpty()) s.values.append(line.trimmed());
    } else if(kind=="define_constraint") {
        s.kind=Statement::Kind::DefineConstraint;
        s.attribute=variableName->currentText().trimmed();
        s.expression=expression->text().trimmed();
        if(s.attribute.isEmpty() || s.expression.isEmpty()) {
            if(why) *why="enter the constraint name and formula";
            return std::nullopt;
        }
    } else if(kind=="return") {
        s.kind=Statement::Kind::Return;
        s.expression=expression->text().trimmed();
    } else if(kind=="call") {
        s.kind=Statement::Kind::Call;
        const auto target=callTarget->currentData().toString();
        if(target.isEmpty()) { if(why) *why="choose the procedure to call"; return std::nullopt; }
        if(target.startsWith("builtin:") && ProgramDocument::geometryCommand(target.mid(8))) {
            // 21ac2: two numbers, refused before any engine with the engine's
            // syntax error.
            s.callee=target.mid(8); s.verb="builtin";
            const auto *geometry=ProgramDocument::geometryCommand(s.callee);
            QStringList given;
            for(const auto &line: callArguments->toPlainText().split('\n'))
                if(!line.trimmed().isEmpty()) given<<line.trimmed();
            if(given.size()!=2) {
                if(why) *why=geometry->verb+" takes two numbers, one per line: "+geometry->first.toLower()+" and "+
                             geometry->second.toLower()+" (engine error "+geometry->syntaxError+")";
                return std::nullopt;
            }
        } else if(target.startsWith("builtin:")) {
            // 21g: refused before any engine with the engine's errors.
            s.callee=target.mid(8); s.verb="builtin";
            QStringList names;
            for(const auto &line: callArguments->toPlainText().split('\n'))
                if(!line.trimmed().isEmpty()) names<<line.trimmed().toLower();
            if(names.size()!=3) {
                if(why) *why="matrix_multiply takes three arrays: first, second and the result (engine error 3790)";
                return std::nullopt;
            }
            if(names[2]==names[0] || names[2]==names[1]) {
                if(why) *why=QString("matrix_multiply: the result must be a different array from the %1 (engine "
                                     "error %2)").arg(names[2]==names[0]?"first":"second",names[2]==names[0]?"3866":"3867");
                return std::nullopt;
            }
        }
        else if(target.startsWith("engine-command:")) { s.callee=target.mid(15); s.verb="command"; }
        else if(target.startsWith("engine:")) s.callee=target.mid(7); else s.variable=target;
        for(const auto &line: callArguments->toPlainText().split('\n'))
            if(!line.trimmed().isEmpty()) s.values.append(line.trimmed());
        if((editor.program().variable(s.variable) && editor.program().variable(s.variable)->role=="command") ||
           s.verb=="command") {
            if(!s.values.isEmpty()) { if(why) *why="a command takes no arguments; give a repeat count"; return std::nullopt; }
            s.condition=condition->text().trimmed();
        }
    } else if(kind=="print" || kind=="printf" || kind=="errprintf" || kind=="binary_printf") {
        if(kind=="print") {
            s.kind=Statement::Kind::Print;
            s.expression=expression->text().trimmed();
            if(s.expression.isEmpty()) { if(why) *why="enter the value to print"; return std::nullopt; }
        } else {
            s.kind=Statement::Kind::Printf;
            if(kind!="printf") s.verb=kind;
            s.format=format->text();
            for(const auto &line: values->toPlainText().split('\n'))
                if(!line.trimmed().isEmpty()) s.values.append(line.trimmed());
        }
    } else if(kind=="file" || kind=="exec" || kind=="parallel_exec" || kind=="task_exec") {
        // 21aa: a file, directory or command text named as text is written
        // as a quoted literal; a string expression is taken as written.
        const auto verbData=fileVerb->currentData().toString();
        s.kind=kind=="file"?Statement::Kind::File:Statement::Kind::Exec;
        if(kind=="file") { s.verb=verbData.section('|',0,0); s.spelling=verbData.section('|',1); }
        else {
            s.verb=kind;
            if(kind=="task_exec") s.condition=condition->text().trimmed();
        }
        if(s.spelling.isEmpty()) {
            const auto text=fileArgument->text();
            if(!text.trimmed().isEmpty()) {
                if(fileArgumentKind->currentData().toString()=="text") {
                    if(text.endsWith('\\')) {
                        if(why) *why="a name cannot end in a backslash (it would escape the closing quote); use /";
                        return std::nullopt;
                    }
                    s.expression=Expressions::quoteText(text);
                } else s.expression=text.trimmed();
            } else if(kind!="file" || (s.verb!="dump" && s.verb!="read" && s.verb!="logfile" &&
                                       s.verb!="keylogfile")) {
                if(why) *why=kind!="file"?"enter the command text":s.verb=="system"?"enter the command":
                             s.verb=="chdir"?"enter the directory":"enter the file name";
                return std::nullopt;
            }
        }
    } else if(kind=="runtime") {
        // 21ac1
        s.kind=Statement::Kind::Runtime;
        s.verb=runtimeVerb->currentData().toString();
        const auto *command=ProgramDocument::runtimeCommand(s.verb);
        if(!command) { if(why) *why="choose the runtime command"; return std::nullopt; }
        if(command->argument=="count" || command->argument=="repeat") s.condition=condition->text().trimmed();
        if(command->argument=="count" && s.condition.isEmpty()) {
            if(why) *why="enter how many times "+s.verb+" runs"; return std::nullopt;
        }
        if(command->argument=="state") s.spelling=runtimeState->currentData().toString();
    } else if(kind=="report") {
        s.kind=Statement::Kind::Report;
        s.verb=reportVerb->currentData().toString();
        const auto argument=reportArgument->text().trimmed();
        if(s.verb=="constraint" || s.verb=="boundary") s.expression=argument;
        if(s.verb=="quantity" || s.verb=="method_instance") s.callee=argument;
        if((s.verb=="constraint" || s.verb=="boundary" || s.verb=="quantity" || s.verb=="method_instance") &&
           argument.isEmpty()) {
            if(why) *why="name the "+s.verb; return std::nullopt;
        }
    } else if(kind=="graphics_menu") {
        s.kind=Statement::Kind::GraphicsMenu;
        s.verb=menuChoice->currentData().toString();
        if(s.verb=="3") s.values<<menuGrid->currentData().toString()<<menuColors->currentData().toString()
                                <<menuLabels->currentData().toString();
        if(s.verb!="0") {
            const auto file=menuFile->text().trimmed();
            if(file.isEmpty()) { if(why) *why="enter the file name"; return std::nullopt; }
            s.values<<file;
        }
    } else if(kind=="subcommand") {
        s.kind=Statement::Kind::Subcommand;
    } else if(kind=="abort") {
        s.kind=Statement::Kind::Abort;
    } else if(kind=="quit") {
        s.kind=Statement::Kind::Quit;
        s.verb=quitSpelling->currentData().toString();
    } else if(kind=="block" || kind=="if" || kind=="while" || kind=="do_while") {
        s.kind=kind=="block"?Statement::Kind::Block:kind=="if"?Statement::Kind::If:
               kind=="while"?Statement::Kind::While:Statement::Kind::DoWhile;
        s.condition=condition->text().trimmed();
        if(s.condition.isEmpty() && kind!="block") { if(why) *why="enter the test"; return std::nullopt; }
        s.hasElse=kind=="if" && hasElse->isChecked();
    } else if(kind=="for") {
        s.kind=Statement::Kind::For;
        s.condition=condition->text().trimmed();
        // The initializer and increment are one assignment each; the
        // variable is named here and bound by AuthorId on insertion.
        static const QRegularExpression assignment("^([A-Za-z_][A-Za-z0-9_]*)\\s*(:=|\\+=|-=|\\*=|/=)\\s*(.+)$");
        for(auto [field,slot,what]: {std::tuple{forInit,&s.init,QString("initializer")},
                                     std::tuple{forStep,&s.step,QString("increment")}}) {
            const auto text=field->text().trimmed();
            if(text.isEmpty()) continue;
            const auto match=assignment.match(text);
            if(!match.hasMatch()) {
                if(why) *why="the "+what+" must be one assignment such as k := 0 or k += 1";
                return std::nullopt;
            }
            Statement part;
            part.kind=Statement::Kind::Assignment;
            const auto name=match.captured(1);
            if(const auto *info=Expressions::findInternalVariable(name)) {
                const auto problem=Expressions::internalAssignmentProblem(*info,name);
                if(!problem.isEmpty()) { if(why) *why=problem; return std::nullopt; }
                part.internal=name;
                part.assignOperator=match.captured(2);
                part.expression=match.captured(3).trimmed();
                slot->append(part);
                continue;
            }
            const auto problem=ProgramDocument::variableNameProblem(name);
            if(!problem.isEmpty()) { if(why) *why=problem; return std::nullopt; }
            const auto *existing=editor.program().variableNamed(name);
            part.variable=existing?existing->authorId:name;
            part.assignOperator=match.captured(2);
            part.expression=match.captured(3).trimmed();
            slot->append(part);
        }
    } else if(kind=="break" || kind=="continue") {
        s.kind=kind=="break"?Statement::Kind::Break:Statement::Kind::Continue;
        s.levels=levels->value();
    } else if(kind=="fix_named") {
        s.kind=Statement::Kind::FixNamed;
        s.verb=fixMode->currentData().toString();
        if(s.verb.startsWith("set:")) { s.spelling=s.verb.mid(4); s.verb="set"; }
        s.callee=memberName->currentText().trimmed();
        if(s.callee.isEmpty()) { if(why) *why="choose the quantity or parameter"; return std::nullopt; }
    } else {
        s.kind=kind=="foreach"?Statement::Kind::Foreach:kind=="set_attribute"?Statement::Kind::SetAttribute:
               kind=="element_assign"?Statement::Kind::ElementAssign:Statement::Kind::ElementVerb;
        auto &sel=s.selector;
        sel.element=selectorElement->currentData().toString();
        const auto source=selectorSource->currentData().toString();
        sel.source=source=="index"?ElementSelector::Source::Index:source=="relative"?ElementSelector::Source::Relative:
                   source=="bound"?ElementSelector::Source::Bound:source=="path"?ElementSelector::Source::Path:
                   ElementSelector::Source::All;
        if(sel.source==ElementSelector::Source::Path) {
            // 21v: the steps table; the parent is optional.  A path the
            // older forms express becomes that form (normalized()).
            sel.parent=selectorParent->currentData().toString();
            if(sel.parent=="-") sel.parent.clear();
            sel.steps=pathSteps();
            if(sel.steps.isEmpty()) { if(why) *why="add the path's steps"; return std::nullopt; }
            for(int i=0;i+1<sel.steps.size();++i)
                if(sel.steps[i].index.isEmpty()) {
                    if(why) *why="every step but the last needs an index"; return std::nullopt;
                }
            if(sel.parent.isEmpty() && sel.steps.first().index.isEmpty()) {
                if(why) *why="choose the enclosing element, or give the first step an index"; return std::nullopt;
            }
            sel=sel.normalized();
        }
        if(sel.source==ElementSelector::Source::Index) {
            sel.index=selectorIndex->text().trimmed();
            if(sel.index.isEmpty()) { if(why) *why="enter the element number"; return std::nullopt; }
        }
        if(sel.source==ElementSelector::Source::Relative || sel.source==ElementSelector::Source::Bound) {
            sel.parent=selectorParent->currentData().toString();
            if(sel.parent=="-") sel.parent.clear();
            if(sel.parent.isEmpty()) { if(why) *why="choose the enclosing named element"; return std::nullopt; }
            // 21w: the enclosing element itself has that block's element type.
            if(sel.source==ElementSelector::Source::Bound)
                if(const auto *parent=editor.program().find(sel.parent)) sel.element=parent->selector.element;
        }
        if(s.kind!=Statement::Kind::ElementAssign) {
            if(sel.source!=ElementSelector::Source::Bound) sel.binding=selectorBinding->text().trimmed();
            sel.where=selectorWhere->text().trimmed();
        }
        if(!sel.binding.isEmpty()) {
            const auto problem=ProgramDocument::bindingNameProblem(sel.binding);
            if(!problem.isEmpty()) { if(why) *why=problem; return std::nullopt; }
        }
        if(s.kind==Statement::Kind::ElementVerb) {
            s.verb=elementVerb->currentData().toString();
            // 21v: a histogram's value.
            if(s.verb.endsWith("histogram")) {
                s.expression=expression->text().trimmed();
                if(s.expression.isEmpty()) { if(why) *why="enter the value to histogram"; return std::nullopt; }
                // Text the analysis.histogram registry form reads imports as
                // that operation block (V13a), so the block is that form:
                // one form per text.
                QString error;
                const auto text=editor.program().statementSource(s,&error);
                if(!text.isEmpty() && s.selector.source==ElementSelector::Source::All) {
                    const auto imported=importProgramText(text.toUtf8(),{});
                    if(imported.valid && imported.program.statements.size()==1 &&
                       imported.program.statements.first().kind==Statement::Kind::Action) {
                        auto action=imported.program.statements.first();
                        action.authorId=s.authorId;
                        return action;
                    }
                }
            }
        }
        if(s.kind==Statement::Kind::SetAttribute || s.kind==Statement::Kind::ElementAssign) {
            s.attribute=chosenAttribute();
            if(s.attribute.isEmpty()) { if(why) *why="enter the extra attribute's name"; return std::nullopt; }
            const auto *info=findElementAttribute(s.attribute);
            if(s.kind==Statement::Kind::SetAttribute) s.verb=setMode->currentData().toString();
            if(s.kind==Statement::Kind::ElementAssign) {
                s.assignOperator=assignOperator->currentText();
                if(s.assignOperator=="::=") {
                    if(why) *why="Permanent assignment applies to a global variable, not an element attribute";
                    return std::nullopt;
                }
            }
            const bool member=s.kind==Statement::Kind::SetAttribute &&
                              (s.attribute=="quantity" || s.attribute=="method_instance");
            if(member) {
                s.callee=memberName->currentText().trimmed();
                if(s.callee.isEmpty()) { if(why) *why="choose the "+s.attribute; return std::nullopt; }
            } else {
                // 21w: one index expression per line.
                for(const auto &line: attributeIndexes->toPlainText().split('\n'))
                    if(!line.trimmed().isEmpty()) s.attributeIndices.append(line.trimmed());
                if(!s.attributeIndices.isEmpty() && info && info->indexes==0) {
                    if(why) *why="'"+s.attribute+"' takes no index"; return std::nullopt;
                }
            }
            const bool valued=s.kind==Statement::Kind::ElementAssign ||
                              (!member && (info?(s.verb=="unset"?info->unsetValue:info->takesValue):s.verb=="set"));
            if(valued) {
                s.expression=expression->text().trimmed();
                if(s.expression.isEmpty()) { if(why) *why="enter the value"; return std::nullopt; }
            }
        }
    }
    // 21z/21aa: where the output goes.  A file or command named as text is
    // written as a quoted literal; a string expression is taken as written.
    if(Statement::redirectable(s.kind)) {
        s.redirect=outputTo->currentData().toString();
        if(!s.redirect.isEmpty()) {
            const auto target=outputTarget->text();
            if(target.trimmed().isEmpty()) {
                if(why) *why=s.redirect=="|"?"enter the command to pipe to":"enter the file name";
                return std::nullopt;
            }
            if(outputTargetKind->currentData().toString()=="text") {
                if(target.endsWith('\\')) {
                    if(why) *why="a name cannot end in a backslash (it would escape the closing quote)";
                    return std::nullopt;
                }
                s.target=Expressions::quoteText(target);
            } else s.target=target.trimmed();
        }
    }
    return s;
}

bool ProgramPanel::insertFromForm(const QString &action,QString *why,AuthorId *inserted)
{
    auto statement=formStatement(why);
    if(!statement) return false;
    statement->authorId=newAuthorId();
    const auto name=formName();
    const auto selected=selectedBlock();
    const auto where=insertWhere->currentData().toString();
    bool ok;
    // One entry: the block and, for a first assignment, its variable.
    if(selected.isEmpty()) ok=editor.insertStatement(*statement,-1,action,why,name,formParameters);
    else if(where=="after") {
        const auto path=editor.program().pathOf(selected);
        const auto *owner=editor.program().find(path->parent);
        const bool backquoted=path->slot=="init" && owner && owner->kind==Statement::Kind::Assignment;
        if((path->slot=="init" || path->slot=="step") && !backquoted) {
            if(why) *why="a for loop has one "+QString(path->slot=="init"?"initializer":"increment")+
                         "; select the loop to add after it";
            return false;
        }
        ok=editor.insertInto(path->parent,path->slot,*statement,path->index+1,action,why,name,formParameters);
    } else if(where=="init") {
        // 21aa: commands run before the selected assignment's value.
        const auto *parent=editor.program().find(selected);
        if(!parent || parent->kind!=Statement::Kind::Assignment) {
            if(why) *why="select an assignment to run commands before its value";
            return false;
        }
        ok=editor.insertInto(selected,"init",*statement,-1,action,why,name,formParameters);
    } else {
        const auto *parent=editor.program().find(selected);
        if(!parent || !parent->isCompound()) {
            if(why) *why="the selected block is not a compound block; choose 'after the selected block'";
            return false;
        }
        if(where=="else" && parent->kind!=Statement::Kind::If) {
            if(why) *why="only an if block has an else branch";
            return false;
        }
        ok=editor.insertInto(selected,where,*statement,-1,action,why,name,formParameters);
    }
    if(ok && inserted) {
        // The inserted block kept the AuthorId given above unless it clashed.
        *inserted=editor.program().find(statement->authorId)?statement->authorId:AuthorId();
    }
    return ok;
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
        assignTarget->setCurrentIndex(assignTarget->findData(s.attributeTarget()?"attribute":"variable"));
        if(s.attributeTarget()) {
            refreshTargetOwners();
            int at=-1;
            for(int i=0;i<targetOwner->count() && at<0;++i)
                if(targetOwner->itemData(i,Qt::UserRole+1).toString().compare(s.callee,Qt::CaseInsensitive)==0) at=i;
            if(at<0) {
                // An owner no symbol source declares: the validator explains.
                targetOwner->addItem(s.callee+"  (not declared here)",QString());
                targetOwner->setItemData(targetOwner->count()-1,s.callee,Qt::UserRole+1);
                at=targetOwner->count()-1;
            }
            targetOwner->setCurrentIndex(at);
            refreshTargetAttributes();
            // The spelling as written stays (`scale` for pscale, `Target`).
            int a=targetAttribute->findText(s.attribute,Qt::MatchCaseSensitive);
            if(a<0) { targetAttribute->addItem(s.attribute); a=targetAttribute->count()-1; }
            targetAttribute->setCurrentIndex(a);
        } else if(!s.internal.isEmpty()) variableName->setCurrentText(s.internal);
        else if(const auto *v=editor.program().variable(s.variable)) variableName->setCurrentText(v->name);
        assignOperator->setCurrentText(s.assignOperator);
        expression->setText(s.expression);
        indices->setPlainText(QStringList(s.indices.begin(),s.indices.end()).join('\n'));
        break;
    case Statement::Kind::Procedure:
    case Statement::Kind::Function: {
        blockKind->setCurrentIndex(blockKind->findData(s.kind==Statement::Kind::Procedure?
                                (s.prototype?"procedure_prototype":"procedure"):
                                (s.prototype?"function_prototype":"function")));
        const auto &program=editor.program();
        if(const auto *v=program.variable(s.variable)) callableName->setText(v->name);
        if(s.kind==Statement::Kind::Function) dataType->setCurrentIndex(dataType->findData(s.dataType));
        formParameters.clear();
        for(const auto &id: s.parameters)
            if(const auto *p=program.variable(id)) formParameters.append({p->name,p->type});
        showParameters();
        break;
    }
    case Statement::Kind::Local:
        blockKind->setCurrentIndex(blockKind->findData("local"));
        if(const auto *v=editor.program().variable(s.variable)) variableName->setCurrentText(v->name);
        {
            QStringList names;
            for(const auto &id: s.parameters)
                if(const auto *v=editor.program().variable(id)) names<<v->name;
            localNames->setPlainText(names.join('\n'));
        }
        break;
    case Statement::Kind::DefineArray:
        blockKind->setCurrentIndex(blockKind->findData("define_array"));
        if(const auto *v=editor.program().variable(s.variable)) variableName->setCurrentText(v->name);
        dataType->setCurrentIndex(dataType->findData(s.dataType));
        dimensions->setPlainText(QStringList(s.values.begin(),s.values.end()).join('\n'));
        break;
    case Statement::Kind::DefineAttribute:
        blockKind->setCurrentIndex(blockKind->findData("define_attribute"));
        variableName->setCurrentText(s.attribute);
        declarationElement->setCurrentIndex(declarationElement->findData(s.verb));
        dataType->setCurrentIndex(dataType->findData(s.dataType));
        dimensions->setPlainText(QStringList(s.values.begin(),s.values.end()).join('\n'));
        break;
    case Statement::Kind::DefineConstraint:
        blockKind->setCurrentIndex(blockKind->findData("define_constraint"));
        variableName->setCurrentText(s.attribute);
        expression->setText(s.expression);
        break;
    case Statement::Kind::Return:
        blockKind->setCurrentIndex(blockKind->findData("return"));
        expression->setText(s.expression);
        break;
    case Statement::Kind::Call:
        blockKind->setCurrentIndex(blockKind->findData("call"));
        callTarget->setCurrentIndex(callTarget->findData(s.callee.isEmpty()?s.variable:
                                                         (s.verb=="builtin"?"builtin:"+s.callee.toLower():
                                                          s.verb=="command"?"engine-command:"+s.callee:
                                                          "engine:"+s.callee)));
        callArguments->setPlainText(QStringList(s.values.begin(),s.values.end()).join('\n'));
        condition->setText(s.condition);
        break;
    case Statement::Kind::Command:
        blockKind->setCurrentIndex(blockKind->findData(s.spelling=="permanent"?"permanent_command":
                                                       s.bareCommand()?"bare_command":"command"));
        if(const auto *v=editor.program().variable(s.variable)) callableName->setText(v->name);
        break;
    case Statement::Kind::Opaque:
        // Kept as written: no form edits it; the text pane does.
        break;
    case Statement::Kind::Print:
    case Statement::Kind::Printf: {
        if(s.kind==Statement::Kind::Print) {
            blockKind->setCurrentIndex(blockKind->findData("print"));
            expression->setText(s.expression);
        } else {
            blockKind->setCurrentIndex(blockKind->findData(s.verb.isEmpty()?QString("printf"):s.verb));
            format->setText(s.format);
            values->setPlainText(QStringList(s.values.begin(),s.values.end()).join('\n'));
        }
        // 21z: one quoted literal shows as its text.
        outputTo->setCurrentIndex(qMax(0,outputTo->findData(s.redirect)));
        const auto parsed=Expressions::parse(s.target);
        const bool literal=parsed.expr && parsed.expr->kind==Expressions::Kind::String;
        outputTargetKind->setCurrentIndex(outputTargetKind->findData(literal?"text":"expression"));
        outputTarget->setText(literal?Expressions::decodeString(parsed.expr->text):s.target);
        break;
    }
    case Statement::Kind::Abort:
        blockKind->setCurrentIndex(blockKind->findData("abort"));
        break;
    case Statement::Kind::Quit:
        blockKind->setCurrentIndex(blockKind->findData("quit"));
        quitSpelling->setCurrentIndex(qMax(0,quitSpelling->findData(s.verb)));
        break;
    case Statement::Kind::Block:
    case Statement::Kind::If:
    case Statement::Kind::While:
    case Statement::Kind::DoWhile:
        blockKind->setCurrentIndex(blockKind->findData(s.kind==Statement::Kind::Block?"block":
                                   s.kind==Statement::Kind::If?"if":s.kind==Statement::Kind::While?"while":"do_while"));
        condition->setText(s.condition);
        hasElse->setChecked(s.hasElse);
        break;
    case Statement::Kind::For: {
        blockKind->setCurrentIndex(blockKind->findData("for"));
        condition->setText(s.condition);
        QString error;
        forInit->setText(s.init.isEmpty()?QString():editor.program().statementSource(s.init.first(),&error));
        forStep->setText(s.step.isEmpty()?QString():editor.program().statementSource(s.step.first(),&error));
        break;
    }
    case Statement::Kind::Break:
    case Statement::Kind::Continue:
        blockKind->setCurrentIndex(blockKind->findData(s.kind==Statement::Kind::Break?"break":"continue"));
        levels->setValue(s.levels);
        break;
    case Statement::Kind::FixNamed:
        blockKind->setCurrentIndex(blockKind->findData("fix_named"));
        fixMode->setCurrentIndex(qMax(0,fixMode->findData(s.verb=="set"?"set:"+s.spelling:s.verb)));
        memberName->setCurrentText(s.callee);
        break;

    case Statement::Kind::Foreach:
    case Statement::Kind::SetAttribute:
    case Statement::Kind::ElementAssign:
    case Statement::Kind::ElementVerb: {
        blockKind->setCurrentIndex(blockKind->findData(s.kind==Statement::Kind::Foreach?"foreach":
            s.kind==Statement::Kind::SetAttribute?"set_attribute":
            s.kind==Statement::Kind::ElementAssign?"element_assign":"element_verb"));
        const auto &sel=s.selector;
        selectorElement->setCurrentIndex(selectorElement->findData(sel.element));
        selectorSource->setCurrentIndex(selectorSource->findData(
            sel.source==ElementSelector::Source::Index?"index":sel.source==ElementSelector::Source::Relative?"relative":
            sel.source==ElementSelector::Source::Bound?"bound":sel.source==ElementSelector::Source::Path?"path":"all"));
        selectorSteps->setRowCount(0);
        for(const auto &step: sel.steps) addPathStep(step.element,step.index);
        selectorIndex->setText(sel.index);
        selectorParent->setCurrentIndex(selectorParent->findData(sel.parent.isEmpty() && sel.source==ElementSelector::Source::Path?QString("-"):sel.parent));
        selectorBinding->setText(sel.binding);
        selectorWhere->setText(sel.where);
        if(s.kind==Statement::Kind::ElementVerb) {
            elementVerb->setCurrentIndex(elementVerb->findData(s.verb));
            if(s.verb.endsWith("histogram")) expression->setText(s.expression);
        }
        if(s.kind==Statement::Kind::SetAttribute) setMode->setCurrentIndex(setMode->findData(s.verb));
        if(s.kind==Statement::Kind::SetAttribute || s.kind==Statement::Kind::ElementAssign) {
            // 21w: a keyword, quantity/method_instance or an extra attribute.
            const int at=elementAttribute->findData(s.attribute);
            if(at>=0) elementAttribute->setCurrentIndex(at);
            else {
                elementAttribute->setCurrentIndex(elementAttribute->findData("@extra"));
                extraAttribute->setCurrentText(s.attribute);
            }
            attributeIndexes->setPlainText(s.attributeIndices.join('\n'));
            memberName->setCurrentText(s.callee);
            expression->setText(s.expression);
        }

        if(s.kind==Statement::Kind::ElementAssign) assignOperator->setCurrentText(s.assignOperator);
        break;
    }
    // 21aa: one quoted literal shows as its text.
    case Statement::Kind::File:
    case Statement::Kind::Exec: {
        blockKind->setCurrentIndex(blockKind->findData(s.kind==Statement::Kind::File?"file":
                                                        s.verb.isEmpty()?QString("exec"):s.verb));
        if(s.kind==Statement::Kind::File)
            fileVerb->setCurrentIndex(qMax(0,fileVerb->findData(s.spelling.isEmpty()?s.verb:s.verb+"|"+s.spelling)));
        const auto parsed=Expressions::parse(s.expression);
        const bool literal=parsed.expr && parsed.expr->kind==Expressions::Kind::String;
        fileArgumentKind->setCurrentIndex(fileArgumentKind->findData(literal || s.expression.isEmpty()?"text":
                                                                     "expression"));
        fileArgument->setText(literal?Expressions::decodeString(parsed.expr->text):s.expression);
        if(s.kind==Statement::Kind::Exec && s.verb=="task_exec") condition->setText(s.condition);
        break;
    }
    case Statement::Kind::Runtime:   // 21ac1
        blockKind->setCurrentIndex(blockKind->findData("runtime"));
        runtimeVerb->setCurrentIndex(qMax(0,runtimeVerb->findData(s.verb)));
        runtimeState->setCurrentIndex(qMax(0,runtimeState->findData(s.spelling)));
        condition->setText(s.condition);
        break;
    case Statement::Kind::Report:
        blockKind->setCurrentIndex(blockKind->findData("report"));
        reportVerb->setCurrentIndex(qMax(0,reportVerb->findData(s.verb)));
        reportArgument->setText(s.callee.isEmpty()?s.expression:s.callee);
        break;
    case Statement::Kind::GraphicsMenu:
        blockKind->setCurrentIndex(blockKind->findData("graphics_menu"));
        menuChoice->setCurrentIndex(qMax(0,menuChoice->findData(s.verb)));
        if(s.verb=="3" && s.values.size()>=3) {
            menuGrid->setCurrentIndex(qMax(0,menuGrid->findData(s.values[0].trimmed().toLower())));
            menuColors->setCurrentIndex(qMax(0,menuColors->findData(s.values[1].trimmed().toLower())));
            menuLabels->setCurrentIndex(qMax(0,menuLabels->findData(s.values[2].trimmed().toLower())));
        }
        menuFile->setText(s.values.isEmpty() || s.verb=="0"?QString():s.values.last());
        break;
    case Statement::Kind::Subcommand:
        blockKind->setCurrentIndex(blockKind->findData("subcommand"));
        break;
    }
    // 21z/21aa: where the block's output goes.
    if(s.kind!=Statement::Kind::Print && s.kind!=Statement::Kind::Printf) {
        outputTo->setCurrentIndex(qMax(0,outputTo->findData(s.redirect)));
        const auto parsed=Expressions::parse(s.target);
        const bool literal=parsed.expr && parsed.expr->kind==Expressions::Kind::String;
        outputTargetKind->setCurrentIndex(outputTargetKind->findData(literal || s.target.isEmpty()?"text":"expression"));
        outputTarget->setText(literal?Expressions::decodeString(parsed.expr->text):s.target);
    }
    refreshing=false;
    updateFormVisibility();
}

AuthorId ProgramPanel::selectedBlock() const
{
    const int row=blocks->currentRow();
    return row>=0 && row<rowIds.size()?rowIds[row]:AuthorId();
}

QVector<QPair<QString,QString>> ProgramPanel::builderScopes() const
{
    QVector<QPair<QString,QString>> scopes;
    const auto id=selectedBlock();
    const auto &program=editor.program();
    if(const auto *block=program.find(id)) {
        for(const auto *a: program.ancestors(id))
            if(a->kind==Statement::Kind::Foreach) scopes.append({a->selector.binding,a->selector.element});
        if(block->kind==Statement::Kind::Foreach && insertWhere->currentData().toString()=="body")
            scopes.append({block->selector.binding,block->selector.element});
    }
    // The block in the form opens its own element for its where condition
    // and a set block's value (the engine's element_gen scope).
    const auto kind=blockKind->currentData().toString();
    if(kind=="foreach" || kind=="set_attribute" || kind=="element_verb") {
        auto element=Expressions::elementOfGenerator(selectorElement->currentText());
        if(selectorSource->currentData().toString()=="path" && !pathSteps().isEmpty())
            element=pathSteps().last().element;
        if(!element.isEmpty()) scopes.append({selectorBinding->text().trimmed(),element});
    }
    return scopes;
}

void ProgramPanel::selectBlock(const AuthorId &id)
{
    const int row=rowIds.indexOf(id);
    if(row>=0) blocks->setCurrentRow(row);
}

void ProgramPanel::updateDebugStatus()
{
    if(debugStatus && shell) {
        // 21ax: the engine's breakpoints and, at a breakpoint, its Debug prompt.
        QStringList lines;
        for(const auto &item : shell->publishedValues().value("breakpoints").toArray()) {
            const auto b=item.toObject();
            lines << b.value("procedure").toString()+" line "+b.value("line").toString()+
                (b.value("active").toBool()?QString():QString(" (inactive: the procedure was redefined)"));
        }
        const auto prompt=shell->engine?shell->engine->promptFor().trimmed():QString();
        debugStatus->setText((lines.isEmpty()?QString("No breakpoints published."):"Breakpoints: "+lines.join(", "))+
            (prompt.startsWith("Debug")?"\nStopped at "+prompt:QString())+
            (debugNote.isEmpty()?QString():"\n"+debugNote));
    }
}

void ProgramPanel::refresh()
{
    updateDebugStatus();
    refreshing=true;
    const auto &program=editor.program();
    const auto previous=blocks->currentRow();
    const auto parameters=shell && shell->authorDocument?[&] {
        QStringList names;
        for(const auto &p: shell->authorDocument->model().parameters) names<<p.name;
        return names;
    }():QStringList();
    editor.modelParameters=parameters;
    editor.engineSymbols=engineSymbols();
    editor.modelRepresentation=shell && shell->authorDocument?
        shell->authorDocument->model().settings.representation:QString();
    const auto diagnostics=program.validate(parameters,editor.engineSymbols,editor.modelRepresentation);
    // 21w: the names the engine publishes for the quantity, method
    // instance, parameter and extra attribute choices (the text is kept).
    {
        const auto keepMember=memberName->currentText(),keepExtra=extraAttribute->currentText();
        memberName->clear(); extraAttribute->clear();
        for(const auto &symbol: editor.engineSymbols) {
            if(symbol.kind=="quantity" || symbol.kind=="method_instance")
                memberName->addItem(symbol.name+"  ("+symbol.kind+")",symbol.name);
            else if(symbol.kind=="extra_attribute")
                extraAttribute->addItem(symbol.name,symbol.name);
        }
        for(const auto &name: parameters) memberName->addItem(name+"  (parameter)",name);
        memberName->setCurrentText(keepMember); extraAttribute->setCurrentText(keepExtra);
    }
    QHash<AuthorId,QString> worst;

    for(const auto &d: diagnostics)
        if(!d.authorId.isEmpty() && (d.severity==Diagnostic::Error || !worst.contains(d.authorId)))
            worst.insert(d.authorId,severityWord(d.severity));

    blocks->clear();
    rowIds.clear();
    const auto rows=program.rows();
    for(const auto &row: rows) {
        const auto &s=*row.statement;
        const auto mark=worst.contains(s.authorId)?" ["+worst.value(s.authorId)+"]":QString();
        const QString slot=row.slot=="else"?"else: ":row.slot=="init"?"init: ":row.slot=="step"?"step: ":QString();
        auto *item=new QListWidgetItem(QString(row.depth*4,' ')+program.label(s.authorId)+". "+slot+
                                       program.describe(s)+mark);
        item->setData(Qt::UserRole,s.authorId);
        blocks->addItem(item);
        rowIds.append(s.authorId);
    }
    if(previous>=0 && previous<blocks->count()) blocks->setCurrentRow(previous);

    // Enclosing named elements an inner selector may refer to (by AuthorId).
    const auto parentChoice=selectorParent->currentData().toString();
    selectorParent->clear();
    for(const auto &row: rows)
        if(row.statement->kind==Statement::Kind::Foreach && !row.statement->selector.binding.isEmpty())
            selectorParent->addItem(row.statement->selector.binding+" ("+row.statement->selector.element+
                                    " of block "+program.label(row.statement->authorId)+")",
                                    row.statement->authorId);
    // 21v: a path may start at its first step's element by number instead.
    selectorParent->addItem("(none: a path starts at its first step's element[index])",QString("-"));
    selectorParent->setCurrentIndex(qMax(0,selectorParent->findData(parentChoice)));

    const auto currentName=variableName->currentText();
    variableName->clear();
    for(const auto &v: program.variables)
        if(v.role!="procedure" && v.role!="function" && v.role!="command" && variableName->findText(v.name)<0)
            variableName->addItem(v.name);
    // 21f: the engine's internal variables, each with its mutability; a
    // read-only one is listed (it may be read) but assigning it is refused.
    variableName->insertSeparator(variableName->count());
    for(const auto &iv: Expressions::internalVariables()) {
        variableName->addItem(iv.name);
        variableName->setItemData(variableName->count()-1,
            "internal variable, "+QString(iv.mutability).replace('_','-')+": "+iv.summary+
            (iv.canonical.isEmpty()?QString():"; same as "+iv.canonical),Qt::ToolTipRole);
    }
    variableName->setCurrentText(currentName);
    refreshTargetOwners();
    variables->setRowCount(program.variables.size());
    for(int r=0;r<program.variables.size();++r) {
        const auto &v=program.variables[r];
        QStringList assigns,reads;
        const QRegularExpression word("\\b"+QRegularExpression::escape(v.name)+"\\b",
                                      QRegularExpression::CaseInsensitiveOption);
        for(const auto &row: rows) {
            const auto &s=*row.statement;
            const auto label=program.label(s.authorId);
            if((s.kind==Statement::Kind::Assignment || s.kind==Statement::Kind::Local ||
                s.kind==Statement::Kind::DefineArray || s.isDefinition() || s.kind==Statement::Kind::Command) &&
               s.variable==v.authorId) assigns<<label;
            if(s.isDefinition() && s.parameters.contains(v.authorId)) assigns<<label;
            for(const auto &field: ProgramDocument::expressionFields(s))
                if(word.match(field.second).hasMatch()) {
                    // V11: only where the name resolves to this entity.
                    const auto *resolved=program.resolveAt(v.name,s.authorId);
                    if(resolved && resolved->authorId==v.authorId) reads<<label;
                    break;
                }
        }
        variables->setItem(r,0,new QTableWidgetItem(v.name));
        variables->setItem(r,1,new QTableWidgetItem(assigns.join(", ")));
        variables->setItem(r,2,new QTableWidgetItem(reads.join(", ")));
        variables->setItem(r,3,new QTableWidgetItem(program.scopeDescription(v)));
    }

    const QSignalBlocker quietProblems(problems);
    problems->clear();
    for(const auto &d: diagnostics) {
        const auto label=program.find(d.authorId)?program.label(d.authorId):QString();
        auto *item=new QListWidgetItem((label.isEmpty()?QString():QString("Block %1: ").arg(label))+
                                       severityWord(d.severity)+" - "+d.message);
        item->setData(Qt::UserRole,label.isEmpty()?QString():d.authorId);
        problems->addItem(item);
    }
    if(textPending())
        for(const auto &d: textDiagnostics) {
            auto *item=new QListWidgetItem(QString("Text line %1, column %2: %3 - %4").arg(d.line).arg(d.column)
                                           .arg(d.severity==Diagnostic::Error?"error":"warning",d.message));
            problems->addItem(item);
        }
    for(int row=0;row<mapped.size();++row) {
        const auto &m=mapped[row];
        auto *item=new QListWidgetItem(QString("%1 engine error %2, %3 line %4 -> %5: %6")
            .arg(m.origin,m.code,QFileInfo(m.file).fileName()).arg(m.line)
            .arg(!m.location.label.isEmpty()?QString("block %1").arg(m.location.label):QString("no block"),
                 m.text.trimmed().section('\n',0,0)));
        item->setData(Qt::UserRole,m.location.statement);
        item->setData(Qt::UserRole+1,row);
        item->setToolTip(m.location.explanation);
        problems->addItem(item);
    }
    transitions->setText(transitionText());

    refreshCallables();
    const auto emission=editor.emission();
    // The text pane follows the program unless it holds typed text that is
    // not applied: that text is never overwritten.
    if(!textPending()) {
        shownText=paneText(emission.source);
        if(sourceView->toPlainText()!=shownText) {
            const auto scroll=sourceView->verticalScrollBar()?sourceView->verticalScrollBar()->value():0;
            sourceView->setPlainText(shownText);
            if(sourceView->verticalScrollBar()) sourceView->verticalScrollBar()->setValue(scroll);
        }
        textDiagnostics.clear(); typedValid=true;
    }
    sourceMap->clear();
    for(const auto &span: emission.spans) {
        if(!program.find(span.authorId)) continue;
        sourceMap->addItem(QString("line %1 %2 -> block %3").arg(span.line).arg(span.role,program.label(span.authorId)));
    }
    for(const auto &span: emission.fields) {
        sourceMap->addItem(QString("line %1 bytes %2-%3 block %4 %5 = %6").arg(span.line).arg(span.byteBegin)
            .arg(span.byteEnd).arg(program.label(span.authorId)).arg(span.role,
                QString::fromUtf8(emission.source.mid(span.byteBegin,span.byteEnd-span.byteBegin))));
    }

    updateButtons();
    const auto actions=editor.historyActions();
    history->setText(QString("Program history %1/%2: %3").arg(editor.historyCursor()+1).arg(actions.size())
                     .arg(actions.value(editor.historyCursor())));
    refreshing=false;
}

void ProgramPanel::updateButtons()
{
    const auto &program=editor.program();
    // Typed text that is not applied keeps the blocks read-only: they show
    // the last valid program, and a block edit would have to overwrite the
    // typed text.
    const bool pending=textPending();
    formBox->setEnabled(!pending);
    for(auto *w: std::initializer_list<QWidget *>{renameTo,renameVariable,renameElement,callSelected,newProgram})
        w->setEnabled(!pending);
    applyTextButton->setEnabled(pending);
    discardTextButton->setEnabled(pending);
    formatButton->setEnabled(!pending && !editor.canonical());
    const auto diagnostics=program.validate(editor.modelParameters,editor.engineSymbols,editor.modelRepresentation);
    const bool blocked=ProgramDocument::hasErrors(diagnostics);
    const bool haveBlocks=!program.statements.isEmpty();
    check->setEnabled(haveBlocks && !blocked && !validation && !pending);
    run->setEnabled(haveBlocks && !blocked && shell && shell->engine && !pending && !runPending() &&
                    !awaitingCheckpoint);
    stop->setEnabled(runPending() || awaitingCheckpoint);
    restoreCheckpoint->setEnabled(!lastRunCheckpoint.isEmpty() && !runPending() && !awaitingCheckpoint);
    applyModel->setEnabled(shell && shell->authorDocument && !shell->authorValidation && !runPending());
    saveCli->setEnabled(!pending);
    undo->setEnabled(editor.canUndo() && !pending); redo->setEnabled(editor.canRedo() && !pending);
    int opaque=0;
    for(const auto &row: program.rows()) opaque+=row.statement->kind==Statement::Kind::Opaque;
    if(!pending)
        textState->setText(QString("Text: %1%2.").arg(editor.canonical()?"the canonical form of the blocks":
                                                    "kept exactly as written; block edits rewrite only their own text")
                           .arg(opaque?QString("; %1 block(s) kept as written, not visually editable").arg(opaque):
                                QString()));
    else if(!typedValid) {
        const auto d=textDiagnostics.value(0);
        textState->setText(QString("Text not valid (line %1, column %2): %3. The text stays as typed; the blocks show "
                                   "the last valid program, read-only.").arg(d.line).arg(d.column).arg(d.message));
    } else
        textState->setText(QString("Text edited and valid%1: Apply to update the blocks, or Discard. The blocks show "
                                   "the last applied program, read-only.")
                           .arg(typedOpaque?QString(" (%1 block(s) would be kept as written)").arg(typedOpaque):QString()));
    const auto selected=selectedBlock();
    const auto path=selected.isEmpty()?std::nullopt:program.pathOf(selected);
    const auto *siblings=path?program.container(path->parent,path->slot):nullptr;
    const bool header=path && (path->slot=="init" || path->slot=="step");
    if(pending) {
        for(auto *b: {moveUp,moveDown,indentBlock,outdentBlock,deleteBlock,updateBlock,renameElement}) b->setEnabled(false);
        return;
    }
    moveUp->setEnabled(path && !header && path->index>0);
    moveDown->setEnabled(path && !header && siblings && path->index+1<siblings->size());
    indentBlock->setEnabled(path && !header && path->index>0 && (*siblings)[path->index-1].isCompound());
    outdentBlock->setEnabled(path && !header && !path->parent.isEmpty());
    deleteBlock->setEnabled(path.has_value()); updateBlock->setEnabled(path.has_value());
    const auto *chosen=selected.isEmpty()?nullptr:program.find(selected);
    renameElement->setEnabled(chosen && chosen->kind==Statement::Kind::Foreach);
}

bool ProgramPanel::saveProgram(const QString &path,QString *why)
{
    if(!writeBytes(path,editor.program().serialize(),why)) return false;
    editor.markSaved();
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
    if(textPending()) {
        // Saving never loses typed text, valid or not.
        if(!writeBytes(path,typedText(),why)) return false;
        status->setText("Saved the typed text to "+QFileInfo(path).fileName()+" exactly as typed"+
                        QString(typedValid?"; it is not applied to the blocks yet.":"; it is not valid, and the blocks "
                                "still show the last valid program."));
        return true;
    }
    if(ProgramDocument::hasErrors(editor.program().validate(editor.modelParameters,editor.engineSymbols,
                                                          editor.modelRepresentation))) {
        if(why) *why="the program has errors";
        return false;
    }
    if(!writeBytes(path,editor.source(),why)) return false;
    editor.markSaved();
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
    if(ProgramDocument::hasErrors(editor.program().validate(editor.modelParameters,editor.engineSymbols,
                                                          editor.modelRepresentation))) {
        if(why) *why="the program has errors";
        return false;
    }
    const auto model=checkModelSource(why);
    if(model.isEmpty()) return false;
    if(textPending()) { if(why) *why="apply or discard the typed text first"; return false; }
    if(!writeBytes(path,editor.datafile(model,nullptr),why)) return false;
    status->setText("Exported "+QFileInfo(path).fileName()+": the model with this program as its read section.");
    return true;
}

void ProgramPanel::checkProgram()
{
    if(validation) return;
    QString why;
    if(ProgramDocument::hasErrors(editor.program().validate(editor.modelParameters,editor.engineSymbols,
                                                          editor.modelRepresentation))) {
        runStatus->setText("Not checked: the program has errors"); return;
    }
    const auto model=checkModelSource(&why);
    if(model.isEmpty()) { runStatus->setText("Not checked: "+why); return; }
    if(!shell || !shell->engine) { runStatus->setText("Not checked: no engine executable"); return; }
    if(textPending()) { runStatus->setText("Not checked: apply or discard the typed text first"); return; }
    checkDatafile=editor.datafile(model,&checkEmission);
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
        if(inCandidate) {
            // A runtime error inside a compound block also names its inner
            // statement's line in the message.
            QString detailFile; int detail=0;
            if(!ProgramDocument::sourceDetail(d.message,&detailFile,&detail) ||
               QFileInfo(detailFile).fileName().compare(QFileInfo(result.candidatePath).fileName(),Qt::CaseInsensitive)!=0)
                detail=0;
            m.location=editor.program().locate(checkEmission,d.line,detail);
            m.textLine=(detail>0?detail:d.line)-checkEmission.firstLine+1;
            if(m.textLine<1) m.textLine=0;
            if(!m.location.statement.isEmpty())
                m.textLine=lineInBlock(editor.emission(),m.location.statement,m.textLine);
        }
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
        runStatus->setText(QString("Check failed at block %1: %2").arg(mapped.last().location.label)
                           .arg(mapped.last().text.trimmed().section('\n',0,0)));
    } else runStatus->setText("Check failed: "+result.failure);
    refresh();
    if(mapped.size()>errorsBefore && !mapped.last().location.statement.isEmpty())
        navigate(mapped.last());
}

bool ProgramPanel::runProgram(QString *why)
{
    if(!shell || !shell->engine) { if(why) *why="there is no simulation"; return false; }
    if(ProgramDocument::hasErrors(editor.program().validate(editor.modelParameters,editor.engineSymbols,
                                                          editor.modelRepresentation))) {
        if(why) *why="the program has errors";
        return false;
    }
    if(textPending()) { if(why) *why="apply or discard the typed text first"; return false; }
    if(runPending() || awaitingCheckpoint) { if(why) *why="the program is already running"; return false; }
    // V13: the transition is explicit.  A program checked against the Author
    // model runs only on that model as it is now: the simulation must hold
    // the document's last Apply, and the document must not have changed.
    if(checkModel->currentData().toString()=="author") {
        if(!shell->authorDocument || shell->modelOrigin!=Shell::ModelOrigin::Author ||
           !shell->authorDocument->appliedMatchesDocument()) {
            if(why) *why=QString("the simulation does not hold the Author model document as it is now (it holds %1); "
                                 "Apply the Author model first").arg(shell->modelOriginText());
            return false;
        }
    }
    if(!shell->engine->ready || shell->engine->busy() || !shell->engine->inputContext().isEmpty()) {
        if(why) *why="the simulation is busy or waiting for input";
        return false;
    }
    if(checkpointFirst->isChecked()) {
        QString problem;
        if(!shell->beginCheckpoint("Before program run",false,&problem)) {
            if(why) *why="the pre-run checkpoint was refused: "+problem;
            return false;
        }
        awaitingCheckpoint=true;
        pendingRunCheckpoint=shell->pendingCheckpoint.value("manifest_path").toString();
        runStatus->setText("Writing a checkpoint of the live surface; the program runs when it is validated.");
        refresh();
        return true;
    }
    return dispatchRun(why);
}

bool ProgramPanel::breakpointTarget(QString *procedure,int *line,QString *why) const
{
    if(runEmission.source.isEmpty()) {
        if(why) *why="Run the program first: a breakpoint names a line of the file the Run read";
        return false;
    }
    if(editor.emission().source!=runEmission.source) {
        if(why) *why="the program changed after its Run; Run it again so the lines match";
        return false;
    }
    const auto id=selectedBlock();
    const Statement *owner=nullptr;
    for(const auto *a : editor.program().ancestors(id))
        if(a->kind==Statement::Kind::Procedure || a->kind==Statement::Kind::Function ||
           a->kind==Statement::Kind::Command) owner=a;
    const auto *v=owner?editor.program().variable(owner->variable):nullptr;
    if(id.isEmpty() || !v) {
        if(why) *why="select a block inside a procedure, function or command";
        return false;
    }
    int first=0;
    for(const auto &span : runEmission.spans)
        if(span.authorId==id && span.role=="statement" && (!first || span.line<first)) first=span.line;
    if(!first) { if(why) *why="the selected block has no statement line"; return false; }
    if(procedure) *procedure=v->name;
    if(line) *line=first;
    return true;
}

bool ProgramPanel::dispatchRun(QString *why)
{
    if(!runDirectory) runDirectory=std::make_unique<QTemporaryDir>();
    if(!runDirectory->isValid()) { if(why) *why="could not create a private directory"; return false; }
    runEmission=editor.emission();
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
    runs.append({int(shell->historyRecords.size())-1,runEmission.source,QString(),pendingRunCheckpoint,
                 shell->engine->stateGeneration});
    pendingRunCheckpoint.clear();
    runStatus->setText("Running the whole program in the simulation: read \""+runPath+"\".");
    refresh();
    return true;
}

void ProgramPanel::engineDiagnostic(const Engine::Diagnostic &diagnostic)
{
    if(runPath.isEmpty() || diagnostic.severity!="error") return;
    auto samePath=[](const QString &a,const QString &b) {
        return QFileInfo(a).absoluteFilePath().compare(QFileInfo(b).absoluteFilePath(),Qt::CaseInsensitive)==0 ||
               QDir::cleanPath(a).compare(QDir::cleanPath(b),Qt::CaseInsensitive)==0;
    };
    QString detailFile; int detail=0;
    const bool haveDetail=ProgramDocument::sourceDetail(diagnostic.text,&detailFile,&detail) &&
                          samePath(detailFile,runPath);
    const bool named=!diagnostic.sourceFile.isEmpty() && samePath(diagnostic.sourceFile,runPath);
    if(!named) {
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
            return;
        }
        // V13: a typed command that runs code the last Run defined (a
        // procedure, function or command) fails inside the program's text:
        // the engine names the typed input, and the message names the
        // program file and line where the failing node was read.
        if(!haveDetail || runPending()) return;
        MappedDiagnostic m;
        m.origin="call"; m.code=diagnostic.code; m.text=diagnostic.text; m.file=diagnostic.sourceFile;
        m.line=diagnostic.line; m.textLine=detail;
        m.location=editor.program().locate(runEmission,detail,detail);
        if(!m.location.statement.isEmpty()) m.textLine=lineInBlock(runEmission,m.location.statement,detail);
        const bool changed=editor.emission().source!=runEmission.source;
        m.location.explanation=QString("a typed command ran code the last Run defined; the error is at line %1 of that "
                                       "program%2").arg(detail)
                               .arg(changed?"; the program has changed since that Run":"");
        mapped.append(m);
        runStatus->setText(QString("A typed command failed in program code: block %1 (line %2): %3")
                           .arg(m.location.label).arg(detail).arg(m.text.trimmed().section('\n',0,0)));
        refresh();
        if(!m.location.statement.isEmpty()) navigate(m);
        return;
    }
    runExecution=diagnostic.execution;
    MappedDiagnostic m;
    m.origin="run"; m.code=diagnostic.code; m.text=diagnostic.text; m.file=diagnostic.sourceFile;
    m.line=diagnostic.line;
    if(!haveDetail) detail=0;
    m.textLine=detail>0?detail:m.line;
    m.location=editor.program().locate(runEmission,diagnostic.line,detail);
    if(!m.location.statement.isEmpty()) m.textLine=lineInBlock(runEmission,m.location.statement,m.textLine);
    mapped.append(m);
    // V13: 2073 is the engine's interrupt error; during a Run it is the Stop.
    if(diagnostic.code=="2073")
        runStatus->setText(QString("Stopped: the engine ended the program in block %1 (line %2); the rest of the "
                                   "program did not run.").arg(m.location.label).arg(m.textLine));
    else
        runStatus->setText(QString("The simulation stopped the program at block %1 (line %2): %3")
                           .arg(m.location.label).arg(m.textLine).arg(m.text.trimmed().section('\n',0,0)));
    refresh();
    if(!m.location.statement.isEmpty()) navigate(m);
}

void ProgramPanel::navigate(const MappedDiagnostic &diagnostic)
{
    if(!diagnostic.location.statement.isEmpty()) selectBlock(diagnostic.location.statement);
    // The text pane shows the program's lines; typed text that is not applied
    // is left where the user has it.
    if(diagnostic.textLine<1 || textPending()) return;
    const auto block=sourceView->document()->findBlockByNumber(diagnostic.textLine-1);
    if(!block.isValid()) return;
    QTextCursor cursor(block);
    cursor.movePosition(QTextCursor::EndOfBlock,QTextCursor::KeepAnchor);
    sourceView->setTextCursor(cursor);
    sourceView->centerCursor();
}

// ---- V13 author/run integration ----------------------------------------------------

bool ProgramPanel::keepUnsavedProgram(const QString &replacing)
{
    if(!editor.modified() && !textPending()) return false;
    return !(shell && shell->askDiscard("The program has changes that are not saved; opening "+replacing+
                                        " would replace them."));
}

QString ProgramPanel::transitionText() const
{
    QStringList lines;
    if(!shell) return QString();
    lines<<"Simulation: "+shell->modelOriginText()+".";
    if(shell->authorDocument) {
        const auto *author=shell->authorDocument;
        QString state=author->isDirty()?"modified, not saved":
                      author->savedModelPath().isEmpty()?"not saved to a file":
                      "saved as "+QFileInfo(author->savedModelPath()).fileName();
        if(shell->modelOrigin==Shell::ModelOrigin::Author)
            state+=author->appliedMatchesDocument()?"; the simulation holds it as it is now":
                   "; changed since its Apply - Apply again to run on it";
        else state+="; not applied";
        lines<<"Author model: "+state+".";
    }
    lines<<QString("Program: %1%2.").arg(editor.modified()?"changes not saved":"saved or unchanged since opened")
           .arg(textPending()?", typed text not applied":"");
    if(awaitingCheckpoint) lines<<"Run: waiting for the pre-run checkpoint.";
    else if(runPending()) lines<<"Run: running in the simulation.";
    else if(!runs.isEmpty())
        lines<<QString("Last Run: %1%2.").arg(runs.last().outcome.isEmpty()?QString("not sent"):runs.last().outcome)
               .arg(runs.last().checkpoint.isEmpty()?QString():"; a checkpoint was taken before it");
    return lines.join(' ');
}

bool ProgramPanel::stopProgram(QString *why)
{
    if(!shell || !shell->engine) { if(why) *why="there is no simulation"; return false; }
    if(awaitingCheckpoint) {
        // The program has not been sent yet: it simply is not sent.
        awaitingCheckpoint=false; pendingRunCheckpoint.clear();
        runStatus->setText("Run cancelled before it started; the checkpoint being written is kept.");
        refresh();
        return true;
    }
    if(!runPending()) { if(why) *why="no program Run is executing"; return false; }
    shell->requestStop();
    runStatus->setText("Stop requested: the engine ends the program at its next iteration boundary.");
    refresh();
    return true;
}

void ProgramPanel::commandFinished(const QString &outcome,const QString &boundary)
{
    if(!runPending() || !shell) return;
    auto &run=runs.last();
    // History has just recorded the outcome of the command that finished.
    if(run.record<0 || run.record>=shell->historyRecords.size() ||
       shell->historyRecords[run.record].outcome=="sent") return;
    run.outcome=outcome;
    if(!run.checkpoint.isEmpty() && Shell::readCheckpoint(run.checkpoint).valid) lastRunCheckpoint=run.checkpoint;
    // 21aa: a load block ran, so the simulation now holds another model.
    if(shell->engine && shell->engine->stateGeneration!=run.generation) noteRunLoad(run);
    int errors=0;
    for(const auto &m: mapped) errors+=m.origin=="run";
    if(outcome=="ok" && !errors)
        runStatus->setText("Run finished at "+boundary+": the simulation ran the whole program.");
    else if(outcome=="cancelled" && errors==0)
        runStatus->setText("Run stopped at "+boundary+".");
    // An error or a mapped Stop already says where it happened.
    refresh();
}

void ProgramPanel::noteRunLoad(const ProgramRun &run)
{
    // 21aa: a Run's load block replaced the model, so the model origin
    // follows as an Apply's does: the file, the History record of the Run
    // that loaded it and its bytes.  The name is resolved as the engine's
    // path_open() does (src/utility.c): as given from the engine's
    // directory, then in each EVOLVERPATH directory, then the same with
    // ".fe" appended.  `load datafilename` reloads the file already held.
    // A name the shell cannot know (a string expression, a load inside an
    // exec text, a relative name after the program changed directory) makes
    // the origin a program load whose file is not resolved.
    const auto imported=importProgramText(run.bytes);
    QStringList described,resolved;
    bool unknown=false,moved=false;
    std::function<void(const QVector<Statement> &)> scan=[&](const QVector<Statement> &list) {
        for(const auto &s: list) {
            if(s.kind==Statement::Kind::File && s.verb=="chdir") moved=true;
            if(s.kind==Statement::Kind::Exec || s.kind==Statement::Kind::Opaque) unknown|=
                (s.expression+s.text).contains("load",Qt::CaseInsensitive);
            scan(s.init); scan(s.body); scan(s.elseBody);
        }
    };
    if(imported.valid) scan(imported.program.statements);
    const auto directory=shell->engine && !shell->engine->workingDirectory().isEmpty()?
                         shell->engine->workingDirectory():QDir::currentPath();
    auto resolve=[&](const QString &name)->QString {
        QStringList places{directory};
        const auto search=shell->engine && !shell->engine->searchPath().isEmpty()?
                          shell->engine->searchPath():qEnvironmentVariable("EVOLVERPATH");
        for(const auto &dir: search.split(';',Qt::SkipEmptyParts)) places<<dir;
        for(const auto &suffix: {QString(),QString(".fe")})
            for(int i=0;i<places.size();++i) {
                const QFileInfo info(QDir::isAbsolutePath(name)?name+suffix:QDir(places[i]).filePath(name+suffix));
                if(info.isFile()) return info.absoluteFilePath();
                if(QDir::isAbsolutePath(name)) break;
            }
        return QString();
    };
    if(imported.valid) for(const auto *s: imported.program.modelLoads()) {
        if(s->verb!="load") continue;
        described<<imported.program.statementSource(*s);
        const auto text=s->expression.trimmed();
        if(text.compare("datafilename",Qt::CaseInsensitive)==0 && !shell->loadedModelPath.isEmpty()) {
            resolved<<shell->loadedModelPath; continue;
        }
        const auto parsed=Expressions::parse(text);
        if(!parsed.expr || parsed.expr->kind!=Expressions::Kind::String) { unknown=true; continue; }
        const auto name=Expressions::decodeString(parsed.expr->text);
        const auto path=moved && !QDir::isAbsolutePath(name)?QString():resolve(name);
        if(path.isEmpty()) unknown=true; else resolved<<QFileInfo(path).absoluteFilePath();
    }
    resolved.removeDuplicates();
    if(!unknown && resolved.size()==1) {
        shell->noteModelLoaded(resolved.first(),run.record);
        runStatus->setText("The program loaded "+QDir::toNativeSeparators(resolved.first())+
                           ": the simulation now holds "+shell->modelOriginText()+".");
    } else {
        shell->modelOrigin=Shell::ModelOrigin::Program;
        shell->loadedModelPath.clear();
        shell->modelLoadBytes.clear();
        shell->modelLoadRecord=run.record;
        shell->modelLoadDescription=described.isEmpty()?QString("a load in command text"):described.join("; ");
        runStatus->setText("The program loaded another model: the simulation now holds "+shell->modelOriginText()+".");
    }
    shell->renderAuthorBinding();
}

void ProgramPanel::pump()
{
    // The transitions follow the engine: a load or a restore changes them.
    if(transitions && shell) {
        const auto text=transitionText();
        if(transitions->text()!=text) transitions->setText(text);
    }
    updateDebugStatus();
    if(!awaitingCheckpoint || checkpointRunQueued || !shell || shell->checkpointPending) return;
    const auto manifest=pendingRunCheckpoint;
    if(!Shell::readCheckpoint(manifest).valid) {
        awaitingCheckpoint=false;
        pendingRunCheckpoint.clear();
        runStatus->setText("Not run: the pre-run checkpoint was not written ("+shell->checkpointNote+").");
        refresh();
        return;
    }
    // Sent from the event loop, not from inside the workflow update that
    // noticed the checkpoint.
    // D-162: keep the waiting state across the queued dispatch, and let Stop
    // cancel it. Otherwise this boundary briefly appears idle and a queued
    // run can survive a cancellation made in that gap.
    checkpointRunQueued=true;
    QTimer::singleShot(0,this,[this,manifest] {
        checkpointRunQueued=false;
        if(!awaitingCheckpoint||pendingRunCheckpoint!=manifest)return;
        awaitingCheckpoint=false;
        QString why;
        if(!dispatchRun(&why)) { pendingRunCheckpoint.clear(); runStatus->setText("Not run: "+why); refresh(); }
    });
}

bool ProgramPanel::restorePreRun(QString *why)
{
    if(!shell) return false;
    if(lastRunCheckpoint.isEmpty()) { if(why) *why="no checkpoint was taken before a Run"; return false; }
    if(runPending()) { if(why) *why="the program is still running"; return false; }
    QString problem;
    if(!shell->beginRestore(lastRunCheckpoint,&problem)) { if(why) *why=problem; return false; }
    runStatus->setText("Restoring the checkpoint taken before the last Run. It reloads the surface; it does not "
                       "reverse anything the program wrote outside it. The simulation then holds a snapshot.");
    refresh();
    return true;
}

QString ProgramPanel::historySkipReason(const QString &command,const QString &origin,const QString &outcome)
{
    if(command.trimmed().isEmpty()) return "empty";
    if(outcome=="error") return "the engine reported an error";
    if(outcome=="cancelled") return "it was stopped before it finished";
    if(outcome=="sent") return "it has not finished";
    if(origin.startsWith("Open")) return "a model load, not a program command";
    if(origin=="Program: Run") return "a Run of a program; its blocks are in a program already";
    if(origin=="Checkpoint" || origin=="Autosave") return "a checkpoint dump for the GUI's store";
    if(origin.startsWith("Reply")) return "an answer to a prompt, meaningless without the command that asked";
    if(origin=="Camera") return "a viewport camera commit, not model work";
    if(origin.startsWith("Export")) return "a graphics export driven through the engine's prompts";
    return QString();
}

QList<int> ProgramPanel::historySinceModel() const
{
    QList<int> records;
    if(!shell) return records;
    for(int i=qMax(0,shell->modelLoadRecord+1);i<shell->historyRecords.size();++i) records<<i;
    return records;
}

bool ProgramPanel::importHistory(const QList<int> &records,QString *why,QStringList *skipped)
{
    if(!shell) return false;
    if(textPending()) { if(why) *why="apply or discard the typed text first"; return false; }
    QStringList commands,skips;
    for(int index: records) {
        if(index<0 || index>=shell->historyRecords.size()) continue;
        const auto &record=shell->historyRecords[index];
        const auto reason=record.disposable?QString("private seed engine; not an applied-model command"):
            historySkipReason(record.command,record.origin,record.outcome);
        if(!reason.isEmpty()) { skips<<record.command.trimmed()+" ("+reason+")"; continue; }
        commands<<record.command;
    }
    if(skipped) *skipped=skips;
    if(commands.isEmpty()) {
        if(why) *why="no command to import"+(skips.isEmpty()?QString():": skipped "+skips.join("; "));
        return false;
    }
    QList<SourceDiagnostic> diagnostics;
    const int before=int(editor.program().rows().size());
    if(!editor.appendText(commands.join('\n').toUtf8(),QString("Import %1 history command(s)").arg(commands.size()),
                          why,&diagnostics)) {
        const auto d=diagnostics.value(0);
        if(why) *why=QString("the history commands do not read as program text (line %1: %2); the program is "
                             "unchanged").arg(d.line).arg(d.message);
        return false;
    }
    mapped.clear();
    status->setText(QString("Imported %1 history command(s) as %2 new block(s), one Program history entry%3.")
                    .arg(commands.size()).arg(int(editor.program().rows().size())-before)
                    .arg(skips.isEmpty()?QString():QString("; skipped %1: %2").arg(skips.size()).arg(skips.join("; "))));
    refresh();
    return true;
}

bool ProgramPanel::saveForCli(const QString &directory,const QString &base,bool overwrite,QString *why,
                              QStringList *written)
{
    if(!shell) return false;
    if(base.trimmed().isEmpty()) { if(why) *why="no file name"; return false; }
    if(textPending()) { if(why) *why="apply or discard the typed text first"; return false; }
    if(runPending() || awaitingCheckpoint) { if(why) *why="a program Run is still executing"; return false; }
    // Never reconstruct a generator from an evolved surface: a snapshot has
    // no source history, and the commands after it did not start from a
    // datafile the CLI could load.
    if(shell->modelOrigin==Shell::ModelOrigin::Snapshot || shell->modelOrigin==Shell::ModelOrigin::Program) {
        if(why) *why="the simulation holds "+shell->modelOriginText()+". Its generator history is not reconstructed; "
                     "load or Apply a model, then run the program and save again";
        return false;
    }
    if(shell->modelLoadBytes.isEmpty()) { if(why) *why="no model has been loaded"; return false; }
    if(ProgramDocument::hasErrors(editor.program().validate(editor.modelParameters,editor.engineSymbols,
                                                          editor.modelRepresentation))) {
        if(why) *why="the program has errors";
        return false;
    }
    const QDir dir(directory);
    const auto model=dir.filePath(base+".fe"),program=dir.filePath(base+".cmd"),
               session=dir.filePath(base+"-session.cmd");
    // Every Run's bytes: the current program's text is <base>.cmd; an earlier
    // Run that read other text gets its own file.
    const auto programBytes=editor.source();
    QMap<QString,QByteArray> files;   // path -> bytes
    files.insert(model,shell->modelLoadBytes);
    files.insert(program,programBytes);
    QMap<int,QString> runFile;        // history record -> file name it read
    int extra=0;
    for(const auto &run: runs) {
        if(run.record<=shell->modelLoadRecord || run.record>=shell->historyRecords.size()) continue;
        if(run.bytes==programBytes) { runFile.insert(run.record,QFileInfo(program).fileName()); continue; }
        QString name;
        for(auto it=files.cbegin();it!=files.cend();++it)
            if(it.value()==run.bytes && it.key()!=model) name=QFileInfo(it.key()).fileName();
        if(name.isEmpty()) {
            name=QString("%1-run-%2.cmd").arg(base).arg(++extra);
            files.insert(dir.filePath(name),run.bytes);
        }
        runFile.insert(run.record,name);
    }
    QStringList lines;
    lines<<"// Surface Evolver GUI session for the plain CLI (V13)."
         <<"// Written "+QDateTime::currentDateTimeUtc().toString(Qt::ISODate)+" UTC."
         <<"// Run it from this directory with:"
         <<"//     evolver -f "+QFileInfo(session).fileName()+" "+QFileInfo(model).fileName()
         <<"// "+QFileInfo(model).fileName()+" is "+shell->modelOriginText()+", byte for byte."
         <<"// Every line below is a command the session sent after loading it, in order;"
         <<"// each program Run reads the program file it ran.";
    if(shell->engine && !shell->engine->options.isEmpty())
        lines<<"// Engine options in the GUI: "+shell->engine->options.join(' ');
    QStringList body;
    int commented=0;
    for(int i=qMax(0,shell->modelLoadRecord+1);i<shell->historyRecords.size();++i) {
        const auto &record=shell->historyRecords[i];
        if(record.command.trimmed().isEmpty()) continue;
        if(record.disposable) {
            body<<"// [private seed engine; not replayed] "+record.command; ++commented; continue;
        }
        if(record.origin=="Checkpoint" || record.origin=="Autosave") {
            body<<"// [checkpoint dump, not replayed] "+record.command; ++commented; continue;
        }
        if(record.outcome=="error" || record.outcome=="cancelled") {
            body<<"// [not replayed: the engine reported "+QString(record.outcome=="error"?"an error":"a Stop")+
                  "] "+(runFile.contains(i)?"read \""+runFile.value(i)+"\"":record.command);
            ++commented; continue;
        }
        if(runFile.contains(i)) { body<<"read \""+runFile.value(i)+"\""; continue; }
        body<<record.command;
    }
    lines<<QString("// Commands: %1; commented out: %2.").arg(body.size()-commented).arg(commented)<<""<<body;
    files.insert(session,(lines.join('\n')+'\n').toUtf8());
    if(!overwrite) {
        QStringList existing;
        for(auto it=files.cbegin();it!=files.cend();++it)
            if(QFileInfo::exists(it.key())) existing<<QFileInfo(it.key()).fileName();
        if(!existing.isEmpty()) { if(why) *why=existing.join(", ")+" already exists"; return false; }
    }
    for(auto it=files.cbegin();it!=files.cend();++it) {
        // A save never writes over a file of another kind (phase 19).
        const auto kind=Shell::fileKind(it.key());
        const bool isModel=it.key()==model;
        if(kind!=Shell::FileKind::Unknown &&
           (isModel?kind!=Shell::FileKind::Datafile&&kind!=Shell::FileKind::DatafileWithDesign:
                    kind!=Shell::FileKind::CommandFile && kind!=Shell::FileKind::HistoryScript)) {
            if(why) *why=QFileInfo(it.key()).fileName()+" is "+Shell::fileKindName(kind)+"; nothing was written";
            return false;
        }
    }
    for(auto it=files.cbegin();it!=files.cend();++it) {
        if(!writeBytes(it.key(),it.value(),why)) return false;
        if(written) *written<<it.key();
    }
    editor.markSaved();
    lastSessionScript=session;
    status->setText(QString("Saved for the CLI in %1: %2, %3 and %4%5. Run: evolver -f %4 %2")
                    .arg(QDir::toNativeSeparators(directory),QFileInfo(model).fileName(),QFileInfo(program).fileName(),
                         QFileInfo(session).fileName())
                    .arg(extra?QString(" (and %1 earlier Run file(s))").arg(extra):QString()));
    refresh();
    return true;
}

// ---- V12 program text --------------------------------------------------------------

QByteArray ProgramPanel::typedText() const
{
    auto bytes=sourceView->toPlainText().toUtf8();
    // The pane shows lines; the program's own newline style is kept.
    if(editor.source().contains("\r\n")) bytes.replace("\n","\r\n");
    return bytes;
}

bool ProgramPanel::textPending() const
{
    return sourceView && sourceView->toPlainText()!=shownText;
}

void ProgramPanel::parseTypedText()
{
    if(!textPending()) {
        textDiagnostics.clear(); typedValid=true; typedOpaque=0;
        return;
    }
    ProgramImportOptions options;
    options.hint=&editor.program();
    const auto result=importProgramText(typedText(),options);
    textDiagnostics=result.diagnostics;
    typedValid=result.valid;
    typedOpaque=int(result.opaque.size());
}

bool ProgramPanel::applyText(QString *why)
{
    if(!textPending()) { if(why) *why="the text is unchanged"; return false; }
    const auto bytes=typedText();
    QList<SourceDiagnostic> diagnostics;
    if(!editor.importText(bytes,"Edit program text",why,&diagnostics)) {
        textDiagnostics=diagnostics; typedValid=false;
        const auto d=diagnostics.value(0);
        if(why) *why=QString("the text is not valid at line %1: %2. It stays as typed; the blocks keep the last valid "
                             "program").arg(d.line).arg(d.message);
        refresh();
        return false;
    }
    textDiagnostics=diagnostics; typedValid=true;
    shownText=sourceView->toPlainText();
    mapped.clear();
    int opaque=0;
    for(const auto &row: editor.program().rows()) opaque+=row.statement->kind==Statement::Kind::Opaque;
    QString identity;
    for(const auto &d: diagnostics) if(d.code=="identity_changed") identity=" "+d.message;
    status->setText(QString("Applied the text as one Program history entry: %1 block(s)%2.%3")
                    .arg(editor.program().rows().size())
                    .arg(opaque?QString(", %1 kept as written").arg(opaque):QString())
                    .arg(identity));
    refresh();
    return true;
}

void ProgramPanel::discardText()
{
    const auto source=paneText(editor.source());
    refreshing=true; sourceView->setPlainText(source); refreshing=false;
    shownText=source;
    textDiagnostics.clear(); typedValid=true; typedOpaque=0;
    status->setText("Discarded the typed text; the pane shows the program's text again.");
    refresh();
}

bool ProgramPanel::formatText(QString *why)
{
    if(textPending()) { if(why) *why="apply or discard the typed text first"; return false; }
    if(!editor.formatText(why)) return false;
    status->setText("Formatted: the text is now the canonical form (one Program history entry).");
    refresh();
    return true;
}

bool ProgramPanel::openCommandFile(const QString &path,QString *why)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)) { if(why) *why="Could not read "+path; return false; }
    QList<SourceDiagnostic> diagnostics;
    if(!editor.openText(file.readAll(),why,&diagnostics)) {
        const auto d=diagnostics.value(0);
        if(why) *why=QString("%1 is not valid at line %2: %3; nothing was changed").arg(QFileInfo(path).fileName())
                        .arg(d.line).arg(d.message);
        return false;
    }
    mapped.clear();
    shownText=paneText(editor.source());
    refreshing=true; sourceView->setPlainText(shownText); refreshing=false;
    status->setText("Opened "+QFileInfo(path).fileName()+" as a program: its text is kept exactly; history starts here.");
    refresh();
    return true;
}

bool ProgramPanel::importReadSection(QString *why)
{
    if(!shell || shell->loadedModelPath.isEmpty()) { if(why) *why="no datafile is loaded"; return false; }
    // V13: a snapshot's text is an evolved surface, not the program that
    // produced it; nothing is reconstructed from it.
    if(shell->modelOrigin==Shell::ModelOrigin::Snapshot) {
        if(why) *why="the simulation holds "+shell->modelOriginText();
        return false;
    }
    QFile file(shell->loadedModelPath);
    if(!file.open(QIODevice::ReadOnly)) { if(why) *why="could not read "+shell->loadedModelPath; return false; }
    const auto datafile=file.readAll();
    int firstLine=1;
    const auto start=readSectionStart(datafile,&firstLine);
    if(start<0) { if(why) *why=QFileInfo(shell->loadedModelPath).fileName()+" has no read section"; return false; }
    QList<SourceDiagnostic> diagnostics;
    if(!editor.openText(datafile.mid(start),why,&diagnostics)) {
        const auto d=diagnostics.value(0);
        if(why) *why=QString("the read section is not valid at line %1: %2").arg(firstLine+d.line-1).arg(d.message);
        return false;
    }
    mapped.clear();
    shownText=paneText(editor.source());
    refreshing=true; sourceView->setPlainText(shownText); refreshing=false;
    status->setText(QString("Imported the read section of %1 (from line %2) as a new program; its text is kept exactly.")
                    .arg(QFileInfo(shell->loadedModelPath).fileName()).arg(firstLine));
    refresh();
    return true;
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
