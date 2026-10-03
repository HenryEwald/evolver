// Phase 11 - the shared action registry: metadata, capability rules,
// parameter validation and command preview.
//
// Nothing here talks to the engine. It turns one reviewed description of an
// operation into the exact text of an Evolver command, and reports why an
// operation is not available when it is not. The caller dispatches.
#include "actions.h"
#include "selection.h"
#include "authoring/expression.h"
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <tuple>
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
QList<ActionSpec> build()
{
    QList<ActionSpec> list;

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

    list << make("evolve.scale","Set motion scale","Evolve",
        "Set the current scale factor. The scale mode is left as it is: this "
        "sets the value the next iteration starts from, and in optimizing mode "
        "the line search is free to move it again.",
        "scale motion step size m",
        "syntax.htm","scale","model_loaded","",
        "set scale {value}",
        {numberParam("value","Scale",
                     "A number, or any Evolver expression that evaluates to one.",
                     "0.1")});

    // ---- phase 13: first-order solver and scale settings ------------------
    // Each control sends the command that changes exactly the setting it
    // names, so pressing one can never quietly move another. Second-order and
    // Hessian settings are deliberately absent: they are phase 16.
    list << make("evolve.optimize","Optimize scale with bound","Evolve",
        "Put the scale in optimizing mode and set its upper bound. Optimizing "
        "mode line-searches along the gradient each iteration.",
        "optimize optimise scale bound line search maxscale scale_limit",
        "commands.htm","optimize","model_loaded","",
        "optimize {bound}",
        {numberParam("bound","Scale bound",
                     "The upper limit the line search may raise the scale to. "
                     "Evolver's default is 1.","1")});

    list << make("evolve.fix_scale","Fix the scale","Evolve",
        "Turn optimizing mode off, so each iteration moves by exactly the "
        "current scale factor instead of line-searching for one.",
        "fixed scale optimize off motion constant step",
        "commands.htm","optimize","model_loaded","",
        "optimize off");

    list << make("evolve.scale_limit","Set scale bound","Evolve",
        "Set the upper bound on the scale factor without changing the scale "
        "mode.",
        "scale_limit bound maxscale upper limit",
        "datafile.htm","scale_limit","model_loaded","",
        "scale_limit := {value}",
        {numberParam("value","Scale bound",
                     "The upper limit on the scale factor. A number or an "
                     "expression.","1")});

    list << make("evolve.scale_scale","Set motion multiplier","Evolve",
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

    list << make("evolve.ribiere","Polak-Ribiere variant","Evolve",
        "Choose the Polak-Ribiere form of the conjugate gradient coefficient. "
        "It handles restarts better than the Fletcher-Reeves form.",
        "ribiere polak fletcher reeves conjugate gradient gamma",
        "toggle.htm","ribiere","model_loaded","",
        "ribiere {state}",
        {enumParam("state","Polak-Ribiere",
                   "Whether the Polak-Ribiere coefficient is used.",
                   {"on","off"})});

    list << make("evolve.check_increase","Reject energy increases","Evolve",
        "When on, a move that would raise the total energy is refused and the "
        "coordinates are restored.",
        "check_increase increase guard blowup safety energy",
        "toggle.htm","check_increase","model_loaded","",
        "check_increase {state}",
        {enumParam("state","Increase check",
                   "Whether a move that raises the energy is refused.",
                   {"on","off"})});

    list << make("evolve.normalize_force","Area normalization","Evolve",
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
    // One plain `g` per pass is used rather than `g 1`, because a cancelled
    // `g 1` clears the break flag as it leaves its repetition and the loop
    // would carry on: with a plain `g` the break reaches the loop and Stop
    // ends the run at the engine's own safe point.
    list << make("evolve.converge","Run to convergence...","Evolve",
        "Iterate until the total energy changes by less than a threshold, or "
        "until an iteration limit, whichever comes first. The engine evaluates "
        "the test; Stop ends it at the next safe point.",
        "converge convergence threshold tolerance until residual stop energy",
        "commands.htm","do","model_loaded","",
        "{ gui_converge_previous := 0; gui_converge_steps := 0; "
        "do { gui_converge_previous := total_energy; g; "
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
        "Set the gravitational constant used by the gravity energy.",
        "gravity constant G weight",
        "toggle.htm","gravity","gravity","G",
        "set gravity {value}",
        {numberParam("value","Gravity constant",
                     "A number, or any Evolver expression that evaluates to one.",
                     "1")});
    list.last().letterTemplate="G {value}";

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

    list << make("analysis.hessian","Hessian step","Analysis",
        "Take one Newton step using the engine's energy Hessian.",
        "hessian newton second order", "commands.htm","hessian command",
        "hessian","", "hessian");
    list << make("analysis.hessian_seek","Hessian seek...","Analysis",
        "Seek along the Newton direction with an upper step bound.",
        "hessian seek newton second order", "commands.htm","hessian_seek",
        "hessian","", "hessian_seek {maxscale}",
        {numberParam("maxscale","Maximum scale","Upper bound for the line search.","1")});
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
    list << make("hessian.augmented","Set augmented Hessian...","Analysis",
        "Choose whether global constraints use the augmented Hessian form.",
        "augmented hessian constraints", "toggle.htm","augmented_hessian",
        "hessian","", "augmented_hessian {state}",
        {enumParam("state","State","Explicitly enable or disable the augmented form.",{"on","off"})});
    list << make("hessian.epsilon","Set Hessian epsilon...","Analysis",
        "Set the diagonal cutoff used while factoring a Hessian.",
        "hessian epsilon pivot cutoff", "syntax.htm","hessian_epsilon",
        "hessian","", "hessian_epsilon := {value}",
        {numberParam("value","Epsilon","A nonnegative Evolver expression.","1e-10")});
    list << make("hessian.slant_cutoff","Set normal slant cutoff...","Analysis",
        "Set the constrained-vertex slant cutoff for normal Hessian motion.",
        "hessian normal slant cutoff", "syntax.htm","hessian_slant_cutoff",
        "hessian","", "hessian_slant_cutoff := {value}",
        {numberParam("value","Slant cutoff","An Evolver expression.","0")});
    list << make("hessian.factorizer","Select Hessian factorizer...","Analysis",
        "Choose the built-in sparse Hessian factorizer.",
        "ysmp minimal degree factorizer hessian", "toggle.htm","ysmp",
        "hessian","", "ysmp {state}",
        {enumParam("state","Factorizer","YSMP on, or minimal-degree when off.",{"on","off"})});
    list << make("hessian.metis_factor","Use METIS Hessian ordering","Analysis",
        "Use METIS ordering for Hessian factorization when compiled in.",
        "metis factor hessian ordering", "toggle.htm","metis_factor",
        "metis_partitioning","", "metis_factor on");

    list << make("model.order","Model order","Model",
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

    list << make("mesh.pop","Pop non-minimal edges","Mesh",
        "Pop edges whose configuration is not minimal.",
        "pop edge O topology",
        "single.htm","O","edge_popping","O",
        "'O'");
    list.last().letterTemplate="O";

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

    list << make("mesh.delete_selected","Delete selected elements...","Mesh",
        "Delete the elements the generator names. Deleting an edge deletes "
        "the facets on it, and deleting a facet deletes the bodies on it: the "
        "engine removes what would otherwise be left dangling, so the surface "
        "stays a valid complex rather than becoming one with a hole in its "
        "connectivity.",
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

    list << make("mesh.pop_modes","Pop selected edges a given way...","Mesh",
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
                       "from the selection.","edges")});

    list << make("mesh.torus_duplicate","Duplicate torus cell","Mesh",
        "Duplicate the surface across the periodic unit cell.",
        "torus duplicate periodic y cell",
        "single.htm","y","torus_duplication","y",
        "'y'");
    list.last().letterTemplate="y";

    list << make("analysis.metis","METIS partition","Mesh",
        "Partition the surface with METIS.",
        "metis partition parallel graph",
        "commands.htm","metis","metis_partitioning","",
        "metis {parts}",
        {countParam("parts","Partitions","How many partitions METIS should make.",
                    "2",2,1024)});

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

    list << make("model.body_volconst","Set body volconst...","Model",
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
         numberParam("value","Value","A number or Evolver expression.","0")});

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
        {"hidden_surface","H","Toggle hidden-surface display","graphics commands"},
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

    list << make("export.graphics_menu","Graphics output file menu","File",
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

    return list;
}

}

namespace Actions {

const QList<ActionSpec> &all()
{
    static const QList<ActionSpec> registry=build();
    return registry;
}

const ActionSpec *find(const QString &id)
{
    for(const auto &action : all()) if(action.id==id) return &action;
    return nullptr;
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
            action.letter).toLower();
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
        if(!reason.isEmpty()) status.explanation=reason;
        return status;
    }
    status.state=Availability::Available;
    return status;
}

