// V06 acceptance gate: visual expressions.
//
// Expressions are built through the real Expression builder widgets and the
// same Builder API, emitted as ordinary Evolver source, and evaluated by a
// separate real isolated engine next to independently handwritten text. The
// GUI never evaluates a value itself: every number compared here was printed
// by Evolver.
#include "authoring/editordocument.h"
#include "authoring/expression.h"
#include "actions.h"
#include "engine.h"
#include "expressions.h"
#include "shell.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QItemSelectionModel>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTreeWidget>
#include <QtTest/QTest>

using namespace Authoring;
using namespace Authoring::Expressions;

namespace {

struct Case {
    QString tag;
    Expr tree;
    QString handwritten;
    QString how;          // widgets, builder or constructors
    QString expected;     // optional engine value the tree must produce
};

QStringList lexerTable(const QString &lex,const QString &table)
{
    QStringList names;
    const QRegularExpression block(table+"\\[\\]\\s*=\\s*\\{(.*?)\\n\\s*\\};",
                                   QRegularExpression::DotMatchesEverythingOption);
    const auto match=block.match(lex);
    if(!match.hasMatch()) return names;
    QRegularExpression entry("\\{\"([^\"]+)\"");
    auto it=entry.globalMatch(match.captured(1));
    while(it.hasNext()) names<<it.next().captured(1);
    return names;
}

int precedenceLine(const QString &grammar,const QString &token)
{
    const auto lines=grammar.split('\n');
    for(int i=0;i<lines.size();++i) {
        const auto line=lines[i].trimmed();
        if(!(line.startsWith("%left") || line.startsWith("%right") || line.startsWith("%nonassoc"))) continue;
        const auto words=line.split(QRegularExpression("\\s+"),Qt::SkipEmptyParts);
        if(words.contains(token)) return i;
    }
    return -1;
}

QString associativity(const QString &grammar,const QString &token)
{
    const int line=precedenceLine(grammar,token);
    return line<0?QString():grammar.split('\n')[line].trimmed().section(QRegularExpression("\\s+"),0,0);
}

QTreeWidgetItem *itemAt(QTreeWidget *tree,const Path &path)
{
    auto item=tree->topLevelItem(0);
    for(int index: path) { if(!item || index>=item->childCount()) return nullptr; item=item->child(index); }
    return item;
}

} // namespace

