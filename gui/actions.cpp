// Phase 11 - the shared action registry: metadata, capability rules,
// parameter validation and command preview.
//
// Nothing here talks to the engine. It turns one reviewed description of an
// operation into the exact text of an Evolver command, and reports why an
// operation is not available when it is not. The caller dispatches.
#include "actions.h"
#include "menulayout.h"
#include "install.h"
#include "selection.h"
#include "authoring/expression.h"
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QHash>
#include <QRegularExpression>
#include <tuple>
#include <cmath>
#include <QUrl>

namespace {

// Every element word `src/datafile.lex` accepts at the head of a generator.
const QStringList elementWords={
    "vertex","vertices","edge","edges","facet","facets","face","faces",
    "body","bodies","facetedge","facetedges","facet_edge","facet_edges"};

// The text is not parsed as an Evolver expression - the engine is the only
// parser (plan rule: do not write a second one). What is checked is that the
// text cannot silently become something other than one argument of one
// command: an unbalanced bracket or quote, or an embedded command separator.
QString expressionProblem(const QString &text)
{
    if(text.trimmed().isEmpty()) return QString("Enter an expression.");
    int round=0,square=0,curly=0; bool inQuote=false;
    for(int i=0;i<text.size();++i) {
        const QChar c=text.at(i);
        if(inQuote) {
            if(c=='\\') { ++i; continue; }
            if(c=='"') inQuote=false;
            continue;
        }
        if(c=='"') { inQuote=true; continue; }
        if(c=='(') round++; else if(c==')') round--;
        else if(c=='[') square++; else if(c==']') square--;
        else if(c=='{') curly++; else if(c=='}') curly--;
        else if(c==';') return QString(
            "A semicolon would make this two commands; the preview must stay one.");
        if(round<0||square<0||curly<0) return QString("Unbalanced brackets.");
    }
    if(inQuote) return QString("Unbalanced quotation mark.");
    if(round||square||curly) return QString("Unbalanced brackets.");
    if(text.contains(":=")) return QString(
        "An assignment here would change a variable instead of supplying a value.");
    return QString();
}

bool looksNumeric(const QString &text)
{
    static const QRegularExpression number(
        "^[+-]?((\\d+\\.?\\d*)|(\\.\\d+))([eE][+-]?\\d+)?$");
    return number.match(text.trimmed()).hasMatch();
}

// Collapse the blank left by a parameter that does not apply, without
// touching anything inside an Evolver string literal.
QString squeeze(const QString &text)
{
    QString out; bool inQuote=false,lastSpace=true;
    for(int i=0;i<text.size();++i) {
        const QChar c=text.at(i);
        if(inQuote) {
            out+=c;
            if(c=='\\'&&i+1<text.size()) { out+=text.at(++i); continue; }
            if(c=='"') inQuote=false;
            continue;
        }
        if(c=='"') { inQuote=true; out+=c; lastSpace=false; continue; }
        if(c==' ') { if(!lastSpace) out+=c; lastSpace=true; continue; }
        out+=c; lastSpace=false;
    }
    return out.trimmed();
}

// An Evolver string literal made of arbitrary text. Unlike a path, nothing is
// interpreted: only the backslash and the quote need escaping, and a newline
// would end the command, so it is refused by being escaped to nothing else -
// the text is sent on one line or not at all.
QString quoteText(const QString &value)
{
    QString text=value;
    text.replace("\\","\\\\");
    text.replace("\"","\\\"");
    text.replace("\r"," ");
    text.replace("\n"," ");
    return "\""+text+"\"";
}

ParamSpec countParam(const QString &id,const QString &label,const QString &help,
                     const QString &value,qlonglong low,qlonglong high)
{
    ParamSpec p; p.id=id; p.label=label; p.help=help; p.kind=ParamSpec::Count;
    p.defaultValue=value; p.minimum=low; p.maximum=high; return p;
}
ParamSpec numberParam(const QString &id,const QString &label,const QString &help,
                      const QString &value)
{
    ParamSpec p; p.id=id; p.label=label; p.help=help; p.kind=ParamSpec::Number;
    p.defaultValue=value; return p;
}
// V13a. A number evaluated on each element the `selector` parameter generates.
ParamSpec elementNumberParam(const QString &id,const QString &label,const QString &help,
                             const QString &value,const QString &selector)
{
    auto p=numberParam(id,label,help,value); p.scopeFrom=selector; return p;
}
ParamSpec enumParam(const QString &id,const QString &label,const QString &help,
                    const QStringList &choices)
{
    ParamSpec p; p.id=id; p.label=label; p.help=help; p.kind=ParamSpec::Enum;
    p.choices=choices; p.defaultValue=choices.value(0); return p;
}
ParamSpec fileParam(const QString &id,const QString &label,const QString &help,
                    bool mustExist)
{
    ParamSpec p; p.id=id; p.label=label; p.help=help; p.kind=ParamSpec::FilePath;
    p.mustExist=mustExist; return p;
}
ParamSpec selectorParam(const QString &id,const QString &label,const QString &help,
                        const QString &value)
{
    ParamSpec p; p.id=id; p.label=label; p.help=help; p.kind=ParamSpec::Selector;
    p.defaultValue=value; return p;
}
// Phase 15. A name is the model's own spelling of a parameter or of a
// boundary parameter (`p1`, `p2`, ...). It is checked to be an identifier so
// it cannot turn one command into something else; what the name *means* stays
// the engine's question, not this registry's.
ParamSpec nameParam(const QString &id,const QString &label,const QString &help,
                    const QString &value)
{
    ParamSpec p; p.id=id; p.label=label; p.help=help; p.kind=ParamSpec::Name;
    p.defaultValue=value; return p;
}
ParamSpec quotedParam(const QString &id,const QString &label,const QString &help,
                      const QString &value)
{
    ParamSpec p; p.id=id; p.label=label; p.help=help; p.kind=ParamSpec::Quoted;
    p.defaultValue=value; return p;
}

// 21al2/21am1. The where-clause choices shared by the guided builders: no
// condition, one attribute comparison, or constraint/boundary membership.
QList<ParamSpec> whereParameters()
{
    QList<ParamSpec> where;
    where << enumParam("test","Where","No condition, a comparison of one "
        "element attribute, or membership of a constraint or boundary.",
        {"every element","attribute comparison","on constraint","on boundary"});
    where << enumParam("attribute","Attribute","An attribute of the element "
        "type: length is for edges, area for facets, volume for bodies, "
        "coordinates for vertices.",
        {"id","original","length","area","volume","valence","color","density",
         "fixed","x","y","z"});
    where.last().dependsOn="test"; where.last().dependsValue="attribute comparison";
    where << enumParam("comparison","Comparison","How the attribute is compared.",
        {"==","!=","<","<=",">",">="});
    where.last().dependsOn="test"; where.last().dependsValue="attribute comparison";
    where << numberParam("value","Value","A number or an expression of global "
        "names to compare against.","0");
    where.last().dependsOn="test"; where.last().dependsValue="attribute comparison";
    ParamSpec constraint; constraint.kind=ParamSpec::Text; constraint.id="constraint";
    constraint.label="Constraint"; constraint.defaultValue="1";
    constraint.help="The constraint's number or declared name.";
    constraint.dependsOn="test"; constraint.dependsValue="on constraint";
    where << constraint;
    ParamSpec boundary=constraint; boundary.id="boundary"; boundary.label="Boundary";
    boundary.help="The boundary's number or declared name.";
    boundary.dependsValue="on boundary";
    where << boundary;
    return where;
}

// 21am1. Whole model by type, or one confirmed selection capture.
QList<ParamSpec> scopeParameters(const QStringList &plural,const QStringList &singular,
                                 const QString &note)
{
    QList<ParamSpec> scope;
    scope << enumParam("scope","Scope","Every element of one type across the "
        "whole model, or only the element captured from the confirmed selection.",
        {"whole model","confirmed selection"});
    scope << enumParam("element","Element type","Which elements the generator visits."+note,plural);
    scope.last().dependsOn="scope"; scope.last().dependsValue="whole model";
    ParamSpec operand; operand.kind=ParamSpec::SelectedElement; operand.id="operand";
    operand.label="Selected element"; operand.choices=singular;
    operand.help="Select the element in the browser or viewport, then capture it. "
        "Any later model change requires capturing it again.";
    operand.dependsOn="scope"; operand.dependsValue="confirmed selection";
    scope << operand;
    return scope;
}

// 21at: hessian_menu choices (src/hessian.c hessian_menu). Every reply field
// names the engine prompt it answers; Actions::hessianMenuReplies orders the
// fixed menu letters around them. Measured with bin/evolver.exe -p1 on
// fe/cube.fe after g 5; r; g 5: F (conjugate gradient lowest eigenvalue)
// crashes this engine, so it has no form.
struct MenuOperation
{
    QString id,title,summary,keywords;
    QList<ParamSpec> parameters;
    bool direction=false; // the choice leaves a motion direction for 4/S
};

ParamSpec menuReply(ParamSpec p,const QString &prompt)
{
    p.prompt=prompt; return p;
}

QList<MenuOperation> hessianMenuOperations()
{
    const auto probe=menuReply(numberParam("probe","Probe value",
        "A numeric literal: the menu reads it with atof, not as an expression.","0"),
        "Enter probe value");
    QList<MenuOperation> ops={
        {"newton","Newton solve","Fill the Hessian (1) and right side (2), then solve for the Newton motion (3).",
         "newton solve fill right side",{},true},
        {"lowest_eigenvalue","Lowest eigenvalue","Fill the Hessian (1), then find the lowest eigenvalue and its eigenvector by factoring (E).",
         "lowest eigenvalue eigenvector factoring",{},true},
        {"lanczos","Lanczos","Fill the Hessian (1), then list Lanczos eigenvalues near the probe value (L).",
         "lanczos eigenvalues",{},false},
        {"selective_lanczos","Selective Lanczos","Fill the Hessian (1), then Lanczos with selective reorthogonalization (R).",
         "lanczos selective reorthogonalization eigenvalues",{},false},
        {"ritz","Ritz vector","Fill the Hessian (1), run Ritz subspace iteration (Z) and pick one Ritz vector as the motion direction (X).",
         "ritz subspace iteration eigenvector",
         {menuReply(numberParam("probe","Ritz probe value",
              "A numeric literal: the menu reads it with atof, not as an expression.","0"),"Ritz probe value"),
          menuReply(countParam("count","Number of eigenvalues","Ritz subspace dimension.","5",1,100),"Number of eigenvalues"),
          menuReply(countParam("vector","Eigenvector number","The Ritz vector used as the direction, 1 to the number of eigenvalues.","1",1,100),"Eigenvector number")},true},
        {"eigenprobe","Eigenvalue probe","Fill the Hessian (1) and report the eigencounts below, at and above one probe value by factoring (P).",
         "eigenprobe inertia eigencounts",{probe},false},
        {"inverse_iteration","Probe with eigenvector","Fill the Hessian (1), then inverse iteration for the eigenvector nearest the probe value (V).",
         "inverse iteration eigenvector probe",
         {probe,menuReply(countParam("iterations","Maximum iterations","Inverse iteration limit.","50",1,100000),"Enter maximum iterations")},true},
        {"chebyshev_solution","Chebyshev solution","Fill the Hessian (1), then Chebyshev iteration for the Hessian solution (B).",
         "chebyshev chebychev solution",{},true},
        {"chebyshev_eigenvector","Chebyshev eigenvector","Fill the Hessian (1), then Chebyshev iteration for the most negative eigenvalue (C). The second Max iterations reply is 0, which ends it.",
         "chebyshev chebychev negative eigenvalue",
         {menuReply(countParam("iterations","Max iterations","Chebyshev iterations before the engine reports.","100",1,100000),"Max iterations")},true},
        {"dump","Dump Hessian","Fill the Hessian (1) and write its upper triangle to <base>_H.dat (D). Factor files need a factored Hessian in minimal degree mode.",
         "dump hessian matrix file",
         {menuReply(fileParam("base","Base name","Path and base name; the engine appends _H.dat and overwrites it.",false),
              "Enter path and base name of Hessian dump files")},false},
        {"project_constraints","Toggle constraint projection","Toggle projecting to global constraints in move (M). The manual says to leave this alone.",
         "project global constraints move toggle",{},false}};
    for(auto &op : ops) if(op.direction) {
        op.parameters << menuReply(enumParam("motion","Then","What to do with the direction before exiting: "
            "nothing, move by a step (4), seek along it (S), or move and restore the original coordinates (4, 7).",
            {"none","move","seek","trial move"}),"Choice(");
        ParamSpec step=menuReply(numberParam("step","Step size",
            "A numeric literal: the menu reads it with atof, not as an expression.","1"),"Step size");
        step.dependsOn="motion"; step.dependsValue="move|trial move";
        op.parameters << step;
    }
    return ops;
}

ActionSpec make(const QString &id,const QString &title,const QString &menu,
                const QString &summary,const QString &keywords,
                const QString &manualFile,const QString &manualAnchor,
                const QString &capability,const QString &letter,
                const QString &commandTemplate,
                const QList<ParamSpec> &parameters=QList<ParamSpec>(),
                bool needsModel=true)
{
    ActionSpec a;
    a.id=id; a.title=title; a.menu=menu; a.summary=summary; a.keywords=keywords;
    a.manualFile=manualFile; a.manualAnchor=manualAnchor;
    a.capability=capability; a.letter=letter;
    a.commandTemplate=commandTemplate; a.parameters=parameters;
    a.needsModel=needsModel;
    return a;
}

// The reviewed registry. Each command form is one `src/command.yac` accepts;
// each manual reference is a page in this checkout's `doc/`.
void registerSession(QList<ActionSpec> &list)
{
    list << make("startup.load","Open model...","File",
        "Load an Evolver datafile through the engine.",
        "open load datafile model file fe",
        "commands.htm","load","","",
        "load {path}",
        {fileParam("path","Datafile","An existing .fe datafile. It is sent as an "
                   "Evolver string literal, so spaces and non-ASCII names are safe.",
                   true)},
        false);

    list << make("session.read","Run command file...","Scripts",
        "Read an Evolver command file through the interpreter. Relative READs "
        "inside it resolve from the containing command file.",
        "read command script cmd include source run",
        "commands.htm","read","model_loaded","",
        "read {path}",
        {fileParam("path","Command file","An existing .cmd file. The absolute "
                   "path is sent as an Evolver string literal; nested READs use "
                   "the engine's existing file stack.",true)});

    list << make("file.dump","Save snapshot...","File",
        "Write the live surface as a datafile with the engine's own dump.",
        "save dump snapshot write datafile export",
        "commands.htm","dump","model_loaded","d",
        "dump {path}",
        {fileParam("path","Snapshot file","Where the engine writes the datafile. "
                   "This is the runtime surface, not the source you opened.",false)});

    list << make("evolve.go","Run iterations","Evolve",
        "Run the given number of iterations of the current solver.",
        "go iterate evolve step run minimize g",
        "single.htm","g","model_loaded","g",
        "go {count}",
        {countParam("count","Iterations",
                    "How many iterations to run. The engine reports energy after each one.",
                    "10",1,100000000)});
    list.last().letterTemplate="g {count}";

    list << make("mesh.refine","Refine whole mesh","Mesh",
        "Subdivide every facet or edge of the surface once.",
        "refine subdivide r mesh whole model",
        "single.htm","r","refinement","r",
        "'r'");
    list.last().letterTemplate="r";

    list << make("evolve.scale","Set step scale","Evolve",
        "Set the current scale factor. The scale mode is left as it is: this "
        "sets the value the next iteration starts from, and in optimizing mode "
        "the line search is free to move it again.",
        "scale motion step size m",
        "syntax.htm","scale","model_loaded","",
        "set scale {value}",
        {numberParam("value","Scale",
                     "A number, or any Evolver expression that evaluates to one.",
                     "0.1")});

    // 21as: exact legacy commands; owner capabilities prevent irrelevant use.
    for(const auto &word : QStringList{"boundary_curvature","normal_curvature","mean_curvature_integral","sqgauss","conf_edge","div_normal_curvature","kusner","effective_area"}) {
        list << make("curvature."+word,word,"Analysis",
            word=="effective_area"?"Use projected star area for curvature. Enabling also enables area_normalization; disabling does not reset it.":
            word=="kusner" || word=="conf_edge"?"Choose an edge curvature formula. Either command clears the other edge formula, even when switching off.":
            word=="div_normal_curvature"?"Unavailable for evolution: the legacy engine has no force implementation.":
            "Set the legacy curvature energy switch explicitly. Values below come from the engine; named quantities use method settings.",
            word,"toggle.htm",word,"curvature_"+word,"",word+" {state}",
            {enumParam("state","State","Explicit engine switch.",{"on","off"})});
        list.last().coverageRow="toggle.curvature";
    }

    // 21au: evolution flow models. Exact engine toggles; deturck and
    // homothety on also answer the prompt that follows (evalmore.c).
    {
        const QList<std::tuple<QString,QString,QString,QString>> flows={
            {"sobolev_mode","Sobolev area mode","Unavailable in this engine: the toggle never sets the Sobolev flag.","toggle.htm"},
            {"dirichlet_mode","Dirichlet area mode","Use the Dirichlet approximation of the facet area Hessian (linear soap films). Switching on converts the model to named quantities.","toggle.htm"},
            {"deturck","DeTurck unit normal motion","Add a weighted unit normal to each vertex force. On also asks for the weight factor.","toggle.htm"},
            {"zener_drag","Zener drag","Reduce motion by the zener_coeff variable's drag (iterate.c).","toggle.htm"},
            {"pinning","Constraint pinning","Check vertices on constraints for pinning before they move.","toggle.htm"},
            {"self_similar","Self-similar motion","Add self-similar motion to squared curvature energies, scaled by self_sim_coeff.","toggle.htm"},
            {"ambient_pressure","Ambient pressure","Treat body volumes as pressure against the ambient pressure instead of constraints. Switching on recalculates energy.","toggle.htm"},
            {"volgrads_every","Volume gradients every projection","Recalculate volume gradients at every constraint projection step.","toggle.htm"},
            {"homothety","Homothety","Scale the surface after each iteration to keep the total body volume at the target. On also asks for the target size.","toggle.htm"}};
        for(const auto &[word,title,summary,page] : flows) {
            list << make("flow."+word,title+"...","Evolve",summary,
                word+" flow model evolution toggle",page,word,"flow_"+word,"",word+" {state}",
                {enumParam("state","State","Explicit engine switch.",{"on","off"})});
            list.last().coverageRow="toggle.flow_models";
            if(word=="deturck" || word=="homothety") {
                ParamSpec reply=numberParam(word=="deturck"?"weight":"target",
                    word=="deturck"?"Weight factor":"Target size",
                    "Number or expression the engine evaluates; blank keeps the current value.",
                    word=="deturck"?"1":"1");
                reply.optional=true; reply.dependsOn="state"; reply.dependsValue="on";
                reply.prompt=word=="deturck"?"Enter unit normal weight factor":"Enter target size";
                list.last().parameters << reply;
            }
        }
    }

    // 21av: numeric iteration switches and extrapolation. check_increase,
    // effective_area and metric_conversion alias evolve.check_increase,
    // curvature.effective_area and hessian.metric_convert.
    for(const auto &entry : {std::make_pair("estimate","Print the estimated and actual energy change of each iteration."),
                            std::make_pair("post_project","Project to quantity constraints after each motion."),
                            std::make_pair("normal_motion","Project vertex motion onto the surface normal."),
                            std::make_pair("old_area","Use the old effective area for area normalization of strings.")}) {
        const QString word=entry.first;
        list << make("numeric."+word,word+"...","Evolve",entry.second,
            word+" numeric iteration toggle","toggle.htm",word,"model_loaded","",word+" {state}",
            {enumParam("state","State","Explicit engine switch.",{"on","off"})});
        list.last().coverageRow="toggle.numeric";
    }
    list << make("numeric.approx_curv","Turn off approximate curvature","Evolve",
        "Switch off approximate polyhedral curvature. To switch it on, type "
        "approx_curv on at the command prompt.",
        "approx_curv approximate curvature polyhedral","toggle.htm","approx_curv",
        "numeric_approx_curv","","approx_curv off");
    list.last().coverageRow="toggle.numeric";
    list << make("analysis.extrapolate","Extrapolate energy","Analysis",
        "Print the energy at each refinement level and its Richardson extrapolation.",
        "e extrapolate refinement energy","single.htm","extrapolate","model_loaded","e","extrapolate");
    list.last().coverageRow="analysis.extrapolation"; list.last().letterTemplate="e";
    list << make("analysis.stability_test","Stability test","Analysis",
        "Find the largest eigenvalue of the mobility matrix.",
        "stability_test mobility eigenvalue","misc.htm","stability_test","stability_test","","stability_test");
    list.last().coverageRow="analysis.extrapolation";
    list << make("analysis.utest","Delaunay test","Analysis",
        "Report vertices inside the void of a simplex facet (Delaunay test).",
        "utest delaunay simplex test","misc.htm","utest","utest","","utest");
    list.last().coverageRow="analysis.extrapolation";

    // 21aw: console output switches, accumulated warnings and string
    // execution. The transcript channels stay separate (protocol v1).
    for(const auto &entry : {std::make_pair("quiet","Suppress normal command output."),
                            std::make_pair("quietgo","Suppress the per-iteration lines of g."),
                            std::make_pair("verbose","Print extra progress messages."),
                            std::make_pair("quietload","Suppress output while a datafile's read section runs."),
                            std::make_pair("break_after_warning","Stop the running command and return to the prompt after any warning (as option -y)."),
                            std::make_pair("show_all_quantities","List default (internal) quantities too, as in Q.")}) {
        const QString word=entry.first;
        list << make("output."+word,word+"...","View",entry.second,
            word+" console output toggle","toggle.htm",word,"model_loaded","",word+" {state}",
            {enumParam("state","State","Explicit engine switch.",{"on","off"})});
        list.last().coverageRow="toggle.output";
    }
    list << make("output.warning_messages","Print warning messages","View",
        "Print the warning messages the engine has accumulated.",
        "warning_messages print warnings","commands.htm","warning_messages","model_loaded","",
        "print warning_messages");
    list.last().coverageRow="toggle.output";
    list << make("program.exec","Run command text...","Scripts",
        "Run a command given as a string, through the interpreter (exec).",
        "exec execute string command","commands.htm","exec","model_loaded","","exec {command}",
        {quotedParam("command","Command text","The command, sent as an Evolver string literal.","print total_energy")});
    list.last().coverageRow="program.execute";
    {
        ParamSpec arguments; arguments.kind=ParamSpec::Text; arguments.id="arguments";
        arguments.label="Arguments"; arguments.defaultValue="total_energy";
        arguments.help="Comma-separated expressions for the format's conversions.";
        list << make("program.exec_sprintf","Run formatted command text...","Scripts",
            "Build the command with sprintf and run it (exec sprintf format, arguments).",
            "exec sprintf string builder command","commands.htm","exec","model_loaded","",
            "exec sprintf {format},{arguments}",
            {quotedParam("format","Format","A C format string, sent as an Evolver string literal.","print %.17g"),arguments});
        list.last().coverageRow="program.execute";
    }
    list << make("program.subcommand","Start a nested command prompt","Scripts",
        "Open a nested command prompt (Subcommand:). Answer it in the console; q, quit or exit returns.",
        "subcommand subshell nested prompt","commands.htm","subcommand","model_loaded","","subcommand");
    list.last().coverageRow="program.execute";

    // 21ax: breakpoints on procedure lines (debugging.htm), the Debug prompt
    // answers, abort and exprint. A Debug prompt answer is sent only while
    // the engine asks at that prompt (Shell::debugPromptProblem).
    {
        ParamSpec procedure=nameParam("procedure","Procedure","A loaded procedure or function name.","pp");
        ParamSpec line=countParam("line","Line","The line in the file that defined it; it must hold executable code.","1",1,100000000);
        list << make("debug.breakpoint","Set breakpoint...","Scripts",
            "Stop at the first instruction on a line of a loaded procedure and open the Debug prompt.",
            "breakpoint debug stop line procedure","debugging.htm","breakpoints","model_loaded","",
            "breakpoint {procedure} {line}",{procedure,line});
        list.last().coverageRow="debug.interpreter";
        list << make("debug.unset_breakpoint","Unset breakpoint...","Scripts",
            "Remove one breakpoint.","unset breakpoint debug","debugging.htm","breakpoints","unset_one_breakpoint","",
            "unset breakpoint {procedure} {line}",{procedure,line});
        list.last().coverageRow="debug.interpreter";
    }
    list << make("debug.unset_breakpoints","Unset all breakpoints","Scripts",
        "Remove every breakpoint.","unset breakpoints debug all","debugging.htm","breakpoints","model_loaded","",
        "unset breakpoints");
    list.last().coverageRow="debug.interpreter";
    list << make("debug.step","Step to next line","Scripts",
        "At the Debug prompt: continue to the next line, then stop again.",
        "n step single debug","debugging.htm","single-stepping","model_loaded","","n");
    list.last().coverageRow="debug.interpreter";
    list << make("debug.continue","Continue past breakpoint","Scripts",
        "At the Debug prompt: leave it and continue the command.",
        "q continue debug","debugging.htm","breakpoints","model_loaded","","q");
    list.last().coverageRow="debug.interpreter";
    list << make("debug.abort","Abort command","Scripts",
        "At the Debug prompt: end the whole executing command and return to the main prompt (error 3234).",
        "abort stop command debug","commands.htm","abort","model_loaded","","abort");
    list.last().coverageRow="debug.interpreter";
    list << make("debug.whereami","Show stack trace","Scripts",
        "Print the stack trace at a breakpoint.","whereami stack trace debug","commands.htm","whereami",
        "whereami","","whereami");
    list.last().coverageRow="debug.interpreter";
    // alice (alice.c): integrate a test bump over the soap-film facets; it
    // asks for the bump's center, vector and size. misc.htm#alice's text
    // describes burchard, a manual error; the command itself is alice().
    list << make("debug.alice","Smoothed curvature test...","Analysis",
        "Integrate a fourth-order test bump over the facets (Alice Underwood's smoothed curvature test). "
        "Blank replies keep the engine's current values.",
        "alice smoothed curvature test bump","misc.htm","alice","model_loaded","","alice",
        {[] { ParamSpec p; p.kind=ParamSpec::Text; p.id="center"; p.label="Center"; p.defaultValue="0 0 0";
              p.help="Space-separated numbers; blank keeps the current center."; p.optional=true;
              p.prompt="Enter center of test function"; return p; }(),
         [] { ParamSpec p; p.kind=ParamSpec::Text; p.id="vector"; p.label="Vector"; p.defaultValue="0 0 1";
              p.help="Space-separated numbers; blank keeps the current vector."; p.optional=true;
              p.prompt="Enter vector of test function"; return p; }(),
         [] { ParamSpec p; p.kind=ParamSpec::Text; p.id="size"; p.label="Characteristic size"; p.defaultValue="0.5";
              p.help="A number; blank keeps the current size."; p.optional=true;
              p.prompt="Enter characteristic size of test function"; return p; }()});
    list.last().coverageRow="debug.interpreter";
    list << make("debug.exprint","Show procedure source...","Scripts",
        "Print the original text defining a user command, including comments (exprint).",
        "exprint procedure source text","commands.htm","exprint","model_loaded","","exprint {procedure}",
        {nameParam("procedure","Procedure","A user-defined command, procedure or function name.","pp")});
    list.last().coverageRow="debug.interpreter";

    // 21ay: memory and profiling diagnostics. Each runs the engine command;
    // the summary says what it changes and what this build prints.
    for(const auto &entry : QList<std::tuple<QString,QString,QString>>{
            {"free_discards","Free deleted elements","Free the storage of deleted elements now instead of when the command completes."},
            {"dump_memlist","List memory blocks","Developer listing of the engine's allocated memory blocks. Sizes and addresses describe this process; without MEMSTRINGS no source lines are named."},
            {"flush_counts","Print internal counters","Print the internal operation counters that have become nonzero."},
            {"reset_counts","Reset internal counters","Set the internal operation counters to zero."},
            {"reorder_storage","Reorder element storage","Reorder element storage by the vertex_order_key, edge_order_key, ... extra attributes. Element order changes; selections must be captured again."},
            {"renumber_all","Renumber all elements","Reassign every element id in storage order. Ids change; earlier selections and captures are refused."}}) {
        const auto &[word,title,summary]=entry;
        list << make("diag."+word,title,"Analysis",summary,word+" memory diagnostics developer",
            "commands.htm",word,"model_loaded","",word);
        list.last().coverageRow="debug.memory";
    }
    list << make("analysis.profiling_times","Show phase times","Analysis",
        "Print elapsed times of the engine's timed phases. This build has no cycle timers and prints that profiling is not enabled.",
        "T profiling times elapsed","single.htm","T","model_loaded","T","'T'");
    list.last().coverageRow="analysis.profiling"; list.last().letterTemplate="T";
    list << make("analysis.print_profiling","Print evaluation profiling","Analysis",
        "Print the cycles spent in each expression (needs PROF_EVALS; this build prints that it is not enabled).",
        "print profiling cycles expressions","profiling.htm","profiling","model_loaded","","print profiling");
    list.last().coverageRow="analysis.profiling";
    list << make("analysis.reset_profiling","Reset profiling","Analysis",
        "Reset the expression profiling counters to zero.",
        "reset_profiling profiling reset","profiling.htm","reset_profiling","model_loaded","","reset_profiling");
    list.last().coverageRow="analysis.profiling";

    // 21az: platform and developer switches. ysmp, blas_flag and ribiere
    // alias hessian.factorizer, hessian.blas_flag and evolve.ribiere.
    for(const auto &entry : QList<std::tuple<QString,QString,QString,QString>>{
            {"big_endian","Big-endian binary output","Most significant byte first in binary_printf output. Switching on clears little_endian.","model_loaded"},
            {"little_endian","Little-endian binary output","Least significant byte first in binary_printf output. Switching on clears big_endian.","model_loaded"},
            {"debug","Parser trace (debug)","Developer: print the YACC parse trace of every command. Very verbose.","model_loaded"},
            {"itdebug","Iteration debugging","Developer: print debugging information during g.","model_loaded"},
            {"memdebug","Memory debugging","Developer: memory usage statistics in c, and allocation messages on some systems.","model_loaded"},
            {"assume_oriented","Assume oriented surface","Let squared mean curvature routines assume a locally consistently oriented surface.","model_loaded"},
            {"autorecalc","Automatic recalculation","Recalculate at the end of a command that changes surface data, such as set facet tension. On after every load.","model_loaded"},
            {"mpi_debug","MPI debugging","MPI build only: debugging messages of the MPI tasks.","mpi"}}) {
        const auto &[word,title,summary,capability]=entry;
        list << make("platform."+word,title+"...","Analysis",summary,word+" platform developer toggle",
            "toggle.htm",word,capability,"",word+" {state}",
            {enumParam("state","State","Explicit engine switch.",{"on","off"})});
        list.last().coverageRow="toggle.platform_debug";
    }

    // 21ak: automatic topology changes. Enabling autopop itself can pop.
    for(const auto &entry : {std::make_pair("autopop","Automatic popping"),
                            std::make_pair("autopop_quartic","Quartic autopop threshold"),
                            std::make_pair("autochop","Automatic edge chopping")}) {
        const QString word=entry.first;
        list << make("evolve."+word,entry.second,"Evolve",
            word=="autopop"?
                "Automatically delete short edges/facets and pop improper vertices. Enabling also immediately examines vertices for popping. Use a fixed scale; this control does not change scale mode.":
            word=="autopop_quartic"?
                "Use the fourth-derivative threshold for autopop. This does not enable autopop or change scale.":
                "Automatically bisect long edges during evolution. Set a positive chop length separately; this control preserves the stored length.",
            word,"toggle.htm",word,"model_loaded","",word+" {state}",
            {enumParam("state","Setting","Explicit on or off.",{"on","off"})});
        list.last().coverageRow="evolve.autopop_chop";
    }
    list << make("evolve.autochop_length","Set automatic chop length...","Evolve",
        "Assign the cutoff without enabling autochop. Whole-model refinement may halve this engine-owned length; published state follows that change.",
        "autochop length cutoff","toggle.htm","autochop_length","model_loaded","",
        "autochop := {value}",
        {numberParam("value","Chop length","Positive number or expression, evaluated by the engine. Assignment does not enable autochop.","0.3")});
    list.last().coverageRow="evolve.autopop_chop";

    // 21ak1: engine-owned topology modifiers, including coupled flags.
    list << make("evolve.immediate_autopop","Pop immediately when found","Evolve",
        "Delete short edges or small facets immediately when detected during autopop. This modifier does not enable autopop.",
        "immediate_autopop","toggle.htm","immediate_autopop","model_loaded","","immediate_autopop {state}",
        {enumParam("state","Setting","Explicit on or off.",{"on","off"})});
    list.last().coverageRow="toggle.topology";
    list << make("evolve.star_finagling","Rearrange neighbours to allow deletion","Evolve",
        "Enable extra configuration detection when deleting edges or facets; consult the manual for the topology effects.",
        "star_finagling","toggle.htm","star_finagling","model_loaded","","star_finagling {state}",
        {enumParam("state","Setting","Explicit on or off.",{"on","off"})});
    list.last().coverageRow="toggle.topology";
    list << make("evolve.force_deletion","Force edge and facet deletion","Evolve",
        "Allow edge/facet deletion even when the engine considers the configuration unsuitable. This can change topology.",
        "force_deletion","toggle.htm","force_deletion","model_loaded","","force_deletion {state}",
        {enumParam("state","Setting","Explicit on or off.",{"on","off"})});
    list.last().coverageRow="toggle.topology";
    list << make("evolve.pop_disjoin","Separate films when popping","Evolve",
        "Prefer disjoined films when popping. Enabling clears pop_enjoin in the engine.",
        "pop_disjoin","toggle.htm","pop_disjoin","model_loaded","","pop_disjoin {state}",
        {enumParam("state","Setting","Explicit on or off.",{"on","off"})});
    list.last().coverageRow="toggle.topology";
    list << make("evolve.pop_enjoin","Join cones when popping","Evolve",
        "Prefer a neck between distinct cones. Enabling clears pop_disjoin in the engine.",
        "pop_enjoin","toggle.htm","pop_enjoin","model_loaded","","pop_enjoin {state}",
        {enumParam("state","Setting","Explicit on or off.",{"on","off"})});
    list.last().coverageRow="toggle.topology";
    list << make("evolve.pop_to_edge","Pop prism cone to edge","Evolve",
        "Prefer an edge for a triangular prism cone. Enabling clears pop_to_face in the engine.",
        "pop_to_edge","toggle.htm","pop_to_edge","model_loaded","","pop_to_edge {state}",
        {enumParam("state","Setting","Explicit on or off.",{"on","off"})});
    list.last().coverageRow="toggle.topology";
    list << make("evolve.pop_to_face","Pop prism cone to face","Evolve",
        "Prefer a facet for a triangular prism cone. Enabling clears pop_to_edge in the engine.",
        "pop_to_face","toggle.htm","pop_to_face","model_loaded","","pop_to_face {state}",
        {enumParam("state","Setting","Explicit on or off.",{"on","off"})});
    list.last().coverageRow="toggle.topology";
    list << make("evolve.kraynikpopvertex","Kraynik vertex popping","Evolve",
        "Use special 3D popping for the six-edge nine-facet vertex configuration.",
        "kraynikpopvertex","toggle.htm","kraynikpopvertex","model_loaded","","kraynikpopvertex {state}",
        {enumParam("state","Setting","Explicit on or off.",{"on","off"})});
    list.last().coverageRow="toggle.topology";
    list << make("evolve.kraynikpopedge","Kraynik edge popping","Evolve",
        "Use facet edge_pop_attribute values to guide edge popping, otherwise use regular popping. Declare and assign the attribute in the model.",
        "kraynikpopedge","toggle.htm","kraynikpopedge","model_loaded","","kraynikpopedge {state}",
        {enumParam("state","Setting","Explicit on or off.",{"on","off"})});
    list.last().coverageRow="toggle.topology";
}

void registerSolver(QList<ActionSpec> &list)
{
    // ---- phase 13: first-order solver and scale settings ------------------
    // Each control sends the command that changes exactly the setting it
    // names, so pressing one can never quietly move another. Second-order and
    // Hessian settings are deliberately absent: they are phase 16.
    list << make("evolve.optimize","Optimize step scale up to a limit","Evolve",
        "Put the scale in optimizing mode and set its upper bound. Optimizing "
        "mode line-searches along the gradient each iteration.",
        "optimize optimise scale bound line search maxscale scale_limit",
        "commands.htm","optimize","model_loaded","",
        "optimize {bound}",
        {numberParam("bound","Scale bound",
                     "The upper limit the line search may raise the scale to. "
                     "Evolver's default is 1.","1")});

    list << make("evolve.move","Move along previous direction...","Evolve",
        "Move by the given step along the previous gradient or Hessian direction. Scale is unchanged; a negative step cannot undo constraint projections.",
        "move explicit motion stepsize", "commands.htm","move","model_loaded","", "move {step}",
        {numberParam("step","Step size","Number or expression; first establish a direction with a gradient or Hessian step.","0.01")});
    list.last().coverageRow="evolve.optimize";
    list << make("evolve.recalc","Recalculate energy and constraints","Evolve",
        "Explicitly recalculate after edits that leave energy stale. Refreshing this panel never runs recalc.",
        "recalc recalculate energy constraints", "commands.htm","recalc","model_loaded","", "recalc");
    list.last().coverageRow="evolve.optimize";
    list << make("evolve.pause","Pause at the prompt","Evolve",
        "Wait at the engine prompt. Send an empty reply to continue or b to break; the GUI does not automatically resume.",
        "pause return break", "commands.htm","pause","model_loaded","", "pause");
    list.last().coverageRow="evolve.optimize";
    list << make("evolve.notch","Notch high-curvature edges...","Evolve",
        "Refine adjacent facets at edges above the dihedral-angle threshold. Follow with equiangulation when appropriate.",
        "notch curvature refine", "commands.htm","notch","notching","", "notch {angle}",
        {numberParam("angle","Maximum angle","Positive angle in radians; expressions are evaluated by the engine.","0.5")});
    list.last().coverageRow="evolve.optimize";
    list << make("evolve.burchard","Burchard scale ramp...","Evolve",
        "Run the legacy scale ramp from the current scale, then restore its original value and mode. Set a small starting scale first. Stop does not end this legacy loop early; recovery errors can leave the ramp scale in place.",
        "burchard ramp scale iterations", "misc.htm","burchard","model_loaded","", "burchard {steps}",
        {countParam("steps","Steps","Limited to 46340 to keep the legacy integer square in range.","5",1,46340)});
    list.last().coverageRow="evolve.optimize";

    list << make("evolve.fix_scale","Keep the step scale fixed","Evolve",
        "Turn optimizing mode off, so each iteration moves by exactly the "
        "current scale factor instead of line-searching for one.",
        "fixed scale optimize off motion constant step",
        "commands.htm","optimize","model_loaded","",
        "optimize off");

    list << make("evolve.scale_limit","Set largest step scale","Evolve",
        "Set the upper bound on the scale factor without changing the scale "
        "mode.",
        "scale_limit bound maxscale upper limit",
        "datafile.htm","scale_limit","model_loaded","",
        "scale_limit := {value}",
        {numberParam("value","Scale bound",
                     "The upper limit on the scale factor. A number or an "
                     "expression.","1")});

    list << make("evolve.scale_scale","Set step multiplier","Evolve",
        "Set the over-relaxation factor the actual move is multiplied by: "
        "iterate() moves the vertices by scale_scale times the scale.",
        "scale_scale over-relaxation multiplier relax",
        "syntax.htm","scale_scale","model_loaded","",
        "scale_scale := {value}",
        {numberParam("value","Multiplier",
                     "Evolver's default is 1. A number or an expression.","1")});

    list << make("evolve.conjugate_gradient","Conjugate gradient","Evolve",
        "Turn conjugate gradient on or off. Turning it on also restarts its "
        "direction history.",
        "conjugate gradient conj_grad cg U",
        "toggle.htm","conj_grad","model_loaded","",
        "conj_grad {state}",
        {enumParam("state","Conjugate gradient",
                   "Whether the solver uses conjugate gradient directions.",
                   {"on","off"})});

    list << make("evolve.ribiere","Polak-Ribiere conjugate gradient","Evolve",
        "Choose the Polak-Ribiere form of the conjugate gradient coefficient. "
        "It handles restarts better than the Fletcher-Reeves form.",
        "ribiere polak fletcher reeves conjugate gradient gamma",
        "toggle.htm","ribiere","model_loaded","",
        "ribiere {state}",
        {enumParam("state","Polak-Ribiere",
                   "Whether the Polak-Ribiere coefficient is used.",
                   {"on","off"})});

    list << make("evolve.check_increase","Reject steps that raise energy","Evolve",
        "When on, a move that would raise the total energy is refused and the "
        "coordinates are restored.",
        "check_increase increase guard blowup safety energy",
        "toggle.htm","check_increase","model_loaded","",
        "check_increase {state}",
        {enumParam("state","Increase check",
                   "Whether a move that raises the energy is refused.",
                   {"on","off"})});

    list << make("evolve.normalize_force","Normalize force by area","Evolve",
        "Normalize the force at each vertex by the area around it, which turns "
        "iteration into motion by mean curvature.",
        "area_normalization mean curvature normalize force a",
        "toggle.htm","area_normalization","model_loaded","",
        "area_normalization {state}",
        {enumParam("state","Area normalization",
                   "Whether the force is normalized by surrounding area.",
                   {"on","off"})});

    list << make("evolve.jiggle","Jiggle each iteration","Evolve",
        "Randomly perturb the vertices after every move, at the jiggle "
        "temperature, to shake a surface out of a local minimum.",
        "jiggle random perturb temperature anneal j",
        "toggle.htm","jiggle","model_loaded","",
        "jiggle {state}",
        {enumParam("state","Jiggle","Whether each move is followed by a jiggle.",
                   {"on","off"})});

    list << make("evolve.jiggle_once","Jiggle once...","Evolve",
        "Perturb free vertices once and recalculate energy. Blank temperature keeps the engine default.",
        "j jiggle once random perturb", "single.htm","j","model_loaded","j","'j'",
        {numberParam("temperature","Temperature","Number or expression; blank keeps the current temperature.","0.05")});
    list.last().parameters[0].optional=true;
    list.last().parameters[0].prompt="Enter temperature for jiggling";
    list.last().coverageRow="evolve.jiggle";
    list << make("evolve.longj","Long-wavelength jiggle...","Evolve",
        "Move free vertices by amplitude times sin(position dot wave vector + phase). "
        "Blank fields retain engine defaults; r chooses random values. Energy is refreshed by the next evolution or Recalculate operation.",
        "longj jiggle wavelength perturb", "commands.htm","longj","model_loaded","","longj",
        {numberParam("wave","Wave vector","Space-separated numeric components, blank for default, or r for random.","1 0 0"),
         countParam("seed","Random wave seed","0 keeps the C random generator state; positive values seed it.","123",0,2147483647),
         numberParam("phase","Phase","Numeric radians, blank for default, or r for random.","0"),
         numberParam("amplitude","Amplitude vector","Space-separated numeric components, blank for default, or r for random.","0.01 0 0")});
    list.last().coverageRow="evolve.jiggle";
    for(auto &p : list.last().parameters) if(p.id!="seed") { p.kind=ParamSpec::Text; p.optional=true; }
    list.last().parameters[1].dependsOn="wave";
    list.last().parameters[1].dependsValue="r";
    list.last().parameters[0].prompt="Enter wave vector";
    list.last().parameters[1].prompt="Enter wave vector"; // The engine repeats it for the seed.
    list.last().parameters[2].prompt="Enter phase";
    list.last().parameters[3].prompt="Enter amplitude";

    list << make("evolve.jiggle_temperature","Set jiggle temperature","Evolve",
        "Set the amplitude used when vertices are jiggled.",
        "jiggle_temperature temperature amplitude random",
        "syntax.htm","jiggle_temperature","model_loaded","",
        "jiggle_temperature := {value}",
        {numberParam("value","Temperature",
                     "The jiggle amplitude. A number or an expression.","0.05")});

    list << make("evolve.runge_kutta","Runge-Kutta motion","Evolve",
        "Use the Runge-Kutta integrator for the motion. It applies only to a "
        "fixed scale, so fix the scale first.",
        "runge_kutta runge kutta integrator time step motion",
        "toggle.htm","runge_kutta","model_loaded","",
        "runge_kutta {state}",
        {enumParam("state","Runge-Kutta","Whether motion uses Runge-Kutta.",
                   {"on","off"})});

    list << make("evolve.diffusion","Diffusion","Evolve",
        "Turn the diffusion step on or off. It runs before the force "
        "calculation in each iteration.",
        "diffusion diffuse coefficient smoothing",
        "iterate.htm","diffusion","model_loaded","",
        "diffusion {state}",
        {enumParam("state","Diffusion","Whether each iteration diffuses first.",
                   {"on","off"})});

    list << make("evolve.diffusion_coefficient","Set diffusion coefficient","Evolve",
        "Set the coefficient the diffusion step uses.",
        "diffusion_coeff diffusion coefficient constant",
        "iterate.htm","diffusion_coeff","model_loaded","",
        "diffusion_coeff := {value}",
        {numberParam("value","Coefficient",
                     "The diffusion coefficient. A number or an expression.",
                     "1")});

    // Convergence stopping. The threshold is evaluated by the interpreter
    // itself, in an ordinary DO ... WHILE loop of plain single iterations, so
    // the GUI neither schedules the solver nor decides when it has converged.
    // One plain 'g' per pass is used rather than 'g' 1, because a cancelled
    // 'g' 1 clears the break flag as it leaves its repetition and the loop
    // would carry on: with a plain 'g' the break reaches the loop and Stop
    // ends the run at the engine's own safe point.
    list << make("evolve.converge","Run to convergence...","Evolve",
        "Iterate until the total energy changes by less than a threshold, or "
        "until an iteration limit, whichever comes first. The engine evaluates "
        "the test; Stop ends it at the next safe point.",
        "converge convergence threshold tolerance until residual stop energy",
        "commands.htm","do","model_loaded","",
        "{ gui_converge_previous := 0; gui_converge_steps := 0; "
        "do { gui_converge_previous := total_energy; 'g'; "
        "gui_converge_steps := gui_converge_steps + 1 } "
        "while (gui_converge_steps < {limit} and "
        "abs(gui_converge_previous - total_energy) > {tolerance} and "
        "breakflag == 0) }",
        {numberParam("tolerance","Energy change below",
                     "Stop once one iteration changes the total energy by less "
                     "than this. A number or an expression.","1e-8"),
         countParam("limit","Iteration limit",
                    "Never run more iterations than this, however the energy "
                    "behaves.","200",1,100000000)});

    list << make("evolve.gravity","Set gravity constant","Evolve",
        "Set the gravitational constant and recalculate. Zero turns gravity off; any nonzero value turns it on.",
        "gravity constant G weight",
        "toggle.htm","gravity","gravity","G",
        "{ gravity_constant := {value}; recalc }",
        {numberParam("value","Gravity constant",
                     "A number, or any Evolver expression that evaluates to one.",
                     "1")});
    list.last().letterTemplate="G {value}";

    list << make("evolve.gravity_toggle","Turn gravity on or off...","Evolve",
        "Include or exclude gravitational energy, keeping the stored constant. Uses the engine's gravity toggle and recalculation.",
        "gravity on off weight", "toggle.htm","gravity","gravity","",
        "gravity {state}",
        {enumParam("state","Gravity","Keep the stored constant and choose whether gravitational energy is included.",{"on","off"})});
    list.last().coverageRow="evolve.gravity";
    list << make("evolve.gravity_prompt","Set gravity by prompt...","Evolve",
        "Run built-in G with its constant prompt. Zero turns gravity off, nonzero turns it on; blank keeps the current setting. Recalculates energy.",
        "G gravity constant prompt", "single.htm","G","gravity","G","'G'",
        {numberParam("value","Gravity constant","Number or expression; zero for off, blank to keep the current setting.","1")});
    list.last().coverageRow="evolve.gravity";
    list.last().parameters[0].optional=true;
    list.last().parameters[0].prompt="Enter new constant (0 for OFF)";
    list << make("evolve.gravity_assign","Set gravity by expression...","Evolve",
        "Assign the engine variable directly. Zero turns gravity off, a nonzero value turns it on, and the engine recalculates energy.",
        "gravity_constant gravity variable assign", "syntax.htm","gravity_constant","gravity","",
        "gravity_constant := {value}",
        {numberParam("value","Gravity constant","Number or expression.","1")});
    list.last().coverageRow="evolve.gravity";

    list << make("mesh.weed","Delete short edges","Mesh",
        "Remove edges shorter than the given length.",
        "edgeweed weed short edges delete t",
        "commands.htm","edgeweed","model_loaded","t",
        "edgeweed {minlength}",
        {numberParam("minlength","Minimum length",
                     "Edges shorter than this are removed. A number or an expression.",
                     "0.05")});
    list.last().letterTemplate="t {minlength}";

    list << make("mesh.average","Average all vertices","Mesh",
        "Move every vertex to the average of its neighbours, in one "
        "simultaneous sweep that keeps the volumes on both sides of the "
        "surface. This is the whole-model operation; the selection-scoped "
        "form visits its vertices one at a time and is a different "
        "calculation, not a restriction of this one.",
        "vertex average smooth V whole model",
        "single.htm","V","vertex_averaging","V",
        "'V'");
    list.last().letterTemplate="V";

    list << make("analysis.element_lists","List elements","Analysis",
        "Print the selected elements and their attributes to the console.",
        "list elements print show table",
        "commands.htm","list","model_loaded","",
        "list {selector}",
        {selectorParam("selector","Elements",
                       "An element generator, for example `edges`, "
                       "`facets where color == 1`, or `body[1]`.",
                       "vertices")});

    // 21ap: named reports are separate actions, with their own manual sections.
    list << make("analysis.list_attributes","List attributes","Analysis",
        "Print the extra attributes of each element type, including the "
        "variable-size built-in attributes currently in use. Fixed-size "
        "attributes such as color and fixedness are not listed.",
        "list attributes extra coordinates parameters forces velocities",
        "commands.htm","list attributes","model_loaded","","list attributes");
    list.last().coverageRow="analysis.element_lists";
    list << make("analysis.list_procedures","List procedures","Analysis",
        "Print the names of the current user-defined commands and procedures.",
        "list procedures user defined commands functions names",
        "commands.htm","list procedures","model_loaded","","list procedures");
    list.last().coverageRow="analysis.element_lists";

    list << make("analysis.information","Report energy and model information","Analysis",
        "Print built-in i information, including stored total energy and area. Does not recalculate.",
        "i information energy area", "single.htm","i","model_loaded","i","'i'");
    list.last().coverageRow="analysis.energy_force"; list.last().letterTemplate="i";
    list << make("analysis.force_dump","Dump vertex forces...","Analysis",
        "Run built-in E and reply with the output filename. Writes stored forces, without recalculation; overwrites that file.",
        "E force energy gradient dump", "single.htm","E","vertex_force_dump","E","'E'",
        {fileParam("path","Force dump file","Output filename for the engine's E prompt. An existing file is overwritten.",false)});
    list.last().coverageRow="analysis.energy_force";
    list.last().parameters[0].prompt="Enter name of dump file:";
    for(const auto &attribute : QStringList{"mean_curvature","vertexnormal"}) {
        ParamSpec vertex; vertex.id="operand"; vertex.label="Selected vertex";
        vertex.kind=ParamSpec::SelectedElement; vertex.choices={"vertex"};
        vertex.help="Capture a vertex confirmed by the engine. A later revision requires capturing again.";
        list << make("analysis."+attribute,"Inspect vertex "+attribute+"...","Analysis",
            "Explicitly evaluate the vertex attribute through the interpreter and show its printed digits in the Selection inspector. Model expressions may be evaluated; this is never part of an automatic refresh.",
            attribute+" energy force normal curvature vertex", "elements.htm",attribute,
            attribute=="mean_curvature"?"vertex_mean_curvature":"model_loaded","",
            "print vertex[{operand}]."+attribute,{vertex});
        list.last().coverageRow="analysis.energy_force";
    }

    // 21ar: geometry attributes are explicit interpreter reads.
    for(const auto &attribute : QStringList{"mid_edge","mid_facet","midv","tetra_point","triple_point","axial_point","dihedral","sqcurve"}) {
        ParamSpec operand; operand.id="operand"; operand.label="Selected element";
        operand.kind=ParamSpec::SelectedElement;
        operand.choices=attribute=="midv"?QStringList{"edge"}:
            attribute=="dihedral"?QStringList{"vertex","edge"}:QStringList{"vertex"};
        operand.help="Capture a confirmed element. midv requires a quadratic edge; dihedral requires a soap-film edge or string vertex. Capture again after a revision.";
        list << make("analysis."+attribute,"Inspect element "+attribute+"...","Analysis",
            "Explicitly print the captured geometry attribute in Selection. mid_edge/mid_facet identify control points; midv prints a vertex ID. sqcurve uses the engine's squared mean curvature routine (not star-method curvature). No automatic evaluation.",
            attribute+" geometry query","elements.htm",attribute,"model_loaded","",
            "print "+(operand.choices.size()==1?operand.choices.first()+"[{operand}]":QString("{operand}"))+"."+attribute,{operand});
        list.last().coverageRow="analysis.geometry_queries";
    }

    // 21aq: explicit information reports and expression values.
    for(const auto &item : QList<QStringList>{
        {"history","Command history","commands.htm","history","history"},
        {"topinfo","Datafile header","commands.htm","list topinfo","list topinfo"},
        {"bottominfo","Definitions and toggle states","commands.htm","list bottominfo","list bottominfo"},
        {"datafilename","Current datafile name","syntax.htm","datafilename","print datafilename"},
        {"date_and_time","Current engine date and time","syntax.htm","date_and_time","print date_and_time"}}) {
        list << make("analysis."+item[0],item[1],"Analysis",
            "Print the engine's current information in the Console. Read explicitly; date and time changes with the clock and history reflects commands already executed.",
            item[0]+" information query",item[2],item[3],"model_loaded","",item[4]);
        list.last().coverageRow="analysis.info_queries";
    }
    for(const auto &attribute : QStringList{"length","area","valence","oid"}) {
        ParamSpec operand; operand.id="operand"; operand.label="Selected element";
        operand.kind=ParamSpec::SelectedElement;
        operand.orientedReference=attribute=="oid";
        operand.choices=attribute=="length"?QStringList{"edge"}:
            attribute=="area"?QStringList{"facet"}:
            attribute=="valence"?QStringList{"vertex","edge","facet","body"}:
                QStringList{"vertex","edge","facet","body","facetedge"};
        operand.help="Capture a confirmed element. Valence is unavailable on facetedges (engine internal error 1298). A later revision requires capturing again.";
        list << make("analysis."+attribute,"Inspect element "+attribute+"...","Analysis",
            "Explicitly print the captured element's expression value and show its exact digits in Selection. No automatic evaluation.",
            attribute+" information element query","elements.htm",
            attribute=="length"?"edge length":attribute=="area"?"facet area":
                attribute=="valence"?"vertex valence":"oid","model_loaded","",
            "print "+(operand.choices.size()==1?operand.choices.first()+"[{operand}]":QString("{operand}"))+"."+attribute,{operand});
        list.last().coverageRow="analysis.info_queries";
    }
    list << make("analysis.total","Print named quantity total...","Analysis",
        "Print total name, the expression alias of a named quantity's value. Choose a published quantity; this does not recalculate it.",
        "total quantity value information","quants.htm","total","named_quantities","",
        "print total {name}",{nameParam("name","Quantity","Published quantity name.","quantity_name")});
    list.last().coverageRow="analysis.info_queries";

    list << make("analysis.volumes","Show body volumes","Analysis",
        "Print each body's volume, target and pressure.",
        "volume body pressure show_vol v",
        "single.htm","v","body_volumes","v",
        "show_vol");
    list.last().letterTemplate="v";

    list << make("analysis.consistency","Consistency check","Analysis",
        "Run the engine's internal consistency check on the surface.",
        "check consistency verify topology",
        "single.htm","check","model_loaded","",
        "check");
}

void registerAnalysis(QList<ActionSpec> &list)
{
    // ---- phase 16: quantities and second-order analysis ------------------
    list << make("quantity.modulus","Set quantity modulus...","Quantities",
        "Set the multiplier on a named quantity.",
        "quantity modulus multiplier energy", "quants.htm","quantity modulus",
        "named_quantities","", "set {name} modulus {value}",
        {nameParam("name","Quantity","A quantity name published by the engine.","quantity_name"),
         numberParam("value","Modulus","A number or Evolver expression.","1")});
    list << make("quantity.target","Set quantity target...","Quantities",
        "Set the target of a fixed named quantity.",
        "quantity target fixed constraint", "quants.htm","quantity target",
        "named_quantities","", "set {name} target {value}",
        {nameParam("name","Quantity","A fixed quantity name.","quantity_name"),
         numberParam("value","Target","A number or Evolver expression.","1")});
    list << make("quantity.tolerance","Set quantity tolerance...","Quantities",
        "Set the tolerance of a fixed named quantity.",
        "quantity tolerance fixed constraint", "quants.htm","quantity tolerance",
        "named_quantities","", "set {name} tolerance {value}",
        {nameParam("name","Quantity","A fixed quantity name.","quantity_name"),
         numberParam("value","Tolerance","A nonnegative Evolver expression.","1e-6")});
    list << make("quantity.volconst","Set quantity volume constant...","Quantities",
        "Set the additive constant on a named quantity.",
        "quantity volconst constant", "quants.htm","quantity volconst",
        "named_quantities","", "set {name} volconst {value}",
        {nameParam("name","Quantity","A quantity name.","quantity_name"),
         numberParam("value","Volume constant","A number or Evolver expression.","0")});
    list << make("quantity.method_modulus","Set method-instance modulus...","Quantities",
        "Set the multiplier on an existing named method instance.",
        "method instance modulus multiplier", "commands.htm","set",
        "method_instances","", "set {name} modulus {value}",
        {nameParam("name","Method instance","A method-instance name published by the engine.","method_name"),
         numberParam("value","Modulus","A number or Evolver expression.","1")});

    // 21ao: runtime quantity tools. The Q report, the declaration listings
    // (which print ignore_constraints and ignore_fixed), on_quantity and
    // on_method_instance element queries, convert_to_quantities and showq.
    // Quantity names are checked against the published list (Shell::
    // quantityToolProblem); a form shows the published value it reports.
    list << make("analysis.quantity_report","Report quantities","Analysis",
        "Print the current value of every named quantity and attached method "
        "instance. Internal quantities appear only with show_all_quantities on.",
        "Q quantities report method instances values","single.htm","Q","model_loaded","Q","'Q'");
    list.last().letterTemplate="Q";
    list.last().coverageRow="analysis.quantities";
    list << make("analysis.list_quantity","List quantity declaration...","Analysis",
        "Print one named quantity's declaration as the engine holds it: type, "
        "methods and their ignore_constraints and ignore_fixed options.",
        "list quantity declaration method ignore_constraints ignore_fixed","commands.htm","list",
        "named_quantities","","list quantity {name}",
        {nameParam("name","Quantity","A quantity name published by the engine.","quantity_name")});
    list.last().coverageRow="analysis.quantities";
    list << make("analysis.list_method_instance","List method instance declaration...","Analysis",
        "Print one method instance's declaration: method, modulus and its "
        "ignore_constraints and ignore_fixed options.",
        "list method_instance declaration ignore_constraints ignore_fixed","commands.htm","list",
        "method_instances","","list method_instance {name}",
        {nameParam("name","Method instance","A method-instance name; instances "
                   "attached to a quantity are published.","method_name")});
    list.last().coverageRow="model.quantity_conversion";
    for(const auto &word : QStringList{"on_quantity","on_method_instance"}) {
        const bool quantity=word=="on_quantity";
        QList<ParamSpec> p;
        p << enumParam("element","Elements","The element type to test. Facetedges are "
            "not offered: a facetedge on_quantity ends the CLI.",{"vertices","edges","facets"});
        p << nameParam("name",quantity?"Quantity":"Method instance",quantity?
            "A quantity name published by the engine.":"A method-instance name; instances "
            "attached to a quantity are published.",quantity?"quantity_name":"method_name");
        p << enumParam("test","Test",quantity?"Elements on any of the quantity's method "
            "instances, or the others. Global instances apply to no element in particular.":
            "Elements the instance applies to, or the others.",{"contributes","does not contribute"});
        list << make("analysis."+word,quantity?"List elements on quantity...":
                "List elements on method instance...","Analysis",
            quantity?"List the elements that contribute to a named quantity (on_quantity).":
                "List the elements that contribute to a named method instance (on_method_instance).",
            word+" list elements contribute quantity method instance",
            "elements.htm",word,quantity?"named_quantities":"method_instances","",
            "list {element} where {test}"+word+" {name}",p);
        list.last().coverageRow="analysis.quantities";
    }
    list << make("model.convert_to_quantities","Convert to named quantities","Model",
        "Convert old-style energies, areas and volumes to named quantities and "
        "method instances, as -q or the everything_quantities datafile keyword "
        "would at load. It cannot be undone except by reloading.",
        "convert_to_quantities everything_quantities named quantities -q",
        "toggle.htm","convert_to_quantities","model_loaded","","convert_to_quantities");
    list.last().coverageRow="model.quantity_conversion";
    list << make("display.showq","Refresh the display","View",
        "Display the surface without entering Graphics command: the engine "
        "publishes the snapshot and returns to the main prompt.",
        "showq show display graphics snapshot","commands.htm","showq","model_loaded","","showq");
    list.last().coverageRow="analysis.quantities";
    {
        QList<ParamSpec> parameters={countParam("enabled","Show","Show or hide the sampled constraint surfaces.","1",0,1),countParam("resolution","Resolution","Even number of grid cells per axis.","32",16,64),countParam("clip","Clip constraint","-1 for every one-sided constraint that the mesh satisfies, zero for none; otherwise the constraint number plus one.","0",-1,1000000),countParam("refresh","Refresh","Explicit preview refresh serial.","0",0,1000000000)};
        QString command="{\ndefine gui_constraint_view real[10];\ndefine gui_constraint_numbers integer[16];\ngui_constraint_view[1]:={enabled};\ngui_constraint_view[2]:={resolution};\n";
        for(int i=0;i<6;++i) {
            parameters<<numberParam("b"+QString::number(i),"Bound "+QString::number(i+1),"Sampling bounds; all zero selects the automatic box.","0");
            command+="gui_constraint_view["+QString::number(i+3)+"]:={b"+QString::number(i)+"};\n";
        }
        command+="gui_constraint_view[9]:={clip};\ngui_constraint_view[10]:={refresh};\n";
        for(int i=0;i<16;++i) {
            parameters<<countParam("n"+QString::number(i),"Constraint "+QString::number(i+1),"Zero for none; otherwise the constraint number plus one.","0",0,1000000);
            command+="gui_constraint_numbers["+QString::number(i+1)+"]:={n"+QString::number(i)+"};\n";
        }
        command+="showq;\n}";
        list<<make("display.constraints","Constraint surfaces…","View","Show the engine-sampled tank, vanes and other constraint surfaces.","constraints tank vanes walls obstacles surfaces transparency wireframe","commands.htm","showq","constraint_surfaces","",command,parameters);
        list.last().coverageRow="display.constraints";
    }
    list << make("analysis.hessian","Hessian step","Analysis",
        "Take one Newton step using the engine's energy Hessian.",
        "hessian newton second order", "commands.htm","hessian command",
        "hessian","", "hessian");
    list << make("analysis.hessian_seek","Hessian step with line search...","Analysis",
        "Seek along the Newton direction with an upper step bound.",
        "hessian seek newton second order", "commands.htm","hessian_seek",
        "hessian","", "hessian_seek {maxscale}",
        {numberParam("maxscale","Maximum scale","Upper bound for the line search.","1")});
    list << make("analysis.solve","Solve to equilibrium...","Analysis",
        "Move the surface to an equilibrium with Newton steps and check that it is stable. "
        "Gradient steps are taken where Newton steps do not work.",
        "solve newton equilibrium converge minimum hessian stable", "commands.htm","solve",
        "hessian","", "solve {steps}",
        {countParam("steps","Step limit","The most steps to take; blank for the engine's 50.","",1,1000000)});
    list.last().parameters[0].optional=true;
    list << make("analysis.eigenprobe","Eigenvalue probe...","Analysis",
        "Report Hessian inertia around a probe value.",
        "eigenprobe inertia stability hessian", "commands.htm","eigenprobe",
        "hessian","", "eigenprobe {probe}",
        {numberParam("probe","Probe value","Shift at which inertia is counted.","0")});
    list << make("analysis.ritz","Ritz eigenvalues...","Analysis",
        "Find Hessian eigenvalues near a shift with Ritz iteration.",
        "ritz eigenvalues hessian spectrum", "commands.htm","ritz",
        "hessian","", "ritz({shift},{count})",
        {numberParam("shift","Shift","Spectral shift.","0"),
         countParam("count","Eigenvalues","Subspace dimension.","5",1,1000)});
    list << make("analysis.histogram","Histogram...","Analysis",
        "Print a 20-bin histogram over an element generator.",
        "histogram distribution elements expression", "commands.htm","histogram",
        "histograms","", "{mode}({selector},{expression})",
        {enumParam("mode","Scale","Linear or logarithmic bins.",{"histogram","loghistogram"}),
         selectorParam("selector","Elements","The element generator.","edges"),
         elementNumberParam("expression","Value","Expression evaluated on each generated element.","length","selector")});

    const QList<QPair<QString,QString>> hessianToggles={
        {"normal","hessian_normal"},{"normal_one","hessian_normal_one"},
        {"normal_perp","hessian_normal_perp"},{"double_normal","hessian_double_normal"},
        {"special_normal","hessian_special_normal"},{"finite_difference","hessian_diff"},
        {"quiet","hessian_quiet"},{"linear_metric","linear_metric"},
        {"inverse_metric","h_inverse_metric"},{"quantities_only","quantities_only"},
        {"bunch_kaufman","bunch_kaufman"},{"squared_gradient","squared_gradient"},
        {"force_positive_definite","force_pos_def"},
        {"sparse_constraints","sparse_constraints"},
        {"function_quantity_sparse","function_quantity_sparse"}};
    for(const auto &item : hessianToggles)
        list << make("hessian."+item.first,"Set "+item.second+"...","Analysis",
            "Change the engine's "+item.second+" second-order setting.",
            item.second+" hessian setting",
            (item.first=="inverse_metric" || item.first=="force_positive_definite")?
                "misc.htm":"toggle.htm",item.second,
            "hessian","", item.second+" {state}",
            {enumParam("state","State","The engine toggle state.",{"on","off"})});
    list << make("hessian.augmented","Augmented constraint Hessian...","Analysis",
        "Choose whether global constraints use the augmented Hessian form.",
        "augmented hessian constraints", "toggle.htm","augmented_hessian",
        "hessian","", "augmented_hessian {state}",
        {enumParam("state","State","Explicitly enable or disable the augmented form.",{"on","off"})});
    list << make("hessian.epsilon","Set factoring cutoff...","Analysis",
        "Set the diagonal cutoff used while factoring a Hessian.",
        "hessian epsilon pivot cutoff", "syntax.htm","hessian_epsilon",
        "hessian","", "hessian_epsilon := {value}",
        {numberParam("value","Epsilon","A nonnegative Evolver expression.","1e-10")});
    list << make("hessian.slant_cutoff","Set slanted normal cutoff...","Analysis",
        "Set the constrained-vertex slant cutoff for normal Hessian motion.",
        "hessian normal slant cutoff", "syntax.htm","hessian_slant_cutoff",
        "hessian","", "hessian_slant_cutoff := {value}",
        {numberParam("value","Slant cutoff","An Evolver expression.","0")});
    list << make("hessian.factorizer","Choose Hessian factorizer...","Analysis",
        "Choose the built-in sparse Hessian factorizer.",
        "ysmp minimal degree factorizer hessian", "toggle.htm","ysmp",
        "hessian","", "ysmp {state}",
        {enumParam("state","Factorizer","YSMP on, or minimal-degree when off.",{"on","off"})});
    list << make("hessian.metis_factor","Use METIS elimination ordering","Analysis",
        "Use METIS ordering for Hessian factorization when compiled in.",
        "metis factor hessian ordering", "toggle.htm","metis_factor",
        "metis_partitioning","", "metis_factor");

    // 21at: the rest of the second-order family. saddle and lanczos are main
    // prompt commands; their optional argument forms are separate entries so
    // each preview is exactly one grammar form (evalmore.c HESSIAN_SADDLE_,
    // LANCZOS_ use 100 and krydim 100 when the argument is absent).
    list << make("analysis.saddle","Saddle step","Analysis",
        "Seek to minimum energy along the eigenvector of the lowest negative Hessian "
        "eigenvalue. With no negative eigenvalue the surface is unchanged.",
        "saddle negative eigenvalue unstable hessian","commands.htm","saddle",
        "hessian","","saddle");
    list.last().coverageRow="analysis.hessian";
    list << make("analysis.saddle_limit","Saddle step with limit...","Analysis",
        "Saddle step whose step size is limited to the given value.",
        "saddle negative eigenvalue limit step hessian","commands.htm","saddle",
        "hessian","","saddle {maxscale}",
        {numberParam("maxscale","Maximum step","Upper limit of the step size.","0.1")});
    list.last().coverageRow="analysis.hessian";
    list << make("analysis.lanczos","Lanczos eigenvalues...","Analysis",
        "Report eigencounts and approximate Hessian eigenvalues nearest a probe value. "
        "The start vector is random: repeat to judge accuracy.",
        "lanczos eigenvalues probe spectrum hessian","commands.htm","lanczos",
        "hessian","","lanczos {probe}",
        {numberParam("probe","Probe value","Eigenvalues nearest this value are reported.","0")});
    list.last().coverageRow="analysis.hessian";
    list << make("analysis.lanczos_count","Lanczos eigenvalues with count...","Analysis",
        "Lanczos with an explicit number of eigenvalues (the Krylov subspace dimension).",
        "lanczos eigenvalues probe count spectrum hessian","commands.htm","lanczos",
        "hessian","","lanczos({probe},{count})",
        {numberParam("probe","Probe value","Eigenvalues nearest this value are reported.","0"),
         countParam("count","Eigenvalues","The number of eigenvalues desired.","15",1,1000)});
    list.last().coverageRow="analysis.hessian";
    for(const auto &word : QStringList{"sobolev","sobolev_seek","dirichlet","dirichlet_seek"}) {
        const bool sobolev=word.startsWith("sobolev"),seek=word.endsWith("_seek");
        list << make("analysis."+word,word,"Analysis",
            QString(sobolev?"Newton step with a positive definite approximation of the area Hessian (Renka-Neuberger). The engine warns that it is not working properly.":
                            "One step minimizing the Dirichlet integral (Polthier-Pinkall).")+
            (seek?" The step is used as a direction for an energy line search.":"")+
            " Area with a fixed boundary only: no volume or other constraints.",
            word+" metric flow area fixed boundary newton","commands.htm",word,
            sobolev?"sobolev_flow":"dirichlet_flow","",word);
        list.last().coverageRow="analysis.metric_flows";
    }
    // The manual's metric_convert spelling fails in this engine with
    // ERROR 1329 (no METRIC_CONVERT_ node in yexparse.c makenode); its
    // documented synonym metric_conversion sets the same metric_convert_flag.
    // With a metric, the flag makes g loop forever (iterate.c), so only
    // switching it off is available (capability metric_conversion).
    list << make("hessian.metric_convert","Turn off metric conversion","Analysis",
        "With a Riemannian metric defined, metric conversion converts gradient forms "
        "to vectors with the metric; in this engine g then never returns. Sends the "
        "synonym metric_conversion: the metric_convert spelling fails (ERROR 1329).",
        "metric_convert metric_conversion riemannian metric form vector",
        "toggle.htm","metric_conversion","metric_conversion","","metric_conversion off");
    list.last().coverageRow="toggle.hessian_modes";
    list << make("hessian.blas_flag","Use BLAS matrix routines...","Analysis",
        "Use BLAS versions of some matrix routines, in an engine compiled with -DBLAS. "
        "Developer use only.",
        "blas_flag blas matrix routines developer","toggle.htm","blas_flag",
        "blas","","blas_flag {state}",
        {enumParam("state","State","The engine toggle state.",{"on","off"})});
    list.last().coverageRow="toggle.solver";
    // hessian_menu (hessian.c): one form per documented choice. Each sends
    // the bare command and answers only the prompts its plan names, in order
    // (hessianMenuReplies). Debugging (9) and the subshell (=) are not offered.
    for(const auto &op : hessianMenuOperations()) {
        list << make("hessian_menu."+op.id,"Hessian menu: "+op.title+"...","Analysis",
            op.summary+" Runs hessian_menu, answers its prompts and exits with 0.",
            "hessian_menu menu "+op.keywords,"commands.htm","hessian_menu",
            "hessian","","hessian_menu",op.parameters);
        list.last().coverageRow="analysis.hessian";
    }

    list << make("model.order","Change element order","Model",
        "Switch the surface between linear, quadratic and Lagrange elements.",
        "linear quadratic lagrange order model M curved",
        "commands.htm","linear","model_order_change","M",
        "{order} {lagrange_order}",
        {enumParam("order","Order","The element model the surface uses.",
                   {"linear","quadratic","lagrange"}),
         [] {
             ParamSpec p=countParam("lagrange_order","Lagrange order",
                 "The polynomial order of the Lagrange elements.","2",1,20);
             p.dependsOn="order"; p.dependsValue="lagrange";
             return p;
         }()});
    // 21am: each order spelling with its own manual. `lagrange n` is the one
    // conversion the simplex model accepts (model.c lagrange_to_lagrange ->
    // simplex_lagrange_to_lagrange), so it carries no model_order_change
    // capability; linear, quadratic and M refuse simplex (command.c, 1454).
    list << make("model.linear","Convert to linear model","Model",
        "Change to the linear model from the quadratic or Lagrange model.",
        "linear model order straight edges flat facets",
        "commands.htm","linear","model_order_change","",
        "linear");
    list.last().coverageRow="model.order";
    list << make("model.quadratic","Convert to quadratic model","Model",
        "Change to the quadratic model, adding a midpoint vertex to each edge.",
        "quadratic model order midpoints curved",
        "commands.htm","quadratic","model_order_change","",
        "quadratic");
    list.last().coverageRow="model.order";
    list << make("model.lagrange","Convert to Lagrange order...","Model",
        "Change to the Lagrange model of the chosen order, or change the "
        "Lagrange order. The engine first converts every energy to named "
        "quantities. lagrange 2 is not the quadratic model.",
        "lagrange order model curved higher order simplex",
        "commands.htm","lagrange","","",
        "lagrange {order}",
        {countParam("order","Lagrange order","Polynomial order, 1 to the "
                    "engine's MAXLAGRANGE 20.","2",1,20)});
    list.last().coverageRow="model.order";
    list << make("model.order_prompt","Choose element order by prompt...","Model",
        "Run the built-in M command and answer its model-type prompt: 1 "
        "linear, 2 quadratic, 3 to 9 Lagrange of that order.",
        "M model type prompt linear quadratic lagrange",
        "single.htm","M","model_order_change","M",
        "'M'",
        {countParam("type","Model type","The engine reads only the first "
                    "character, so one digit: 1 linear, 2 quadratic, 3-9 "
                    "Lagrange order.","2",1,9)});
    list.last().parameters.last().prompt="Pick new model type";
    list.last().letterTemplate="M";
    list.last().coverageRow="model.order";

    // 21am1: general set and unset of element attributes and run-time extra
    // attribute declarations, with the 21al2 scope and where-clause choices.
    {
        QList<ParamSpec> change=scopeParameters({"vertices","edges","facets","bodies"},
            {"vertex","edge","facet","body"},"");
        change << enumParam("property","Attribute","The attribute to change. "
            "Coordinates are for vertices; target, volconst and pressure for bodies; "
            "frontcolor and backcolor for facets. Fixed is a flag and takes no value.",
            {"x","y","z","density","color","frontcolor","backcolor","target",
             "volconst","pressure","fixed","constraint","extra attribute"});
        ParamSpec extra=nameParam("extra","Extra attribute","The name of an extra "
            "attribute declared in the datafile or with Define element attribute.","weight");
        extra.dependsOn="property"; extra.dependsValue="extra attribute";
        change << extra;
        ParamSpec index=countParam("index","Array index","For an array attribute, "
            "the 1-based index to set; 0 sets a single-value attribute or every "
            "entry of an array.","0",0,1000000);
        index.dependsOn="property"; index.dependsValue="extra attribute";
        change << index;
        ParamSpec amount=numberParam("amount","Value","The new value: a number or an "
            "expression of global names. Colors are numbers 0 to 15.","1");
        amount.dependsOn="property"; amount.dependsValue="!fixed|constraint";
        change << amount;
        ParamSpec number; number.kind=ParamSpec::Text; number.id="number";
        number.label="Constraint or boundary"; number.defaultValue="1";
        number.help="The constraint's or boundary's number or declared name.";
        number.dependsOn="property"; number.dependsValue="constraint|boundary";
        change << number;
        change << whereParameters();
        list << make("model.set_attribute","Set element attribute...","Model",
            "Set one attribute of every element of a type, or of the confirmed "
            "selection, optionally only where a condition holds: coordinates, "
            "density, colors, body target, volconst and pressure, the fixed flag, "
            "a level-set constraint, or a declared extra attribute.",
            "set attribute value coordinates density color fixed constraint target pressure extra where",
            "commands.htm","set","model_loaded","",
            "set {scope}{element}{operand} {property}{extra}{index}{amount}{number}"
                " where {test}{attribute}{comparison}{value}{constraint}{boundary}",change);
        list.last().coverageRow="model.attributes";

        QList<ParamSpec> remove=scopeParameters({"vertices","edges","facets","bodies"},
            {"vertex","edge","facet","body"},"");
        remove << enumParam("property","Attribute","The attribute to remove: the fixed "
            "flag, a constraint or boundary, the facet's front or back body, or a "
            "body's target volume, pressure or gravitational density.",
            {"fixed","constraint","boundary","frontbody","backbody","target","pressure","density"});
        number.dependsOn="property"; number.dependsValue="constraint|boundary";
        remove << number;
        remove << whereParameters();
        list << make("model.unset_attribute","Unset element attribute...","Model",
            "Remove one attribute from every element of a type, or from the "
            "confirmed selection, optionally only where a condition holds. "
            "Unsetting a body target lets its volume float.",
            "unset remove attribute fixed constraint boundary target pressure frontbody backbody where",
            "commands.htm","unset","model_loaded","",
            "unset {scope}{element}{operand} {property}{number}"
                " where {test}{attribute}{comparison}{value}{constraint}{boundary}",remove);
        list.last().coverageRow="model.attributes";

        ParamSpec dimension=countParam("dimension","Dimension","The number of entries "
            "for a vector attribute; 0 declares a single value. Redeclaring an "
            "array keeps its data as far as possible.","0",0,1000000);
        list << make("model.define_attribute","Define element attribute...","Model",
            "Declare a new extra attribute for every element of one type at run "
            "time, as a single value or a vector. New elements made by refining "
            "inherit it.",
            "define attribute extra declare new vertex edge facet body real integer vector",
            "commands.htm","define","model_loaded","",
            "define {element} attribute {name} {datatype} {dimension}",
            {enumParam("element","Element type","Which elements get the attribute.",
                       {"vertex","edge","facet","body","facetedge"}),
             nameParam("name","Name","A new name: a letter or underscore followed by "
                       "letters, digits or underscores, not a built-in word.","weight"),
             enumParam("datatype","Type","Values are stored as reals either way; "
                       "integer values are truncated.",{"real","integer"}),
             dimension});
        list.last().coverageRow="model.attributes";
    }

    // 21am2: run-time element creation (evalmore.c CREATE_VERTEX_ ...
    // CREATE_BODY_). Each is a function returning the new ID, so the form
    // prints it; operands are typed IDs or confirmed selection captures.
    {
        ParamSpec coordinates; coordinates.kind=ParamSpec::Text; coordinates.id="coordinates";
        coordinates.label="Coordinates"; coordinates.defaultValue="0, 0, 0";
        coordinates.help="One number or expression per space dimension, separated "
            "by commas, for example `0, 0, 2` or `pi/2, 0, max(vertex,x)`.";
        list << make("model.new_vertex","Create vertex...","Model",
            "Create a new vertex at the given coordinates and print its ID. The "
            "vertex is not connected to anything; connect it with Create edge.",
            "new_vertex create add vertex point coordinates",
            "commands.htm","new_vertex","model_loaded","",
            "print new_vertex({coordinates})",{coordinates});
        list.last().coverageRow="model.create_elements";

        QList<ParamSpec> edge;
        edge << enumParam("source","Vertices","Type the vertex IDs, or capture "
            "each vertex from the confirmed selection.",{"typed vertex IDs","captured vertices"});
        for(const auto &end : {QString("tail"),QString("head")}) {
            auto typed=countParam(end,end=="tail"?"Tail vertex ID":"Head vertex ID",
                "The ID of an existing vertex. The engine refuses one that does not "
                "exist (ERROR 2009, 2010).",end=="tail"?"1":"2",1,INT_MAX);
            typed.dependsOn="source"; typed.dependsValue="typed vertex IDs";
            edge << typed;
        }
        for(const auto &end : {QString("tail"),QString("head")}) {
            ParamSpec p; p.kind=ParamSpec::SelectedElement; p.id=end+"_vertex";
            p.label=end=="tail"?"Tail vertex":"Head vertex"; p.choices={"vertex"};
            p.help="Select a vertex in the browser or viewport, then capture it here. "
                "A model change requires capturing both again.";
            p.dependsOn="source"; p.dependsValue="captured vertices";
            edge << p;
        }
        list << make("model.new_edge","Create edge...","Model",
            "Create a new edge from the tail vertex to the head vertex and print "
            "its ID. It has default properties and no facets.",
            "new_edge create add edge connect vertices",
            "commands.htm","new_edge","model_loaded","",
            "print new_edge({source}{tail}{tail_vertex},{head}{head_vertex})",edge);
        list.last().coverageRow="model.create_elements";

        QList<ParamSpec> facet;
        facet << enumParam("loop","Boundary","Type the oriented edge IDs, or "
            "capture each edge in loop order from the confirmed selection. In the "
            "simplex model the IDs are the facet's vertices.",
            {"typed IDs","3 captured edges","4 captured edges","5 captured edges","6 captured edges"});
        ParamSpec ids; ids.kind=ParamSpec::Text; ids.id="ids"; ids.label="Oriented IDs";
        ids.dependsOn="loop"; ids.dependsValue="typed IDs";
        ids.help="Edge IDs around the facet, head to tail, a minus sign reversing "
            "an edge, separated by spaces or commas. Simplex model: the vertex IDs.";
        facet << ids;
        const QStringList sizes={"3 captured edges","4 captured edges","5 captured edges","6 captured edges"};
        for(int k=1;k<=6;++k) {
            ParamSpec p; p.kind=ParamSpec::SelectedElement; p.id=QString("edge%1").arg(k);
            p.label=QString("Edge %1").arg(k); p.choices={"edge"};
            p.help="Select the next edge of the loop, then capture it. The picked "
                "orientation is kept; a reversed edge is sent with a minus sign.";
            p.dependsOn="loop"; p.dependsValue=sizes.mid(qMax(0,k-3)).join('|');
            facet << p;
        }
        list << make("model.new_facet","Create facet...","Model",
            "Create a new facet bounded by an oriented edge loop and print its ID. "
            "In the soapfilm model a loop of more than three edges is triangulated "
            "around a new central vertex, and the ID printed is the original of "
            "the new facets.",
            "new_facet create add facet face edge loop boundary",
            "commands.htm","new_facet","model_loaded","",
            "print new_facet({loop}{ids}{edge1},{edge2},{edge3},{edge4},{edge5},{edge6})",facet);
        list.last().coverageRow="model.create_elements";

        list << make("model.new_body","Create body","Model",
            "Create a new body with no facets and print its ID. Install its "
            "facets with `set facet frontbody` or `backbody` (commands.htm#set).",
            "new_body create add body volume",
            "commands.htm","new_body","model_loaded","",
            "print new_body");
        list.last().coverageRow="model.create_elements";
    }

    // 21an: element orientation, wrap and flags. Each spelling has its own
    // manual section; the scope and where choices are the 21am1 helpers, and
    // the form shows the captured element's published value (Shell::
    // operandCurrentValue). `no_display` is the lexer's synonym of nodisplay
    // and `self` an expression word, so neither has a form of its own.
    {
        QList<ParamSpec> reverse=scopeParameters({"edges","facets"},{"edge","facet"},"");
        reverse << whereParameters();
        list << make("model.reverse_orientation","Reverse orientation...","Model",
            "Reverse the internal orientation of edges or facets, as if the "
            "datafile had listed them the other way round. Oriented integrals "
            "compensate, so energy and volumes stay the same; a facet's front "
            "and back bodies change places.",
            "reverse_orientation reverse orientation flip edge facet direction",
            "commands.htm","reverse_orientation","model_loaded","",
            "reverse_orientation {scope}{element}{operand} where {test}{attribute}"
                "{comparison}{value}{constraint}{boundary}",reverse);
        list.last().coverageRow="model.orientation_and_wrap";

        QList<ParamSpec> wrap;
        ParamSpec vertex; vertex.kind=ParamSpec::SelectedElement; vertex.id="vertex";
        vertex.label="Vertex"; vertex.choices={"vertex"};
        vertex.help="Select the vertex in the browser or viewport, then capture it. "
            "The engine does not check a typed vertex ID here, so only a capture is taken.";
        wrap << vertex;
        wrap << enumParam("transform","Transform","Shift the vertex by whole torus "
            "periods, or apply a symmetry group element by its integer code.",
            {"torus period shifts","group element code"});
        ParamSpec shifts; shifts.kind=ParamSpec::Text; shifts.id="shifts";
        shifts.label="Period shifts"; shifts.defaultValue="1 0 0";
        shifts.help="One whole number from -15 to 15 per period, separated by spaces: "
            "how many periods to move the vertex along each one.";
        shifts.dependsOn="transform"; shifts.dependsValue="torus period shifts";
        wrap << shifts;
        ParamSpec code=countParam("code","Group element","The symmetry group "
            "element's integer code, as edges' wraps are written for this group "
            "(model.htm#symmetry groups); 0, the identity, does nothing.","1",1,INT_MAX);
        code.dependsOn="transform"; code.dependsValue="group element code";
        wrap << code;
        list << make("model.wrap_vertex","Wrap vertex...","Model",
            "Move one vertex to its image under a torus or symmetry group "
            "element, adjusting the wraps of its edges so the surface is unchanged.",
            "wrap_vertex wrap vertex torus period symmetry group move",
            "commands.htm","wrap_vertex","symmetry_group","",
            "wrap_vertex({vertex},{transform}{shifts}{code})",wrap);
        list.last().coverageRow="model.orientation_and_wrap";

        for(const auto &side : {QString("frontbody"),QString("backbody")}) {
            QList<ParamSpec> body;
            body << enumParam("operation","Operation","Set installs the facet on the "
                "body's boundary; clear removes it from that side.",{"set","clear"});
            body << scopeParameters({"facets"},{"facet"},"");
            auto id=countParam("body","Body ID","The ID of a body the engine has "
                "published. 0 or a missing body is refused: the engine would "
                "silently change the facet's body.","1",1,INT_MAX);
            id.dependsOn="operation"; id.dependsValue="set";
            body << id << whereParameters();
            const bool front=side=="frontbody";
            list << make("model."+side,front?"Set facet front body...":"Set facet back body...","Model",
                QString("Set or clear the body on the %1 side of facets; useful after "
                        "Create body.").arg(front?"positively oriented (front)":"negatively oriented (back)"),
                side+" body facet install boundary set unset",
                "elements.htm",side,"model_loaded","",
                "{operation} {scope}{element}{operand} "+side+" {body} where {test}"
                    "{attribute}{comparison}{value}{constraint}{boundary}",body);
            list.last().coverageRow="model.orientation_and_wrap";
        }

        struct Flag { const char *word,*title,*file,*anchor,*summary; QStringList plural,singular; };
        const QList<Flag> flags={
            {"bare","Set bare flag...","misc.htm","bare",
             "Mark vertices or edges as bare: not expected to have an adjacent "
             "facet (or edge, in the string model), which avoids warnings.",
             {"vertices","edges"},{"vertex","edge"}},
            {"hit_partner","Set hit_partner flag...","elements.htm","hit_partner",
             "Mark vertices as having hit their partner on a partner_hitting "
             "boundary, so their velocities are averaged.",
             {"vertices"},{"vertex"}},
            {"no_refine","Set no_refine flag...","elements.htm","no_refine",
             "Keep edges from being refined; facets pass the flag to edges "
             "refining creates inside them.",
             {"edges","facets"},{"edge","facet"}},
            {"noncontent","Set noncontent flag...","elements.htm","noncontent",
             "Leave edges or facets out of body volume (soapfilm) or facet area "
             "(string) calculations. Not in everything_quantities mode (ERROR 2484).",
             {"edges","facets"},{"edge","facet"}},
            {"nodisplay","Set nodisplay flag...","elements.htm","nodisplay",
             "Hide facets in graphics. no_display is the same flag.",
             {"facets"},{"facet"}}};
        for(const auto &flag : flags) {
            QList<ParamSpec> p;
            p << enumParam("operation","Operation","Set the flag, or clear it with unset.",{"set","clear"});
            p << scopeParameters(flag.plural,flag.singular,"");
            p << whereParameters();
            const QString word=flag.word;
            list << make("model."+word,flag.title,"Model",flag.summary,
                word+" flag set unset clear "+flag.plural.join(' '),
                flag.file,flag.anchor,"model_loaded","",
                "{operation} {scope}{element}{operand} "+word+" where {test}{attribute}"
                    "{comparison}{value}{constraint}{boundary}",p);
            list.last().coverageRow="model.orientation_and_wrap";
        }
    }

    list << make("mesh.pop","Pop non-minimal edges","Mesh",
        "Pop edges whose configuration is not minimal.",
        "pop edge O topology",
        "single.htm","O","edge_popping","O",
        "'O'");
    list.last().letterTemplate="O";
}

void registerMesh(QList<ActionSpec> &list)
{
    // ---- phase 14: mesh operations, with scope always explicit ------------
    // A whole-model operation and a selection-scoped one are different
    // commands, never the same command with an inferred argument (D-050): a
    // whole-model entry carries no element generator at all, and a scoped
    // entry carries one and will not run without it. The panel fills a scoped
    // generator from the phase-12 selection, which is the engine's own packed
    // ID confirmed at the current revision (D-043).
    list << make("mesh.refine_selected","Refine selected elements...","Mesh",
        "Subdivide only the elements the generator names. `refine edge[k]` "
        "splits that edge in two and splits every facet on it; `refine "
        "facet[k]` triangulates that facet. Neighbouring facets follow, so the "
        "surface stays a valid complex.",
        "refine subdivide selected selection edges facets partial",
        "commands.htm","refine","refinement","",
        "refine {selector}",
        {selectorParam("selector","Elements",
                       "An element generator, for example `edge[3]`, "
                       "`edges where length > 0.3`, or `facets where color == 1`. "
                       "The Mesh panel fills this from the selection.",
                       "edges where length > 0.3")});

    list << make("mesh.divide_long_short","Divide long edges","Mesh",
        "Subdivide every edge longer than the given length, over the whole "
        "model. The facets on a divided edge are divided with it.",
        "edge_divide divide long edges subdivide l length whole model",
        "single.htm","edge_divide","edge_divide","l",
        "edge_divide {maxlength}",
        {numberParam("maxlength","Maximum length",
                     "Edges longer than this are divided. A number or an "
                     "expression.","0.5")});
    list.last().letterTemplate="l {maxlength}";

    list << make("mesh.equiangulate","Equiangulate whole mesh","Mesh",
        "Swap the diagonal of every adjacent facet pair where doing so makes "
        "the triangles more equiangular. The element counts do not change: "
        "this rearranges the mesh, it does not grow it.",
        "equiangulate u swap diagonal delaunay whole model",
        "single.htm","u","equiangulation","u",
        "'u'");
    list.last().letterTemplate="u";

    list << make("mesh.equiangulate_selected","Equiangulate selected edges...","Mesh",
        "Consider only the edges the generator names for an equiangulating "
        "swap. An edge is swapped only where the swap is legal and improves "
        "the angles, so the count of edges actually switched is usually "
        "smaller than the count considered.",
        "equiangulate selected selection edges swap diagonal",
        "commands.htm","equiangulate","equiangulation","",
        "equiangulate {selector}",
        {selectorParam("selector","Edges",
                       "An edge generator, for example `edge[7]` or `edges "
                       "where length > 0.4`. The Mesh panel fills this from "
                       "the selection.","edges")});

    list << make("mesh.edgeswap","Swap selected edges...","Mesh",
        "Swap an edge to the other diagonal of the two facets on it. "
        "`edgeswap` is the unconditional swap; `t1_edgeswap` is the T1 "
        "topological swap, which is the one that works in the string model.",
        "edgeswap t1_edgeswap swap edges selected selection topology T1",
        "commands.htm","edgeswap","model_loaded","",
        "{mode} {selector}",
        {enumParam("mode","Swap","Which swap the engine performs.",
                   {"edgeswap","t1_edgeswap"}),
         selectorParam("selector","Edges",
                       "An edge generator, for example `edge[7]`. The Mesh "
                       "panel fills this from the selection.","edges")});

    list << make("mesh.average_selected","Average selected vertices...","Mesh",
        "Move the vertices the generator names to the average of their "
        "neighbours, one vertex at a time in the order the generator produces "
        "them. `vertex_average` keeps the volumes on both sides, "
        "`raw_vertex_average` obeys only the constraints, and "
        "`rawest_vertex_average` ignores both.",
        "vertex_average raw rawest average smooth selected selection vertices",
        "commands.htm","vertex_average","model_loaded","",
        "{mode} {selector}",
        {enumParam("mode","Mode","What the average is allowed to move.",
                   {"vertex_average","raw_vertex_average","rawest_vertex_average"}),
         selectorParam("selector","Vertices",
                       "A vertex generator, for example `vertex[5]`, "
                       "`vertices`, or `vertices where on_constraint 1`. The "
                       "Mesh panel fills this from the selection.","vertices")});

    list << make("mesh.areaweed","Delete small facets","Mesh",
        "Remove facets smaller than the given area, over the whole model. "
        "This is the non-interactive spelling of the `w` letter, which asks "
        "for the area at a prompt.",
        "areaweed weed small facets triangles delete area w whole model",
        "commands.htm","areaweed","areaweed","w",
        "areaweed {minarea}",
        {numberParam("minarea","Minimum area",
                     "Facets smaller than this are removed. A number or an "
                     "expression.","0.001")});
    list.last().letterTemplate="w {minarea}";

    // 21al1: operands are captured from the engine-confirmed selection.
    for(const auto &type : {QString("vertex"),QString("edge"),QString("facet")}) {
        QList<ParamSpec> operands;
        for(const auto &id : {QString("first"),QString("second")}) {
            ParamSpec p; p.kind=ParamSpec::SelectedElement; p.id=id;
            p.label=id=="first"?"Keep element":"Merge into keep element";
            p.choices={type};
            p.help="Select a "+type+" in the browser or viewport, then capture it here. "
                "The first operand stays captured while you select the second. "
                "A model change requires capturing both again. Signs preserve picked orientation.";
            operands << p;
        }
        list << make("mesh."+type+"_merge","Merge two "+type+"s...","Mesh",
            "Join two confirmed selected elements. Vertices must not share an edge; "
            "edges must not share a facet. Facet matching follows engine orientation and bodies. "
            "This changes connectivity; inspect the preview and run a consistency check afterwards.",
            type+"_merge merge selection orientation connectivity", "commands.htm",type+"_merge",
            "rebody","",type+"_merge({first},{second})",operands);
        list.last().coverageRow="mesh.merge_rebody";
    }
    ParamSpec oriented; oriented.kind=ParamSpec::SelectedElement;
    oriented.id="element"; oriented.label="Edge or facet";
    oriented.choices={"edge","facet"};
    oriented.help="Capture a confirmed edge or facet. Reverse its internal orientation; "
        "the engine compensates attached integrals. Check energy and volume afterwards.";
    list << make("mesh.reverse_orientation","Reverse selected orientation...","Mesh",
        "Reverse the internal orientation of one confirmed edge or facet. "
        "The selected source element is used even when picked on a display copy.",
        "reverse_orientation edge facet selection", "commands.htm","reverse_orientation",
        "rebody","","reverse_orientation {element}",{oriented});
    list.last().coverageRow="mesh.merge_rebody";
    list << make("mesh.rebody","Rebuild bodies","Mesh",
        "Rebuild bodies across the whole model from connected facets, preserving original "
        "lineage. This is a whole-model operation, independent of the current selection. "
        "On torus models inspect volume constants and adjust them when needed. "
        "Rebody does not request a redraw; use Open engine graphics prompt on the Display panel to show the result.",
        "rebody bodies foam connectivity", "commands.htm","rebody","rebody","","rebody");
    list.last().coverageRow="mesh.merge_rebody";

    list << make("mesh.delete_selected","Delete selected elements...","Mesh",
        "Delete the edges or facets the generator names. An edge is collapsed "
        "to zero length and a facet loses one of its edges, so the surface "
        "stays continuous and connected. The engine refuses other element "
        "types and skips edges whose fixed endpoints or constraints forbid it.",
        "delete remove selected selection edges facets destroy",
        "commands.htm","delete","model_loaded","",
        "delete {selector}",
        {selectorParam("selector","Elements",
                       "An element generator, for example `edge[3]` or "
                       "`facets where color == 4`. The Mesh panel fills this "
                       "from the selection.","edges where id == 1")});

    list << make("mesh.dissolve_selected","Dissolve selected elements...","Mesh",
        "Dissolve the elements the generator names: the element is removed "
        "but the elements on its boundary are kept. An element that something "
        "else still uses is left alone rather than forced, so dissolving is "
        "the safe removal and deleting is the thorough one.",
        "dissolve remove selected selection keep boundary facets edges",
        "commands.htm","dissolve","model_loaded","",
        "dissolve {selector}",
        {selectorParam("selector","Elements",
                       "An element generator, for example `facet[2]` or "
                       "`facets where color == 4`. The Mesh panel fills this "
                       "from the selection.","facets where id == 1")});

    // 21al2: guided where-clause builders for the same two engine commands.
    // Scope is either every element of one type or one confirmed selection
    // capture; the predicate is assembled from named choices, never typed.
    for(const auto &verb : {QString("delete"),QString("dissolve")}) {
        const bool del=verb=="delete";
        QList<ParamSpec> guided;
        guided << scopeParameters(del?QStringList{"edges","facets"}:
                QStringList{"vertices","edges","facets","bodies","facetedges"},
            del?QStringList{"edge","facet"}:
                QStringList{"vertex","edge","facet","body","facetedge"},
            del?" The engine deletes only edges and facets.":"");
        guided << whereParameters();
        list << make("mesh."+verb+"_where",
            del?"Delete elements matching...":"Dissolve elements matching...","Mesh",
            del?"Delete the edges or facets that match a condition, across the whole "
                "model or within the confirmed selection. Edges collapse to zero "
                "length and facets lose an edge, keeping the surface connected. "
                "A condition that matches nothing changes nothing.":
                "Dissolve the elements that match a condition, across the whole model "
                "or within the confirmed selection, as if their datafile lines were "
                "erased. Elements still used by a higher-dimensional element are "
                "kept. A condition that matches nothing changes nothing.",
            verb+" where predicate condition builder attribute selection whole model",
            "commands.htm",verb,"model_loaded","",
            // Every parameter feeds the assembled generator and where clause.
            verb+" {scope}{element}{operand} where {test}{attribute}{comparison}{value}"
                 "{constraint}{boundary}",guided);
        list.last().coverageRow="mesh.delete_dissolve";
    }

    list << make("mesh.pop_vertices","Pop non-minimal vertices","Mesh",
        "Pop every vertex whose configuration is not a minimal cone, over the "
        "whole model. In the string model this is the same operation the `O` "
        "letter performs.",
        "pop vertex o nonminimal cone topology whole model",
        "single.htm","o","vertex_popping","o",
        "'o'");
    list.last().letterTemplate="o";

    list << make("mesh.pop_selected","Pop selected elements...","Mesh",
        "Pop only the vertices or edges the generator names. Only vertices "
        "and edges are poppable; the engine refuses any other element type.",
        "pop selected selection edge vertex nonminimal topology",
        "commands.htm","pop","edge_popping","",
        "pop {selector}",
        {selectorParam("selector","Vertices or edges",
                       "A vertex or edge generator, for example `edge[3]` or "
                       "`vertices where valence > 4`. The Mesh panel fills "
                       "this from the selection.","edges")});

    list << make("mesh.pop_modes","Pop edges a chosen way...","Mesh",
        "Perform a directed pop on the elements the generator names, instead "
        "of letting the engine choose: a triangle to an edge, an edge to a "
        "triangle, or a quadrilateral to the other quadrilateral.",
        "pop_tri_to_edge pop_edge_to_tri pop_quad_to_quad directed pop topology",
        "commands.htm","pop_tri_to_edge","edge_popping","",
        "{mode} {selector}",
        {enumParam("mode","Pop","Which directed pop the engine performs.",
                   {"pop_tri_to_edge","pop_edge_to_tri","pop_quad_to_quad"}),
         selectorParam("selector","Elements",
                       "The generator the pop runs over, for example "
                       "`facet[1]` or `edge[3]`. The Mesh panel fills this "
                       "from the selection.","facets")});

    list << make("mesh.torus_duplicate","Duplicate torus cell","Mesh",
        "Double one chosen period of the torus cell and duplicate its surface. "
        "The engine prompts for the period index; the form supplies that reply.",
        "torus duplicate periodic y cell",
        "single.htm","y","torus_duplication","y",
        "'y'",
        {countParam("period","Period index","One-based period to double, within "
                    "the engine's published space dimension.","1",1,INT_MAX)});
    list.last().parameters.last().prompt="Duplicate which period";
    list.last().letterTemplate="y";

    list << make("analysis.metis","Partition facets with METIS","Mesh",
        "Partition the surface with METIS.",
        "metis partition parallel graph",
        "commands.htm","metis","metis_partitioning","",
        "metis {parts}",
        {countParam("parts","Partitions","How many partitions METIS should make.",
                    "2",2,1024)});

    list.last().coverageRow="analysis.metis";
    // 21ba: the other METIS commands, the MPI commands and their non-MPI forms.
    list << make("analysis.kmetis","Partition facets with K-way METIS","Mesh",
        "Partition the facets (edges in the string model) with METIS's k-way method.",
        "kmetis metis partition","commands.htm","kmetis","metis_partitioning","","kmetis {parts}",
        {countParam("parts","Partitions","How many partitions.","2",2,1024)});
    list.last().coverageRow="analysis.metis";
    list << make("analysis.body_metis","Partition bodies with METIS","Mesh",
        "Partition the bodies with METIS.","body_metis metis partition bodies","commands.htm","body_metis",
        "metis_partitioning","","body_metis {parts}",
        {countParam("parts","Partitions","How many partitions.","2",2,1024)});
    list.last().coverageRow="analysis.metis";
    list << make("analysis.metis_readjust","Readjust METIS partition","Mesh",
        "Partition again with METIS's dual-graph method.","metis_readjust metis partition","commands.htm","metis_readjust",
        "metis_partitioning","","metis_readjust {parts}",
        {countParam("parts","Partitions","How many partitions.","2",2,1024)});
    list.last().coverageRow="analysis.metis";
    list << make("analysis.ometis","METIS elimination ordering","Analysis",
        "Compute an ordering for Hessian factoring with METIS.","ometis metis ordering hessian","commands.htm","ometis",
        "metis_partitioning","","ometis {size}",
        {countParam("size","Smallest partition","Smallest partition size of the nested dissection.","100",1,1000000)});
    list.last().coverageRow="analysis.metis";
    list << make("parallel.repartition","Redistribute elements among MPI tasks","Mesh",
        "MPI build only: move elements between tasks to rebalance them.","repartition mpi tasks","commands.htm","repartition",
        "mpi","","repartition");
    list.last().coverageRow="parallel.mpi";
    list << make("parallel.parallel_exec","Run command on all tasks...","Scripts",
        "Run a command string on all MPI tasks; without MPI it runs on task 0, the only task.",
        "parallel_exec mpi exec tasks","commands.htm","parallel_exec","model_loaded","","parallel_exec {command}",
        {quotedParam("command","Command text","The command, sent as an Evolver string literal.","print total_energy")});
    list.last().coverageRow="parallel.mpi";
    list << make("parallel.task_exec","Run command on task 0...","Scripts",
        "Run a command string on one MPI task; this build has only task 0 (3169 for any other).",
        "task_exec mpi exec task","commands.htm","task_exec","model_loaded","","task_exec 0,{command}",
        {quotedParam("command","Command text","The command, sent as an Evolver string literal.","print total_energy")});
    list.last().coverageRow="parallel.mpi";
}

void registerParameters(QList<ActionSpec> &list)
{
    // ---- phase 15: parameters, bodies, constraints and boundaries ---------
    // Each entry is one runtime command. None of them writes a declaration:
    // declaring a parameter, constraint or boundary is datafile source, and
    // source authoring is the separate visual-authoring work (D-052).
    list << make("model.parameter","Set parameter value...","Model",
        "Assign a new value to a parameter the loaded model declares. This is "
        "a runtime assignment: it changes the value the surface is evolving "
        "with, and it does not edit the datafile that declared it.",
        "parameter variable assign value set runtime global",
        "datafile.htm","parameter_1","parameters","",
        "{name} := {value}",
        {nameParam("name","Parameter",
                   "The name of a parameter the engine published. Names are "
                   "the model's own; the engine is the only parser of the "
                   "value.","angle"),
         numberParam("value","Value",
                     "A number, or any Evolver expression that evaluates to "
                     "one.","90")});

    list << make("model.parameter_text","Set string parameter...","Model",
        "Assign a new string to a string parameter the model declares. The "
        "text is sent as an Evolver string literal.",
        "parameter string text assign value set runtime",
        "datafile.htm","parameter_1","parameters","",
        "{name} := {text}",
        {nameParam("name","Parameter","The name of a string parameter the "
                   "engine published.","name"),
         quotedParam("text","Text","The new string. It is quoted and escaped "
                     "before it is sent.","")});

    list << make("model.body_target","Set body target volume...","Model",
        "Set a body's target volume. The volume constraint then pulls the "
        "body towards this value; the engine reports the difference between "
        "the body's actual volume and its target as the volume residual.",
        "body target volume fixed volume constraint prescribed",
        "commands.htm","set","body_volumes","",
        "set {body} target {value}",
        {selectorParam("body","Body","A body generator, normally `body[k]`. "
                       "The Model panel fills this from the row.","body[1]"),
         elementNumberParam("value","Target volume",
                            "A number, or any Evolver expression that evaluates to "
                            "one.","1","body")});

    list << make("model.body_unfix","Release target volume","Model",
        "Remove a body's fixed-volume constraint, so its volume is free to "
        "change. The body keeps its current volume; nothing holds it there.",
        "body unset target volume release free unfix",
        "commands.htm","unset","body_volumes","",
        "unset {body} target",
        {selectorParam("body","Body","A body generator, normally `body[k]`.",
                       "body[1]")});

    list << make("model.body_pressure","Set body pressure...","Model",
        "Prescribe a body's pressure. The engine's own rule applies and the "
        "panel states it: setting the pressure on a body automatically "
        "unfixes its volume, so a body cannot have both a prescribed "
        "pressure and a fixed volume.",
        "body pressure prescribed ambient volume unfix",
        "commands.htm","set","body_volumes","",
        "set {body} pressure {value}",
        {selectorParam("body","Body","A body generator, normally `body[k]`.",
                       "body[1]"),
         elementNumberParam("value","Pressure",
                            "A number, or any Evolver expression that evaluates to "
                            "one.","1","body")});

    list << make("model.body_unpressure","Release prescribed pressure","Model",
        "Remove a body's prescribed pressure.",
        "body unset pressure release prescribed",
        "commands.htm","unset","body_volumes","",
        "unset {body} pressure",
        {selectorParam("body","Body","A body generator, normally `body[k]`.",
                       "body[1]")});

    list << make("model.body_volconst","Set body volume constant...","Model",
        "Set the constant the engine adds to a body's computed volume. It "
        "exists for models whose facets do not enclose the whole body, and it "
        "changes the reported volume, not the surface.",
        "body volconst volume constant offset",
        "commands.htm","set","body_volumes","",
        "set {body} volconst {value}",
        {selectorParam("body","Body","A body generator, normally `body[k]`.",
                       "body[1]"),
         elementNumberParam("value","Volconst",
                            "A number, or any Evolver expression that evaluates to "
                            "one.","0","body")});

    list << make("model.constraint_set","Put elements on a constraint...","Model",
        "Add a declared level-set constraint to the elements the generator "
        "names. The engine refuses an element that is already on a boundary, "
        "and a vertex is projected onto the constraint as it is set.",
        "constraint set assign level set surface element vertex edge facet",
        "constrnt.htm","level set constraints","constraints","",
        "set {selector} constraint {constraint}",
        {selectorParam("selector","Elements",
                       "An element generator, for example `vertex[3]`. The "
                       "Model panel fills this from the selection.","vertex[1]"),
         elementNumberParam("constraint","Constraint",
                            "The constraint's number, as the engine published it.","1","selector")});

    list << make("model.constraint_unset","Take elements off a constraint...","Model",
        "Remove a declared constraint from the elements the generator names. "
        "The elements keep their current positions; nothing holds them on the "
        "constraint afterwards.",
        "constraint unset remove release level set element",
        "constrnt.htm","level set constraints","constraints","",
        "unset {selector} constraint {constraint}",
        {selectorParam("selector","Elements",
                       "An element generator, for example `vertex[3]`.","vertex[1]"),
         elementNumberParam("constraint","Constraint",
                            "The constraint's number, as the engine published it.","1","selector")});

    list << make("model.constraint_global","Make a constraint global","Model",
        "Make a declared constraint global, so it applies to every vertex "
        "instead of only the elements it is set on.",
        "constraint global every vertex applies all",
        "constrnt.htm","global constraints","constraints","",
        "set constraint {constraint} global",
        {numberParam("constraint","Constraint",
                     "The constraint's number, as the engine published it.","1")});

    list << make("model.constraint_unglobal","Make a constraint local","Model",
        "Stop a declared constraint from applying globally. It still applies "
        "to the elements it is individually set on.",
        "constraint global unset local individual",
        "constrnt.htm","global constraints","constraints","",
        "unset constraint {constraint} global",
        {numberParam("constraint","Constraint",
                     "The constraint's number, as the engine published it.","1")});

    list << make("model.boundary_set","Put elements on a boundary...","Model",
        "Put the elements the generator names on a declared parametric "
        "boundary. A vertex's position is then whatever the boundary's "
        "coordinate functions make of its boundary parameters, so the "
        "parameters are set first - the manual's own order.",
        "boundary parametric set assign p1 p2 parameters curve",
        "constrnt.htm","parametric boundaries","boundaries","",
        "set {selector} boundary {boundary}",
        {selectorParam("selector","Elements",
                       "An element generator, for example `vertex[3]`.","vertex[1]"),
         elementNumberParam("boundary","Boundary",
                            "The boundary's number, as the engine published it.","1","selector")});

    list << make("model.boundary_unset","Take elements off a boundary...","Model",
        "Remove a declared parametric boundary from the elements the "
        "generator names. They keep the positions they have.",
        "boundary unset remove release parametric",
        "constrnt.htm","parametric boundaries","boundaries","",
        "unset {selector} boundary {boundary}",
        {selectorParam("selector","Elements",
                       "An element generator, for example `vertex[3]`.","vertex[1]"),
         elementNumberParam("boundary","Boundary",
                            "The boundary's number, as the engine published it.","1","selector")});

    list << make("model.boundary_parameter","Set a boundary parameter...","Model",
        "Set one boundary parameter of a vertex on a parametric boundary. The "
        "vertex's coordinates are the boundary's coordinate functions of these "
        "parameters, so this is how such a vertex is moved.",
        "boundary parameter p1 p2 vertex parametric move coordinate",
        "constrnt.htm","parametric boundaries","boundaries","",
        "{vertex}.{parameter} := {value}",
        {selectorParam("vertex","Vertex","A single vertex, for example "
                       "`vertex[3]`. The Model panel fills this from the "
                       "selection.","vertex[1]"),
         nameParam("parameter","Parameter","The parameter's name: `p1` for the "
                   "first, `p2` for the second, and so on.","p1"),
         numberParam("value","Value","A number, or any Evolver expression that "
                     "evaluates to one.","0")});

    list << make("model.fix","Fix elements...","Model",
        "Fix the elements the generator names, so the solver does not move "
        "them. A fixed vertex stays where it is; fixing an edge or facet "
        "fixes it as an element.",
        "fixed fix set immobile pin vertex edge facet",
        "commands.htm","set","model_loaded","",
        "set {selector} fixed",
        {selectorParam("selector","Elements",
                       "An element generator, for example `vertex[3]`.","vertex[1]")});

    list << make("model.unfix","Unfix elements...","Model",
        "Release the elements the generator names, so the solver may move "
        "them again.",
        "fixed unfix unset release free vertex edge facet",
        "commands.htm","unset","model_loaded","",
        "unset {selector} fixed",
        {selectorParam("selector","Elements",
                       "An element generator, for example `vertex[3]`.","vertex[1]")});

    list << make("display.auto","Engine display","View",
        "Turn the engine's own display publication on or off.",
        "autodisplay display redraw view graphics",
        "toggle.htm","autodisplay","model_loaded","D",
        "autodisplay {state}",
        {enumParam("state","Display","Whether the engine publishes a display.",
                   {"on","off"})});

    // 21ah: display entry and edge/facet predicates. A bare show (like s)
    // enters the graphics prompt; show_expr only updates an existing display.
    list << make("display.open","Open engine graphics prompt","View",
        "Capture a display and enter Graphics command. Enter q there to return "
        "to the main prompt and publish the snapshot to the integrated viewport.",
        "s show graphics prompt display", "commands.htm","show","model_loaded","s","show");
    list.last().letterTemplate="s";
    list.last().coverageRow="display.open";
    list << make("display.text_add","Add positioned text...","View",
        "Create engine-owned text. Coordinates run from (0,0) at lower left "
        "to (1,1) at upper right. Save the returned ID in the named variable; "
        "reload clears these annotations. Height is in window units; 0.04 suits most "
        "views. No font or color setting.",
        "display_text annotation caption text","commands.htm","display_text","model_loaded","",
        "{name} := display_text({x},{y},{size},{text})",
        {nameParam("name","ID variable","This variable receives the engine's returned ID.","gui_text_id"),
         numberParam("x","Window x","Lower left is 0; upper right is 1.","0.1"),
         numberParam("y","Window y","Lower left is 0; upper right is 1.","0.9"),
         numberParam("size","Height","Font height in window units.","0.04"),
         quotedParam("text","Caption","Engine text, including quotes and line breaks.","Caption")});
    list.last().parameters.last().multiline=true;
    list.last().coverageRow="display.text";
    list << make("display.text_delete","Delete positioned text...","View",
        "Remove the engine text with this ID. IDs belong to the current model "
        "generation; an unused valid ID is a no-op.",
        "delete_text annotation caption","commands.htm","delete_text","model_loaded","",
        "delete_text({id})",{countParam("id","Text ID","Use the published annotation ID.","1",1,100)});
    list.last().coverageRow="display.text";
    list << make("display.colorfile","Set graphics colour file...","View",
        "Select a backend colormap file. Its palette is not carried by the "
        "snapshot and cannot be applied by the integrated viewport.",
        "colorfile colormap palette","toggle.htm","colorfile","display_colormap","",
        "colorfile := {path}",{fileParam("path","Colormap file","Backend colormap resource.",true)});
    list.last().coverageRow="display.text";
    for(const auto &word : QStringList{"show","show_expr"}) {
        const QString effect=word=="show"
            ? "Redraw; with autodisplay off this enters Graphics command (q returns)."
            : "Set the predicate; redraw only while autodisplay is on. Otherwise use Open engine graphics prompt.";
        list << make("display."+word,"Set "+word+" predicate...","View",
            effect,"show show_expr predicate visibility edges facets",
            "commands.htm",word,"model_loaded","",word+" {element} where {predicate}",
            {enumParam("element","Elements","Which display predicate to set.",{"facets","edges"}),
             elementNumberParam("predicate","Show when","Boolean expression on each selected element.","1","element")});
        list.last().coverageRow="display.open";
        list << make("display."+word+"_default","Restore "+word+" defaults...","View",
            "Restore all facets or the engine's special-edge default. "+effect,
            "show show_expr restore default edges facets","commands.htm",word,
            "model_loaded","",word+" {element}",
            {enumParam("element","Elements","Restore this element type's default predicate.",{"facets","edges"})});
        list.last().coverageRow="display.open";
    }

    for(const auto &word : QStringList{"close_show","show_off"}) {
        list << make("display."+word,"Close native display ("+word+")","View",
            "Close the engine's native graphics window, where one exists.",
            "close_show show_off backend graphics","commands.htm",word,
            "close_native_display","",word);
        list.last().coverageRow="display.backend";
    }

    list << make("display.transform_color","Set transform color swap...","View",
        "Set the engine's indexed color entry to 0 (same colors) or 1 (swap front/back). "
        "This array is documented read-only, but this engine accepts indexed writes. "
        "The command requests a display after writing; swaps take effect when "
        "the engine's transform color flag is active.",
        "view_transform_swap_colors transform color swap","graphics.htm","view_transform_swap_colors",
        "transform_color_array","","{ view_transform_swap_colors[{index}] := {value}; show_trans \"\"; }",
        {countParam("index","Transform index","Use a current published index, including the engine's identity.","1",1,1000000),
         enumParam("value","Color behavior","0 retains colors; 1 swaps front/back colors.",{"0","1"})});
    list.last().coverageRow="display.backend";
    const QList<QPair<QString,QString>> rotations={
        {"u","Tip up"},{"d","Tip down"},{"r","Rotate right"},
        {"l","Rotate left"},{"c","Roll clockwise"},{"C","Roll counterclockwise"}};
    for(const auto &pair : rotations) {
        list << make("display.rotate_"+pair.first,pair.second+" (graphics "+pair.first+")","View",
            "One graphics "+pair.first+" step: 6 degrees. Updates the shared viewport camera.",
            "camera rotate tip roll graphics "+pair.first,"graphics.htm","graphics commands",
            "model_loaded","","show_trans "+Actions::quoteString(pair.first));
        list.last().coverageRow="display.rotate";
    }
    list << make("display.navigate","Camera zoom, fit or pan...","View",
        "Graphics z/s scales by 1.2 or its inverse; R fits the engine bounds; "
        "m centers the displayed bounds. Arrows translate by 0.25. "
        "These change the camera, leaving surface geometry intact.",
        "camera graphics zoom fit center arrows pan","graphics.htm","graphics commands",
        "model_loaded","","show_trans {key}",
        {enumParam("key","Graphics command","z: zoom in; s: zoom out; R: fit; m: center; "
            "Arrow keys: up, down, right, left.",{"z","s","R","m","up","down","right","left"})});
    list.last().coverageRow="display.zoom_fit_center";
    list << make("display.surface_zoom","Isolate surface around vertex...","View",
        "Removes surface elements outside this vertex radius and fixes the cut edges. "
        "This changes the model. Save a snapshot first if you need the complete surface. "
        "Sends noninteractive zoom, equivalent to built-in Z with those prompt answers.",
        "zoom Z vertex radius crop isolate surface","commands.htm","zoom",
        "surface_zoom","Z","zoom {vertex} {radius}",
        {countParam("vertex","Vertex number","Current engine vertex number.","1",1,1000000000),
         numberParam("radius","Cut-off radius","A positive radius; this removes geometry outside it.","1")});
    list.last().coverageRow="display.zoom_fit_center";
}

void registerDisplay(QList<ActionSpec> &list)
{
    // ---- phase 17: advanced display ------------------------------------
    // Every entry here is a spelling the engine already accepts. The
    // visibility group goes through `show_trans "..."`, which is exactly the
    // graphics-mode key processor (`src/grapher.c` view_transform) reached
    // from the ordinary command prompt, so the GUI needs no graphics prompt
    // and no second parser. Those keys *flip* their flag rather than set it,
    // which is why the panel reconciles each one from the published state.
    const QList<std::tuple<QString,QString,QString,QString,QString>> displayToggles={
        // id suffix, engine toggle word, title, manual file, manual anchor
        {"facet_colors","facet_colors","facet colouring","toggle.htm","facet_colors"},
        {"rgb_colors","rgb_colors","RGBA element colours","toggle.htm","rgb_colors"},
        {"shading","shading","orientation shading","toggle.htm","shading"},
        {"backcull","backcull","back-face culling","toggle.htm","backcull"},
        {"interp_normals","interp_normals","interpolated normals","toggle.htm","interp_normals"},
        {"smooth_graph","smooth_graph","smooth Lagrange plotting","toggle.htm","smooth_graph"},
        {"bezier_basis","bezier_basis","Bezier basis polynomials","toggle.htm","bezier_basis"},
        {"circular_arc_draw","circular_arc_draw","circular arc drawing","toggle.htm","circular_arc_draw"},
        {"colormap","colormap","colormap colouring","toggle.htm","colormap"},
        {"thicken","thicken","thickened facet backs","toggle.htm","thicken"},
        {"show_inner","show_inner","inner facets","toggle.htm","show_inner"},
        {"show_outer","show_outer","outer facets","toggle.htm","show_outer"},
        {"full_bounding_box","full_bounding_box","full window bounding box","toggle.htm","full_bounding_box"},
        {"visibility_test","visibility_test","PostScript visibility testing","toggle.htm","visibility_test"},
        {"view_4d","view_4d","four-dimensional output","toggle.htm","view_4d"},
        {"labels","labelflag","element-number labels","toggle.htm","labelflag"},
        {"grid_lines","gridflag","PostScript grid lines","toggle.htm","ps_gridflag"},
        {"crossings","crossingflag","PostScript crossings","graphics.htm","crossings"},
        {"ps_colors","ps_colorflag","PostScript colour","toggle.htm","ps_colorflag"}};
    for(const auto &item : displayToggles) {
        const auto &suffix=std::get<0>(item),&word=std::get<1>(item);
        const auto &what=std::get<2>(item);
        const auto &file=std::get<3>(item),&anchor=std::get<4>(item);
        list << make("display."+suffix,"Set "+word+"...","View",
            "Turn the engine's "+what+" setting on or off.",
            word+" display graphics "+what,file,anchor,
            "model_loaded","", word+" {state}",
            {enumParam("state","State","The engine toggle state.",{"on","off"})});
    }

    list << make("display.clip_view","Clip view","View",
        "Clip the display with the planes in clip_coeff[][].",
        "clip clipping plane clip_view section",
        "graphics.htm","clip view","model_loaded","",
        "clip_view {state}",
        {enumParam("state","State","Whether graphgen applies the clipping planes.",
                   {"on","off"})});
    list << make("display.slice_view","Slice view","View",
        "Show the cross-section defined by slice_coeff[].",
        "slice cross section plane slice_view",
        "graphics.htm","slice view","model_loaded","",
        "slice_view {state}",
        {enumParam("state","State","Whether graphgen takes the cross-section.",
                   {"on","off"})});
    list << make("display.clip_coeff","Set a clipping-plane coefficient...","View",
        "Set one coefficient of one clipping plane. A plane is "
        "a*x + b*y + c*z = d and the visible side is the one below d.",
        "clip coefficient plane clip_coeff a b c d",
        "graphics.htm","clip_coeff","model_loaded","",
        "clip_coeff[{plane}][{index}] := {value}",
        {countParam("plane","Plane","Which clipping plane, 1 to 10.","1",1,10),
         countParam("index","Coefficient","1..space dimension for a normal "
                    "component, one past it for the plane constant.","1",1,9),
         numberParam("value","Value","A number or Evolver expression.","0")});
    list << make("display.slice_coeff","Set a slice-plane coefficient...","View",
        "Set one coefficient of the slicing plane.",
        "slice coefficient plane slice_coeff a b c d",
        "graphics.htm","slice_coeff","model_loaded","",
        "slice_coeff[{index}] := {value}",
        {countParam("index","Coefficient","1..space dimension for a normal "
                    "component, one past it for the plane constant.","1",1,9),
         numberParam("value","Value","A number or Evolver expression.","1")});

    list << make("display.torus_mode","Periodic display mode...","View",
        "Choose how the engine draws a periodic model's fundamental cell.",
        "torus periodic raw clipped connected cells wrap",
        "toggle.htm","clipped","torus","",
        "{mode}",
        {enumParam("mode","Mode","raw_cells keeps the stored cell, "
                   "clipped_cells clips to the unit cell, connected_cells "
                   "keeps each body in one piece.",
                   {"raw_cells","clipped_cells","connected_cells"})});
    list << make("display.transforms","Show view transforms","View",
        "Show or hide the extra copies in view_transforms[][][].",
        "transforms copies symmetry periodic view_transforms",
        "toggle.htm","transforms","model_loaded","",
        "transforms {state}",
        {enumParam("state","State","Whether graphgen expands the copies.",
                   {"on","off"})});
    list << make("display.transform_depth","Generate transforms to a depth...","View",
        "Generate the view-transform list from the datafile's generators, to "
        "the given word length.",
        "transform depth generators copies symmetry",
        "commands.htm","transform_depth","model_loaded","",
        "transform_depth := {depth}",
        {countParam("depth","Depth","Word length in the generators.","1",0,12)});
    list << make("display.transform_expr","Generate transforms from an expression...","View",
        "Generate the view-transform list from a generator word expression.",
        "transform expression generators copies symmetry",
        "commands.htm","transform_expr","model_loaded","",
        "transform_expr {expression}",
        {quotedParam("expression","Generator expression",
                     "A generator word expression, for example `abc*`.","a")});

    // grapher.c view_transform keys, reached from the command prompt by
    // `show_trans`. Each flips one flag, so the control is a toggle button
    // reconciled from the published `display` block, never a setter.
    const QList<std::tuple<QString,QString,QString,QString>> displayKeys={
        {"edges","e","Toggle showing all edges","e (graphics)"},
        {"triple_edges","E","Toggle showing triple edges","e (graphics)"},
        // 2.70a removed the H (hidden surface) key and web.hide_flag.
        {"bounding_box","b","Toggle the outline box","bounding box"},
        {"boundary_facets","B","Toggle showing facets on a boundary","B (graphics)"},
        {"wall_facets","w","Toggle suppressing wall facets","w (graphics)"},
        {"ridge_colors","v","Toggle ridge colouring","v (graphics)"},
        {"fill_color_up","+","Increase the fill colour index","+ (graphics)"},
        {"fill_color_down","-","Decrease the fill colour index","- (graphics)"},
        {"center","m","Centre the view on the surface","m (graphics)"}};
    for(const auto &item : displayKeys) {
        const auto &suffix=std::get<0>(item),&key=std::get<1>(item);
        const auto &title=std::get<2>(item),&anchor=std::get<3>(item);
        list << make("display."+suffix,title,"View",
            title+". This sends the engine's own graphics command `"+key+
            "`, which flips the setting rather than setting it.",
            "graphics display "+suffix+" show_trans",
            "graphics.htm",anchor,"model_loaded","",
            "show_trans "+Actions::quoteString(key));
    }

    list << make("display.thickness","Set facet back thickness...","View",
        "Set the offset the back of a two-sided facet is drawn at.",
        "thickness thicken back facet offset",
        "syntax.htm","thickness","model_loaded","",
        "thickness := {value}",
        {numberParam("value","Thickness","A number or Evolver expression.","0.001")});
    list << make("display.string_curve_tolerance","Set curved-edge tolerance...","View",
        "Set the angle, in degrees, a curved edge is tessellated to.",
        "string curve tolerance quadratic lagrange tessellation smooth",
        "syntax.htm","string_curve_tolerance","model_loaded","",
        "string_curve_tolerance := {value}",
        {numberParam("value","Degrees","A positive Evolver expression.","2")});
    list << make("display.element_color","Set element colour...","View",
        "Set the colour of elements the generator names. `color` is the edge "
        "or facet colour, `frontcolor` and `backcolor` are the two sides of a "
        "facet.",
        "color frontcolor backcolor facet edge paint appearance",
        "commands.htm","set","model_loaded","",
        "set {selector} {attribute} {color}",
        {selectorParam("selector","Elements","An element generator, for "
                       "example `facet[1]` or `facets where id < 5`.","facet[1]"),
         enumParam("attribute","Attribute","Which colour attribute to set.",
                   {"color","frontcolor","backcolor"}),
         enumParam("color","Colour","An Evolver colour word.",evolverColorNames())});
    list << make("display.opacity","Set facet opacity...","View",
        "Set the engine's facet opacity value.",
        "opacity transparency alpha facet",
        "misc.htm","opacity","model_loaded","",
        "set facet opacity {value}",
        {numberParam("value","Opacity","0 is transparent, 1 is opaque.","1")});
}

void registerFiles(QList<ActionSpec> &list)
{
    // ---- phase 19: files, exports and reproducibility --------------------
    list << make("session.system","Run external command...","File",
        "Run a noninteractive command with the engine's system interpreter. "
        "Confirmation shows the exact command line; output goes to the transcript. "
        "External side effects cannot be restored by a checkpoint.",
        "system external command process execute", "commands.htm","system","","",
        "system {command}",
        {quotedParam("command","Command line","The exact system command line. "
                     "Use noninteractive commands; terminal input is unavailable.","")});
    list << make("session.shell","Interactive system shell","File",
        "Start the engine's interactive operating-system shell.",
        "shell terminal external", "commands.htm","shell","external_shell","","shell");
    list.last().coverageRow="session.system";
    for(const auto &choice : QStringList{"8","9","A","B","C"}) {
        const QString title=choice=="8"?"Start Geomview":choice=="9"?"Stop Geomview":
            choice=="A"?"Geomview named pipe":choice=="B"?"Stop Geomview pipe":"Geomview command pipe";
        list << make("export.geomview_"+choice,title+" (P "+choice+")","File",
            "Geomview transport through the engine's P menu; requires a connected reader.",
            "geomview pipe P "+choice,"single.htm","P","geomview_transport","","'P'");
        list.last().coverageRow="export.graphics_menu";
    }
    list << make("display.gv_binary","Geomview binary transport","View",
        "Choose binary or ASCII transport for the Geomview reader.",
        "gv_binary geomview binary ascii", "toggle.htm","gv_binary","geomview_transport","",
        "gv_binary {state}",{enumParam("state","Transport","Binary on or ASCII off.",{"on","off"})});
    list.last().coverageRow="toggle.display_style";
    // Three of the seven graphics output formats have a command of their own
    // that carries the file name; the other four are only reachable through
    // the engine's own `P` output menu, which prompts for the choice and the
    // file name. The registry sends the quoted letter, which the lexer always
    // resolves to the built-in meaning, and the Files panel answers the
    // engine's own prompts from a declared plan. `'P' 6` is deliberately not
    // sent: a quoted letter is SINGLE_LETTER_, so that form means "run P six
    // times", not "menu choice 6" (src/datafile.lex:1091, src/command.yac:445).
    list << make("export.postscript","Export PostScript...","File",
        "Write the current display as an Encapsulated PostScript file. The "
        "grid, crossing, label and colour settings are the engine's own "
        "PostScript toggles; this writes the picture with them as they are.",
        "export postscript ps eps print picture graphics file",
        "graphics.htm","postscript","model_loaded","",
        "postscript {path}",
        {fileParam("path","PostScript file","Where the engine writes the "
                   ".eps file. It is sent as an Evolver string literal.",false)});

    list << make("export.oogl","Export OOGL (Geomview)...","File",
        "Write the surface as an OOGL CPOLY/CNPOLY quadrilateral file. The "
        "engine appends `.quad` to the name it is given, so the file written "
        "is the name plus that suffix.",
        "export oogl geomview quad cpoly pixar minneview graphics file",
        "commands.htm","ooglfile","model_loaded","",
        "ooglfile {path}",
        {fileParam("path","OOGL base name","The engine writes this name with "
                   "`.quad` appended. Soapfilm models only.",false)});

    list << make("export.binary_off","Export binary OFF...","File",
        "Write the display as the binary OFF file `evmovie` reads.",
        "export binary off evmovie movie graphics file",
        "commands.htm","binary_off_file","model_loaded","",
        "binary_off_file {path}",
        {fileParam("path","Binary OFF file","Where the engine writes the "
                   "binary OFF file.",false)});

    list << make("export.graphics_menu","Engine graphics export menu","File",
        "Open the engine's own graphics output menu. The engine then prompts "
        "for the format choice and the file name; the Files panel answers "
        "those prompts for the OFF, triangle and Softimage formats.",
        "export off triangle softimage menu P graphics file output",
        "single.htm","P","model_loaded","P",
        "'P'");
    list.last().letterTemplate="P";

    // 21ae: the engine's current directory is published on every snapshot
    // (`working_directory`, D-103); the File > Working directory dialog shows
    // it and changes it with this entry.  `whereami` is not a directory
    // query: it prints a stack trace at a debugging breakpoint.
    list << make("session.chdir","Change working directory...","File",
        "Change the engine's own working directory. Relative paths in later "
        "commands, and in files it reads, resolve from there.",
        "chdir directory folder cd working path",
        "commands.htm","chdir","","",
        "chdir {path}",
        {[] { auto p=fileParam("path","Directory","An existing directory, sent as an "
                               "Evolver string literal.",false);
              p.directory=true; return p; }()});

    // 21ae: q, x, quit, exit and bye all run the built-in `q` at the main
    // prompt (src/command.c letter_command): the model is released and the
    // engine waits at its file-name prompt (NO_MODEL).  The word `quit` is
    // sent because a datafile can redefine the letter q but not the keyword.
    // File > Exit sends the same `quit` again at the file-name prompt, where
    // src/tmain.c ends the engine with exit code 0.
    list << make("session.quit","Close model","File",
        "Release the loaded model; the engine stays running at its file-name "
        "prompt, where Open loads another datafile. Nothing is saved.",
        "close quit exit bye q x unload model",
        "commands.htm","quit","","q",
        "quit");

    // 21ae: `help <topic>` prints the engine's own entry from doc/evhelp.txt
    // and the related keywords; bare `help` (like h, H and ?) prints the
    // one-letter command overview.  Help > Command help shows that text next
    // to the manual anchor of the same topic.
    {
        auto topic=nameParam("topic","Topic","A keyword, command or name, for "
                             "example chdir. The engine prints its help entry. "
                             "Left empty, bare help prints the overview, the same "
                             "as h, H and ?.",
                             "help");
        topic.optional=true;
        list << make("session.help","Command help...","Help",
            "Print the engine's own help for a keyword, or its overview of the "
            "one-letter commands.",
            "help h ? manual keyword topic documentation",
            "commands.htm","help","","h",
            "help {topic}",
            {topic});
    }

    list << make("session.logfile","Start a transcript log...","File",
        "Ask the engine to copy its own output to a log file. This is the "
        "engine's transcript, not the GUI's history.",
        "logfile log transcript record output session",
        "commands.htm","logfile","","",
        "logfile {path}",
        {fileParam("path","Log file","Where the engine writes its transcript.",
                   false)},
        true);
    list << make("session.logfile_off","Stop the transcript log","File",
        "Stop the engine's transcript log.",
        "logfile log off stop transcript",
        "commands.htm","logfile","","",
        "logfile off",{},true);

    list << make("session.keylogfile","Start a keystroke log...","File",
        "Ask the engine to record the input it receives, which replays as a "
        "command file.",
        "keylogfile keylog input record replay script",
        "commands.htm","keylogfile","","",
        "keylogfile {path}",
        {fileParam("path","Keystroke log","Where the engine records its input.",
                   false)},
        true);
    list << make("session.keylogfile_off","Stop the keystroke log","File",
        "Stop the engine's keystroke log.",
        "keylogfile keylog off stop input",
        "commands.htm","keylogfile","","",
        "keylogfile off",{},true);
}

void registerViewport(QList<ActionSpec> &list)
{
    // VD-2 / VP2: these controls compute the viewport camera locally; nothing
    // is sent to the engine (Viewport::commitCamera).
    const QStringList navigationIds={"front","right","top","back","left","bottom","isometric","home","perspective","selection"};
    const QStringList navigationTitles={"Front","Right","Top","Back","Left","Bottom","Isometric","Home","Perspective (display only)","Zoom to selection"};
    for(int i=0;i<navigationIds.size();++i) {
        list << make("viewport."+navigationIds[i],navigationTitles[i],"View",
            i==8?"Local viewing aid; never changes the engine camera or exports.":"Navigate the viewport camera; nothing is sent to the engine.",
            "viewport navigation orientation camera","graphics.htm","graphics commands","model_loaded","",
            i==8?QString("// Perspective is display only"):QString("// Local viewport camera"));
        list.last().coverageRow=i==8?"display.zoom_fit_center":i<7?"display.rotate":"display.zoom_fit_center";
    }
    const QStringList localIds={"iso2","iso3","iso4","set_home","save_view","preset0","preset1","preset2","animate","roll_left","roll_right"};
    const QStringList localTitles={"Isometric 2","Isometric 3","Isometric 4","Set current as Home","Save view...","Evolver mouse preset","Fusion 360 mouse preset","ANSYS mouse preset","Animate view changes","Roll left 90 degrees","Roll right 90 degrees"};
    for(int i=0;i<localIds.size();++i) {
        const bool camera=i<3||i>=9;
        list << make("viewport."+localIds[i],localTitles[i],"View",
            camera?"Navigate the viewport camera; nothing is sent to the engine.":"Local navigation preference or saved camera; no engine command.",
            "viewport navigation camera preference","graphics.htm","graphics commands","model_loaded","",
            camera?"// Local viewport camera":"// Local navigation preference");
        list.last().coverageRow=camera?"display.rotate":"display.zoom_fit_center";
    }
    list << make("viewport.section","Section plane","View",
        "Drag a section plane and apply engine clip_coeff and clip_view through History.",
        "viewport section clip plane","graphics.htm","clip view","model_loaded","",
        "clip_coeff[{plane}][1] := {a}; clip_coeff[{plane}][2] := {b}; clip_coeff[{plane}][3] := {c}; clip_coeff[{plane}][4] := {d}; clip_view on");
    list.last().coverageRow="display.clip_slice";
    const QStringList sectionTitles={"Section X","Section Y","Section Z","Align section to view","Flip section side"};
    for(int i=0;i<sectionTitles.size();++i) {
        auto spec=list.last();spec.id=QString("viewport.section_%1").arg(i);spec.title=sectionTitles[i];
        list<<spec;
    }
}

void registerDesign(QList<ActionSpec> &list)
{
    const QStringList designIds={"new","open","save","save_as","move","rotate","place","duplicate","delete","suppress","preview_mesh","fill_tank","new_template","add_parameter","remove_fluid"};
    const QStringList designTitles={"New design","Open design...","Save design","Save design As...","Move feature","Rotate feature","Place on face","Duplicate feature","Delete feature","Suppress feature","Preview design mesh","Fill tank","New design from template...","Add design parameter","Remove fluid"};
    for(int i=0;i<designIds.size();++i) {
        list<<make("design."+designIds[i],designTitles[i],"Design","Edit the GUI-owned fluid design document; no engine command.",
                   "fluid design local document","datafile.htm","vertices section","","","",{},false);
        list.last().coverageRow="design.workspace";
    }
    list<<make("design.create_domed_tank","Create domed tank","Design","Create a domed tank wall in the local Design document.",
               "fluid design domed tank create","datafile.htm","vertices section","","","",{},false);
    list.last().coverageRow="design.workspace";
    list<<make("design.configure_tank","Configure tank","Design","Set a tank's flat or spheroidal ends, ring baffle and gas start together.",
               "fluid design tank dome end aspect ratio ring baffle ullage gas start","datafile.htm","vertices section","","","",{},false);
    list.last().coverageRow="design.workspace";
    list<<make("design.role_obstacle","Obstacle","Design","Use a Plate or closed planar sketch as a containment obstacle.",
               "fluid design obstacle vane role","constrnt.htm","general constraints","","","",{},false);
    list.last().coverageRow="design.roles";
    const QStringList primitiveNames={"Box","Cylinder","Sphere","Spherical cap","Plate","Rod","Ring","Cylindrical tank","Box tank","Extrude","Revolve"};
    for (const auto &id : QStringList{"undo", "redo"}) {
        list << make("design." + id, id == "undo" ? "Design undo" : "Design redo", "Design",
                     "Edit the GUI-owned Design undo history; no engine command.",
                     "fluid design local undo redo", "datafile.htm", "vertices section", "", "", "", {}, false);
        list.last().coverageRow = "design.workspace";
        list.last().icon = "ev-" + id;
    }
    for(int i=0;i<primitiveNames.size();++i) {
        list<<make("design.create_"+QString::number(i),"Create "+primitiveNames[i],"Design","Insert a parametric primitive in the local Design document.",
                   "fluid design primitive create","datafile.htm","vertices section","","","",{},false);
        list.last().coverageRow="design.workspace";
    }
    for(const auto &id:QStringList{"new","edit","finish","delete_constraint","tool_select","tool_line","tool_arc","tool_circle","tool_rectangle","tool_dimension","construction"}) {
        list<<make("design.sketch_"+id,"Sketch "+id,"Design","Edit the local constrained sketch with Design Undo.","fluid sketch dimension profile","datafile.htm","vertices section","","","",{},false);
        list.last().coverageRow="design.sketch";
    }
    for (const auto &kind : QStringList{"horizontal", "coincident", "tangent", "equal", "parallel", "perpendicular", "fix", "midpoint", "concentric", "collinear", "symmetric", "on_curve", "curvature"}) {
        list << make("design.sketch_constraint_" + kind, "Sketch " + kind, "Design",
                     "Apply a constraint to the sketch selection with Design Undo.",
                     "fluid sketch constraint", "datafile.htm", "vertices section", "", "", "", {}, false);
        list.last().coverageRow = "design.sketch";
    }
    // R4 (RD-9, Task 40): the create and edit tools, one ribbon action each.
    struct SketchToolAction {
        const char *name;
        const char *title;
        const char *description;
    };
    static const SketchToolAction sketchTools[] = {
        {"centre_rectangle", "Centre rectangle", "Draw a rectangle from its centre and a corner."},
        {"circle_2point", "Circle by two points", "Draw a circle from the two ends of a diameter."},
        {"circle_3point", "Circle by three points", "Draw a circle through three points."},
        {"arc_3point", "Arc by three points", "Draw an arc from its ends and a point on it."},
        {"arc_tangent", "Tangent arc", "Draw an arc tangent to the end of a line, arc or spline."},
        {"point", "Point", "Place a standalone sketch point."},
        {"polygon", "Polygon", "Draw a regular polygon from its centre and a vertex."},
        {"slot", "Slot", "Draw a slot from its two arc centres and a width."},
        {"ellipse", "Ellipse", "Draw an ellipse from its centre, the end of its major axis and its minor radius."},
        {"spline", "Spline", "Draw a spline through fit points."},
        {"trim", "Trim", "Remove the clicked piece of a curve between crossings."},
        {"extend", "Extend", "Extend a curve to the next crossing."},
        {"break", "Break", "Split a curve at its nearest crossings."},
        {"offset", "Offset", "Offset a curve or chain by a distance."},
        {"fillet", "Fillet", "Round a corner where two lines meet."},
        {"mirror", "Mirror", "Mirror the selection about a line."},
        {"pattern", "Rectangular pattern", "Repeat the selection along two directions."},
        {"circular_pattern", "Circular pattern", "Repeat the selection about a centre point."},
        {"project", "Project", "Project the edges of a design face into the sketch."},
    };
    for (const auto &tool : sketchTools) {
        list << make("design.sketch_tool_" + QString(tool.name), tool.title, "Design",
                     QString(tool.description) + " Local sketch edit with Design Undo.",
                     "fluid sketch tool", "datafile.htm", "vertices section", "", "", "", {}, false);
        list.last().coverageRow = "design.sketch";
    }
    for(const auto &id:QStringList{"generate","preview","apply","solve","stop","detach","sweep","run_sweep"}) {
        list<<make("design.study_"+id,"Study "+id,"Design","Generate, validate or run the fluid study.","fluid study workflow","constrnt.htm","general constraints","","","",{},false);
        if(id=="sweep")list.last().title="Sweep...";
        if(id=="run_sweep")list.last().title="Run sweep";
        list.last().coverageRow="design.study";
    }
    const QStringList extraIds = {"show_fluid_setup", "show_mesh", "show_study", "show_results", "show_datafile",
                                  "role_liquid", "role_gas", "role_wall", "role_pinned", "role_film", "role_boundary_curve", "role_constraint",
                                  "contact_angles", "gravity", "measure", "offset_plane", "axis"};
    const QStringList extraTitles = {"Fluid setup", "Mesh settings", "Study settings", "Results", "Show datafile",
                                     "Liquid", "Gas bubble", "Wall", "Pinned edge", "Film", "Boundary curve", "Constraint surface",
                                     "Contact angles", "Acceleration", "Measure", "Offset plane", "Axis"};
    for (int i = 0; i < extraIds.size(); ++i) {
        list << make("design." + extraIds[i], extraTitles[i], "Design",
                     "Edit the GUI-owned design document; no engine command.",
                     "fluid design ribbon", "datafile.htm", "vertices section", "", "", "", {}, false);
        const bool surfaceRole = extraIds[i] == "role_film" || extraIds[i] == "role_boundary_curve" || extraIds[i] == "role_constraint";
        list.last().coverageRow = extraIds[i]=="gravity" ? "design.acceleration" : surfaceRole ? "design.roles" : "design.workspace";
        if(extraIds[i]=="gravity") { list.last().manualFile="../gui/user-guide.html";list.last().manualAnchor="acceleration";list.last().summary="Configure uniform and orbital gravity-gradient acceleration."; }
    }
    // D-259: CAD import into Design (gui/cad/).
    list << make("design.import_cad", "Import CAD...", "Design",
                 "Bring an STL, OBJ or PLY part (STEP and IGES with the CAD import component) into the design as a display-only reference body; no engine command.",
                 "cad import stl obj ply step iges mesh reference part", "../gui/user-guide.html", "importing-cad", "", "", "", {}, false);
    list.last().coverageRow = "design.cad_import";
    list << make("design.import_cavity", "Import planar cavity...", "Design",
                 "Check a closed convex shell with planar walls (STL, OBJ or PLY) in a preview, then create its walls, inward constraints and gas start; no engine command.",
                 "cad import stl cavity box planar convex tank walls constraints", "../gui/user-guide.html", "planar-cavity", "", "", "", {}, false);
    list.last().coverageRow = "design.cad_import";
    list << make("design.cad_convert_face", "Convert face...", "Design",
                 "Turn the selected reference faces into a Patch wall, constraint or pinned edge, a plate obstacle, or a construction plane or axis, in one Undo step; no engine command.",
                 "cad convert face wall patch reference plane axis plate", "../gui/user-guide.html", "converting-faces", "", "", "", {}, false);
    list.last().coverageRow = "design.cad_convert";
    list << make("design.section_to_sketch", "Section to sketch...", "Design",
                 "Cut the selected reference body with a plane and fit the section into a new sketch of lines, arcs and circles, in one Undo step; no engine command.",
                 "cad section sketch plane cut profile reference fit lines arcs", "../gui/user-guide.html", "section-to-sketch", "", "", "", {}, false);
    list.last().coverageRow = "design.cad_section";
    list << make("design.sketch_project_edges", "Project imported edges", "Design",
                 "Project the sharp edges of the visible reference bodies into the sketch as fixed geometry, in one Undo step; no engine command.",
                 "cad project imported edges reference sketch", "../gui/user-guide.html", "section-to-sketch", "", "", "", {}, false);
    list.last().coverageRow = "design.cad_section";
    list << make("design.sketch_project_silhouette", "Project silhouette", "Design",
                 "Project the outline of the visible reference bodies seen along the sketch normal into the sketch, in one Undo step; no engine command.",
                 "cad project silhouette outline reference sketch", "../gui/user-guide.html", "section-to-sketch", "", "", "", {}, false);
    list.last().coverageRow = "design.cad_section";
    list << make("design.convert", "Convert body...", "Design",
                 "Convert the selected reference body into one wall: a profile sketch and a Revolve wall when it is axisymmetric, a section sketch and an Extrude Tube wall when it is prismatic, in one Undo step; no engine command.",
                 "cad convert body revolve profile prism tube wall reference whole", "../gui/user-guide.html", "convert-body", "", "", "", {}, false);
    list.last().coverageRow = "design.cad_convert";
    list << make("design.deviation", "Measure deviation", "Design",
                 "Compare the selected reference with the wall converted from it: colour the reference by distance and report the largest and RMS deviation and the cavity volumes; no engine command.",
                 "cad deviation inspect compare reference converted volume distance", "../gui/user-guide.html", "convert-body", "", "", "", {}, false);
    list.last().coverageRow = "design.cad_convert";
    // D-259 Tasks 24-27: Modify tools.
    list << make("design.combine", "Combine...", "Design",
                 "Make the selected body a Join, Cut or Intersect tool of another body (hole rims for a Cut through a wall), in one Undo step; no engine command.",
                 "cad combine join cut intersect boolean body tool target", "../gui/user-guide.html", "modify-tools", "", "", "", {}, false);
    list.last().coverageRow = "design.cad_modify";
    list << make("design.pattern", "Pattern or mirror...", "Design",
                 "Repeat the selected feature in a line or about an axis, or mirror it across a plane; the copies follow edits of the source; one Undo step, no engine command.",
                 "cad pattern linear circular mirror copy array repeat", "../gui/user-guide.html", "modify-tools", "", "", "", {}, false);
    list.last().coverageRow = "design.cad_modify";
    list << make("design.split", "Split body...", "Design",
                 "Cut the selected wall by a plane and keep one side or both; the cut face is recorded for a symmetry study; one Undo step, no engine command.",
                 "cad split body plane half symmetry cut face", "../gui/user-guide.html", "modify-tools", "", "", "", {}, false);
    list.last().coverageRow = "design.cad_modify";
    list << make("design.offset_face", "Offset face...", "Design",
                 "Add a copy of the selected converted face moved along its outward normal by a distance, exact for planes, cylinders, cones, spheres and tori; one Undo step, no engine command.",
                 "cad offset face shell thickness inner surface wall", "../gui/user-guide.html", "modify-tools", "", "", "", {}, false);
    list.last().coverageRow = "design.cad_modify";
    list << make("design.cad_fit_face", "Fit face as...", "Design",
                 "Refit the selected reference face as a plane, cylinder, sphere, cone or torus and keep the fit for later conversions; no engine command.",
                 "cad fit face freeform primitive residual", "../gui/user-guide.html", "converting-faces", "", "", "", {}, false);
    list.last().coverageRow = "design.cad_convert";
    list<<make("fluid.solve","Run fluid solve","Scripts","Run the visible generated fluid_solve command through Program.","fluid study solve","commands.htm","command definition","model_loaded","","fluid_solve");
    list.last().coverageRow="fluid.study_solve";
    list<<make("fluid.sweep","Run fluid sweep","Scripts","Run the configured generated sweep on an applied design.","fluid sweep fill continuation","commands.htm","procedure definition","model_loaded","","fluid_sweep()");
    list.last().coverageRow="fluid.study_solve";
    list<<make("fluid.report","Update fluid report","Analysis","Explicit generated contact angle and height report.","fluid results angles","commands.htm","procedure definition","model_loaded","","fluid_report()");
    list.last().coverageRow="fluid.results";
    list<<make("fluid.virtual_work","Fluid virtual work...","Analysis","Moves the wall by +/-h, recalculates and restores; vertices are re-projected.","fluid force virtual work","commands.htm","recalc","model_loaded","",
        "{ local fluid_vw_plus, fluid_vw_minus; {offset} := {offset} + 0.0001; recalc; fluid_vw_plus := total_energy - sum(body where volfixed,pressure*(volume-target)); {offset} := {offset} - 2*0.0001; recalc; fluid_vw_minus := total_energy - sum(body where volfixed,pressure*(volume-target)); {offset} := {offset} + 0.0001; recalc; printf \"fluid_virtual_work {offset} %.17g\\n\",-(fluid_vw_plus-fluid_vw_minus)/(2*0.0001); }",
        {nameParam("offset","Wall offset parameter","Generated delta_<wall> parameter.","delta_Top")});
    list.last().coverageRow="fluid.results";
    list<<make("fluid.stability","Check fluid stability","Analysis","Explicit Hessian inertia and five Ritz eigenvalues on the converged model.","fluid stability hessian","commands.htm","eigenprobe","model_loaded","","{ local fluid_ritz_index; eigenprobe -1e-6; ritz(-1e-3,5); for (fluid_ritz_index := 1; fluid_ritz_index <= minimum(5,sizeof(eigenvalues)); fluid_ritz_index += 1) { printf \"fluid_ritz %d %.17g\\n\",fluid_ritz_index,eigenvalues[fluid_ritz_index]; }; }");
    list.last().coverageRow="fluid.results";
    const QStringList hudIds={"style_0","style_1","style_2","style_3","style_4","lighting_0","lighting_1","xray","grid","edges","vertices","tint","shrink","collapse","screenshot"};
    const QStringList hudTitles={"Engine style","Shaded style","Shaded with edges style","Wireframe style","Hidden line style","Studio lighting","Legacy lighting","X-ray","Ground grid","Edge classes","Vertex markers","Orientation tint","Element shrink","Collapse viewport controls","Save viewport image..."};
    const QStringList hudIcons={"eye","style-shaded","style-shaded-edges","style-wireframe","style-hidden-line","sun","sun","ghost","grid-3x3","grid-2x2","circle-dot","eye","box","chevron-down","image"};
    for(int i=0;i<hudIds.size();++i) {
        list<<make("viewport."+hudIds[i],hudTitles[i],"View","Local viewport presentation; no engine command.",
            "viewport display presentation","graphics.htm","graphics commands","","","// Local viewport presentation",{},false);
        list.last().coverageRow="display.zoom_fit_center";list.last().icon=hudIcons[i];
    }
    list<<make("viewport.copy_image","Copy viewport image","View","Copy the rendered viewport to the clipboard.",
        "viewport image clipboard screenshot","graphics.htm","graphics commands","","","// Local viewport image",{},false);
    list.last().coverageRow="display.zoom_fit_center";list.last().icon="copy";
    const QHash<QString,QString> icons={
        {"startup.load","folder-open"},{"file.dump","save"},
        {"evolve.go","play"},{"mesh.refine","grid-2x2"},
        {"viewport.home","house"},{"viewport.selection","focus"},
        {"viewport.perspective","camera"},{"viewport.section","scissors"}};
    for(auto &spec:list) {
        if(icons.contains(spec.id))spec.icon=icons.value(spec.id);
        if(spec.id.startsWith("viewport.") && spec.icon.isEmpty())spec.icon="view-cube";
    }
    struct Placement {
        const char *id;
        const char *tab;
        const char *group;
        int order;
        const char *icon;
        bool large;
    };
    static const Placement placements[] = {
        {"design.sketch_new", "DESIGN", "CREATE", 0, "ev-sketch", true},
        {"design.create_9", "DESIGN", "CREATE", 1, "ev-extrude", false},
        {"design.create_10", "DESIGN", "CREATE", 2, "ev-revolve", false},
        {"design.create_0", "DESIGN", "CREATE", 3, "ev-box", false},
        {"design.create_1", "DESIGN", "CREATE", 4, "ev-cylinder", false},
        {"design.create_2", "DESIGN", "CREATE", 5, "ev-sphere", false},
        {"design.create_4", "DESIGN", "CREATE", 6, "ev-plate", false},
        {"design.create_7", "DESIGN", "CREATE", 7, "ev-tank", false},
        {"design.create_domed_tank", "DESIGN", "CREATE", 8, "ev-tank-domed", false},
        {"design.import_cad", "DESIGN", "INSERT", 0, "ev-import", true},   // D-259
        {"design.cad_convert_face", "DESIGN", "INSERT", 1, "ev-wall", false},   // D-259 Task 10
        {"design.cad_fit_face", "DESIGN", "INSERT", 2, "ev-classify", false},
        {"design.section_to_sketch", "DESIGN", "INSERT", 3, "ev-section", false},   // D-259 Task 15
        {"design.convert", "DESIGN", "INSERT", 4, "ev-revolve", false},   // D-259 Task 22
        {"design.import_cavity", "DESIGN", "INSERT", 5, "ev-cavity", false},   // SE-FIT D2
        {"design.move", "DESIGN", "MODIFY", 0, "ev-move", false},
        {"design.rotate", "DESIGN", "MODIFY", 1, "ev-rotate", false},
        {"design.place", "DESIGN", "MODIFY", 2, "ev-place", false},
        {"design.duplicate", "DESIGN", "MODIFY", 3, "ev-duplicate", false},
        {"design.delete", "DESIGN", "MODIFY", 4, "ev-delete", false},
        {"design.add_parameter", "DESIGN", "MODIFY", 5, "ev-parameter", false},
        {"design.combine", "DESIGN", "SHAPE", 0, "ev-extrude", false},   // D-259 Tasks 24-27
        {"design.pattern", "DESIGN", "SHAPE", 1, "ev-pattern", false},
        {"design.split", "DESIGN", "SHAPE", 2, "ev-trim", false},
        {"design.offset_face", "DESIGN", "SHAPE", 3, "ev-offset", false},
        {"design.configure_tank", "DESIGN", "SHAPE", 4, "ev-tank-family", false},   // SE-FIT D1; SHAPE folds before INSPECT
        {"design.role_liquid", "DESIGN", "ASSIGN", 0, "ev-liquid", false},
        {"design.role_gas", "DESIGN", "ASSIGN", 1, "ev-bubble", false},
        {"design.role_wall", "DESIGN", "ASSIGN", 2, "ev-wall", false},
        {"design.role_pinned", "DESIGN", "ASSIGN", 3, "ev-pinned", false},
        {"design.role_constraint", "DESIGN", "ASSIGN", 4, "ev-constraint", false},
        {"design.role_film", "DESIGN", "ASSIGN", 5, "ev-film", false},
        {"design.role_boundary_curve", "DESIGN", "ASSIGN", 6, "ev-boundary-curve", false},
        {"design.role_obstacle", "DESIGN", "ASSIGN", 7, "ev-obstacle", false},
        {"design.offset_plane", "DESIGN", "CONSTRUCT", 0, "ev-plane", false},
        {"design.axis", "DESIGN", "CONSTRUCT", 1, "ev-axis", false},
        {"design.measure", "DESIGN", "INSPECT", 0, "ev-measure", false},
        {"viewport.section", "DESIGN", "INSPECT", 1, "ev-section", false},
        {"design.preview_mesh", "DESIGN", "INSPECT", 2, "ev-mesh", false},
        {"design.deviation", "DESIGN", "INSPECT", 3, "ev-measure", false},   // D-259 Task 23
        {"design.study_generate", "DESIGN", "STUDY", 0, "ev-generate", true},
        {"design.show_fluid_setup", "FLUID", "MATERIALS", 0, "ev-fluids", false},
        {"design.contact_angles", "FLUID", "CONTACT", 0, "ev-contact", false},
        {"design.gravity", "FLUID", "LOADS", 0, "ev-gravity", false},
        {"design.fill_tank", "FLUID", "LOADS", 1, "ev-fill", false},
        {"design.show_mesh", "MESH", "SIZING", 0, "ev-sizing", false},
        {"design.show_study", "STUDY", "GENERATE", 0, "ev-settings", false},
        {"design.study_preview", "STUDY", "GENERATE", 1, "ev-preview", false},
        {"design.show_datafile", "STUDY", "GENERATE", 2, "ev-show-datafile", false},
        {"design.study_apply", "STUDY", "RUN", 0, "ev-apply", false},
        {"design.study_solve", "STUDY", "RUN", 1, "ev-solve", true},
        {"evolve.go", "STUDY", "RUN", 2, "ev-run", false},
        {"design.study_stop", "STUDY", "RUN", 3, "ev-stop", false},
        {"design.study_sweep", "STUDY", "SWEEP", 0, "ev-settings", false},
        {"design.study_run_sweep", "STUDY", "SWEEP", 1, "ev-run", false},
        {"design.study_detach", "STUDY", "EXPORT", 0, "ev-detach", false},
        {"design.show_results", "RESULTS", "REPORT", 0, "ev-results", false},
        {"design.sketch_tool_select", "SKETCH", "CREATE", 0, "ev-select", false},
        {"design.sketch_tool_line", "SKETCH", "CREATE", 1, "ev-line", false},
        {"design.sketch_tool_rectangle", "SKETCH", "CREATE", 2, "ev-rectangle", false},
        {"design.sketch_tool_circle", "SKETCH", "CREATE", 3, "ev-circle", false},
        {"design.sketch_tool_arc", "SKETCH", "CREATE", 4, "ev-arc", false},
        {"design.sketch_tool_dimension", "SKETCH", "DIMENSION", 0, "ev-dimension", false},
        {"design.sketch_construction", "SKETCH", "MODIFY", 0, "ev-construction", false},
        {"design.sketch_constraint_horizontal", "SKETCH", "CONSTRAINTS", 0, "ev-c-horizontal", false},
        {"design.sketch_constraint_coincident", "SKETCH", "CONSTRAINTS", 1, "ev-c-coincident", false},
        {"design.sketch_constraint_tangent", "SKETCH", "CONSTRAINTS", 2, "ev-c-tangent", false},
        {"design.sketch_constraint_equal", "SKETCH", "CONSTRAINTS", 3, "ev-c-equal", false},
        {"design.sketch_constraint_parallel", "SKETCH", "CONSTRAINTS", 4, "ev-c-parallel", false},
        {"design.sketch_constraint_perpendicular", "SKETCH", "CONSTRAINTS", 5, "ev-c-perpendicular", false},
        {"design.sketch_constraint_fix", "SKETCH", "CONSTRAINTS", 6, "ev-c-fix", false},
        {"design.sketch_constraint_midpoint", "SKETCH", "CONSTRAINTS", 7, "ev-c-midpoint", false},
        {"design.sketch_constraint_concentric", "SKETCH", "CONSTRAINTS", 8, "ev-c-concentric", false},
        {"design.sketch_constraint_collinear", "SKETCH", "CONSTRAINTS", 9, "ev-c-collinear", false},
        {"design.sketch_constraint_symmetric", "SKETCH", "CONSTRAINTS", 10, "ev-c-symmetric", false},
        {"design.sketch_constraint_on_curve", "SKETCH", "CONSTRAINTS", 11, "ev-c-on-curve", false},
        {"design.sketch_constraint_curvature", "SKETCH", "CONSTRAINTS", 12, "ev-c-curvature", false},
        {"design.sketch_tool_centre_rectangle", "SKETCH", "CREATE", 5, "ev-centre-rectangle", false},
        {"design.sketch_tool_circle_2point", "SKETCH", "CREATE", 6, "ev-circle-2point", false},
        {"design.sketch_tool_circle_3point", "SKETCH", "CREATE", 7, "ev-circle-3point", false},
        {"design.sketch_tool_arc_3point", "SKETCH", "CREATE", 8, "ev-arc-3point", false},
        {"design.sketch_tool_arc_tangent", "SKETCH", "CREATE", 9, "ev-arc-tangent", false},
        {"design.sketch_tool_point", "SKETCH", "CREATE", 10, "ev-point", false},
        {"design.sketch_tool_polygon", "SKETCH", "CREATE", 11, "ev-polygon", false},
        {"design.sketch_tool_slot", "SKETCH", "CREATE", 12, "ev-slot", false},
        {"design.sketch_tool_ellipse", "SKETCH", "CREATE", 13, "ev-ellipse", false},
        {"design.sketch_tool_spline", "SKETCH", "CREATE", 14, "ev-spline", false},
        {"design.sketch_tool_trim", "SKETCH", "MODIFY", 1, "ev-trim", false},
        {"design.sketch_tool_extend", "SKETCH", "MODIFY", 2, "ev-extend", false},
        {"design.sketch_tool_break", "SKETCH", "MODIFY", 3, "ev-break", false},
        {"design.sketch_tool_offset", "SKETCH", "MODIFY", 4, "ev-offset", false},
        {"design.sketch_tool_fillet", "SKETCH", "MODIFY", 5, "ev-fillet", false},
        {"design.sketch_tool_mirror", "SKETCH", "MODIFY", 6, "ev-mirror", false},
        {"design.sketch_tool_pattern", "SKETCH", "MODIFY", 7, "ev-pattern", false},
        {"design.sketch_tool_circular_pattern", "SKETCH", "MODIFY", 8, "ev-circular-pattern", false},
        {"design.sketch_tool_project", "SKETCH", "MODIFY", 9, "ev-project", false},
        {"design.sketch_project_edges", "SKETCH", "MODIFY", 10, "ev-project", false},   // D-259 Task 16
        {"design.sketch_project_silhouette", "SKETCH", "MODIFY", 11, "ev-project", false},
        {"design.sketch_finish", "SKETCH", "FINISH", 0, "ev-finish", true},
    };
    for (ActionSpec &spec : list)
        for (const Placement &p : placements)
            if (spec.id == QLatin1String(p.id)) {
                spec.ribbonTab = p.tab;
                spec.ribbonGroup = p.group;
                spec.ribbonOrder = p.order;
                spec.ribbonLarge = p.large;
                spec.icon = p.icon;
            }
    {   // CC-7 (Task 38): the design checks panel.
        auto spec=make("design.checks","Design checks","Design","List design health checks with their fixes; errors block Generate.",
                       "fluid design checks warnings errors fix","../gui/user-guide.html","design-checks","","","",{},false);
        spec.coverageRow="design.channels";spec.ribbonTab="DESIGN";spec.ribbonGroup="INSPECT";spec.ribbonOrder=10;spec.icon="ev-checks";list.append(spec);
    }
    {   // CC-12 (Task 41): regime map setup and run.
        auto spec=make("design.regime_map","Regime map","Design","Set up a regime map over fluid shapes, contact angles and volumes: existence first, then energy.",
                       "fluid regime map existence energy plug drop sleeve","../gui/user-guide.html","regime-map","","","",{},false);
        spec.coverageRow="design.regime_map";spec.ribbonTab="STUDY";spec.ribbonGroup="MAP";spec.ribbonOrder=0;spec.ribbonLarge=true;spec.icon="ev-regime";list.append(spec);
        auto run=make("design.study_run_regime","Run regime map","Design","Run the regime map stage on private worker engines; Stop keeps partial results.",
                      "fluid regime map run existence energy","../gui/user-guide.html","regime-map","","","",{},false);
        run.coverageRow="design.regime_map";run.ribbonTab="STUDY";run.ribbonGroup="MAP";run.ribbonOrder=1;run.icon="ev-run";list.append(run);
        auto show=make("design.show_regime","Regime map results","Design","Show the regime map results: map, E-V branches, existence table and point inspector.",
                       "fluid regime map results existence winners trace","../gui/user-guide.html","regime-map","","","",{},false);
        show.coverageRow="design.regime_map";show.ribbonTab="RESULTS";show.ribbonGroup="REPORT";show.ribbonOrder=1;show.icon="ev-map";list.append(show);
    }
    {   // D-243: critical-point tools (RESULTS > STABILITY) and the convergence monitor (STUDY > MONITOR).
        // GUI-local rows: each opens its dock, whose buttons send their commands through History.
        struct StabilityAction { const char *id, *title, *summary, *keywords, *icon; int order; bool large; };
        for (const auto &entry : QVector<StabilityAction>{
                 {"stability.classify", "Classify point", "Newton check, Hessian inertia and the lowest eigenvalues, then the surface is put back: minimum, saddle, marginal or not critical.",
                  "classify critical point minimum saddle marginal hessian inertia eigenvalue newton stability", "ev-classify", 0, true},
                 {"stability.modes", "Show mode shapes", "Move the surface along one Hessian eigenvector and colour facets by normal displacement; Restore puts it back.",
                  "mode eigenvector shape hessian display stability", "ev-modes", 1, false},
                 {"stability.perturb", "Perturb along a mode", "Push along a mode both ways and relax each push: does the surface come back or fall away?",
                  "perturb relax mode saddle stability", "ev-perturb", 2, false},
                 {"stability.track", "Track lowest eigenvalue", "Lowest eigenvalue against mesh refinement, or against V* along regime-map branches (folds).",
                  "lambda min eigenvalue track refinement fold branch", "ev-lambda", 3, false}}) {
            auto spec = make(entry.id, entry.title, "Analysis", entry.summary, entry.keywords, "../gui/user-guide.html", "stability", "", "", "", {}, false);
            spec.coverageRow = "analysis.critical_point"; spec.ribbonTab = "RESULTS"; spec.ribbonGroup = "STABILITY";
            spec.ribbonOrder = entry.order; spec.ribbonLarge = entry.large; spec.icon = entry.icon; list.append(spec);
        }
        auto monitor = make("stability.convergence", "Convergence monitor", "Analysis",
                            "Relax steps of the running sweep, regime map or g: relative energy change and normal residual per step, like a CFD residual plot.",
                            "convergence residual monitor sweep relax iterations plot", "../gui/user-guide.html", "convergence-monitor", "", "", "", {}, false);
        monitor.coverageRow = "study.convergence_monitor"; monitor.ribbonTab = "STUDY"; monitor.ribbonGroup = "MONITOR";
        monitor.ribbonOrder = 0; monitor.ribbonLarge = true; monitor.icon = "ev-convergence"; list.append(monitor);
    }
    {   // CC-6 (Task 37): place a FluidShape on a Tube wall.
        auto spec=make("design.place_fluid","Place fluid","Design","Place a Tube starting shape or a free drop from a construction extrusion. Local design edit with Design Undo.",
                       "fluid place shape drop plug sleeve bridge blob channel solid construction vessel","../gui/user-guide.html","place-fluid","","","",{},false);
        spec.coverageRow="design.channels";spec.ribbonTab="FLUID";spec.ribbonGroup="PLACE";spec.ribbonOrder=0;spec.ribbonLarge=true;spec.icon="ev-place-fluid";list.append(spec);
    }
    auto limit=make("design.limit_search","Limit search","Design","Bracket a gas body crossing a plane by signed Bond number, gas volume or runtime parameter.",
                    "study limit search gas plane signed bond volume runtime parameter","../gui/user-guide.html","limit-search","","","",{},false);
    limit.coverageRow=limit.id;list.append(limit);
    for(const auto &entry:QVector<QPair<QString,QString>>{{"critical_fill","Critical fill"},{"topology","Topology"}}) {
        auto spec=make("design."+entry.first,entry.second,"Design","Inspect engine probe records and advisory topology.",
                       "critical fill topology moments","../gui/user-guide.html","critical-fill","","","",{},false);
        spec.coverageRow="design."+entry.first;list.append(spec);
    }
}

void registerAutomation(QList<ActionSpec> &list)
{
    auto automation=make("automation.preferences","Automation…","Preferences","Configure agent attachment, consent and project budgets.",
                         "agent MCP automation consent","../gui/user-guide.html","automation","","", "",{},false);
    automation.coverageRow="automation.connect";
    list.append(automation);
    for(const auto &entry:QVector<QPair<QString,QString>>{{"agent.dock","Agent"},{"agent.stop","Stop agent job"},{"agent.pause","Pause agent"},{"agent.revoke","Revoke agent"}}) {
        auto spec=make(entry.first,entry.second,"Automation","Control the attached agent from the Agent dock.",
                       "agent MCP pause stop revoke","../gui/user-guide.html","agent-dock","","","",{},false);
        spec.coverageRow="automation.agent"; list.append(spec);
    }
    struct ResearchAction { const char *id,*title,*group; };
    for(const auto &entry:QVector<ResearchAction>{{"research.new","New","PROJECT"},{"research.open","Open","PROJECT"},{"research.manifest","Manifest","PROJECT"},{"research.workspace","Scoreboard","REPLICATION"},{"research.figures","Figures","REPLICATION"},{"research.discrepancies","Discrepancies","REPLICATION"},{"help.connect_agent","Connect an agent…","AGENT"},{"research.report","Build report","REPORT"}}) {
        auto spec=make(entry.id,entry.title,"Research","Open research project records and review evidence.","research project scoreboard figures agent","../gui/user-guide.html","research-workspace","","","",{},false);
        spec.coverageRow=QString(entry.id)=="research.figures"?"research.figures":QString(entry.id)=="help.connect_agent"?"help.connect_agent":"research.workspace";spec.ribbonTab="RESEARCH";spec.ribbonGroup=entry.group;spec.ribbonOrder=list.size();spec.icon="ev-results";list.append(spec);
    }
    for(auto &spec:list)if(spec.id=="agent.dock"){spec.ribbonTab="RESEARCH";spec.ribbonGroup="AGENT";spec.icon="ev-settings";}
}

QList<ActionSpec> build()
{
    QList<ActionSpec> list;

    registerSession(list);
    registerSolver(list);
    registerAnalysis(list);
    registerMesh(list);
    registerParameters(list);
    registerDisplay(list);
    registerFiles(list);
    registerViewport(list);
    registerDesign(list);
    registerAutomation(list);
    for(auto &action : list) {
        const auto title=MenuLayout::title(action.id);
        if(!title.isEmpty()) action.title=title;
        const auto icon=MenuLayout::icon(action.id);
        if(!icon.isEmpty()) action.icon=icon;
    }
    return list;
}

}