QString validate(const ParamSpec &parameter,const QString &value,
                 const QMap<QString,QString> &values)
{
    const auto text=value.trimmed();
    if(parameter.optional && text.isEmpty()) return QString();
    switch(parameter.kind) {
    case ParamSpec::Count: {
        static const QRegularExpression digits("^[0-9]+$");
        if(text.isEmpty()) return "Enter a whole number.";
        if(!digits.match(text).hasMatch())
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
    return values.value(parameter.dependsOn).trimmed()==parameter.dependsValue;
}

QMap<QString,QString> defaults(const ActionSpec &action)
{
    QMap<QString,QString> values;
    for(const auto &parameter : action.parameters)
        values.insert(parameter.id,parameter.defaultValue);
    return values;
}

QString preview(const ActionSpec &action,const QMap<QString,QString> &values,
                QString *error)
{
    if(action.id=="session.system") {
        const auto line=values.value("command");
        if(line.trimmed().isEmpty() || line.contains('\n') || line.contains('\r') || line.contains(QChar(0))) {
            if(error) *error="Enter one nonempty command line without line breaks or NUL.";
            return QString();
        }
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
        text.replace(token,substitute(parameter,value));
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
    return QString();
}

QString manualPath(const ActionSpec &action,const QString &docRoot)
{
    if(docRoot.isEmpty()||action.manualFile.isEmpty()) return QString();
    const auto file=QDir(docRoot).filePath(action.manualFile);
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