int verifyExpressions(Shell &shell,Engine &active,const QString &engineExecutable,
                      const QString &directory)
{
    QDir().mkpath(directory);
    QFile checks(QDir(directory).filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok;
    };
    auto wait=[&](auto condition,int timeout=60000) {
        QElapsedTimer elapsed; elapsed.start();
        while(!condition() && elapsed.elapsed()<timeout) QTest::qWait(20);
        return condition();
    };
    const QDir root(active.workingDirectory().isEmpty()?QDir::currentPath():active.workingDirectory());

    // Active simulation identity: nothing in this gate may touch it.
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");
    const auto activePid=active.childProcessId();
    const auto activeGeneration=active.stateGeneration,activeRevision=active.stateRevision;
    const auto activeStdout=active.stdoutBytes.size();

    // ---- 1. catalog against the engine's own tables ------------------------
    QFile lexFile(root.filePath("src/datafile.lex")),yacFile(root.filePath("src/command.yac"));
    check(lexFile.open(QIODevice::ReadOnly) && yacFile.open(QIODevice::ReadOnly),
          "engine lexer and grammar sources are readable for mechanical comparison");
    const auto lex=QString::fromLatin1(lexFile.readAll()),grammar=QString::fromLatin1(yacFile.readAll());
    QStringList unaryNames,binaryNames;
    for(const auto &f: unaryFunctions()) { unaryNames<<f.name; }
    for(const auto &f: binaryFunctions()) { binaryNames<<f.name; }
    auto sorted=[](QStringList list) { list.sort(); return list; };
    const auto lexUnary=lexerTable(lex,"mathfunc_keywords"),lexBinary=lexerTable(lex,"mathfunc2_keywords");
    check(lexUnary.size()==22 && sorted(lexUnary)==sorted(unaryNames),
          "function picker has exactly the 22 unary lexer math functions with arity 1");
    check(lexBinary.size()==7 && sorted(lexBinary)==sorted(binaryNames),
          "function picker has exactly the 7 binary lexer math functions with arity 2");
    bool arities=true;
    for(const auto &f: unaryFunctions()) arities&=f.arity==1;
    for(const auto &f: binaryFunctions()) arities&=f.arity==2;
    check(arities,"catalog arity matches the MATHFUNC_/MATHFUNC2_ grammar productions");
    const auto lexInternal=lexerTable(lex,"internal_variables");
    bool internalKnown=true;
    for(const auto &v: internalVariables()) internalKnown&=lexInternal.contains(v.name);
    // 21f closed the table: every lexer name, nothing else.
    check(internalKnown && internalVariables().size()==lexInternal.size(),
          "the internal-variable catalog is exactly the lexer table (21f closed the V06 subset)");
    const auto commandWords=lexerTable(lex,"command_keywords");
    bool aggregatesKnown=true;
    for(const auto &name: aggregateFunctions()) aggregatesKnown&=commandWords.contains(name);
    const auto constantWords=lexerTable(lex,"const_expr_keywords");
    check(aggregatesKnown && constantWords.contains("pi") && constantWords.contains("e") &&
          constantWords.contains("g"),"aggregate words and pi/e/G constants are real lexer keywords");
    const int power=precedenceLine(grammar,"'^'"),negate=precedenceLine(grammar,"UMINUS_"),
              times=precedenceLine(grammar,"'*'"),plus=precedenceLine(grammar,"'+'"),
              compare=precedenceLine(grammar,"EQ_"),notOp=precedenceLine(grammar,"NOT_"),
              andOp=precedenceLine(grammar,"AND_"),orOp=precedenceLine(grammar,"OR_"),
              cond=precedenceLine(grammar,"'?'"),equation=precedenceLine(grammar,"'='");
    check(equation<cond && cond<orOp && orOp<andOp && andOp<notOp && notOp<compare &&
          compare<plus && plus<times && times<negate && negate<power && equation>=0,
          "emitter precedence ladder matches the src/command.yac declaration order");
    check(associativity(grammar,"'^'")=="%left" && associativity(grammar,"EQ_")=="%right" &&
          associativity(grammar,"'?'")=="%right" && associativity(grammar,"'+'")=="%left" &&
          associativity(grammar,"'*'")=="%left",
          "emitter associativity matches src/command.yac (^ left, comparisons and ?: right)");
    const QStringList multiplyOps={"'/'","'%'","IMOD_","IDIV_"};
    bool sameLine=true;
    for(const auto &token: multiplyOps) sameLine&=precedenceLine(grammar,token)==times;
    check(sameLine && precedenceLine(grammar,"'-'")==plus && precedenceLine(grammar,"LE_")==compare,
          "operator families share their grammar precedence rows");

    // ---- 2. build the author model and parameterized values with widgets ---
    shell.setAuthorMode(true);
    auto *panel=shell.expressionPanel;
    check(panel && shell.expressionDock && shell.expressionDock->isVisible(),
          "Expression builder dock is part of the Author workspace");
    shell.expressionDock->raise();
    QTest::qWait(150);
    auto &document=*shell.authorDocument;
    document.useTemplate("Cube wireframe");
    QVector<AuthorId> edgeIds; for(const auto &edge: document.model().edges) edgeIds<<edge.authorId;
    const int faceEdges[][4]={{0,1,2,3},{4,5,6,7},{0,9,4,8},{1,10,5,9},{2,11,6,10},{3,8,7,11}};
    QVector<AuthorId> facetIds;
    for(const auto &face: faceEdges) {
        QVector<AuthorId> loop; for(int e: face) loop<<edgeIds[e];
        facetIds<<document.makeFacet(loop);
    }
    document.reverseFacet(facetIds[0]);
    const auto bodyId=document.makeBody(facetIds,"1");
    shell.renderAuthor();
    check(!bodyId.isEmpty() && document.report().valid,"author cube with one body is available for expressions");
    const int historyBefore=document.historySize();

    auto click=[&](QPushButton *button) { QTest::mouseClick(button,Qt::LeftButton); QTest::qWait(10); };
    auto selectPath=[&](const Path &path) {
        auto item=itemAt(panel->tree,path);
        if(item) { panel->tree->setCurrentItem(item); QTest::qWait(10); }
        return item!=nullptr && panel->builder.selection()==path;
    };
    auto literal=[&](const QString &text) {
        panel->literal->setText(text); click(panel->setLiteral);
    };
    auto combine=[&](const QString &op) {
        panel->operatorChoice->setCurrentIndex(panel->operatorChoice->findData(op)); click(panel->combine);
    };
    auto pickKey=[&](const QString &key) {
        panel->filter->setText(key.section(':',1));
        for(int i=0;i<panel->picker->count();++i)
            if(panel->picker->item(i)->data(Qt::UserRole+2).toString()==key) {
                panel->picker->setCurrentRow(i); click(panel->insert); return true;
            }
        return false;
    };
    auto fresh=[&] { panel->builder.reset(hole(),"New expression"); panel->refresh(); };

    // W1: parameter side = (3 + 2) / 4, built and committed through widgets.
    fresh();
    literal("3"); combine("+"); literal("2");
    check(selectPath({}),"tree widget selection addresses the expression root");
    combine("/"); literal("4");
    check(panel->source->text()=="(3 + 2) / 4" && panel->formula->text()=="(3 + 2) / 4",
          "literal and operator gestures build (3 + 2) / 4 with required parentheses");
    const auto w1=panel->builder.root();
    panel->target->setCurrentIndex(0); panel->parameterName->setText("side");
    click(panel->commit);
    const auto parameters=document.model().parameters;
    check(parameters.size()==1 && parameters[0].name=="side" && parameters[0].value=="(3 + 2) / 4" &&
          document.historySize()==historyBefore+1,
          "committing the parameter value is one Author history entry with exact source");
    check(document.source().contains("parameter side = (3 + 2) / 4"),
          "the generated datafile declares the visually built parameter");
    panel->refresh();
    bool pickerHasSide=false;
    panel->filter->setText("side");
    for(int i=0;i<panel->picker->count();++i)
        pickerHasSide|=panel->picker->item(i)->data(Qt::UserRole+2).toString()=="symbol:side";
    check(pickerHasSide,"symbol picker offers the newly declared parameter");

    // W2: body target volume side ^ 3 / 1.953125 through the picker.
    fresh();
    check(pickKey("symbol:side"),"parameter inserted from the symbol picker");
    combine("^"); literal("3"); selectPath({}); combine("/"); literal("1.953125");
    const auto w2=panel->builder.root();
    check(panel->source->text()=="side ^ 3 / 1.953125","parameterized volume expression is emitted canonically");
    shell.authorBodyTable->selectRow(0); QTest::qWait(20);
    panel->target->setCurrentIndex(1); click(panel->commit);
    check(document.model().bodies.value(0).targetVolume.value_or(QString())=="side ^ 3 / 1.953125" &&
          document.source().contains("volume side ^ 3 / 1.953125"),
          "visually built expression is committed as the body target volume");
    check(document.historySize()==historyBefore+2,"each commit is one Author history entry");

    // W3: parameterized arithmetic with functions and a constant.
    fresh();
    pickKey("symbol:side"); combine("^"); literal("2"); selectPath({}); combine("+"); literal("1");
    selectPath({}); pickKey("function:sqrt"); selectPath({}); combine("*"); pickKey("constant:pi");
    selectPath({}); combine("-"); pickKey("symbol:side"); pickKey("function:atan2"); literal("2");
    const auto w3=panel->builder.root();
    check(panel->source->text()=="sqrt(side ^ 2 + 1) * pi - atan2(side, 2)",
          "function picker wraps the selection and fills the next argument");
    check(panel->formula->text().contains(QString::fromUtf8("\u221a")) &&
          panel->formula->text().contains(QString::fromUtf8("\u03c0")),
          "formula display renders square root and pi as mathematical notation");
    check(!hasErrors(panel->diagnostics()) && panel->commit->isEnabled(),
          "complete parameterized arithmetic validates without errors");

    // W4: indexed element attributes.
    fresh();
    panel->filter->setText("x");
    for(int i=0;i<panel->picker->count();++i)
        if(panel->picker->item(i)->data(Qt::UserRole+2).toString()=="attribute:x") panel->picker->setCurrentRow(i);
    panel->elementChoice->setCurrentText("vertex"); panel->elementIndex->setText("7");
    click(panel->insertIndexed);
    combine("+");
    panel->filter->setText("length");
    for(int i=0;i<panel->picker->count();++i)
        if(panel->picker->item(i)->data(Qt::UserRole+2).toString()=="attribute:length") panel->picker->setCurrentRow(i);
    panel->elementChoice->setCurrentText("edge"); panel->elementIndex->setText("1");
    click(panel->insertIndexed);
    selectPath({}); combine("*"); pickKey("symbol:side");
    const auto w4=panel->builder.root();
    check(panel->source->text()=="(vertex[7].x + edge[1].length) * side",
          "attribute browser inserts indexed vertex and edge attributes");

    // W5: aggregate with a where predicate.
    fresh();
    pickKey("attribute:area");
    panel->aggregateChoice->setCurrentText("sum"); panel->generatorChoice->setCurrentText("facets");
    panel->binding->clear(); panel->withPredicate->setChecked(true); click(panel->aggregate);
    check(panel->builder.selection()==Path{1} && hasErrors(panel->diagnostics()) &&
          !panel->commit->isEnabled(),"aggregate gesture selects its empty where predicate and blocks commit");
    pickKey("attribute:area"); combine(">"); literal("0.1");
    const auto w5=panel->builder.root();
    check(panel->source->text()=="sum(facets where area > 0.1, area)" && !hasErrors(panel->diagnostics()),
          "aggregate builder owns generator, predicate and expression");

    // W6: boolean logic with not.
    fresh();
    pickKey("symbol:side"); combine(">="); literal("1"); selectPath({}); combine("&&");
    pickKey("symbol:side"); combine("=="); literal("2"); selectPath({1}); pickKey("unary:!");
    selectPath({}); combine("||"); literal("0");
    const auto w6=panel->builder.root();
    check(panel->source->text()=="side >= 1 && !(side == 2) || 0" && typeOf(w6)==ValueType::Boolean,
          "boolean gestures build a typed boolean tree");
    check(panel->formula->text().contains(QString::fromUtf8("\u2227")) &&
          panel->formula->text().contains(QString::fromUtf8("\u00ac")),
          "formula display renders logical and/not");

    // Expression Undo/Redo is exact and local.
    const auto beforeUndo=panel->builder.root();
    const int authorHistory=document.historySize();
    click(panel->undo);
    check(!structurallyEqual(panel->builder.root(),beforeUndo),"Expression Undo reverts the last gesture");
    click(panel->redo);
    check(structurallyEqual(panel->builder.root(),beforeUndo) &&
          panel->builder.root().authorId==beforeUndo.authorId &&
          document.historySize()==authorHistory,
          "Expression Redo restores the exact tree and IDs without author-document entries");

    // Text import into the builder; invalid text never replaces the tree.
    panel->importText->setText("side +"); click(panel->importButton);
    check(structurallyEqual(panel->builder.root(),beforeUndo) && panel->problems->count()>0 &&
          panel->problems->item(0)->text().startsWith("Import refused"),
          "invalid imported text is reported and leaves the last valid expression unchanged");
    fresh();
    panel->importText->setText("max(vertices vv where vv.z > 0.5, vv.x + vv.y)"); click(panel->importButton);
    check(panel->builder.root().kind==Kind::Aggregate && panel->builder.root().binding=="vv" &&
          !hasErrors(panel->diagnostics()),"valid text imports into a structured aggregate with its binding");
    const auto imported=panel->builder.root();

    // ---- 3. constructor/builder cases, precedence and literals -------------
    QVector<Case> cases;
    cases<<Case{"w1-parameter",w1,"(3+2)/4","widgets","1.25"}
         <<Case{"w2-volume",w2,"side^3/1.953125","widgets","1"}
         <<Case{"w3-arith",w3,"sqrt(side^2+1)*pi-atan2(side,2)","widgets",{}}
         <<Case{"w4-attributes",w4,"(vertex[7].x+edge[1].length)*side","widgets","2.5"}
         <<Case{"w5-aggregate",w5,"sum(facets where area>0.1,area)","widgets","6"}
         <<Case{"w6-boolean",w6,"(side>=1 and not (side==2)) or 0","widgets","1"}
         <<Case{"t1-import",imported,"max(vertices vv where vv.z>0.5,vv.x+vv.y)","text import","2"};
    cases<<Case{"a1-count",aggregate("count","edges",number("1"),
                 binary(">",attribute("length"),binary("/",symbol("side"),number("2")))),
                "count(edges where length > side/2, 1)","constructors",{}};
    cases<<Case{"a2-avg",aggregate("avg","bodies",binary("/",attribute("volume"),attribute("target"))),
                "avg(bodies, volume/target)","constructors","1"};
    cases<<Case{"a3-binding",aggregate("min","facets",binary("*",attribute("area","ff"),number("2")),{},"ff"),
                "min(facets ff, ff.area*2)","constructors","0.5"};
    Builder conditionalBuilder;
    conditionalBuilder.reset(binary(">",symbol("side"),number("1")));
    conditionalBuilder.wrapConditional();
    conditionalBuilder.replaceSelected(symbol("side"),"then");
    conditionalBuilder.selectNextHole();
    conditionalBuilder.replaceSelected(binary("/",number("1"),symbol("side")),"else");
    cases<<Case{"c1-conditional",conditionalBuilder.root(),"side>1 ? side : (1/side)","builder","1.25"};
    // Precedence: each pair of trees differs only in grouping; the emitter
    // must reproduce the grouping in text that the real parser reads back.
    cases<<Case{"p1-neg-pow",unary("-",binary("^",number("2"),number("2"))),"-(2^2)","constructors","-4"}
         <<Case{"p2-pow-neg",binary("^",unary("-",number("2")),number("2")),"(-2)^2","constructors","4"}
         <<Case{"p3-cmp-right",binary("<",number("1"),binary("<",number("2"),number("3"))),"1<(2<3)","constructors","0"}
         <<Case{"p4-cmp-left",binary("<",binary("<",number("1"),number("2")),number("3")),"(1<2)<3","constructors","1"}
         <<Case{"p5-pow-left",binary("^",binary("^",number("2"),number("3")),number("2")),"(2^3)^2","constructors","64"}
         <<Case{"p6-pow-right",binary("^",number("2"),binary("^",number("3"),number("2"))),"2^(3^2)","constructors","512"}
         <<Case{"p7-not-eq",unary("!",binary("==",number("0"),number("2"))),"!0 == 2","constructors","1"}
         <<Case{"p8-eq-not",binary("==",unary("!",number("0")),number("2")),"(!0)==2","constructors","0"}
         <<Case{"p9-minus-neg",binary("-",number("3"),unary("-",number("2"))),"3-(-2)","constructors","5"}
         <<Case{"p10-sub-right",binary("-",number("10"),binary("-",number("4"),number("3"))),"10-(4-3)","constructors","9"}
         <<Case{"p11-neg-times",binary("*",unary("-",symbol("side")),number("2")),"(-side)*2","constructors","-2.5"}
         <<Case{"p12-int-ops",binary("+",binary("+",binary("idiv",number("7"),number("2")),
                binary("imod",number("7"),number("3"))),binary("mod",number("7"),number("4"))),
                "7 idiv 2 + 7 imod 3 + 7 % 4","constructors","7"}
         <<Case{"p13-words",binary("or",unary("not",number("1")),binary("and",number("1"),number("0"))),
                "(!1) || (1 && 0)","constructors","0"}
         <<Case{"p14-cond-else",conditional(number("1"),number("2"),conditional(number("0"),number("3"),number("4"))),
                "1 ? 2 : (0 ? 3 : 4)","constructors","2"}
         <<Case{"p15-cond-test",conditional(conditional(number("1"),number("0"),number("1")),number("5"),number("6")),
                "(1 ? 0 : 1) ? 5 : 6","constructors","6"}
         <<Case{"p16-cond-in-sum",binary("+",number("1"),conditional(number("0"),number("10"),number("20"))),
                "1 + (0 ? 10 : 20)","constructors","21"};
    // Literals keep their lexeme; Evolver decides the REAL value.
    const QString longLiteral="0.1000000000000000055511151231257827021181583404541015625";
    cases<<Case{"l1-long",number(longLiteral),"0.1","constructors",{}}
         <<Case{"l2-hex-binary",binary("+",number("0x1F"),number("101b")),"31+5","constructors","36"}
         <<Case{"l3-forms",binary("+",binary("+",number("2.5e-3"),number(".5")),number("7.")),
                "0.0025+0.5+7","constructors",{}}
         <<Case{"l4-d-exponent",number("1.5D+2"),"1.5d+2","constructors",{}}
         <<Case{"l5-big-integer",number("123456789012345678901234567890"),"1.2345678901234568e29","constructors",{}}
         <<Case{"l6-pi-digits",number("3.14159265358979323846264338327950288"),"pi","constructors",{}};
    // Every math function, spelled in upper/mixed case in the handwritten text.
    for(const auto &f: unaryFunctions()) {
        const QString argument=f.name=="acosh"?"1.5":"0.5";
        cases<<Case{"m-"+f.name,call(f.name,{number(argument)}),f.name.toUpper()+"( "+argument+" )","constructors",{}};
    }
    for(const auto &f: binaryFunctions())
        cases<<Case{"m-"+f.name,call(f.name,{number("0.5"),number("0.25")}),
                    f.name.toUpper()+"(0.5,0.25)","constructors",{}};
    cases<<Case{"v1-internal",binary("+",binary("+",internalVariable("vertex_count"),
                 internalVariable("edge_count")),binary("*",constant("pi"),constant("e"))),
                "vertex_count+edge_count+PI*E","constructors",{}};

    Context commandContext; commandContext.parameters={"side"};
    bool allValid=true,allImport=true,allIdempotent=true,allPreserve=true;
    QStringList importFailures;
    for(auto &item: cases) {
        assignIds(item.tree);
        allValid&=!hasErrors(validate(item.tree,commandContext));
        const auto text=emitSource(item.tree);
        const auto again=parse(text,commandContext);
        const bool importOk=again.expr && structurallyEqual(*again.expr,item.tree);
        allImport&=importOk;
        if(!importOk) importFailures<<item.tag+": "+text;
        allIdempotent&=again.expr && emitSource(*again.expr)==text;
        const auto hand=parse(item.handwritten,commandContext);
        allPreserve&=hand.expr.has_value();
    }
    check(allValid,"every generated expression validates without errors");
    check(allImport,"text import of each generated expression reproduces the same typed tree");
    log<<"import_failures "<<importFailures.join(" | ")<<'\n';
    check(allIdempotent,"emission is idempotent through import");
    check(allPreserve,"every handwritten comparison text imports");
    check(emitSource(number(longLiteral))==longLiteral && significantDigits(longLiteral)>17,
          "56-digit literal is emitted exactly, not rounded through binary64");
    check(emitSource(parse("0x1F + 101b + 1.5D+2 + 7.").expr.value_or(hole()))=="0x1F + 101b + 1.5D+2 + 7.",
          "hex, binary, D-exponent and trailing-point lexemes survive import and emission");
    auto warns=[&](const QString &text,const QString &code) {
        for(const auto &d: validate(number(text),commandContext))
            if(d.code==code && d.severity==Diagnostic::Warning) return true;
        return false;
    };
    check(warns("1.5D+2","exponent_portability") && !warns("1.5E+2","exponent_portability"),
          "a D exponent keeps its lexeme but carries a C-library portability warning");
    check(classifyNumber("0x1F")=="hex" && classifyNumber("101b")=="binary" &&
          classifyNumber("123")=="integer" && classifyNumber("1.5D+2")=="real" &&
          classifyNumber("-1").isEmpty() && classifyNumber("1e").isEmpty(),
          "numeric literals are classified by the lexer's token forms");
    const auto upper=parse("NOT 0 AND SIN(0.5) > Pi",commandContext);
    check(upper.expr && emitSource(*upper.expr)=="NOT 0 AND SIN(0.5) > Pi",
          "case-insensitive keywords keep their source spelling");

    // ---- 4. type and arity validation -----------------------------------
    auto errorCode=[&](const QString &text,const QString &code,Context context) {
        const auto parsed=parse(text,context);
        if(!parsed.expr) return false;
        for(const auto &d: validate(*parsed.expr,context))
            if(d.code==code && d.severity==Diagnostic::Error) return true;
        return false;
    };
    check(errorCode("sin(1, 2)","arity",commandContext) && errorCode("atan2(1)","arity",commandContext),
          "function arity is checked against the catalog");
    check(errorCode("area + 1","attribute_scope",commandContext),
          "an attribute outside an element scope is rejected");
    check(errorCode("sum(facets, length)","attribute_element",commandContext) &&
          !errorCode("sum(edges, length)","attribute_element",commandContext),
          "attribute validity follows the aggregate generator's element type");
    auto unbound=aggregate("max","vertices",attribute("x","ww"),{},"vv");
    assignIds(unbound);
    bool unboundReported=false;
    for(const auto &d: validate(unbound,commandContext))
        unboundReported|=d.code=="attribute_scope" && d.severity==Diagnostic::Error;
    check(unboundReported,"a qualified attribute must name an enclosing binding");
    check(errorCode("\"abc\" + 1","type_mismatch",commandContext) &&
          errorCode("sqrt(\"4\")","type_mismatch",commandContext),
          "string operands are rejected in numeric positions");
    check(errorCode("sidee * 2","unknown_symbol",commandContext),"unknown symbols are reported");
    Context datafile=commandContext; datafile.where=Context::DatafileValue;
    check(errorCode("sum(facets, area)","aggregate_context",datafile) &&
          errorCode("vertex[1].x","attribute_context",datafile),
          "datafile values reject runtime element aggregates and attributes");
    Context formula=commandContext; formula.where=Context::ConstraintFormula;
    const auto circle=parse("x^2 + y^2 = side^2",formula);
    check(circle.expr && circle.expr->kind==Kind::Binary && circle.expr->text=="=" &&
          !hasErrors(validate(*circle.expr,formula)) && emitSource(*circle.expr)=="x ^ 2 + y ^ 2 = side ^ 2",
          "constraint-formula context parses '=' as the lowest-precedence equation with coordinates");
    const auto commandEquals=parse("side = 1",commandContext);
    check(commandEquals.expr && commandEquals.expr->text=="==" && emitSource(*commandEquals.expr)=="side == 1",
          "in a command '=' is the comparison the lexer returns as EQ_");
    ParamSpec numberSpec; numberSpec.kind=ParamSpec::Number;
    check(Actions::validate(numberSpec,"2*pi").isEmpty() && Actions::validate(numberSpec,"0.5").isEmpty() &&
          Actions::validate(numberSpec,"sqrt(total_area)/q1.value").isEmpty() &&
          Actions::validate(numberSpec,"sin(1,2)").contains("takes 1 argument") &&
          !Actions::validate(numberSpec,"2 +").isEmpty(),
          "shared action Number schema uses the expression checker for syntax and arity");

    // ---- 5. deferred families are labelled, never guessed ------------------
    struct Deferred { QString text,coverage; };
    // 21g: expr.matrix and expr.misc are typed Special nodes now (checked
    // below), so they left this list.
    // 21i: expr.quantity_values and expr.attributes are typed too (checked
    // below): q1.value is a QuantityValue node and vertex[1].edges, a
    // generator, is refused like the engine (3574).
    // 21v: an aggregate over an indexed element's subelements is typed
    // (checked below), so it left this list.
    const QList<Deferred> deferred={
        {"`print 1`","program.exec"}};
    bool opaqueOk=true; QStringList opaqueLog;
    for(const auto &item: deferred) {
        const auto parsed=parse(item.text,commandContext);
        const bool ok=parsed.expr && opaqueCoverage(*parsed.expr).contains(item.coverage) &&
                      !hasErrors(validate(*parsed.expr,commandContext));
        opaqueOk&=ok;
        opaqueLog<<item.text+" -> "+(parsed.expr?opaqueCoverage(*parsed.expr).join(","):QString("parse failed"));
        if(parsed.expr) opaqueOk&=emitSource(*parsed.expr).contains(item.text.section(' ',0,0));
    }
    check(opaqueOk,"deferred grammar families import as labelled opaque nodes with coverage owners");
    {
        // 21v: the aggregate runs through edge 1's vertices.
        const auto aggregate=parse("sum(edge[1].vertices, x)",commandContext);
        check(aggregate.expr && aggregate.expr->kind==Kind::Aggregate && aggregate.expr->hasOrigin &&
              opaqueCoverage(*aggregate.expr).isEmpty() && !hasErrors(validate(*aggregate.expr,commandContext)) &&
              emitSource(*aggregate.expr)=="sum(edge[1].vertices, x)",
              "sum(edge[1].vertices, x) is a typed aggregate over the subelements of edge 1 (21v), no opaque node");
    }
    {
        const auto value=parse("q1.value * 2",commandContext);
        const auto generator=parse("vertex[1].edges",commandContext);
        check(value.expr && value.expr->children.value(0).kind==Kind::QuantityValue &&
              emitSource(*value.expr)=="q1.value * 2" && !hasErrors(validate(*value.expr,[&] { auto c=commandContext; c.quantities={"q1"}; return c; }())) &&
              !generator.expr && generator.diagnostics.value(0).message.contains("3574"),
              "21i: the former V06 fixtures are typed: q1.value * 2 is a QuantityValue node, and vertex[1].edges (a "
              "generator, not a value) is refused with the engine's 3574");
    }
    // V11 converted user function calls and array elements (D-074): they
    // import as FunctionCall and ArrayElement nodes; an undeclared name is an
    // error (a warning with allowUnknownSymbols) and a declared one is checked.
    {
        const auto call=parse("myfunc(2)",commandContext);
        const auto element=parse("arr[2] + 1",commandContext);
        const bool converted=call.expr && call.expr->kind==Kind::FunctionCall && call.expr->children.size()==1 &&
            element.expr && element.expr->children.value(0).kind==Kind::ArrayElement &&
            emitSource(*call.expr)=="myfunc(2)" && emitSource(*element.expr)=="arr[2] + 1" &&
            hasErrors(validate(*call.expr,commandContext)) && hasErrors(validate(*element.expr,commandContext));
        Context declared=commandContext;
        declared.functions={{"myfunc",1}}; declared.arrays={{"arr",1}};
        const bool bound=call.expr && element.expr && !hasErrors(validate(*call.expr,declared)) &&
            !hasErrors(validate(*element.expr,declared)) && hasErrors(validate(*parse("myfunc(2, 3)",declared).expr,declared));
        check(converted && bound,"V11: myfunc(2) and arr[2] import as FunctionCall and ArrayElement nodes (no longer "
              "opaque); undeclared they are errors, declared they check arity");
    }
    // 21g (D-085): the former V06 matrix and misc fixtures import as typed
    // Special nodes with their text kept; usr1 in a command is an error.
    {
        bool typed=true; QStringList typedLog;
        for(const auto &text: {QString("matrix_determinant(mm)"),QString("sizeof(arr) + 1"),
                               QString("is_defined(\"side\")"),QString("aa dot_product bb"),QString("usr1 + 1")}) {
            const auto parsed=parse(text,commandContext);
            const bool ok=parsed.expr && opaqueCoverage(*parsed.expr).isEmpty() && emitSource(*parsed.expr)==text &&
                          describe(*parsed.expr).contains("Special");
            typed&=ok;
            typedLog<<text+(ok?" typed":" NOT typed");
        }
        const auto user=parse("usr1 + 1",commandContext);
        Context integrand=commandContext; integrand.where=Context::MethodIntegrand;
        typed&=user.expr && hasErrors(validate(*user.expr,commandContext)) && !hasErrors(validate(*user.expr,integrand));
        check(typed,"21g: matrix and misc fixtures import as typed Special nodes with their text kept; usr1 is an "
              "error in a command and accepted in an integrand ("+typedLog.join(", ")+")");
    }
    log<<"opaque "<<opaqueLog.join(" | ")<<'\n';

    // ---- 6. real engine evaluation -------------------------------------------
    QTemporaryDir temporary;
    const auto modelPath=QDir(temporary.path()).filePath("v06-expressions.fe");
    const auto modelSource=document.source();
    QFile model(modelPath),evidence(QDir(directory).filePath("v06-expressions.fe"));
    check(model.open(QIODevice::WriteOnly) && model.write(modelSource)==modelSource.size() &&
          evidence.open(QIODevice::WriteOnly) && evidence.write(modelSource)==modelSource.size(),
          "generated parameterized model written to a private file and evidence");
    model.close(); evidence.close();

    QStringList commands;
    for(const auto &item: cases) {
        commands<<QString("printf \"V06 %1 generated %.17g\\n\", %2").arg(item.tag,emitSource(item.tree));
        commands<<QString("printf \"V06 %1 handwritten %.17g\\n\", %2").arg(item.tag,item.handwritten);
    }
    commands<<"printf \"V06 target body1 %.17g\\n\", body[1].target";
    commands<<"printf \"V06 parameter side %.17g\\n\", side";
    QFile fixture(QDir(directory).filePath("v06-expressions.cmd"));
    check(fixture.open(QIODevice::WriteOnly|QIODevice::Text) &&
          fixture.write((commands.join('\n')+"\nq\nq\n").toUtf8())>0,
          "handwritten and generated print commands saved as a CLI fixture");
    fixture.close();

    Engine probe(nullptr);
    probe.options={"-p1"};
    probe.launch(engineExecutable,modelPath,root.absolutePath());
    check(wait([&] { return (probe.ready && probe.haveState) || probe.failed || probe.finished; }) &&
          probe.ready && !probe.failed,"separate real engine loads the generated parameterized model");
    check(!probe.stateValues.isEmpty(),"real engine publishes the loaded model state");
    int submitted=0;
    for(const auto &command: commands) {
        if(!probe.submit(command)) break;
        ++submitted;
        if(!wait([&] { return probe.ready || probe.failed || probe.finished; })) break;
    }
    check(submitted==commands.size() && !probe.failed,"every comparison command executes in the real engine");
    // The last two reports may still be in the stdout pipe after socket READY.
    probe.stop();
    check(wait([&] { return probe.finished; },10000),"complete comparison stdout drained after engine exit");
    QHash<QString,QString> generated,handwritten;
    QString parameterValue,targetValue;
    const QRegularExpression line("V06 (\\S+) (generated|handwritten|body1|side) (\\S+)");
    auto it=line.globalMatch(QString::fromUtf8(probe.stdoutBytes));
    while(it.hasNext()) {
        const auto m=it.next();
        if(m.captured(2)=="generated") generated[m.captured(1)]=m.captured(3);
        else if(m.captured(2)=="handwritten") handwritten[m.captured(1)]=m.captured(3);
        else if(m.captured(1)=="target") targetValue=m.captured(3);
        else parameterValue=m.captured(3);
    }

    QFile table(QDir(directory).filePath("expressions.txt"));
    table.open(QIODevice::WriteOnly|QIODevice::Text);
    QTextStream results(&table);
    results<<"tag\thow\tgenerated_source\thandwritten_source\tgenerated_value\thandwritten_value\texpected\n";
    int identical=0,expectedOk=0,expectedCount=0;
    QStringList mismatches;
    for(const auto &item: cases) {
        const auto g=generated.value(item.tag),h=handwritten.value(item.tag);
        results<<item.tag<<'\t'<<item.how<<'\t'<<emitSource(item.tree)<<'\t'<<item.handwritten<<'\t'
               <<g<<'\t'<<h<<'\t'<<item.expected<<'\n';
        if(!g.isEmpty() && g==h) ++identical; else mismatches<<item.tag+" "+g+" "+h;
        if(!item.expected.isEmpty()) { ++expectedCount; expectedOk+=g==item.expected; }
    }
    table.close();
    log<<"engine_cases "<<cases.size()<<" identical "<<identical<<" expected "<<expectedOk<<"/"<<expectedCount<<'\n';
    log<<"mismatches "<<mismatches.join(" | ")<<'\n';
    check(identical==cases.size(),
          QString("all %1 generated expressions print the same %.17g value as handwritten text in Evolver").arg(cases.size()));
    check(expectedOk==expectedCount,"precedence, boolean and attribute cases produce their recorded engine values");
    check(generated.value("p1-neg-pow")!=generated.value("p2-pow-neg") &&
          generated.value("p3-cmp-right")!=generated.value("p4-cmp-left") &&
          generated.value("p5-pow-left")!=generated.value("p6-pow-right") &&
          generated.value("p7-not-eq")!=generated.value("p8-eq-not"),
          "differently grouped trees emit text the engine reads with different, correct grouping");
    check(parameterValue=="1.25" && targetValue=="1",
          "engine reads the visually built parameter as 1.25 and body target volume as 1");
    const auto stderrText=QString::fromUtf8(probe.stderrBytes);
    check(!stderrText.contains("ERROR",Qt::CaseInsensitive),"no engine error was reported for generated source");
    log<<"engine_stderr_json "<<QString(QJsonDocument(QJsonArray{stderrText}).toJson(QJsonDocument::Compact))<<'\n';

    // ---- 7. separation and evidence --------------------------------------
    panel->builder.reset(w3); panel->refresh();
    panel->target->setCurrentIndex(2); click(panel->commit);
    check(shell.input->text()=="print sqrt(side ^ 2 + 1) * pi - atan2(side, 2)" &&
          active.stdoutBytes.size()==activeStdout,
          "console target only places print text in the input; nothing is executed");
    shell.input->clear();
    check(active.childProcessId()==activePid && active.stateGeneration==activeGeneration &&
          active.stateRevision==activeRevision && active.stdoutBytes.size()==activeStdout,
          "expression building, commits and engine comparison leave the active simulation untouched");
    const int beforeAuthorUndo=document.historySize();
    check(document.undo() && document.model().bodies.value(0).targetVolume.value_or(QString())=="1" &&
          document.undo() && document.model().parameters.isEmpty() && document.historySize()==beforeAuthorUndo,
          "Author Undo removes the committed volume and parameter as separate entries");
    document.redo(); document.redo(); shell.renderAuthor();
    panel->builder.reset(w6); panel->refresh();
    QTest::qWait(150);
    check(shell.expressionDock->grab().save(QDir(directory).filePath("v06-expression-builder.png")),
          "Expression builder screenshot saved as evidence");
    QFile trees(QDir(directory).filePath("trees.txt"));
    if(trees.open(QIODevice::WriteOnly|QIODevice::Text)) {
        QTextStream out(&trees);
        for(const auto &item: cases) out<<"== "<<item.tag<<"  "<<emitSource(item.tree)<<"\n"<<describe(item.tree)<<"\n";
    }
    shell.setAuthorMode(false);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