namespace Actions {

Preparation prepare(const ActionSpec &action,const QMap<QString,QString> &values,
                    const QJsonObject &state,bool haveState,bool useLetter)
{
    Preparation result;
    result.capability=availability(action,state,haveState);
    for(const auto &p:action.parameters) {
        if(!applies(p,values)) continue;
        if(!p.optional) result.required<<p.id;
        if(p.kind==ParamSpec::SelectedElement) result.selectionFields<<p.id;
        if(!p.prompt.isEmpty()) result.promptFields<<p.id;
    }
    ActionSpec effective=action;
    if(useLetter && !action.letterTemplate.isEmpty()) effective.commandTemplate=action.letterTemplate;
    result.command=preview(effective,values,&result.error);
    return result;
}

const QList<ActionSpec> &all()
{
    static const QList<ActionSpec> registry=build();
    return registry;
}

const ActionSpec *find(const QString &id)
{
    // D-157: the registry has process lifetime and is immutable. Index its
    // identities once, retaining the linear search's first-match semantics.
    static const QHash<QString,const ActionSpec *> index=[] {
        QHash<QString,const ActionSpec *> entries;
        entries.reserve(all().size());
        for(const auto &action:all())
            if(!entries.contains(action.id)) entries.insert(action.id,&action);
        return entries;
    }();
    return index.value(id,nullptr);
}

ActionSpec fileReadAction(const QString &scope)
{
    ActionSpec action=*find(scope=="load"?"startup.load":"session.read");
    if(scope=="permload" || scope=="addload") {
        action.commandTemplate=scope+" {path}";
        action.manualAnchor=scope;
        action.parameters[0].label="Datafile";
        action.parameters[0].help="An existing datafile.";
        action.title=scope=="permload"?"Replace model and continue":"Add surface";
        action.summary=scope=="permload"?
            "Replace the surface and continue the current command after the new datafile's read section. "
            "Only permanent definitions survive.":
            "Keep the current surface and add a datafile's elements. New elements are renumbered; "
            "declarations may overwrite existing ones. The new datafile's read section is skipped.";
        if(scope=="permload") action.capability="permload";
    }
    return action;
}

QList<const ActionSpec *> search(const QString &query)
{
    QList<const ActionSpec *> hits;
    const auto terms=query.simplified().toLower().split(' ',Qt::SkipEmptyParts);
    for(const auto &action : all()) {
        const auto haystack=(action.title+' '+action.id+' '+action.menu+' '+
            action.summary+' '+action.keywords+' '+action.commandTemplate+' '+
            action.letter+' '+MenuLayout::path(action.id)).toLower();
        bool all=true;
        for(const auto &term : terms) if(!haystack.contains(term)) { all=false; break; }
        if(all) hits << &action;
    }
    return hits;
}

Status availability(const ActionSpec &action,const QJsonObject &values,bool haveState)
{
    Status status;
    // An action that requires neither a model nor a capability has nothing to
    // look up, so an engine that has published nothing yet does not make it
    // unknown. Anything else does: unknown is reported as unknown.
    if(!haveState) {
        if(!action.needsModel && action.capability.isEmpty()) {
            status.state=Availability::Available;
            return status;
        }
        status.state=Availability::Unknown;
        status.explanation="The engine has not published its state yet, so whether "
            "this operation is available is unknown. It is not disabled.";
        return status;
    }
    const bool model=values.value("model_present").toBool();
    if(action.needsModel && !model) {
        status.state=Availability::NeedsModel;
        status.explanation="No model is loaded. Open a datafile first.";
        return status;
    }
    if(action.capability.isEmpty()) {
        status.state=Availability::Available;
        return status;
    }
    if(action.coverageRow=="mesh.merge_rebody" && action.id.endsWith("_merge")) {
        const auto model=values.value("model_type").toString();
        if((action.id=="mesh.vertex_merge" && model!="linear" && model!="quadratic") ||
           (action.id!="mesh.vertex_merge" && model!="linear")) {
            status.state=Availability::Disabled;
            status.explanation=action.id=="mesh.vertex_merge"?
                "The engine supports vertex_merge only in linear or quadratic models (modify.c).":
                "The engine supports edge_merge and facet_merge only in linear models (modify.c).";
            return status;
        }
        if(action.id=="mesh.facet_merge" && values.value("representation").toString()!="soapfilm") {
            status.state=Availability::Disabled;
            status.explanation="Facet merging requires the soapfilm representation.";
            return status;
        }
    }
    // UI sweep: the fluid.* actions run procedures that only a generated
    // fluid design defines (fluid/generator.cpp). On any other model
    // fluid_solve was a syntax error and the others did nothing. The engine
    // publishes its procedure names in `symbols` (plus `extra_symbol_names`
    // when the list is budgeted); an engine that publishes no symbols leaves
    // the rule unapplied rather than guessing.
    if(action.id.startsWith("fluid.") && values.contains("symbols")) {
        const QString needed=action.id=="fluid.solve"?"fluid_solve":
                             action.id=="fluid.sweep"?"fluid_sweep":"fluid_report";
        bool found=values.value("extra_symbol_names").toString().split(' ',Qt::SkipEmptyParts).contains(needed);
        for(const auto &item : values.value("symbols").toArray())
            found|=item.toObject().value("name").toString()==needed;
        if(!found) {
            status.state=Availability::Disabled;
            status.explanation="The loaded model defines no "+needed+": apply a Design whose study "
                "generates it (Model > Fluid design > Study > Apply study to Evolve), then run this.";
            return status;
        }
    }
    // UI sweep: with colormap on, graphgen.c asks "Enter name of colormap
    // file" in every redraw, and the GUI redraws after every command, so each
    // later command stopped at that prompt. The colormap file is a backend
    // palette the integrated viewport does not use (as display.colorfile).
    // While it is off it cannot usefully be turned on; while a datafile has
    // it on, the control stays available so it can be turned off.
    if(action.id=="display.colormap") {
        const auto display=values.value("display").toObject();
        if(display.contains("colormap") && !display.value("colormap").toBool()) {
            status.state=Availability::Disabled;
            status.explanation="Unavailable in the integrated viewport: colormap reads a backend colormap "
                "file and the engine would ask for that file at every redraw.";
            return status;
        }
    }
    // UI sweep: transform_expr builds view transforms from the datafile's
    // view transform generators; with none the engine answers "No generator".
    if(action.id=="display.transform_expr") {
        const auto display=values.value("display").toObject();
        if(display.contains("transform_generator_count") &&
           display.value("transform_generator_count").toVariant().toLongLong()==0) {
            status.state=Availability::Disabled;
            status.explanation="The datafile declares no view transform generators, "
                "so there is nothing for transform_expr to compose.";
            return status;
        }
    }
    if(action.id=="analysis.midv" && values.value("model_type").toString()!="quadratic") {
        status.state=Availability::Disabled;
        status.explanation="midv requires a quadratic edge (engine ERROR 2066).";
        return status;
    }
    if(action.id=="analysis.dihedral" && values.value("representation").toString()=="simplex") {
        status.state=Availability::Disabled;
        status.explanation="dihedral requires STRING vertices or SOAPFILM edges (engine ERROR 1467).";
        return status;
    }
    const auto capabilities=values.value("capabilities").toObject();
    if(!capabilities.contains(action.capability)) {
        status.state=Availability::Unknown;
        status.explanation="This engine build does not report the capability \""+
            action.capability+"\", so the operation's availability is unknown. "
            "It has not been reported as disabled.";
        return status;
    }
    if(!capabilities.value(action.capability).toBool()) {
        status.state=Availability::Disabled;
        status.explanation="The engine reports the capability \""+action.capability+
            "\" as unavailable for this build and model.";
        const auto reason=capabilities.value(action.capability+"_reason").toString();
        if(!reason.isEmpty()) status.explanation=reason+" (capability \""+action.capability+"\")";
        return status;
    }
    // UI sweep (D-257): the engine's own preconditions for the Hessian family,
    // published in second_order and capabilities. A field an older engine
    // does not publish leaves the rule unapplied.
    {
        const auto so=values.value("second_order").toObject();
        // analysis.solve is not in this list: solve takes gradient steps first
        // when the pressures are not set.
        static const QStringList hessianRuns={"analysis.hessian","analysis.hessian_seek",
            "analysis.eigenprobe","analysis.ritz","analysis.saddle","analysis.saddle_limit",
            "analysis.lanczos","analysis.lanczos_count","fluid.stability"};
        if((hessianRuns.contains(action.id) || action.id.startsWith("hessian_menu.")) &&
           so.contains("pressures_valid") && !so.value("pressures_valid").toBool()) {
            status.state=Availability::Disabled;
            status.explanation="Run a regular iteration first (Model > Evolution > Step): the model has volume or "
                "fixed-quantity constraints whose pressures are not set yet (hessian.c, ERROR 1606).";
            return status;
        }
        if(action.id=="analysis.solve" && !so.contains("solve_name_taken")) {
            status.state=Availability::Unknown;
            status.explanation="This engine build does not report the solve command, so its availability is unknown.";
            return status;
        }
        if(action.id=="analysis.solve" && so.value("solve_name_taken").toBool()) {
            status.state=Availability::Disabled;
            status.explanation="The model has a procedure, variable or attribute named solve, which takes the "
                "place of the engine's solve command (commands.htm#solve).";
            return status;
        }
        if(action.id=="hessian.special_normal" && !so.value("special_normal").toBool() &&
           so.contains("special_normal_vector_set") && !so.value("special_normal_vector_set").toBool()) {
            status.state=Availability::Disabled;
            status.explanation="The datafile declares no HESSIAN_SPECIAL_NORMAL_VECTOR, and the engine "
                "refuses to turn hessian_special_normal on without it (ERROR 3835).";
            return status;
        }
        if(action.id=="hessian.finite_difference" && so.contains("finite_difference_allowed") &&
           !so.value("finite_difference_allowed").toBool()) {
            status.state=Availability::Disabled;
            status.explanation="Hessian by differences is not implemented for models with volume or "
                "fixed-quantity constraints (evalmore.c, ERROR 3902).";
            return status;
        }
        if(action.id=="diag.reorder_storage" && capabilities.contains("reorder_storage") &&
           !capabilities.value("reorder_storage").toBool()) {
            status.state=Availability::Disabled;
            status.explanation=capabilities.value("reorder_storage_reason").toString();
            if(status.explanation.isEmpty())
                status.explanation="reorder_storage needs the *_order_key extra attributes (ERROR 2188).";
            return status;
        }
    }
    // 21ax: alice() integrates over triangular soap-film facets.
    if(action.id=="debug.alice" && values.value("representation").toString()!="soapfilm") {
        status.state=Availability::Disabled;
        status.explanation="alice integrates a test function over soap-film facets (alice.c); this model is not a soap film.";
        return status;
    }
    // 21at: square_grad() (hessian.c) reads Hessian normal projections that
    // exist only inside a Hessian, so with hessian_normal on every recalc
    // after squared_gradient on crashes this engine (measured: segfault on
    // fe/cube.fe; hessian_normal off works). Either side is refused while the
    // other is on; turning the enabled one off stays available.
    if(action.id=="hessian.squared_gradient" || action.id=="hessian.normal") {
        const auto so=values.value("second_order").toObject();
        const bool square=so.value("squared_gradient").toBool(),normal=so.value("normal").toBool();
        if(action.id=="hessian.squared_gradient" && normal && !square) {
            status.state=Availability::Disabled;
            status.explanation="Turn hessian_normal off first: squared_gradient with hessian_normal on "
                "crashes this engine at the next recalculation (square_grad reads Hessian normal "
                "projections outside a Hessian).";
            return status;
        }
        if(action.id=="hessian.normal" && square && !normal) {
            status.state=Availability::Disabled;
            status.explanation="Turn squared_gradient off first: hessian_normal on with squared_gradient "
                "on crashes this engine at the next recalculation.";
            return status;
        }
    }
    // 21ao: evalmore.c only prints "Everything already quantities." again.
    if(action.id=="model.convert_to_quantities" && values.value("everything_quantities").toBool()) {
        status.state=Availability::Disabled;
        status.explanation="Already converted: the engine publishes everything_quantities 1 "
            "(convert_to_quantities, -q or the everything_quantities datafile keyword).";
        return status;
    }
    // 21an: utility.c wrap_vertex refuses other models (ERROR 4323).
    if(action.id=="model.wrap_vertex") {
        const auto model=values.value("model_type").toString();
        if(model!="linear" && model!="quadratic") {
            status.state=Availability::Disabled;
            status.explanation="The engine wraps vertices only in linear and quadratic models (utility.c, ERROR 4323).";
            return status;
        }
    }
    status.state=Availability::Available;
    return status;
}

QString solveResult(const QJsonObject &values)
{
    const auto so=values.value("second_order").toObject();
    if(!so.contains("solve_status")) return QString();
    static const QStringList texts={"converged and stable (a local minimum)","converged with gradient steps, stability not checked",
        "reached the step limit, not converged","stationary but unstable, not a minimum",
        "stopped by the user, not converged","failed, not converged"};
    const auto code=so.value("solve_status").toString();
    const auto steps=so.value("solve_steps").toString();
    return "Last solve: "+texts.value(code.toInt(),"unknown status")+" (status "+code+", "+steps+
        (steps=="1"?" step":" steps")+", predicted decrease "+so.value("solve_decrement").toString()+")";
}

QString validate(const ParamSpec &parameter,const QString &value,
                 const QMap<QString,QString> &values)
{
    const auto text=value.trimmed();
    if(parameter.optional && text.isEmpty()) return QString();
    switch(parameter.kind) {
    case ParamSpec::SelectedElement: {
        static const QRegularExpression id("^-?[1-9][0-9]*$");
        if(parameter.choices.size()>1)
            return QRegularExpression("^("+parameter.choices.join('|')+")\\["+
                (parameter.orientedReference?QString("-?"):QString())+"[1-9][0-9]*\\]$").match(text).hasMatch()?
                QString():parameter.choices==QStringList{"edge","facet"}?QString("Capture an edge or facet."):
                QString("Capture one of: "+parameter.choices.join(", ")+".");
        bool ok=false; const auto n=text.toLongLong(&ok);
        if(!ok || !id.match(text).hasMatch() || n>INT_MAX || n< -INT_MAX)
            return "Capture a confirmed selection with an integer element ID.";
        if(parameter.choices==QStringList{"vertex"} && n<0)
            return "Vertex merges use positive vertex IDs.";
        return QString();
    }
    case ParamSpec::Count: {
        static const QRegularExpression digits("^[0-9]+$");
        if(text.isEmpty()) return "Enter a whole number.";
        // D-299: the clip count has one named value below zero.
        const bool negative=parameter.minimum<0&&text.startsWith('-');
        if(!digits.match(negative?text.mid(1):text).hasMatch())
            return "A count is a whole number with no sign, point or exponent.";
        bool ok=false; const qlonglong n=text.toLongLong(&ok);
        if(!ok) return "That count is too large to send.";
        if(n<parameter.minimum||n>parameter.maximum)
            return QString("Enter a count between %1 and %2.")
                   .arg(parameter.minimum).arg(parameter.maximum);
        return QString();
    }
    case ParamSpec::Number: {
        if(looksNumeric(text)) return QString();
        const auto problem=expressionProblem(text);
        if(!problem.isEmpty()) return problem;
        // V06: the shared Number schema is a numeric expression.  The typed
        // expression tree reports syntax, arity and type problems; names it
        // cannot resolve here are left to the engine, the final authority.
        Authoring::Expressions::Context context;
        context.allowUnknownSymbols=true;
        // V13a: an expression the engine evaluates on each generated element
        // has that element in scope, so `length` over edges is valid and
        // `area` over edges is still explained before sending.
        if(!parameter.scopeFrom.isEmpty()) {
            const auto generator=values.value(parameter.scopeFrom).trimmed();
            const auto element=Authoring::Expressions::elementOfGenerator(
                generator.section(QRegularExpression("[\\s\\[]"),0,0));
            if(!element.isEmpty()) context.elements << qMakePair(QString(),element);
        }
        const auto parsed=Authoring::Expressions::parse(text,context);
        if(!parsed.expr) return "Not an Evolver expression: "+parsed.diagnostics.value(0).message+".";
        for(const auto &d: Authoring::Expressions::validate(*parsed.expr,context))
            if(d.severity==Authoring::Diagnostic::Error) return d.message+".";
        if(Authoring::Expressions::typeOf(*parsed.expr)==Authoring::Expressions::ValueType::String)
            return "A number is required here, not a string.";
        return QString();
    }
    case ParamSpec::Enum:
        if(parameter.choices.contains(text)) return QString();
        return "Choose one of: "+parameter.choices.join(", ")+".";
    case ParamSpec::FilePath: {
        if(parameter.directory) {
            if(text.isEmpty()) return "Choose a directory.";
            if(!QFileInfo(text).isDir()) return "There is no directory at that path.";
            return QString();
        }
        if(text.isEmpty()) return "Choose a file.";
        if(parameter.mustExist && !QFileInfo(text).isFile())
            return "There is no file at that path.";
        if(!parameter.mustExist) {
            const auto directory=QFileInfo(text).absolutePath();
            if(!QDir(directory).exists())
                return "The folder "+QDir::toNativeSeparators(directory)+" does not exist.";
        }
        return QString();
    }
    case ParamSpec::Selector: {
        if(text.isEmpty()) return "Enter an element generator, for example `edges`.";
        const auto head=text.section(QRegularExpression("[\\s\\[]"),0,0).toLower();
        if(!elementWords.contains(head))
            return "A generator starts with an element word: "+
                   QString("vertices, edges, facets, bodies or facetedges.");
        const auto rest=text.mid(head.size());
        const auto problem=expressionProblem(rest.trimmed().isEmpty()?
                                             QString("1"):rest);
        if(!problem.isEmpty()) return problem;
        return QString();
    }
    case ParamSpec::Text:
        return expressionProblem(text);
    case ParamSpec::Name: {
        static const QRegularExpression identifier("^[A-Za-z_][A-Za-z0-9_]*$");
        if(text.isEmpty()) return "Enter a name.";
        if(!identifier.match(text).hasMatch())
            return "A name is a letter or underscore followed by letters, "
                   "digits or underscores.";
        return QString();
    }
    case ParamSpec::Quoted:
        // Any text can be sent: it becomes one Evolver string literal, and
        // quoting it is what stops it becoming anything else.
        return QString();
    }
    return QString();
}

QString substitute(const ParamSpec &parameter,const QString &value)
{
    const auto text=value.trimmed();
    if(parameter.kind==ParamSpec::FilePath)
        return quoteString(QFileInfo(text).absoluteFilePath());
    // A quoted parameter keeps its own text, including leading and trailing
    // spaces, which is why the untrimmed value is escaped here.
    if(parameter.kind==ParamSpec::Quoted) return quoteText(value);
    return text;
}

bool applies(const ParamSpec &parameter,const QMap<QString,QString> &values)
{
    if(parameter.dependsOn.isEmpty()) return true;
    const auto value=values.value(parameter.dependsOn).trimmed();
    if(!parameter.dependsValue.contains('|') && !parameter.dependsValue.startsWith('!'))
        return value==parameter.dependsValue;
    const bool negate=parameter.dependsValue.startsWith('!');
    const bool listed=parameter.dependsValue.mid(negate?1:0).split('|').contains(value);
    return negate?!listed:listed;
}

QMap<QString,QString> defaults(const ActionSpec &action)
{
    QMap<QString,QString> values;
    for(const auto &parameter : action.parameters)
        values.insert(parameter.id,parameter.defaultValue);
    return values;
}

// 21al2. The attributes the engine accepts in a where clause, per element
// type, as measured on fe/cube.fe. Other pairs are engine errors 1459, 1462,
// 1468, 1473, 1474 and 1269; body coordinates and facetedge coordinates or
// valence end the CLI, so they are refused here.
// 21am1: the scope and where clause are shared with the set and unset
// builders, which put their change between the generator and the clause.
static bool scopedWhere(const ActionSpec &action,const QMap<QString,QString> &values,
                        QString *generator,QString *type,QString *where,QString *error)
{
    auto fail=[&](const QString &why) { if(error) *error=why; return false; };
    for(const auto &parameter : action.parameters) {
        if(!applies(parameter,values)) continue;
        const auto problem=validate(parameter,values.value(parameter.id),values);
        if(!problem.isEmpty()) return fail(parameter.label+": "+problem);
    }
    const bool selected=values.value("scope")=="confirmed selection";
    *generator=selected?values.value("operand").trimmed():values.value("element").trimmed();
    // 21an: a capture of a single-type operand is the bare ordinal; the
    // generator names the type, without the orientation sign.
    if(selected && !generator->isEmpty() && !generator->contains('['))
        for(const auto &parameter : action.parameters)
            if(parameter.id=="operand" && parameter.choices.size()==1)
                *generator=parameter.choices.first()+"["+
                    (generator->startsWith('-')?generator->mid(1):*generator)+"]";
    *type=Authoring::Expressions::elementOfGenerator(generator->section('[',0,0));
    static const QMap<QString,QStringList> attributes={
        {"vertex",{"id","original","valence","fixed","x","y","z"}},
        {"edge",{"id","original","length","valence","color","density","fixed"}},
        {"facet",{"id","original","area","valence","color","density","fixed"}},
        {"body",{"id","original","volume","valence","density","fixed"}},
        {"facetedge",{"id","original","fixed"}}};
    if(!attributes.contains(*type)) return fail("Choose an element type or capture a selection.");
    where->clear();
    const auto test=values.value("test");
    if(test=="attribute comparison") {
        const auto attribute=values.value("attribute");
        if(!attributes.value(*type).contains(attribute))
            return fail("Attribute: "+attribute+" is not available for "+*type+" elements. Use one of: "+
                        attributes.value(*type).join(", ")+".");
        *where=attribute+" "+values.value("comparison")+" "+values.value("value").trimmed();
    } else if(test=="on constraint" || test=="on boundary") {
        const bool constraint=test=="on constraint";
        const auto name=values.value(constraint?"constraint":"boundary").trimmed();
        static const QRegularExpression word("^([1-9][0-9]*|[A-Za-z_][A-Za-z0-9_]*)$");
        if(!word.match(name).hasMatch())
            return fail(QString(constraint?"Constraint":"Boundary")+": enter a number or a declared name.");
        if(*type!="vertex" && *type!="edge" && *type!="facet")
            return fail(QString("Only vertices, edges and facets can be tested for ")+
                        (constraint?"constraints (engine error 1272).":"boundaries (engine error 1274)."));
        *where=(constraint?"on_constraint ":"on_boundary ")+name;
    } else if(test!="every element") return fail("Choose a where condition.");
    if(error) error->clear();
    return true;
}

static QString wherePreview(const ActionSpec &action,const QMap<QString,QString> &values,
                            QString *error)
{
    QString generator,type,where;
    if(!scopedWhere(action,values,&generator,&type,&where,error)) return QString();
    return squeeze(action.commandTemplate.section(' ',0,0)+" "+generator+(where.isEmpty()?QString():" where "+where));
}

// 21am1. Names the attribute builders refuse as extra attribute names: the
// built-in attributes below and the words the command grammar reserves
// around them, which the engine rejects (ERROR 2379, 2532).
static const QStringList reservedAttributeNames={
    "x","y","z","id","original","valence","length","area","volume","density",
    "color","frontcolor","backcolor","fixed","constraint","boundary","target",
    "volconst","pressure","frontbody","backbody","opacity","tag","where","real",
    "integer","attribute","on_constraint","on_boundary"};

// 21am1. What `set` and `unset` change per element type, measured with
// bin/evolver.exe -p1 on fe/cube.fe, fe/mound.fe and fe/cat.fe
// (doc/commands.htm#set, #unset). Fixed is a flag and takes no value; a
// constraint or boundary is named by its number or declared name.
static QString attributeChangePreview(const ActionSpec &action,const QMap<QString,QString> &values,
                                      QString *error)
{
    auto fail=[&](const QString &why) { if(error) *error=why; return QString(); };
    QString generator,type,where;
    if(!scopedWhere(action,values,&generator,&type,&where,error)) return QString();
    const bool set=action.id=="model.set_attribute";
    static const QMap<QString,QStringList> settable={
        {"vertex",{"x","y","z","fixed","constraint","extra attribute"}},
        {"edge",{"density","color","fixed","constraint","extra attribute"}},
        {"facet",{"density","color","frontcolor","backcolor","fixed","constraint","extra attribute"}},
        {"body",{"density","target","volconst","pressure","extra attribute"}}};
    static const QMap<QString,QStringList> unsettable={
        {"vertex",{"fixed","constraint","boundary"}},
        {"edge",{"fixed","constraint","boundary"}},
        {"facet",{"fixed","constraint","boundary","frontbody","backbody"}},
        {"body",{"target","pressure","density"}}};
    const auto &table=set?settable:unsettable;
    if(!table.contains(type))
        return fail(QString("Only vertices, edges, facets and bodies have attributes to ")+(set?"set.":"unset."));
    const auto property=values.value("property");
    if(!table.value(type).contains(property))
        return fail("Attribute: "+property+" cannot be "+(set?"set":"unset")+" on "+type+
                    " elements. Use one of: "+table.value(type).join(", ")+".");
    QString change=property;
    if(property=="extra attribute") {
        const auto name=values.value("extra").trimmed();
        if(reservedAttributeNames.contains(name,Qt::CaseInsensitive))
            return fail("Extra attribute: "+name+" is a built-in word; choose the declared extra attribute's name.");
        const auto index=values.value("index").trimmed().toLongLong();
        change=name+(index>0?QString("[%1]").arg(index):QString())+" "+values.value("amount").trimmed();
    } else if(property=="constraint" || property=="boundary") {
        const auto name=values.value("number").trimmed();
        static const QRegularExpression word("^([1-9][0-9]*|[A-Za-z_][A-Za-z0-9_]*)$");
        if(!word.match(name).hasMatch())
            return fail(QString(property=="constraint"?"Constraint":"Boundary")+": enter a number or a declared name.");
        change+=" "+name;
    } else if(set && property!="fixed") change+=" "+values.value("amount").trimmed();
    if(error) error->clear();
    // An indexed attribute before a where clause ends the engine (measured:
    // `set vertices weight[2] 1.5 where id == 2` is a segmentation fault),
    // so it is sent in the other order the manual documents, which works.
    if(!where.isEmpty() && change.section(' ',0,0).contains('['))
        return squeeze("set "+generator+" where "+where+" "+change);
    return squeeze(QString(set?"set ":"unset ")+generator+" "+change+
                   (where.isEmpty()?QString():" where "+where));
}

// 21am1. `define elementtype attribute name type [dim]` at run time
// (doc/commands.htm#define). A dimension of 0 is not sent: the engine would
// make an empty array, not a single value.
static QString defineAttributePreview(const ActionSpec &action,const QMap<QString,QString> &values,
                                      QString *error)
{
    auto fail=[&](const QString &why) { if(error) *error=why; return QString(); };
    for(const auto &parameter : action.parameters) {
        const auto problem=validate(parameter,values.value(parameter.id),values);
        if(!problem.isEmpty()) return fail(parameter.label+": "+problem);
    }
    const auto name=values.value("name").trimmed();
    if(reservedAttributeNames.contains(name,Qt::CaseInsensitive))
        return fail("Name: "+name+" is a built-in word the engine refuses (ERROR 2379).");
    const auto dimension=values.value("dimension").trimmed().toLongLong();
    if(error) error->clear();
    return "define "+values.value("element")+" attribute "+name+" "+values.value("datatype")+
           (dimension>0?QString("[%1]").arg(dimension):QString());
}

// 21am2. Top-level comma-separated arguments; commas inside brackets or a
// string literal belong to the argument.
QStringList splitArguments(const QString &text)
{
    QStringList parts; QString part; int depth=0; bool inQuote=false;
    for(int i=0;i<text.size();++i) {
        const QChar c=text.at(i);
        if(inQuote) {
            part+=c;
            if(c=='\\' && i+1<text.size()) { part+=text.at(++i); continue; }
            if(c=='"') inQuote=false;
            continue;
        }
        if(c=='"') inQuote=true;
        else if(c=='(' || c=='[' || c=='{') depth++;
        else if(c==')' || c==']' || c=='}') depth--;
        else if(c==',' && depth==0) { parts << part.trimmed(); part.clear(); continue; }
        part+=c;
    }
    parts << part.trimmed();
    return parts;
}

// 21am2. `print new_vertex(...)`, `print new_edge(t,h)`, `print
// new_facet(...)`. Checks that need the published model (space dimension,
// representation) are Shell::elementCreationProblem.
static QString creationPreview(const ActionSpec &action,const QMap<QString,QString> &values,
                               QString *error)
{
    auto fail=[&](const QString &why) { if(error) *error=why; return QString(); };
    if(action.id=="model.new_facet" && values.value("loop")=="typed IDs" && values.value("ids").trimmed().isEmpty())
        return fail("Enter edge IDs in a closed loop (minus reverses an edge), or vertex IDs for a simplex facet.");
    for(const auto &parameter : action.parameters) {
        if(!applies(parameter,values)) continue;
        const auto problem=validate(parameter,values.value(parameter.id),values);
        if(!problem.isEmpty()) return fail(parameter.label+": "+problem);
    }
    QStringList arguments;
    if(action.id=="model.new_vertex") {
        arguments=splitArguments(values.value("coordinates"));
        const auto number=numberParam("x","Coordinate",QString(),QString());
        for(int i=0;i<arguments.size();++i) {
            const auto problem=validate(number,arguments[i]);
            if(!problem.isEmpty()) return fail(QString("Coordinate %1: ").arg(i+1)+problem);
        }
        if(arguments.size()>4)
            return fail("Coordinates: at most 4, the engine's MAXCOORD.");
    } else if(action.id=="model.new_edge") {
        const bool typed=values.value("source")=="typed vertex IDs";
        arguments << values.value(typed?"tail":"tail_vertex").trimmed()
                  << values.value(typed?"head":"head_vertex").trimmed();
        if(arguments[0]==arguments[1])
            return fail("The tail and head must be different vertices.");
    } else {
        if(values.value("loop")=="typed IDs") {
            static const QRegularExpression id("^-?[1-9][0-9]*$");
            arguments=values.value("ids").split(QRegularExpression("[\\s,]+"),Qt::SkipEmptyParts);
            if(arguments.isEmpty()) return fail("Oriented IDs: enter the IDs around the facet.");
            for(const auto &a : arguments) {
                bool ok=false; const auto n=a.toLongLong(&ok);
                if(!id.match(a).hasMatch() || !ok || n>INT_MAX || n< -INT_MAX)
                    return fail("Oriented IDs: "+a+" is not a nonzero whole-number ID.");
            }
        } else {
            const int size=values.value("loop").section(' ',0,0).toInt();
            for(int k=1;k<=size;++k) arguments << values.value(QString("edge%1").arg(k)).trimmed();
        }
        QStringList seen;
        for(const auto &a : arguments) {
            const auto magnitude=a.startsWith('-')?a.mid(1):a;
            if(seen.contains(magnitude))
                return fail("Element "+magnitude+" appears twice; a facet boundary uses each one once.");
            seen << magnitude;
        }
    }
    if(error) error->clear();
    return "print "+action.id.section('.',1)+"("+arguments.join(',')+")";
}

// 21an. reverse_orientation, set/unset of frontbody, backbody and the element
// flags over the shared scope and where choices, and wrap_vertex. Checks
// against the published model (bodies, torus) are Shell::elementFlagProblem.
static QString orientationPreview(const ActionSpec &action,const QMap<QString,QString> &values,
                                  QString *error)
{
    auto fail=[&](const QString &why) { if(error) *error=why; return QString(); };
    if(action.id=="model.wrap_vertex") {
        for(const auto &parameter : action.parameters) {
            if(!applies(parameter,values)) continue;
            const auto problem=validate(parameter,values.value(parameter.id),values);
            if(!problem.isEmpty()) return fail(parameter.label+": "+problem);
        }
        qlonglong code=0;
        if(values.value("transform")=="torus period shifts") {
            // torus.c: each period's wrap is a TWRAPBITS (6) field holding a
            // 5-bit two's complement count (WRAPMASK, WRAPNUM).
            static const QRegularExpression whole("^-?[0-9]{1,2}$");
            const auto parts=values.value("shifts").split(QRegularExpression("[\\s,]+"),Qt::SkipEmptyParts);
            if(parts.isEmpty() || parts.size()>4)
                return fail("Period shifts: one whole number per period, at most 4.");
            bool moved=false;
            for(int k=0;k<parts.size();++k) {
                const int n=parts[k].toInt();
                if(!whole.match(parts[k]).hasMatch() || n< -15 || n>15)
                    return fail("Period shifts: "+parts[k]+" is not a whole number from -15 to 15.");
                code|=qlonglong(n & 31)<<(6*k);
                moved|=n!=0;
            }
            if(!moved) return fail("Period shifts: all zero is the identity; the engine would do nothing.");
        } else code=values.value("code").trimmed().toLongLong();
        if(error) error->clear();
        return QString("wrap_vertex(%1,%2)").arg(values.value("vertex").trimmed()).arg(code);
    }
    QString generator,type,where;
    if(!scopedWhere(action,values,&generator,&type,&where,error)) return QString();
    QString command;
    if(action.id=="model.reverse_orientation") command="reverse_orientation "+generator;
    else {
        const auto word=action.id.section('.',1);
        const bool set=values.value("operation")=="set";
        command=QString(set?"set ":"unset ")+generator+" "+word;
        if(set && (word=="frontbody" || word=="backbody")) command+=" "+values.value("body").trimmed();
    }
    if(error) error->clear();
    return squeeze(command+(where.isEmpty()?QString():" where "+where));
}

QList<QPair<QString,QString>> hessianMenuReplies(const ActionSpec &action,
    const QMap<QString,QString> &values,QString *error)
{
    QList<QPair<QString,QString>> plan;
    if(error) error->clear();
    const QString op=action.id.section('.',1);
    auto fail=[&](const QString &why) {
        if(error) *error=why;
        return QList<QPair<QString,QString>>();
    };
    // hessian_menu's response buffer is 30 bytes, bk.c's 100; atof/atoi read
    // a reply, so only a numeric literal means what the form shows.
    for(const auto &p : action.parameters) {
        if(!applies(p,values) || p.kind==ParamSpec::Enum || p.kind==ParamSpec::FilePath) continue;
        const auto v=values.value(p.id).trimmed();
        if(!looksNumeric(v) || v.toUtf8().size()>29)
            return fail(p.label+": enter a numeric literal of at most 29 characters; the menu does not evaluate expressions.");
    }
    const auto value=[&](const QString &id) { return values.value(id).trimmed(); };
    const QString choice="Choice(";
    auto add=[&](const QString &expect,const QString &answer) { plan.append(qMakePair(expect,answer)); };
    if(op!="project_constraints") add(choice,"1");
    if(op=="newton") { add(choice,"2"); add(choice,"3"); }
    else if(op=="lowest_eigenvalue") add(choice,"E");
    else if(op=="lanczos") add(choice,"L");
    else if(op=="selective_lanczos") add(choice,"R");
    else if(op=="ritz") {
        if(value("vector").toLongLong()>value("count").toLongLong())
            return fail("Eigenvector number: at most the number of eigenvalues.");
        add(choice,"Z"); add("Ritz probe value",value("probe"));
        add("Number of eigenvalues",value("count"));
        add(choice,"X"); add("Eigenvector number",value("vector"));
    }
    else if(op=="eigenprobe") {
        // bk_eigenprobe asks again until an empty reply or q.
        add(choice,"P"); add("Enter probe value",value("probe"));
        add("Enter probe value","q");
    }
    else if(op=="inverse_iteration") {
        add(choice,"V"); add("Enter probe value",value("probe"));
        add("Enter maximum iterations",value("iterations"));
    }
    else if(op=="chebyshev_solution") add(choice,"B");
    else if(op=="chebyshev_eigenvector") {
        // chebychev_ev repeats Max iterations until a pass of zero iterations.
        add(choice,"C"); add("Max iterations",value("iterations"));
        add("Max iterations","0");
    }
    else if(op=="dump") {
        const auto path=value("base");
        const auto absolute=QFileInfo(path).absoluteFilePath();
        if(path.isEmpty() || absolute.contains('\n') || absolute.contains('\r') ||
           absolute.contains(QChar(0)) || absolute.toUtf8().size()>190)
            return fail("Base name: one line of at most 190 UTF-8 bytes (the engine appends _H.dat to a 200-byte buffer).");
        add(choice,"D");
        add("Enter path and base name of Hessian dump files",absolute);
    }
    else if(op=="project_constraints") add(choice,"M");
    else return fail("Unknown hessian_menu operation.");
    const auto motion=value("motion");
    if(motion=="move" || motion=="trial move") {
        add(choice,"4"); add("Step size",value("step"));
        if(motion=="trial move") add(choice,"7");
    }
    else if(motion=="seek") add(choice,"S");
    add(choice,"0");
    return plan;
}

QString preview(const ActionSpec &action,const QMap<QString,QString> &values,
                QString *error)
{
    if(action.id=="analysis.force_dump") {
        const auto entered=values.value("path").trimmed();
        const auto path=QFileInfo(entered).absoluteFilePath();
        if(path.contains('\n') || path.contains('\r') || path.contains(QChar(0)) || path.toUtf8().size()>399) {
            if(error) *error="The E filename reply must be one line of at most 399 UTF-8 bytes.";
            return QString();
        }
    }
    if(action.id=="evolve.longj" || action.id=="evolve.jiggle_once" || action.id=="evolve.gravity_prompt" ||
       action.id=="flow.deturck" || action.id=="flow.homothety" || action.id=="debug.alice") {
        if(action.id=="evolve.longj" && values.value("wave").trimmed()=="r") {
            const auto problem=validate(action.parameters[1],values.value("seed"),values);
            if(!problem.isEmpty()) { if(error) *error=problem; return QString(); }
        }
        const QStringList replyKeys=action.id=="evolve.longj"?QStringList{"wave","phase","amplitude"}:
            action.id=="evolve.gravity_prompt"?QStringList{"value"}:
            action.id=="flow.deturck"?QStringList{"weight"}:action.id=="flow.homothety"?QStringList{"target"}:
            action.id=="debug.alice"?QStringList{"center","vector","size"}:QStringList{"temperature"};
        for(const auto &key : replyKeys) {
            const auto value=values.value(key).trimmed();
            if(value.toUtf8().size()>90 || value.contains('\n') || value.contains('\r') || value.contains(QChar(0))) {
                if(error) *error="Prompt replies must be at most 90 UTF-8 bytes on one line.";
                return QString();
            }
            if(action.id=="evolve.longj" && !value.isEmpty() && value!="r") {
                const auto parts=value.split(QRegularExpression("\\s+"),Qt::SkipEmptyParts);
                bool valid=key!="phase" || parts.size()==1;
                for(const auto &part : parts) {
                    bool ok=false; double n=part.toDouble(&ok);
                    valid &= looksNumeric(part) && ok && std::isfinite(n);
                }
                if(!valid) { if(error) *error="Use numeric components, r, or a blank default."; return QString(); }
            }
        }
    }
    if(action.id=="display.navigate") {
        const auto key=values.value("key", "z");
        const QMap<QString,QString> keys={{"up",QString(QChar(30))},{"down",QString(QChar(31))},
            {"right",QString(QChar(28))},{"left",QString(QChar(29))}};
        if(keys.contains(key)) {
            if(error) error->clear();
            return "show_trans "+quoteString(keys.value(key));
        }
    }
    if(action.id=="display.text_add" &&
       (values.value("text").contains(QChar(0)) || values.value("text").toUtf8().size()>4096)) {
        if(error) *error="Caption must be at most 4096 UTF-8 bytes without NUL.";
        return QString();
    }
    if(action.id=="session.system") {
        const auto line=values.value("command");
        if(line.trimmed().isEmpty() || line.contains('\n') || line.contains('\r') || line.contains(QChar(0))) {
            if(error) *error="Enter one nonempty command line without line breaks or NUL.";
            return QString();
        }
    }
    if(action.id.startsWith("hessian_menu.")) {
        QString problem;
        hessianMenuReplies(action,values,&problem);
        if(!problem.isEmpty()) { if(error) *error=problem; return QString(); }
    }
    if(action.id=="mesh.delete_where" || action.id=="mesh.dissolve_where")
        return wherePreview(action,values,error);
    if(action.id=="model.set_attribute" || action.id=="model.unset_attribute")
        return attributeChangePreview(action,values,error);
    if(action.id=="model.define_attribute")
        return defineAttributePreview(action,values,error);
    if(action.coverageRow=="model.create_elements" && !action.parameters.isEmpty())
        return creationPreview(action,values,error);
    if(action.coverageRow=="model.orientation_and_wrap")
        return orientationPreview(action,values,error);
    // 21ao: the test choice is `not` or nothing before the attribute.
    if(action.id=="analysis.on_quantity" || action.id=="analysis.on_method_instance") {
        const auto test=values.value("test");
        if(test!="contributes" && test!="does not contribute") {
            if(error) *error="Test: choose contributes or does not contribute.";
            return QString();
        }
        auto spec=action;
        spec.id.clear();   // expanded once; the generic substitution follows
        spec.commandTemplate.replace("{test}",test=="does not contribute"?"not ":"");
        spec.parameters.removeIf([](const ParamSpec &p) { return p.id=="test"; });
        return preview(spec,values,error);
    }
    if(action.id.startsWith("viewport.")) {
        if(error)*error="Use the View menu for viewport navigation.";
        return QString();
    }
    QString text=action.commandTemplate;
    for(const auto &parameter : action.parameters) {
        const QString token="{"+parameter.id+"}";
        if(!applies(parameter,values)) { text.replace(token,QString()); continue; }
        const auto value=values.value(parameter.id);
        const auto problem=validate(parameter,value,values);
        if(!problem.isEmpty()) {
            if(error) *error=parameter.label+": "+problem;
            return QString();
        }
        if(action.id=="display.text_add" && parameter.id=="text") {
            QString caption=value;
            caption.replace("\\","\\\\"); caption.replace("\"","\\\"");
            caption.replace("\r","\\r"); caption.replace("\n","\\n");
            caption.replace("\t","\\t");
            text.replace(token,"\""+caption+"\"");
        } else if(action.id=="display.navigate") text.replace(token,quoteString(value));
        else text.replace(token,substitute(parameter,value));
    }
    if(error) error->clear();
    return squeeze(text);
}

QString quoteString(const QString &path)
{
    QString text=QDir::fromNativeSeparators(path);
    text.replace("\\","\\\\");
    text.replace("\"","\\\"");
    return "\""+text+"\"";
}

QStringList redefinedLetters(const QJsonObject &values)
{
    QStringList letters;
    const auto published=values.value("redefined_letters");
    if(!published.isArray()) return letters;
    for(const auto &entry : published.toArray()) {
        const auto letter=entry.toString();
        if(letter.size()==1) letters << letter;
    }
    return letters;
}

QString letterDisclosure(const ActionSpec &action,const QJsonObject &values,
                         bool haveState)
{
    if(action.letter.isEmpty()) return QString();
    const bool quoted=action.commandTemplate.startsWith("'");
    const QString sends=quoted?
        QString("This sends the quoted form %1, which the engine always reads as "
                "the built-in command.").arg(action.commandTemplate):
        QString("This sends the explicit command \"%1\" rather than the bare "
                "letter %2.").arg(action.commandTemplate.section('{',0,0).trimmed(),
                                  action.letter);
    if(!haveState || !values.contains("redefined_letters"))
        return QString("The single letter %1 can be redefined by a datafile or a "
                       "command, and this engine has not reported which letters "
                       "are redefined. %2")
               .arg(action.letter,sends);
    if(redefinedLetters(values).contains(action.letter))
        return QString("The single letter %1 is currently redefined in this model, "
                       "so typing %1 runs the redefinition, not this operation. %2")
               .arg(action.letter,sends);
    return QString("The single letter %1 is not redefined in this model. %2")
           .arg(action.letter,sends);
}

QString documentationRoot()
{
    // Phase 23: an installed GUI uses its own manual first.
    const auto packaged=Install::documentationDirectory();
    if(!packaged.isEmpty()) return packaged;
    const auto path=qEnvironmentVariable("EVOLVERPATH");
    const auto separator=
#ifdef Q_OS_WIN
        QChar(';');
#else
        QChar(':');
#endif
    for(const auto &entry : path.split(separator,Qt::SkipEmptyParts))
        if(QFileInfo(QDir(entry).filePath("commands.htm")).isFile())
            return QDir(entry).absolutePath();
    const auto local=QDir(QDir::currentPath()).filePath("doc");
    if(QFileInfo(QDir(local).filePath("commands.htm")).isFile())
        return QDir(local).absolutePath();
    // A development build run from bin/ or a build tree reads the repo manual.
    return Install::sourceDocumentationDirectory();
}

QString manualPath(const ActionSpec &action,const QString &docRoot)
{
    if(docRoot.isEmpty()||action.manualFile.isEmpty()) return QString();
    auto file=QDir(docRoot).filePath(action.manualFile);
    // The installer places the GUI guide beside the executable and doc/.
    if(!QFileInfo(file).isFile() && action.manualFile=="../gui/user-guide.html")
        file=QDir(docRoot).filePath("../user-guide.html");
    return QFileInfo(file).isFile()?QFileInfo(file).absoluteFilePath():QString();
}

QString manualUrl(const ActionSpec &action,const QString &docRoot)
{
    const auto file=manualPath(action,docRoot);
    if(file.isEmpty()) return QString();
    auto url=QUrl::fromLocalFile(file);
    if(!action.manualAnchor.isEmpty()) url.setFragment(action.manualAnchor);
    return url.toString();
}

}
