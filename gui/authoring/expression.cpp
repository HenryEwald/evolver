#include "expression.h"

#include <QHash>
#include <QRegularExpression>
#include <algorithm>
#include <functional>

namespace Authoring {
// 21v: the measured subelement generator rules (programdocument.cpp).
QString subelementProblem(const QString &parent,const QString &child,bool simplex);
namespace Expressions {

namespace {

// Precedence levels transcribed from the %left/%right/%nonassoc table of
// src/command.yac (higher binds tighter).  EQUATION is the datafile '=' used by
// constraint formulas; in a command '=' lexes as EQ_ and is a comparison.
enum Level { EQUATION=1, CONDITIONAL=2, OR=3, AND=4, NOT=5, COMPARE=6, ADD=7,
             MULTIPLY=8, NEGATE=9, POWER=10, PRIMARY=11 };

QString lower(const QString &text) { return text.toLower(); }

Expr node(Kind kind,const QString &text)
{
    Expr result; result.kind=kind; result.text=text; return result;
}

bool isCoordinate(const QString &name)
{
    static const QRegularExpression pattern("^([xyzw]|x[1-9][0-9]*)$",
        QRegularExpression::CaseInsensitiveOption);
    return pattern.match(name).hasMatch();
}

} // namespace

int coordinateIndex(const QString &name)
{
    if(!isCoordinate(name)) return 0;
    const auto key=name.toLower();
    if(key.size()==1) return key=="w"?4:key[0].unicode()-'x'+1;
    return key.mid(1).toInt();
}

int boundaryParameterIndex(const QString &name)
{
    // src/datafile.lex: toupper(lexeme[0])=='P' && isdigit(lexeme[1]) && !lexeme[2]
    if(name.size()!=2 || name[0].toLower()!='p' || !name[1].isDigit()) return 0;
    return name[1].digitValue();
}

Expr substituteBoundaryParameters(const Expr &expr,const QVector<Expr> &values)
{
    if(expr.kind==Kind::Symbol) {
        const int index=boundaryParameterIndex(expr.text);
        if(index>=1 && index<=values.size()) return values[index-1];
    }
    Expr result=expr;
    for(auto &child: result.children) child=substituteBoundaryParameters(child,values);
    return result;
}

namespace {

const QHash<QString,QString> &generatorWords()
{
    // src/datafile.lex maps singular and plural spellings to one token.
    static const QHash<QString,QString> words={
        {"vertices","vertex"},{"vertex","vertex"},{"edges","edge"},{"edge","edge"},
        {"facets","facet"},{"facet","facet"},{"faces","facet"},{"face","facet"},
        {"bodies","body"},{"body","body"},{"facetedges","facetedge"},
        {"facetedge","facetedge"},{"facet_edges","facetedge"},{"facet_edge","facetedge"}};
    return words;
}

} // namespace

// ---- catalog --------------------------------------------------------------

const QList<FunctionInfo> &unaryFunctions()
{
    static const QList<FunctionInfo> list={
        {"abs",1,"ABS","absolute value"},{"sqr",1,"SQR","square"},
        {"sqrt",1,"SQRT","square root"},{"sin",1,"SIN","sine"},{"cos",1,"COS","cosine"},
        {"tan",1,"TAN","tangent"},{"asin",1,"ASIN","arcsine"},{"acos",1,"ACOS","arccosine"},
        {"atan",1,"ATAN","arctangent"},{"sinh",1,"SINH","hyperbolic sine"},
        {"cosh",1,"COSH","hyperbolic cosine"},{"tanh",1,"TANH","hyperbolic tangent"},
        {"asinh",1,"ASINH","inverse hyperbolic sine"},{"acosh",1,"ACOSH","inverse hyperbolic cosine"},
        {"atanh",1,"ATANH","inverse hyperbolic tangent"},{"log",1,"LOG","natural logarithm"},
        {"exp",1,"EXP","exponential"},{"ceil",1,"CEIL_","ceiling"},{"floor",1,"FLOOR_","floor"},
        {"ellipticK",1,"ELLIPTICK","complete elliptic integral K"},
        {"ellipticE",1,"ELLIPTICE","complete elliptic integral E"},
        {"wrap_inverse",1,"WRAP_INVERSE_","inverse of a symmetry-group wrap"}};
    return list;
}

const QList<FunctionInfo> &binaryFunctions()
{
    static const QList<FunctionInfo> list={
        {"atan2",2,"ATAN2_","two-argument arctangent atan2(y,x)"},
        {"pow",2,"POW","power pow(x,y)"},{"minimum",2,"MINIMUM_","smaller of two values"},
        {"maximum",2,"MAXIMUM_","larger of two values"},
        {"incompleteEllipticF",2,"INCOMPLETE_ELLIPTICF","incomplete elliptic integral F(phi,m)"},
        {"incompleteEllipticE",2,"INCOMPLETE_ELLIPTICE","incomplete elliptic integral E(phi,m)"},
        {"wrap_compose",2,"WRAP_COMPOSE_","composition of two symmetry-group wraps"}};
    return list;
}

const QList<OperatorInfo> &operators()
{
    static const QList<OperatorInfo> list={
        {"+","plus",ADD,true,false,ValueType::Numeric,"addition"},
        {"-","minus",ADD,true,false,ValueType::Numeric,"subtraction"},
        {"*","times",MULTIPLY,true,false,ValueType::Numeric,"multiplication"},
        {"/","divide",MULTIPLY,true,false,ValueType::Numeric,"division"},
        {"%","mod",MULTIPLY,true,false,ValueType::Numeric,"real modulus (also spelled mod)"},
        {"idiv","idiv",MULTIPLY,true,false,ValueType::Numeric,"integer division"},
        {"imod","imod",MULTIPLY,true,false,ValueType::Numeric,"integer modulus"},
        {"^","power",POWER,true,false,ValueType::Numeric,"power; left associative"},
        {"==","equal",COMPARE,true,true,ValueType::Boolean,"equality test"},
        {"!=","not equal",COMPARE,true,true,ValueType::Boolean,"inequality test"},
        {"<","less",COMPARE,true,true,ValueType::Boolean,"less than"},
        {">","greater",COMPARE,true,true,ValueType::Boolean,"greater than"},
        {"<=","at most",COMPARE,true,true,ValueType::Boolean,"less than or equal"},
        {">=","at least",COMPARE,true,true,ValueType::Boolean,"greater than or equal"},
        {"&&","and",AND,true,false,ValueType::Boolean,"logical and (also spelled and)"},
        {"||","or",OR,true,false,ValueType::Boolean,"logical or (also spelled or)"},
        {"=","equation",EQUATION,true,false,ValueType::Boolean,"datafile formula equation"},
        {"-","negate",NEGATE,false,true,ValueType::Numeric,"unary minus; binds looser than ^"},
        {"+","unary plus",NEGATE,false,true,ValueType::Numeric,"unary plus"},
        {"!","not",NOT,false,true,ValueType::Boolean,"logical not; binds looser than comparisons"},
        // 21z: src/command.yac rexpr EPRINT_ rexpr, the tightest binding
        // (so eprint 2^3 is (eprint 2)^3).  It prints its operand on standard
        // output and passes the value on, without a datatype (measured).
        {"eprint","print value",PRIMARY,false,true,ValueType::Numeric,
         "prints the value on standard output and passes it on; only as a whole value (misc.htm#eprint)"}};
    return list;
}

const QList<AttributeInfo> &attributes()
{
    // 21i: every src/command.yac getattrib rule with a src/datafile.lex
    // spelling, plus the predefined array extra attributes the lexer names
    // (vertexnormal reads __vertex_normal).  Elements and errors measured
    // on the CLI for each element type (planning/gui/validation/
    // 21i-references/cli/attributes-by-element.txt).  STAR_ has no spelling,
    // so no text reads it; sq_mean_curvature is not an attribute (3573).
    // The first entry stands for every coordinate (x, y, z, w, xN).
    const QStringList all={"vertex","edge","facet","body","facetedge"};
    auto a=[](const char *name,QStringList elements,const char *summary,const char *token,const char *error,
              const char *anchor,QStringList spellings={},int dimensions=0,const char *note="",
              const char *file="elements.htm") {
        AttributeInfo info;
        info.name=QLatin1String(name); info.elements=elements; info.summary=QLatin1String(summary);
        info.token=QLatin1String(token); info.error=QLatin1String(error); info.dimensions=dimensions;
        info.note=QLatin1String(note);
        info.spellings=spellings.isEmpty()?QStringList{info.name}:spellings;
        info.helpFile=QLatin1String(file); info.helpAnchor=QLatin1String(anchor);
        return info;
    };
    static const QList<AttributeInfo> list={
        a("x",{"vertex","edge","facet"},"coordinate (vertex), edge vector or facet normal component; x y z w "
          "or x1, x2, ...; x[i] is component i","COORD_","2650","coordinates",{},0,
          "a coordinate above the space dimension is ERROR 2475"),
        a("y",{"vertex","edge","facet"},"second coordinate or component","COORD_","2650","coordinates"),
        a("z",{"vertex","edge","facet"},"third coordinate or component","COORD_","2650","coordinates"),
        a("w",{"vertex","edge","facet"},"fourth coordinate or component (space dimension 4 or more, else "
          "ERROR 2475)","COORD_","2650","coordinates"),
        a("length",{"edge"},"edge length","LENGTH_","1462","edge length"),
        a("area",{"facet"},"facet area","AREA_","1468","facet area"),
        a("volume",{"body"},"actual body volume","VOLUME_","1473","body volume"),
        a("target",{"body"},"body target volume","TARGET_","1471","target volume"),
        a("pressure",{"body"},"body pressure (Lagrange multiplier)","PRESSURE_","1267","body pressure"),
        a("volconst",{"body"},"body volume constant","VOLCONST_","1472","body volconst"),
        a("volfixed",{"body"},"1 when the body volume is fixed","FIXEDVOL_","1463","volfixed"),
        a("density",{"edge","facet","body"},"surface tension (edge, facet) or density (body); also spelled "
          "tension","DENSITY_","1474 (vertex), 1269 (facetedge)","facet density",{"density","tension"}),
        a("valence",{"vertex","edge","facet","body"},"number of incident edges (vertex), facets (edge), edges "
          "(facet) or facets (body)","VALENCE_","1298 (facetedge: engine internal error)","vertex valence",{},0,
          "a facetedge's valence is an engine internal error (1298), refused"),
        a("id",all,"current element number","ID_","","id"),
        a("oid",all,"oriented element number (negative when reversed)","OID_","","oid"),
        a("original",all,"datafile element number","ORIGINAL_","","original"),
        a("tag",{"facet"},"user tag","TAG_","1455","attr values",{},0,"",
          "syntax.htm"),
        a("fixed",all,"1 when the element is fixed","FIXED_","","fixed vertex"),
        a("no_refine",all,"1 when refine skips the element","NO_REFINE_","","no_refine"),
        a("bare",all,"1 when the element is bare","BARE_","","bare vertex"),
        a("noncontent",all,"1 when the element is noncontent","NONCONTENT_","","noncontent"),
        a("no_display",all,"1 when the element is not displayed; also spelled nodisplay","NODISPLAY_","",
          "no_display",{"no_display","nodisplay"}),
        a("hit_partner",all,"1 when the element hit its partner constraint","HIT_PARTNER_","","attr values",{},0,
          "","syntax.htm"),
        a("axial_point",all,"1 for an axial point","AXIAL_POINT_","","axial_point"),
        a("triple_point",all,"1 for a triple point","TRIPLE_POINT_","","triple_point"),
        a("tetra_point",all,"1 for a tetra point","TETRA_POINT_","","tetra_point"),
        a("mpi_task",all,"MPI task owning the element (0 in this build)","MPI_TASK_ATTR_","","attr values",{},0,
          "always 0 without MPI","syntax.htm"),
        a("dihedral",{"vertex","edge"},"soap-film edge angle or string vertex angle","DIHEDRAL_","1465/1466/1467","dihedral"),
        a("orientation",{"edge","facet"},"orientation sign","ORIENTATION_","1461","orientation"),
        a("show",{"edge","facet"},"1 when the element passes the show criterion","SHOW_","2243","show"),
        a("color",{"edge","facet"},"display color","COLOR_","1459","facet color"),
        a("frontcolor",{"facet"},"front display color","FRONTCOLOR_","1458","frontcolor"),
        a("backcolor",{"facet"},"back display color","BACKCOLOR_","1458","backcolor"),
        a("frontbody",{"facet"},"body on the facet's front (0: none)","FRONTBODY_","1297","frontbody"),
        a("backbody",{"facet"},"body on the facet's back (0: none)","BACKBODY_","1297","backbody"),
        a("phase",{"facet","body"},"phase number","PHASE_","1268","facet phase"),
        a("wrap",{"edge"},"torus wrap code","WRAP_","1464","wrap"),
        a("midv",{"edge"},"midpoint vertex of a quadratic edge","MIDV_","1456 (not an edge), 2066 (linear model)",
          "midv",{},0,"only in the quadratic model (ERROR 2066 otherwise)"),
        a("mean_curvature",{"vertex"},"mean curvature","MEAN_CURVATURE_","2872","mean_curvature"),
        a("sqcurve",{"vertex"},"squared mean curvature","SQ_MEAN_CURV_","1457","sq_mean_curv"),
        a("mid_edge",{"vertex"},"1 for a quadratic or Lagrange edge midpoint","MID_EDGE_","3112","mid_edge"),
        a("mid_facet",{"vertex"},"1 for a Lagrange facet interior point","MID_FACET_","3113","mid_facet"),
        a("vertexnormal",{"vertex"},"unit normal at the vertex; one index, 1 to the space dimension (3023 "
          "past it)","VERTEXNORMAL_","3678","vertexnormal",{},1),
        a("__v_constraint_list",{"vertex"},"the vertex's constraint list: [1] the count, then the numbers",
          "EXTRA_ATTRIBUTE_","3678","__v_constraint_list",{},1),
        a("__e_constraint_list",{"edge"},"the edge's constraint list: [1] the count, then the numbers",
          "EXTRA_ATTRIBUTE_","3678","__e_constraint_list",{},1),
        a("__f_constraint_list",{"facet"},"the facet's constraint list: [1] the count, then the numbers",
          "EXTRA_ATTRIBUTE_","3678","__f_constraint_list",{},1),
        a("__force",{"vertex"},"force on the vertex; one index","EXTRA_ATTRIBUTE_","3678","__force",{},1),
        a("__velocity",{"vertex"},"velocity of the vertex; one index","EXTRA_ATTRIBUTE_","3678","__velocity",{},1)};
    return list;
}

const QList<SymbolInfo> &constants()
{
    static const QList<SymbolInfo> list={
        {"pi","constant","pi, 3.14159...",false},
        {"e","constant","base of natural logarithms",false},
        {"G","constant","gravitational constant",true}};
    return list;
}

namespace {

// One src/datafile.lex internal_variables row.  `mutability` is what the
// engine does with `name := value`, measured on the CLI (21f): read_only is
// SYNTAX ERROR 1414 (src/yexparse.c SET_INTERNAL_ settable list), read_write
// assigns, set_only (gap_constant, spring_constant) lexes as the GAP_CONSTANT
// setting token: `gap_constant := value` sets it, but the name cannot be read
// in an expression (errors 2385, 2382).  The help anchor is the name's
// <a name> in doc/<file>; a file ending in '#' has only the table anchor.
SymbolInfo iv(const char *name,const char *category,const char *summary,const char *mutability,
              const char *help="syntax.htm",const char *canonical="",const char *note="",
              const char *guard="",bool volatileValue=false)
{
    SymbolInfo info;
    info.name=QLatin1String(name); info.category=QLatin1String(category); info.summary=QLatin1String(summary);
    info.mutability=QLatin1String(mutability);
    info.mutableValue=info.mutability!="read_only";
    info.canonical=QLatin1String(canonical);
    info.note=QLatin1String(note); info.guard=QLatin1String(guard); info.volatileValue=volatileValue;
    info.helpFile=QLatin1String(help);
    info.helpAnchor=info.name;
    if(info.helpFile.endsWith('#')) { info.helpFile.chop(1); info.helpAnchor="internal variables"; }
    return info;
}

} // namespace

const QList<SymbolInfo> &internalVariables()
{
    // 21f: every row of src/datafile.lex internal_variables, in the lexer's
    // order with aliases included, and with the mutability measured
    // on the CLI by `print name` and `name := name`.
    static const char *RO="read_only",*RW="read_write",*SO="set_only";
    static const QList<SymbolInfo> list={
        iv("bounding_box_color","display","bounding box color number",RW,"syntax.htm#"),
        iv("detorus_epsilon","tolerance","detorus vertex merging tolerance",RW,"syntax.htm#"),
        iv("high_constraint","model","highest constraint number",RO),
        iv("high_boundary","model","highest boundary number",RO),
        iv("autochop_length","mesh","autochop edge length",RW,"toggle.htm"),
        iv("string_curve_tolerance","display","curve display tolerance of the quadratic string model",RW),
        iv("corona_state","parallel","MPI corona state",RW,"syntax.htm#","",
           "an MPI build only: this build reports ERROR 1208 when it is read","MPI_EVOLVER"),
        iv("mpi_maxtask","parallel","highest MPI task number (1 without MPI)",RO,"syntax.htm#"),
        iv("this_task","parallel","this MPI task's number",RO,"syntax.htm#"),
        iv("window_aspect_ratio","display","graphics window aspect ratio",RW),
        iv("mindeg_debug_level","hessian","minimal-degree factoring debug level",RW,"debugging.htm"),
        iv("mindeg_min_region_size","hessian","minimal-degree factoring minimum region size",RW,"debugging.htm"),
        iv("mindeg_margin","hessian","minimal-degree factoring margin",RW,"debugging.htm"),
        iv("fix_count","counter","elements fixed by the last fix command",RO),
        iv("unfix_count","counter","elements unfixed by the last unfix command",RO),
        iv("edge_delete_count","counter","edges deleted",RO),
        iv("facet_delete_count","counter","facets deleted",RO),
        iv("vertex_dissolve_count","counter","vertices dissolved",RO),
        iv("edge_dissolve_count","counter","edges dissolved",RO),
        iv("facet_dissolve_count","counter","facets dissolved",RO),
        iv("body_dissolve_count","counter","bodies dissolved",RO),
        iv("edge_refine_count","counter","edges refined",RO),
        iv("facet_refine_count","counter","facets refined",RO),
        iv("vertex_pop_count","counter","vertices popped",RO),
        iv("edge_pop_count","counter","edges popped",RO),
        iv("pop_tri_to_edge_count","counter","triangle-to-edge pops",RO),
        iv("pop_edge_to_tri_count","counter","edge-to-triangle pops",RO),
        iv("pop_quad_to_quad_count","counter","quadrilateral-to-quadrilateral pops",RO),
        iv("edgeswap_count","counter","edges swapped",RO),
        iv("t1_edgeswap_count","counter","T1 edge swaps",RO),
        iv("ps_labelsize","postscript","PostScript label size",RW,"graphics.htm"),
        iv("ps_stringwidth","postscript","PostScript string edge width",RW,"graphics.htm"),
        iv("ps_fixededgewidth","postscript","PostScript fixed edge width",RW,"graphics.htm"),
        iv("ps_tripleedgewidth","postscript","PostScript triple edge width",RW,"graphics.htm"),
        iv("ps_conedgewidth","postscript","PostScript constraint edge width",RW,"graphics.htm"),
        iv("ps_bareedgewidth","postscript","PostScript bare edge width",RW,"graphics.htm"),
        iv("ps_gridedgewidth","postscript","PostScript grid edge width",RW,"graphics.htm"),
        iv("scrollbuffersize","display","console scroll buffer size",RO),
        iv("visibility_debug","debug","visibility test debug level",RO,"graphics.htm"),
        iv("check_count","debug","errors found by the last check",RO),
        iv("bad_next_prev_count","debug","broken next and previous links found by check",RO,"syntax.htm#"),
        iv("inconsistent_bodies_count","debug","inconsistent facet bodies found by check",RO,"syntax.htm#"),
        iv("edge_loop_count","debug","edge loops found by check",RO,"syntax.htm#"),
        iv("edges_same_vertices_count","debug","duplicate edges found by check",RO,"syntax.htm#"),
        iv("facets_same_vertices_count","debug","duplicate facets found by check",RO,"syntax.htm#"),
        iv("bad_error_count","debug","errors counted by the engine",RO,"syntax.htm#"),
        iv("breakflag","iteration","user break flag",RO),
        iv("everything_quantities","model","1 when every energy is a named quantity",RO,"datafile.htm"),
        iv("gravity_constant","energy","gravitational constant",RW),
        iv("hessian_slant_cutoff","hessian","hessian slant cutoff",RW),
        iv("ambient_pressure_value","energy","ambient pressure",RW),
        iv("last_error","debug","number of the last error",RW),
        iv("memory_arena","timing","memory arena size (0 on this build)",RO,"syntax.htm","","","",true),
        iv("memory_used","timing","memory in use",RO,"syntax.htm","","","",true),
        iv("background","display","background color number (a color name may be assigned)",RW),
        iv("brightness","display","display brightness, 0 to 1 (ERROR 2020 outside)",RW),
        iv("diffusion_coeff","energy","diffusion coefficient",RW,"iterate.htm"),
        iv("transform_count","display","number of view transforms",RO),
        iv("scale_limit","iteration","upper limit of the scale factor",RW,"datafile.htm"),
        iv("clock","timing","process clock seconds",RO,"syntax.htm","","","",true),
        iv("cpu_counter","timing","CPU cycle counter",RO,"syntax.htm","","","",true),
        iv("target_tolerance","tolerance","target tolerance",RW),
        iv("thickness","display","display thickness of doubled facets",RW),
        iv("spring_constant","energy","gap energy constant",SO,"datafile.htm","gap_constant"),
        iv("gap_constant","energy","gap energy constant",SO,"datafile.htm"),
        iv("lagrange_order","model","Lagrange model order",RO),
        iv("last_eigenvalue","hessian","last eigenvalue found",RO),
        iv("last_hessian_scale","hessian","last hessian step scale",RO),
        iv("integral_order","model","integration order (reads (1D order + 2)/2)",RW,"syntax.htm","",
           "setting it gives WARNING 1413 (use integral_order_1d or integral_order_2d) and sets both"),
        iv("integral_order_1d","model","1D integration order",RW),
        iv("integral_order_2d","model","2D integration order",RW),
        iv("integration_order","model","integration order (reads (1D order + 2)/2)",RW,"syntax.htm",
           "integral_order","setting it gives WARNING 1413 (use integral_order_1d or integral_order_2d) and sets both"),
        iv("integration_order_1d","model","1D integration order",RW,"syntax.htm","integral_order_1d"),
        iv("integration_order_2d","model","2D integration order",RW,"syntax.htm","integral_order_2d"),
        iv("random_seed","random","random number seed",RW),
        iv("random","random","uniform random number on [0,1); set random_seed instead",RO,"syntax.htm","","","",true),
        iv("linear_metric_mix","hessian","linear metric mixing fraction",RW),
        iv("quadratic_metric_mix","hessian","quadratic metric mixing fraction",RW),
        iv("pickvnum","display","last picked vertex",RW),
        iv("pickenum","display","last picked edge",RW),
        iv("pickfnum","display","last picked facet",RW),
        iv("eigen_pos","hessian","positive eigenvalues of the last hessian",RO),
        iv("eigen_neg","hessian","negative eigenvalues of the last hessian",RO),
        iv("eigen_zero","hessian","zero eigenvalues of the last hessian",RO),
        iv("eigenpos","hessian","positive eigenvalues of the last hessian",RO,"syntax.htm","eigen_pos"),
        iv("eigenneg","hessian","negative eigenvalues of the last hessian",RO,"syntax.htm","eigen_neg"),
        iv("eigenzero","hessian","zero eigenvalues of the last hessian",RO,"syntax.htm","eigen_zero"),
        iv("total_time","iteration","elapsed evolution time",RW),
        iv("jiggle_temperature","iteration","jiggle temperature",RW),
        iv("iteration_counter","iteration","iteration counter",RO),
        iv("scale_scale","iteration","scale factor multiplier",RW),
        iv("vertex_count","count","number of vertices",RO),
        iv("edge_count","count","number of edges",RO),
        iv("facet_count","count","number of facets",RO),
        iv("body_count","count","number of bodies",RO),
        iv("facetedge_count","count","number of facetedges",RO),
        iv("total_energy","energy","total energy",RO),
        iv("total_area","energy","total facet area",RO),
        iv("total_length","energy","total edge length",RO),
        iv("scale","iteration","current scale factor",RW),
        iv("space_dimension","model","ambient space dimension",RO),
        iv("surface_dimension","model","surface dimension",RO),
        iv("torus","model","1 for a torus model",RO),
        iv("symmetry_group","model","1 with a symmetry group",RO),
        iv("simplex_representation","model","1 for the simplex model",RO),
        iv("constraint_tolerance","tolerance","constraint tolerance",RW),
        iv("hessian_epsilon","hessian","hessian epsilon",RW),
        iv("equi_count","counter","edges equiangulated",RO),
        iv("delete_count","counter","edges and facets deleted",RO),
        iv("refine_count","counter","edges and facets refined",RO),
        iv("notch_count","counter","edges notched",RO),
        iv("dissolve_count","counter","elements dissolved",RO),
        iv("pop_count","counter","vertices and edges popped",RO),
        iv("where_count","counter","elements a where clause accepted",RO)};
    return list;
}

const SymbolInfo *findInternalVariable(const QString &name)
{
    // The lexer compares with stricmp (src/datafile.lex keyword_compare).
    const auto key=lower(name);
    for(const auto &item: internalVariables()) if(item.name==key) return &item;
    return nullptr;
}

QString internalAssignmentProblem(const SymbolInfo &info,const QString &spelling,QString *warning)
{
    const auto shown=spelling.isEmpty()?info.name:spelling;
    if(warning) *warning=info.mutability=="read_write"?info.note:QString();
    if(!info.guard.isEmpty())
        return "'"+shown+"' exists only in an engine built with "+info.guard+"; this engine reports ERROR 1208 "
               "for it";
    if(info.mutability=="read_only")
        return "'"+shown+"' is a read-only internal variable (engine SYNTAX ERROR 1414: Cannot set internal "
               "variable '"+shown+"')";
    return QString();
}

const QList<ColorInfo> &colors()
{
    // src/datafile.lex colornames: the lexer turns each name into its integer
    // (src/extern.h CLEAR and enum COLORS; doc/syntax.htm#colors).  Swatches
    // are the classic 16-color palette the manual names.
    static const QList<ColorInfo> list={
        {"clear",-1,"clear","transparent facet",""},
        {"transparent",-1,"clear","transparent facet",""},
        {"black",0,"black","black","#000000"},
        {"blue",1,"blue","blue","#0000aa"},
        {"green",2,"green","green","#00aa00"},
        {"cyan",3,"cyan","cyan","#00aaaa"},
        {"red",4,"red","red","#aa0000"},
        {"magenta",5,"magenta","magenta","#aa00aa"},
        {"brown",6,"brown","brown","#aa5500"},
        {"lightgray",7,"lightgray","light gray","#aaaaaa"},
        {"lightgrey",7,"lightgray","light gray","#aaaaaa"},
        {"gray",7,"lightgray","light gray (gray is 7, not darkgray)","#aaaaaa"},
        {"grey",7,"lightgray","light gray (grey is 7, not darkgray)","#aaaaaa"},
        {"darkgray",8,"darkgray","dark gray","#555555"},
        {"darkgrey",8,"darkgray","dark gray","#555555"},
        {"lightblue",9,"lightblue","light blue","#5555ff"},
        {"lightgreen",10,"lightgreen","light green","#55ff55"},
        {"lightcyan",11,"lightcyan","light cyan","#55ffff"},
        {"lightred",12,"lightred","light red","#ff5555"},
        {"lightmagenta",13,"lightmagenta","light magenta","#ff55ff"},
        {"yellow",14,"yellow","yellow","#ffff55"},
        {"white",15,"white","white","#ffffff"}};
    return list;
}

const ColorInfo *findColor(const QString &name)
{
    const auto key=lower(name);
    for(const auto &item: colors()) if(item.name==key) return &item;
    return nullptr;
}

const QStringList &aggregateFunctions()
{
    static const QStringList list={"sum","avg","max","min","count"};
    return list;
}

const QStringList &elementGenerators()
{
    static const QStringList list={"vertices","edges","facets","bodies","facetedges"};
    return list;
}

QString elementOfGenerator(const QString &generator)
{
    return generatorWords().value(lower(generator));
}

const FunctionInfo *findFunction(const QString &name)
{
    const auto key=lower(name);
    for(const auto &item: unaryFunctions()) if(lower(item.name)==key) return &item;
    for(const auto &item: binaryFunctions()) if(lower(item.name)==key) return &item;
    return nullptr;
}

const OperatorInfo *findOperator(const QString &op,bool binary)
{
    for(const auto &item: operators()) if(item.op==op && item.binary==binary) return &item;
    return nullptr;
}

const AttributeInfo *findAttribute(const QString &name)
{
    const auto key=lower(name);
    for(const auto &item: attributes()) if(item.spellings.contains(key)) return &item;
    if(isCoordinate(key)) return &attributes().first();
    return nullptr;
}

QString deferredFamily(const QString &keyword)
{
    // 21g: the matrix and special functions are typed Special nodes now;
    // 21w: so are the element creation functions (creationFunctions()).
    Q_UNUSED(keyword);
    return QString();
}

const QList<SpecialInfo> &creationFunctions()
{
    // src/command.yac rexpr NEWVERTEX_ '(' exprlist ')', NEWEDGE_ '(' rexpr ','
    // rexpr ')', NEWFACET_ '(' exprlist ')' and NEWBODY_; each returns the new
    // element's id.  Errors measured on the CLI
    // (planning/gui/validation/21w-elementops/engine-rules.txt).  `operands`
    // holds the default operand count the Expression dock offers ("list": one
    // or more numbers).
    static const QList<SpecialInfo> list={
        {"new_vertex","NEWVERTEX_",{"list"},false,false,ValueType::Numeric,
         "creates a vertex at the given coordinates and returns its id; exactly one coordinate per space dimension "
         "(2217), at least one (2387)","2217, 2387","commands.htm","new_vertex"},
        {"new_edge","NEWEDGE_",{"numeric","numeric"},false,false,ValueType::Numeric,
         "creates an edge from the tail vertex id to the head vertex id and returns its id (2388 for another "
         "form)","2388","commands.htm","new_edge"},
        {"new_facet","NEWFACET_",{"list"},false,false,ValueType::Numeric,
         "creates a facet from its oriented edge ids (a negative id reverses an edge) and returns its id (2389 "
         "without edges)","2389","commands.htm","new_facet"},
        {"new_body","NEWBODY_",{},false,false,ValueType::Numeric,
         "creates an empty body and returns its id; it takes no argument list (new_body() is ERROR 2333)","2333",
         "commands.htm","new_body"}};
    return list;
}

const SpecialInfo *findCreation(const QString &name)
{
    const auto key=lower(name);
    for(const auto &item: creationFunctions()) if(item.name==key) return &item;
    return nullptr;
}


// ---- 21i quantity values and element references ---------------------------------

const QList<QuantityAttributeInfo> &quantityAttributes()
{
    // src/command.yac rexpr rules QUANTITY_NAME_ '.' ..., METHOD_NAME_ '.'
    // VALUE_/MODULUS_, IDENT_ '.' FIXED_ and the lvalues IDENT_ '.' DELTA_/SCALE_
    // (pdelta; pscale, also spelled scale).  Results and errors measured on
    // the CLI (21i-references).
    static const QList<QuantityAttributeInfo> list={
        {"value",{"quantity","method_instance"},"the current total value (total name is the same for a "
         "quantity); a datafile value cannot read it: in a parameter value the CLI ends (access violation) and "
         "in a constraint formula it never finishes (measured)","quants.htm","quantity value",false},
        {"modulus",{"quantity","method_instance"},"the multiplier applied to the value","quants.htm",
         "quantity modulus"},
        {"target",{"quantity"},"the target value of a fixed quantity","quants.htm","quantity target"},
        {"pressure",{"quantity"},"the Lagrange multiplier of a fixed quantity","quants.htm","quantity pressure"},
        {"volconst",{"quantity"},"the constant added to the value","quants.htm","quantity volconst"},
        {"tolerance",{"quantity"},"the constraint tolerance (-1: the global target_tolerance)","quants.htm",
         "quantity tolerance"},
        {"fixed",{"quantity","parameter"},"1 when the quantity is a fixed constraint, or the optimizing parameter is fixed","quants.htm","fixed quantity"},
        {"energy",{"quantity"},"1 when the quantity is an energy","quants.htm","energy quantity"},
        {"info_only",{"quantity"},"1 when the quantity is info_only","quants.htm","info_only quantity"},
        {"conserved",{"quantity"},"1 when the quantity is conserved","quants.htm","conserved quantity"},
        {"pdelta",{"parameter"},"the finite-difference step of an optimizing parameter (0.0001 unless set; 0 for "
         "an ordinary variable)","datafile.htm","pdelta"},
        {"pscale",{"parameter"},"the scale of an optimizing parameter's motion (1 unless set; 0 for an ordinary "
         "variable)","datafile.htm","pscale"}};
    return list;
}

const QuantityAttributeInfo *findQuantityAttribute(const QString &name)
{
    auto key=lower(name);
    if(key=="scale") key="pscale";   // SCALE_ is spelled scale and pscale
    for(const auto &item: quantityAttributes()) if(item.name==key) return &item;
    return nullptr;
}

QString subelementIndexProblem(const QString &parent,const QString &child)
{
    // src/yexparse.c INDEXED_SUBTYPE_; the codes were each seen on the CLI.
    static const QHash<QString,QPair<QStringList,QString>> table={
        {"vertex",{{"edge","facet"},"1419"}},
        {"edge",{{"vertex","facet","facetedge"},"1420"}},
        {"facet",{{"vertex","edge","body"},"1421"}},
        {"body",{{"facet"},"1422"}},
        {"facetedge",{{"edge","facet"},"1423"}}};
    if(parent.isEmpty() || !table.contains(parent) || elementOfGenerator(child).isEmpty()) return QString();
    const auto type=elementOfGenerator(child);
    if(type==parent) return "a "+parent+" has no indexed "+parent+" of its own (engine error 1418)";
    const auto &row=table.value(parent);
    if(row.first.contains(type)) return QString();
    return "a "+parent+"'s indexed subelements are its "+row.first.join(", ")+"; ."+type+"[i] is engine error "+
           row.second+" (unimplemented subtype)";
}

Expr quantityValue(const QString &name,const QString &attribute)
{
    const auto *info=findQuantityAttribute(attribute);
    Expr result; result.kind=Kind::QuantityValue;
    result.text=info?info->name:attribute;
    if(result.text!=attribute) result.spelling=attribute;
    result.qualifier=name;
    return result;
}

Expr totalValue(const QString &name,const QString &keyword)
{
    Expr result; result.kind=Kind::QuantityValue;
    result.text="value"; result.qualifier=name; result.generator=keyword;
    return result;
}

Expr elementName(const QString &binding,const QString &element)
{
    Expr result; result.kind=Kind::ElementRef; result.text="name";
    result.qualifier=binding; result.element=element;
    return result;
}

Expr indexedElement(const QString &element,Expr index)
{
    Expr result; result.kind=Kind::ElementRef; result.text="indexed";
    result.element=elementOfGenerator(element);
    if(result.element!=element) result.spelling=element;
    result.children={std::move(index)};
    return result;
}

Expr subelement(Expr parent,const QString &element,Expr index)
{
    Expr result; result.kind=Kind::ElementRef; result.text="sub";
    result.element=elementOfGenerator(element);
    if(result.element!=element) result.spelling=element;
    result.children={std::move(parent),std::move(index)};
    return result;
}

QString elementTypeOf(const Expr &ref)
{
    if(ref.kind==Kind::ElementRef) return ref.element;
    return QString();
}

QVector<ExtraAttributeInfo> extraAttributesIn(const QString &text)
{
    // Comments removed first, so a commented-out definition does not count.
    QString plain=text;
    plain.remove(QRegularExpression("/\\*.*?\\*/",QRegularExpression::DotMatchesEverythingOption));
    plain.remove(QRegularExpression("//[^\n]*"));
    static const QRegularExpression pattern(
        "\\bdefine\\s+(vertex|vertices|edge|edges|facet|facets|face|faces|body|bodies|facetedge|facetedges)\\s+"
        "attribute\\s+([A-Za-z_][A-Za-z0-9_]*)\\s+([A-Za-z_]+)((?:\\s*\\[[^\\]]*\\])*)",
        QRegularExpression::CaseInsensitiveOption);
    QVector<ExtraAttributeInfo> list;
    for(auto it=pattern.globalMatch(plain);it.hasNext();) {
        const auto m=it.next();
        ExtraAttributeInfo info;
        info.element=elementOfGenerator(m.captured(1));
        info.name=m.captured(2);
        info.type=m.captured(3).toLower();
        info.dimensions=int(m.captured(4).count('['));
        list.removeIf([&](const ExtraAttributeInfo &x) { return x.name.compare(info.name,Qt::CaseInsensitive)==0; });
        list.append(info);
    }
    return list;
}

Expr attributeOf(Expr element,const QString &name)
{
    if(element.kind==Kind::ElementRef && element.text=="name") return attribute(name,element.qualifier);
    if(element.kind==Kind::ElementRef && element.text=="indexed") {
        auto result=elementAttribute(element.spelling.isEmpty()?element.element:element.spelling,
                                     element.children.value(0),name);
        return result;
    }
    Expr result; result.kind=Kind::Attribute; result.text=name;
    result.children={std::move(element)};
    return result;
}

Expr indexedAttribute(Expr attribute,QVector<Expr> indices)
{
    Expr result; result.kind=Kind::IndexedAttribute;
    result.children={std::move(attribute)};
    for(auto &index: indices) result.children.append(std::move(index));
    return result;
}

// ---- 21g matrix and special functions ------------------------------------------

const QList<SpecialInfo> &specialFunctions()
{
    // src/datafile.lex command_keywords tokens and src/command.yac rules;
    // results and errors measured on the CLI (planning/gui/validation/
    // 21g-special).  Keywords are case-insensitive.
    static const QList<SpecialInfo> list={
        {"matrix_multiply","MATRIX_MULTIPLY_TOK",{"array","array","array"},false,true,ValueType::Unknown,
         "stores A times B in C; a command, not a value (print matrix_multiply(...) is ERROR 2385); C must "
         "differ from A and B (3866, 3867); dimensions 2x2x2, 1x2x1 or 2x1x1 (3869)",
         "3790-3793, 3798, 3866, 3867, 3869","syntax.htm","matrix_multiply"},
        {"matrix_inverse","MATRIX_INVERSE_TOK",{"array","array"},false,false,ValueType::Numeric,
         "stores the inverse of A in B; returns 1, or 0 for a singular matrix (measured; the manual says it "
         "returns nothing); both two-dimensional (3870, 3871) and square (3218, 3872)",
         "3794-3796, 3870-3875, 3218","syntax.htm","matrix_inverse"},
        {"matrix_determinant","MATRIX_DETERMINANT_TOK",{"array"},false,false,ValueType::Numeric,
         "the determinant of a square two-dimensional array (3219, 3220)","3219, 3220","syntax.htm",
         "matrix_determinant"},
        {"dot_product","DOT_TOK",{"array","array"},true,false,ValueType::Numeric,
         "infix: the sum of products of corresponding entries of two one-dimensional real arrays (3329, 3330)",
         "3329, 3330","syntax.htm","dot_product"},
        {"sizeof","SIZEOF_TOK",{"sized"},false,false,ValueType::Numeric,
         "the number of entries of an array or an array extra attribute, or the length of a string (3816 for "
         "anything else)","3816","syntax.htm","sizeof"},
        {"is_defined","IS_DEFINED_TOK",{"string"},false,false,ValueType::Boolean,
         "1 when the quoted name is a keyword or a defined name, else 0 (3814 without a string)","3814, 3815",
         "syntax.htm","is_defined"},
        {"valid_element","VALID_ELEMENT_TOK",{"element"},false,false,ValueType::Boolean,
         "1 when element type[index] exists, else 0 (3904 for another form)","3904","syntax.htm","valid_element"},
        {"valid_constraint","VALID_CONSTRAINT_TOK",{"numeric"},false,false,ValueType::Boolean,
         "1 when the constraint number is in use, else 0 (1901 for a string)","1901","syntax.htm",
         "valid_constraint"},
        {"valid_boundary","VALID_BOUNDARY_TOK",{"numeric"},false,false,ValueType::Boolean,
         "1 when the boundary number is in use, else 0 (3029 for a string)","3029","syntax.htm","valid_boundary"}};
    return list;
}

const SpecialInfo *findSpecial(const QString &name)
{
    const auto key=lower(name);
    for(const auto &item: specialFunctions()) if(item.name==key) return &item;
    return nullptr;
}

const QList<UserFunctionInfo> &userFunctions()
{
    // src/userfunc.c: userfunc[] = {usr1, usr_poly}.  Both read x, y, z.
    static const QList<UserFunctionInfo> list={
        {1,"usr1","16/(4+x^2+y^2+z^2)^2","conformal metric factor of the 3-sphere in stereographic projection"},
        {2,"usr2","x^2+y*z+z^3","a polynomial example (usr_poly)"}};
    return list;
}

int userFunctionNumber(const QString &lexeme)
{
    // src/datafile.lex: strncmp(lexeme,"usr",3) then only digits; atoi of
    // the rest ("usr" alone is 0).  USR1 is a new identifier (measured 2381).
    static const QRegularExpression pattern("^usr([0-9]*)$");
    const auto match=pattern.match(lexeme);
    if(!match.hasMatch()) return -1;
    return match.captured(1).isEmpty()?0:match.captured(1).toInt();
}

bool userFunctionContext(int where)
{
    return where==Context::ConstraintFormula || where==Context::MethodIntegrand;
}

// ---- 21h string expressions ------------------------------------------------------

const QList<StringFormInfo> &stringForms()
{
    // src/command.yac stringexpr and src/datafile.lex tokens; the %s column
    // is src/evalmore.c's check, confirmed on the CLI (planning/gui/
    // validation/21h-strings).  Keywords are case-insensitive.
    static const QList<StringFormInfo> list={
        {"concat","QUOTATION_","adjacent texts","successive quoted texts, joined into one text when read (a variable "
         "or sprintf cannot be joined this way: SYNTAX ERROR 2333)",true,false,"syntax.htm","stringexpr"},
        {"sprintf","SPRINTF_","sprintf format, values","the text a printf would print: the format's conversions "
         "take the values in order (%s a text, %d %u %o %x %X %p an integer, %f %g %e %E %G a real); more conversions "
         "than values is ERROR 2044, a text for %s that is not a literal, string variable, sprintf without values, "
         "date_and_time or datafilename is ERROR 3111",false,false,"commands.htm","sprintf"},
        {"date_and_time","DATE_AND_TIME_","date_and_time","the current date and time, such as Fri Sep 25 21:44:51 "
         "2026",true,true,"syntax.htm","date_and_time"},
        {"datafilename","DATAFILENAME_","datafilename","the datafile name as given on the command line or to load",
         true,false,"syntax.htm","datafilename"},
        {"warning_messages","WARNING_MESSAGES_","warning_messages","the warning messages accumulated so far; not "
         "accepted by sprintf's %s (ERROR 3111, measured): assign it to a string variable first",false,true,
         "commands.htm","warning_messages"},
        {"transform_expr","TRANSFORM_EXPR_","transform_expr","the current view transform generator expression; not "
         "accepted by sprintf's %s (ERROR 3111, measured): assign it to a string variable first",false,false,
         "commands.htm","transform_expr"}};
    return list;
}

const StringFormInfo *findStringForm(const QString &name)
{
    const auto key=lower(name);
    for(const auto &item: stringForms()) if(item.name==key) return &item;
    return nullptr;
}

QString decodeString(const QString &quotedLexeme)
{
    auto body=quotedLexeme;
    if(body.startsWith('"')) body.remove(0,1);
    if(body.endsWith('"')) body.chop(1);
    // src/evalmore.c reduce_string(); a newline inside the quotes is omitted.
    QString out;
    for(int i=0;i<body.size();++i) {
        const QChar c=body.at(i);
        if(c=='\n') continue;
        if(c!='\\' || i+1>=body.size()) { out+=c; continue; }
        const QChar next=body.at(++i);
        out+=next=='n'?QChar('\n'):next=='t'?QChar('\t'):next=='b'?QChar('\b'):next=='r'?QChar('\r'):
             next=='q'?QChar('"'):next;
    }
    return out;
}

QString quoteText(const QString &text)
{
    // The engine's lexer ends a literal at the first quote whose preceding
    // character is not a backslash, so a text ending in a backslash has no
    // literal (its closing quote would read as escaped).
    if(text.endsWith('\\')) return QString();
    QString body;
    for(const QChar c: text) {
        if(c=='\\') body+="\\\\";
        else if(c=='"') body+="\\q";
        else if(c=='\n') body+="\\n";
        else if(c=='\t') body+="\\t";
        else body+=c;
    }
    return "\""+body+"\"";
}

std::optional<QString> constantString(const Expr &expr)
{
    if(expr.kind==Kind::String) return decodeString(expr.text);
    if(expr.kind==Kind::StringExpr && expr.text=="concat") {
        QString joined;
        for(const auto &part: expr.children) {
            if(part.kind!=Kind::String) return std::nullopt;
            joined+=decodeString(part.text);
        }
        return joined;
    }
    return std::nullopt;
}

QVector<FormatConversion> formatConversions(const QString &given)
{
    // src/evalmore.c: strip %0.0s and %.0s, then '%%' is a percent sign and
    // any other '%' runs to the first letter, the conversion character.
    QString format=given;
    for(const auto &munge: {QStringLiteral("%0.0s"),QStringLiteral("%.0s")})
        for(int at;(at=format.indexOf(munge))>=0;) format.remove(at,munge.size());
    QVector<FormatConversion> list;
    for(int i=0;i<format.size();++i) {
        if(format.at(i)!='%') continue;
        if(i+1<format.size() && format.at(i+1)=='%') { ++i; continue; }
        FormatConversion c; c.begin=i;
        int j=i+1;
        while(j<format.size() && !format.at(j).isLetter()) ++j;
        if(j>=format.size()) {
            c.kind=FormatConversion::Incomplete; c.end=format.size(); c.text=format.mid(i);
            list.append(c); break;
        }
        const QChar letter=format.at(j);
        c.end=j+1; c.text=format.mid(i,j+1-i);
        c.kind=letter=='s'?FormatConversion::String:
               QString("duoxXp").contains(letter)?FormatConversion::Integer:
               QString("fgeEG").contains(letter)?FormatConversion::Real:FormatConversion::Unrecognized;
        list.append(c);
        i=j;
    }
    return list;
}

// ---- construction -----------------------------------------------------------

Expr hole() { return node(Kind::Hole,QString()); }

Expr number(const QString &lexeme)
{
    auto result=node(Kind::Number,lexeme);
    result.numberClass=classifyNumber(lexeme);
    return result;
}

Expr string(const QString &quotedLexeme) { return node(Kind::String,quotedLexeme); }

Expr constant(const QString &name)
{
    auto result=node(Kind::Constant,lower(name)=="g"?QString("G"):lower(name));
    if(result.text!=name) result.spelling=name;
    return result;
}

Expr symbol(const QString &name) { return node(Kind::Symbol,name); }

Expr internalVariable(const QString &name)
{
    // 21f: an alias (eigenpos, integration_order, spring_constant) means its
    // canonical variable; the spelling is kept.
    const auto *info=findInternalVariable(name);
    auto result=node(Kind::InternalVariable,info && !info->canonical.isEmpty()?info->canonical:lower(name));
    if(result.text!=name) result.spelling=name;
    return result;
}

Expr color(const QString &name)
{
    // 21f: gray/grey mean lightgray (7) and transparent means clear (-1),
    // exactly as the lexer's table maps them; the spelling is kept.
    const auto *info=findColor(name);
    auto result=node(Kind::Constant,info?info->canonical:lower(name));
    if(result.text!=name) result.spelling=name;
    return result;
}

Expr attribute(const QString &name,const QString &qualifier)
{
    auto result=node(Kind::Attribute,name);
    result.qualifier=qualifier;
    return result;
}

Expr elementAttribute(const QString &element,Expr index,const QString &name)
{
    auto result=node(Kind::Attribute,name);
    result.element=elementOfGenerator(element);
    if(result.element!=element) result.spelling=element;
    result.children={std::move(index)};
    return result;
}

Expr unary(const QString &op,Expr operand)
{
    const bool word=lower(op)=="not";
    auto result=node(Kind::Unary,word?QString("!"):op);
    if(word) result.spelling=op;
    result.children={std::move(operand)};
    return result;
}

Expr binary(const QString &op,Expr left,Expr right)
{
    static const QHash<QString,QString> words={{"and","&&"},{"or","||"},{"mod","%"}};
    const auto key=lower(op);
    auto result=node(Kind::Binary,words.value(key,key));
    if(words.contains(key)) result.spelling=op;
    result.children={std::move(left),std::move(right)};
    return result;
}

Expr conditional(Expr test,Expr then,Expr otherwise)
{
    auto result=node(Kind::Conditional,"?:");
    result.children={std::move(test),std::move(then),std::move(otherwise)};
    return result;
}

Expr call(const QString &function,QVector<Expr> arguments)
{
    const auto *info=findFunction(function);
    auto result=node(Kind::Call,info?info->name:function);
    if(info && info->name!=function) result.spelling=function;
    result.children=std::move(arguments);
    return result;
}

Expr aggregate(const QString &function,const QString &generator,Expr body,
               std::optional<Expr> predicate,const QString &binding)
{
    auto result=node(Kind::Aggregate,lower(function));
    if(result.text!=function) result.spelling=function;
    result.generator=generator;
    result.binding=binding;
    result.children={std::move(body)};
    if(predicate) { result.hasPredicate=true; result.children.append(std::move(*predicate)); }
    return result;
}

Expr aggregateOf(const QString &function,Expr origin,const QString &generator,Expr body,
                 std::optional<Expr> predicate,const QString &binding)
{
    auto result=aggregate(function,generator,std::move(body),std::move(predicate),binding);
    result.hasOrigin=true;
    result.children.append(std::move(origin));
    return result;
}

const Expr *aggregateOrigin(const Expr &aggregate)
{
    if(aggregate.kind!=Kind::Aggregate || !aggregate.hasOrigin || aggregate.children.isEmpty()) return nullptr;
    return &aggregate.children.last();
}

bool membershipTest(const QString &name)
{
    static const QStringList words={"on_constraint","hit_constraint","on_boundary","on_quantity",
                                    "on_method_instance"};
    return words.contains(lower(name));
}

Expr membershipOf(const QString &keyword,Expr argument,std::optional<Expr> element)
{
    Expr result; result.kind=Kind::Special; result.text=lower(keyword);
    if(result.text!=keyword) result.spelling=keyword;
    result.children={std::move(argument)};
    if(element) { result.hasOrigin=true; result.children.append(std::move(*element)); }
    return result;
}

QString aggregateElement(const Expr &aggregate)
{
    if(!aggregate.generator.isEmpty()) return elementOfGenerator(aggregate.generator);
    const auto *origin=aggregateOrigin(aggregate);
    return origin?origin->element:QString();
}

Expr functionCall(const QString &name,QVector<Expr> arguments)
{
    auto result=node(Kind::FunctionCall,name);
    result.children=std::move(arguments);
    return result;
}

Expr arrayElement(const QString &name,QVector<Expr> indices)
{
    auto result=node(Kind::ArrayElement,name);
    result.children=std::move(indices);
    return result;
}

Expr special(const QString &name,QVector<Expr> operands,const QString &element)
{
    const auto *info=findSpecial(name);
    if(!info) info=findCreation(name);   // 21w
    auto result=node(Kind::Special,info?info->name:lower(name));
    if(result.text!=name) result.spelling=name;
    if(!element.isEmpty()) {
        result.element=elementOfGenerator(element).isEmpty()?lower(element):elementOfGenerator(element);
        if(element!=result.element) result.generator=element;
    }
    result.children=std::move(operands);
    return result;
}

Expr arrayName(const QString &name) { return node(Kind::ArrayName,name); }

Expr userFunction(const QString &lexeme) { return node(Kind::Special,lexeme); }

Expr concat(QVector<Expr> literals)
{
    auto result=node(Kind::StringExpr,"concat");
    result.children=std::move(literals);
    return result;
}

Expr sprintfExpr(Expr format,QVector<Expr> values,const QString &spelling)
{
    auto result=node(Kind::StringExpr,"sprintf");
    if(spelling!="sprintf") result.spelling=spelling;
    result.children.append(std::move(format));
    for(auto &v: values) result.children.append(std::move(v));
    return result;
}

Expr stringKeyword(const QString &name)
{
    auto result=node(Kind::StringExpr,lower(name));
    if(name!=lower(name)) result.spelling=name;
    return result;
}

Expr stringVariable(const QString &name) { return node(Kind::StringVariable,name); }

void assignIds(Expr &expr)
{
    if(expr.authorId.isEmpty()) expr.authorId=newAuthorId();
    for(auto &child: expr.children) assignIds(child);
}

// ---- literals ---------------------------------------------------------------

QString classifyNumber(const QString &lexeme)
{
    static const QRegularExpression hex("^0x[0-9A-Fa-f]+$");
    static const QRegularExpression bin("^[01]+[Bb]$");
    static const QRegularExpression integer("^[0-9]+$");
    static const QRegularExpression real(
        "^(([0-9]+\\.[0-9]*|[0-9]*\\.[0-9]+)([DdEe][+-]?[0-9]+)?|[0-9]+[DdEe][+-]?[0-9]+)$");
    if(hex.match(lexeme).hasMatch()) return "hex";
    if(bin.match(lexeme).hasMatch()) return "binary";
    if(integer.match(lexeme).hasMatch()) return "integer";
    if(real.match(lexeme).hasMatch()) return "real";
    return QString();
}

int significantDigits(const QString &lexeme)
{
    if(classifyNumber(lexeme)!="real" && classifyNumber(lexeme)!="integer") return 0;
    QString mantissa=lexeme.section(QRegularExpression("[DdEe]"),0,0);
    mantissa.remove('.');
    while(mantissa.startsWith('0')) mantissa.remove(0,1);
    while(mantissa.endsWith('0')) mantissa.chop(1);
    return mantissa.size();
}

// ---- parser -----------------------------------------------------------------

namespace {

struct Token {
    enum Type { End, Number, Identifier, String, Operator, Backquote, Bad } type=End;
    QString text;
    int begin=0,end=0;
};

class Parser {
public:
    Parser(const QString &source,const Context &context):text(source),context(context),bindings(context.elements) {}
    ParseResult run();
private:
    const QString &text;
    const Context &context;
    QVector<Token> tokens;
    int position=0;
    QString failure;
    int failureAt=-1;
    QVector<QPair<QString,QString>> bindings;  // name -> element

    void tokenize();
    const Token &peek(int ahead=0) const {
        return tokens[qMin(position+ahead,tokens.size()-1)];
    }
    Token take() { auto t=peek(); if(position<tokens.size()-1) ++position; return t; }
    bool isOp(const QString &op,int ahead=0) const {
        return peek(ahead).type==Token::Operator && peek(ahead).text==op;
    }
    bool isWord(const QString &word,int ahead=0) const {
        return peek(ahead).type==Token::Identifier && lower(peek(ahead).text)==word;
    }
    bool fail(const QString &message,int at) {
        if(failure.isEmpty()) { failure=message; failureAt=at; }
        return false;
    }
    std::optional<Expr> expression(int minimum);
    std::optional<Expr> prefix();
    std::optional<Expr> identifier();
    std::optional<Expr> aggregateNode(const Token &function);
    std::optional<Expr> opaqueFrom(int startToken,const QString &coverage);
    std::optional<Expr> arrayOperand();                       // 21g
    std::optional<Expr> specialNode(const Token &function,const SpecialInfo &info);   // 21g
    std::optional<Expr> sprintfNode(const Token &keyword);   // 21h
    // 21v: a membership test (src/command.yac fullattrib ON_CONSTRAINT_ ...),
    // of the element in scope or of `element`.
    std::optional<Expr> membership(const Token &keyword,std::optional<Expr> element);
    // 21i: the rest of an element path after its first element: indexed
    // subelements, then an attribute and its indexes.
    std::optional<Expr> elementPath(Expr base,const Token &first);
    std::optional<Expr> attributeIndexes(Expr attribute);
    bool knownExtra(const QString &name) const {
        for(const auto &x: context.extraAttributes) if(x.name.compare(name,Qt::CaseInsensitive)==0) return true;
        return false;
    }
    bool knownQuantity(const QString &name) const {
        return context.quantities.contains(name,Qt::CaseInsensitive) ||
               context.methodInstances.contains(name,Qt::CaseInsensitive);
    }
    int binaryLevel(const Token &token,QString *op,bool *right) const;
    int matching(int openToken) const;
};

void Parser::tokenize()
{
    int i=0; const int n=text.size();
    auto push=[&](Token::Type type,int begin,int end) {
        tokens.append({type,text.mid(begin,end-begin),begin,end});
    };
    while(i<n) {
        const QChar c=text.at(i);
        if(c.isSpace()) { ++i; continue; }
        if(c=='/' && i+1<n && text.at(i+1)=='/') break;
        if(c=='/' && i+1<n && text.at(i+1)=='*') {
            const int close=text.indexOf("*/",i+2);
            if(close<0) { push(Token::Bad,i,n); return; }
            i=close+2; continue;
        }
        const int begin=i;
        if(c.isDigit() || (c=='.' && i+1<n && text.at(i+1).isDigit())) {
            if(c=='0' && i+1<n && text.at(i+1)=='x') {
                i+=2; while(i<n && (text.at(i).isDigit() ||
                        QString("abcdefABCDEF").contains(text.at(i)))) ++i;
            } else {
                int j=i; while(j<n && (text.at(j)=='0' || text.at(j)=='1')) ++j;
                if(j>i && j<n && (text.at(j)=='b' || text.at(j)=='B') &&
                   !(j+1<n && (text.at(j+1).isLetterOrNumber() || text.at(j+1)=='_'))) {
                    i=j+1;
                } else {
                    while(i<n && text.at(i).isDigit()) ++i;
                    if(i<n && text.at(i)=='.') { ++i; while(i<n && text.at(i).isDigit()) ++i; }
                    if(i<n && QString("DdEe").contains(text.at(i))) {
                        int k=i+1;
                        if(k<n && (text.at(k)=='+' || text.at(k)=='-')) ++k;
                        if(k<n && text.at(k).isDigit()) {
                            while(k<n && text.at(k).isDigit()) ++k;
                            i=k;
                        }
                    }
                }
            }
            push(Token::Number,begin,i); continue;
        }
        if(c.isLetter() || c=='_') {
            while(i<n && (text.at(i).isLetterOrNumber() || text.at(i)=='_')) ++i;
            push(Token::Identifier,begin,i); continue;
        }
        if(c=='"') {
            ++i;
            // src/datafile.lex: the literal ends at the first quote whose
            // preceding character is not a backslash ("a\\" does not end).
            while(i<n && !(text.at(i)=='"' && text.at(i-1)!='\\')) ++i;
            if(i>=n) { push(Token::Bad,begin,n); return; }
            ++i; push(Token::String,begin,i); continue;
        }
        if(c=='`') { ++i; push(Token::Backquote,begin,i); continue; }
        static const QStringList two={"==","!=","<=",">=","&&","||"};
        if(i+1<n && two.contains(text.mid(i,2))) { i+=2; push(Token::Operator,begin,i); continue; }
        if(QString("+-*/%^<>!?:()[],.=").contains(c)) { ++i; push(Token::Operator,begin,i); continue; }
        push(Token::Bad,begin,i+1); ++i;
    }
    tokens.append({Token::End,QString(),n,n});
}

int Parser::matching(int openToken) const
{
    int depth=0;
    for(int k=openToken;k<tokens.size();++k) {
        const auto &t=tokens[k];
        if(t.type==Token::Operator && (t.text=="(" || t.text=="[")) ++depth;
        if(t.type==Token::Operator && (t.text==")" || t.text=="]") && --depth==0) return k;
        if(t.type==Token::End) break;
    }
    return -1;
}

std::optional<Expr> Parser::opaqueFrom(int startToken,const QString &coverage)
{
    // Capture one balanced primary: the keyword/identifier chain plus any
    // bracketed argument lists and member suffixes, exactly as written.
    int last=startToken;
    position=startToken+1;
    for(;;) {
        if(isOp("(") || isOp("[")) {
            const int close=matching(position);
            if(close<0) { fail("Unbalanced brackets",peek().begin); return std::nullopt; }
            last=close; position=close+1; continue;
        }
        if(isOp(".") && peek(1).type==Token::Identifier) { last=position+1; position+=2; continue; }
        break;
    }
    auto result=node(Kind::Opaque,text.mid(tokens[startToken].begin,
                                           tokens[last].end-tokens[startToken].begin));
    result.coverageId=coverage;
    result.begin=tokens[startToken].begin; result.end=tokens[last].end;
    return result;
}

std::optional<Expr> Parser::arrayOperand()
{
    // src/command.yac arraylvalue: an array name without an index, or an
    // element's whole array attribute (singlep ARRAY_ATTRIBUTE_, such as
    // vertex[1].vat or ff.vat; 21i: typed as that attribute).
    if(peek().type!=Token::Identifier) { fail("A whole array is needed here: its name",peek().begin); return std::nullopt; }
    const auto name=take();
    std::optional<Expr> path;
    bool element=false;
    if(!elementOfGenerator(name.text).isEmpty() && isOp("[")) {
        take();
        auto index=expression(EQUATION);
        if(!index) return std::nullopt;
        if(!isOp("]")) { fail("Missing ']' after element index",peek().begin); return std::nullopt; }
        take();
        element=true;
        path=elementPath(indexedElement(name.text,*index),name);
    } else if(isOp(".")) {
        for(int i=bindings.size()-1;i>=0 && !element;--i)
            if(!bindings[i].first.isEmpty() && bindings[i].first==name.text) {
                element=true;
                path=elementPath(elementName(name.text,bindings[i].second),name);
            }
    }
    if(element) {
        if(!path) return std::nullopt;
        if(path->kind!=Kind::Attribute) {
            fail("A whole array attribute is needed here, without an index",path->end);
            return std::nullopt;
        }
        return path;
    }
    if(isOp("[") || isOp("(") || isOp(".")) {
        fail("A whole array is needed here: '"+name.text+"' without an index or argument list",peek().begin);
        return std::nullopt;
    }
    auto result=arrayName(name.text);
    result.begin=name.begin; result.end=name.end;
    return result;
}

std::optional<Expr> Parser::specialNode(const Token &function,const SpecialInfo &info)
{
    if(info.statement) {
        fail(info.name+" is a command (a Program block), not a value; in an expression the engine reports "
             "ERROR 2385",function.begin);
        return std::nullopt;
    }
    if(info.infix) { fail(info.name+" goes between two arrays: a "+info.name+" b",function.begin); return std::nullopt; }
    if(!isOp("(")) { fail(info.name+" needs a parenthesized argument list",peek().begin); return std::nullopt; }
    take();
    QVector<Expr> operands;
    QString element;
    for(int i=0;i<info.operands.size();++i) {
        if(i>0) {
            if(!isOp(",")) {
                fail(QString("%1 takes %2 arguments").arg(info.name).arg(info.operands.size()),peek().begin);
                return std::nullopt;
            }
            take();
        }
        const auto &kind=info.operands[i];
        std::optional<Expr> operand;
        if(kind=="array") operand=arrayOperand();
        else if(kind=="element") {
            // valid_element(type[index]); '@' (an MPI task) is not tokenized.
            if(peek().type!=Token::Identifier || elementOfGenerator(peek().text).isEmpty()) {
                fail("valid_element needs element_type[index], such as vertex[1] (engine error 3904)",peek().begin);
                return std::nullopt;
            }
            element=take().text;
            if(!isOp("[")) { fail("valid_element needs element_type[index] (engine error 3904)",peek().begin); return std::nullopt; }
            take();
            operand=expression(EQUATION);
            if(!operand) return std::nullopt;
            if(!isOp("]")) { fail("Missing ']' after the element index",peek().begin); return std::nullopt; }
            take();
        } else if(kind=="sized" && peek().type==Token::Identifier && isOp(")",1) &&
                  !findInternalVariable(peek().text) &&
                  (!findStringForm(peek().text) || lower(peek().text)=="concat") &&
                  !context.strings.contains(peek().text,Qt::CaseInsensitive)) {
            // A lone name is an array or an array extra attribute; the
            // lexer's token decides which (SIZEOF_ARRAY_ or SIZEOF_ATTR_).
            const auto name=take();
            operand=arrayName(name.text);
            operand->begin=name.begin; operand->end=name.end;
        } else operand=expression(EQUATION);
        if(!operand) return std::nullopt;
        operands.append(*operand);
    }
    if(!isOp(")")) { fail("Missing ')' after the "+info.name+" arguments",peek().begin); return std::nullopt; }
    const auto close=take();
    auto result=special(function.text,operands,element);
    result.begin=function.begin; result.end=close.end;
    return result;
}

std::optional<Expr> Parser::aggregateNode(const Token &function)
{
    const int start=position-1;
    take(); // (
    Q_UNUSED(start);
    if(peek().type!=Token::Identifier) {
        fail("An aggregate needs an element generator such as facets",peek().begin);
        return std::nullopt;
    }
    // 21v: the generator is a type, or the subelements of one element
    // (src/command.yac multiple: singlep eltype), or one element itself
    // (element_gen: singlep): type[i], a name in scope, then .type[i] steps.
    std::optional<Expr> origin;
    Token generator;
    const bool plain=!elementOfGenerator(peek().text).isEmpty() && !isOp("[",1) && !isOp(".",1);
    if(plain) generator=take();
    else {
        const auto first=take();
        if(!elementOfGenerator(first.text).isEmpty() && isOp("[")) {
            take();
            auto index=expression(EQUATION);
            if(!index) return std::nullopt;
            if(!isOp("]")) { fail("Missing ']' after element index",peek().begin); return std::nullopt; }
            take();
            origin=indexedElement(first.text,*index);
        } else if(isOp(".") && peek(1).type==Token::Identifier && !elementOfGenerator(peek(1).text).isEmpty()) {
            QString element;
            for(int i=bindings.size()-1;i>=0;--i)
                if(!bindings[i].first.isEmpty() && bindings[i].first==first.text) { element=bindings[i].second; break; }
            origin=elementName(first.text,element);
        } else {
            fail("An aggregate needs an element generator such as facets, ff.edges or edge[1].vertices",first.begin);
            return std::nullopt;
        }
        origin->begin=first.begin; origin->end=tokens[position-1].end;
        while(isOp(".") && peek(1).type==Token::Identifier && !elementOfGenerator(peek(1).text).isEmpty()) {
            take();
            const auto word=take();
            if(!isOp("[")) { generator=word; break; }
            take();
            auto index=expression(EQUATION);
            if(!index) return std::nullopt;
            if(!isOp("]")) { fail("Missing ']' after the subelement index",peek().begin); return std::nullopt; }
            take();
            const int begin=origin->begin;
            origin=subelement(*origin,word.text,*index);
            origin->begin=begin; origin->end=tokens[position-1].end;
        }
        if(!generator.text.isEmpty() && isOp(".") && peek(1).type==Token::Identifier &&
           !elementOfGenerator(peek(1).text).isEmpty()) {
            fail("'"+generator.text+"' lists elements, so nothing can follow it; give it an index to go on through "
                 "one of them (engine error 3988)",peek().begin);
            return std::nullopt;
        }
    }
    const auto generatedElement=!generator.text.isEmpty()?elementOfGenerator(generator.text):origin->element;
    QString binding;
    if(peek().type==Token::Identifier && !isWord("where")) binding=take().text;
    bindings.append({binding,generatedElement});
    std::optional<Expr> predicate;
    if(isWord("where")) {
        take();
        predicate=expression(EQUATION);
        if(!predicate) { bindings.removeLast(); return std::nullopt; }
    }
    if(!isOp(",")) {
        bindings.removeLast();
        fail("Aggregate syntax is "+lower(function.text)+"(generator [name] [where condition], expression)",
             peek().begin);
        return std::nullopt;
    }
    take();
    auto body=expression(EQUATION);
    bindings.removeLast();
    if(!body) return std::nullopt;
    if(!isOp(")")) { fail("Missing ')' after aggregate expression",peek().begin); return std::nullopt; }
    const auto close=take();
    auto result=origin?aggregateOf(function.text,*origin,generator.text,*body,predicate,binding):
                      aggregate(function.text,generator.text,*body,predicate,binding);
    result.begin=function.begin; result.end=close.end;
    return result;
}

std::optional<Expr> Parser::membership(const Token &keyword,std::optional<Expr> element)
{
    // fullattrib: ON_CONSTRAINT_ rexpr (or a name).  The rule has the
    // keyword's precedence, above the comparisons and below '+', so the
    // argument takes sums and products (measured precedence table).
    const int begin=element?element->begin:keyword.begin;
    if(peek().type==Token::End || isOp(")") || isOp(",")) {
        fail("'"+keyword.text+"' needs a constraint, boundary, quantity or method name or number (engine error "+
             QString(lower(keyword.text)=="on_boundary"?"3897":lower(keyword.text)=="hit_constraint"?"3898":
                     lower(keyword.text)=="on_quantity"?"4004":lower(keyword.text)=="on_method_instance"?"3813":
                     "3807")+")",peek().begin);
        return std::nullopt;
    }
    auto argument=expression(ADD);
    if(!argument) return std::nullopt;
    auto result=membershipOf(keyword.text,*argument,element);
    result.begin=begin; result.end=tokens[position-1].end;
    return result;
}

std::optional<Expr> Parser::identifier()
{
    const int start=position;
    const auto token=take();
    const auto key=lower(token.text);
    auto located=[&](Expr e) { e.begin=token.begin; e.end=tokens[position-1].end; return e; };

    // 21g: `a dot_product b` between two whole arrays.  The grammar takes
    // only an array on each side (arraylvalue DOT_ arraylvalue), so it binds
    // like a primary: `-a dot_product b` is -(a.b) and `a dot_product b^2`
    // is (a.b)^2 (measured).
    if(isWord("dot_product") && !findSpecial(key)) {
        auto left=arrayName(token.text);
        left.begin=token.begin; left.end=token.end;
        const auto keyword=take();
        auto right=arrayOperand();
        if(!right) return std::nullopt;
        auto result=special(keyword.text,{left,*right});
        result.begin=token.begin; result.end=right->end;
        return result;
    }
    if(const auto *info=findSpecial(key)) return specialNode(token,*info);
    // 21ac2: the geometry commands of two numbers are commands (src/command.yac
    // vcommand), never values (measured: print edge_merge(2,-9) is ERROR 2385).
    if(key=="wrap_vertex" || key=="vertex_merge" || key=="edge_merge" || key=="facet_merge") {
        fail(key+" is a command (a Program block), not a value; in an expression the engine reports ERROR 2385",
             token.begin);
        return std::nullopt;
    }
    if(membershipTest(key)) return membership(token,std::nullopt);   // 21v
    // 21h: sprintf and the string keywords (src/command.yac stringexpr).
    if(key=="sprintf") return sprintfNode(token);
    if(key!="concat" && findStringForm(key)) return located(stringKeyword(token.text));
    // 21g: usrN, case-sensitive and without an argument list.
    if(userFunctionNumber(token.text)>=0) return located(userFunction(token.text));
    // 21i: `total name` is name.value (TOTAL_ QUANTITY_NAME_).
    if(key=="total" && peek().type==Token::Identifier && !isOp(".",1)) {
        const auto name=take();
        return located(totalValue(name.text,token.text));
    }
    const auto deferred=deferredFamily(key);
    if(!deferred.isEmpty()) return opaqueFrom(start,deferred);
    // 21w: new_vertex(x, y, z), new_edge(t, h), new_facet(e1, ...), new_body.
    if(const auto *info=findCreation(key)) {
        if(info->name=="new_body") {
            if(isOp("(")) { fail("new_body takes no argument list (engine error 2333)",peek().begin); return std::nullopt; }
            return located(special(token.text,{}));
        }
        if(!isOp("(")) { fail(info->name+" needs a parenthesized argument list ("+info->errors+")",peek().begin); return std::nullopt; }
        take();
        QVector<Expr> arguments;
        if(!isOp(")")) for(;;) {
            auto argument=expression(EQUATION);
            if(!argument) return std::nullopt;
            arguments.append(*argument);
            if(isOp(",")) { take(); continue; }
            break;
        }
        if(!isOp(")")) { fail("Missing ')' after the "+info->name+" arguments",peek().begin); return std::nullopt; }
        take();
        return located(special(token.text,arguments));
    }

    if(const auto *info=findFunction(key)) {
        if(!isOp("(")) { fail(info->name+" needs a parenthesized argument list",peek().begin); return std::nullopt; }
        take();
        QVector<Expr> arguments;
        if(!isOp(")")) for(;;) {
            auto argument=expression(EQUATION);
            if(!argument) return std::nullopt;
            arguments.append(*argument);
            if(isOp(",")) { take(); continue; }
            break;
        }
        if(!isOp(")")) { fail("Missing ')' after function arguments",peek().begin); return std::nullopt; }
        take();
        return located(call(token.text,arguments));
    }
    if(aggregateFunctions().contains(key) && isOp("(")) return aggregateNode(token);
    if(key=="pi" || key=="e" || key=="g") return located(constant(token.text));
    // 21f: color names are integer literals to the lexer (INTEGER_).
    if(findColor(key)) return located(color(token.text));
    if(!elementOfGenerator(key).isEmpty() && isOp("[")) {
        // 21i: type[index], then its subelements and attribute.
        take();
        auto index=expression(EQUATION);
        if(!index) return std::nullopt;
        if(!isOp("]")) { fail("Missing ']' after element index",peek().begin); return std::nullopt; }
        take();
        return elementPath(indexedElement(token.text,*index),token);
    }
    if(findInternalVariable(key)) return located(internalVariable(token.text));
    if(isOp(".") && peek(1).type==Token::Identifier) {
        for(int i=bindings.size()-1;i>=0;--i)
            if(!bindings[i].first.isEmpty() && bindings[i].first==token.text)
                return elementPath(elementName(token.text,bindings[i].second),token);
        // 21i: name.attribute of a quantity, method instance or variable
        // (QUANTITY_NAME_ / METHOD_NAME_ / IDENT_ '.' ...).  Anything else
        // after an unbound name is an element name out of scope; the
        // validator reports it (engine error 2381).
        const auto member=peek(1).text;
        if(findQuantityAttribute(member) || knownQuantity(token.text)) {
            take(); take();
            return located(quantityValue(token.text,member));
        }
        return elementPath(elementName(token.text),token);
    }
    // 21i: an element name followed by an attribute or subelement without
    // the dot (ff area, ff vertex[1] id) is the same path (measured).
    if(peek().type==Token::Identifier &&
       !QStringList({"and","or","not","mod","idiv","imod","dot_product","where","do","then","else"})
            .contains(lower(peek().text)))
        for(int i=bindings.size()-1;i>=0;--i)
            if(!bindings[i].first.isEmpty() && bindings[i].first==token.text)
                return elementPath(elementName(token.text,bindings[i].second),token);
    // V11: name(args) is a user-defined function call and name[i]... an
    // array element (the lexer's FUNCTION_IDENT_ and ARRAYIDENT_).
    if(isOp("(")) {
        take();
        QVector<Expr> arguments;
        if(!isOp(")")) for(;;) {
            auto argument=expression(EQUATION);
            if(!argument) return std::nullopt;
            arguments.append(*argument);
            if(isOp(",")) { take(); continue; }
            break;
        }
        if(!isOp(")")) { fail("Missing ')' after function arguments",peek().begin); return std::nullopt; }
        take();
        return located(functionCall(token.text,arguments));
    }
    // 21i: an attribute keyword or a known extra attribute followed by '['
    // is an indexed attribute of the element in scope (x[2], newx[1]).
    const bool attributeWord=(findAttribute(key) || knownExtra(token.text)) &&
                             !context.parameters.contains(token.text);
    if(isOp("[")) {
        if(attributeWord) {
            auto base=attribute(token.text);
            base.begin=token.begin; base.end=token.end;
            return attributeIndexes(base);
        }
        QVector<Expr> indices;
        while(isOp("[")) {
            take();
            auto index=expression(EQUATION);
            if(!index) return std::nullopt;
            if(!isOp("]")) { fail("Missing ']' after array index",peek().begin); return std::nullopt; }
            take();
            indices.append(*index);
        }
        if(isOp(".")) {
            fail("An array element has no attributes; '.' after "+token.text+"[...] is not valid",peek().begin);
            return std::nullopt;
        }
        return located(arrayElement(token.text,indices));
    }
    // Attribute words and coordinates are keywords in src/datafile.lex, so a
    // declared parameter cannot share their spelling.  21i: a known extra
    // attribute, quantity or method instance is the element's own value.
    if(attributeWord || (knownQuantity(token.text) && !context.parameters.contains(token.text)))
        return located(attribute(token.text));
    // 21h: a variable that holds a string here is the lexer's STRINGGLOBAL_.
    if(context.strings.contains(token.text,Qt::CaseInsensitive)) return located(stringVariable(token.text));
    return located(symbol(token.text));
}

std::optional<Expr> Parser::elementPath(Expr base,const Token &first)
{
    // src/command.yac: singlep eltype '[' rexpr ']' (INDEXED_SUBTYPE_) any
    // number of times, then singlep fullattrib, where singlep is an element
    // with or without a following '.' (measured: edge[1] vertex[2] id and
    // ff area read like edge[1].vertex[2].id and ff.area).
    base.begin=first.begin; base.end=tokens[position-1].end;
    static const QStringList operatorWords={"and","or","not","mod","idiv","imod","dot_product","where","do",
                                            "then","else"};
    for(;;) {
        const bool dot=isOp(".") && peek(1).type==Token::Identifier;
        const int ahead=dot?1:0;
        if(peek(ahead).type!=Token::Identifier || (!dot && operatorWords.contains(lower(peek().text)))) {
            fail("An element is not a value by itself: add an attribute, such as ."+
                 QString(base.element=="edge"?"length":"id")+" (engine error 3574, missing attribute)",peek().begin);
            return std::nullopt;
        }
        const auto word=peek(ahead);
        // 21v: singlep fullattrib with a membership test (ee.on_constraint 1).
        if(membershipTest(word.text)) {
            if(dot) take();
            take();
            return membership(word,base);
        }
        if(!elementOfGenerator(word.text).isEmpty() && isOp("[",ahead+1)) {
            if(dot) take();
            take(); take();
            auto index=expression(EQUATION);
            if(!index) return std::nullopt;
            if(!isOp("]")) { fail("Missing ']' after the subelement index",peek().begin); return std::nullopt; }
            take();
            const int begin=base.begin;
            base=subelement(base,word.text,*index);
            base.begin=begin; base.end=tokens[position-1].end;
            continue;
        }
        if(!elementOfGenerator(word.text).isEmpty()) {
            // vertex[1].edges lists elements: a generator for foreach or an
            // aggregate, not a value (measured: ERROR 3574, missing attribute).
            fail("'"+word.text+"' without an index lists elements (a generator for foreach or an aggregate); in a "
                 "value give one of them and an attribute, such as ."+word.text+"[1].id (engine error 3574)",
                 word.begin);
            return std::nullopt;
        }
        if(dot) take();
        take();
        const int begin=base.begin;
        auto result=attributeOf(base,word.text);
        result.begin=begin; result.end=word.end;
        if(isOp(".") && peek(1).type==Token::Identifier) {
            fail("'"+word.text+"' is an attribute; an attribute has no members (a subelement needs an index, as in "
                 ".vertex[1])",peek().begin);
            return std::nullopt;
        }
        if(isOp("[")) return attributeIndexes(result);
        return result;
    }
}

std::optional<Expr> Parser::attributeIndexes(Expr attribute)
{
    // ggetattrib indexset: one or more [index].
    const int begin=attribute.begin;
    QVector<Expr> indices;
    while(isOp("[")) {
        take();
        auto index=expression(EQUATION);
        if(!index) return std::nullopt;
        if(!isOp("]")) { fail("Missing ']' after the attribute index",peek().begin); return std::nullopt; }
        take();
        indices.append(*index);
    }
    auto result=indexedAttribute(attribute,indices);
    result.begin=begin; result.end=tokens[position-1].end;
    return result;
}

std::optional<Expr> Parser::sprintfNode(const Token &keyword)
{
    // src/command.yac: SPRINTF_ stringexpr [',' exprlist].  The format is a
    // string expression, never parenthesized (`sprintf("%d", 3)` is ERROR
    // 3894, measured); the value list is right-recursive, so it takes every
    // remaining comma-separated value.
    if(isOp("(")) {
        fail("sprintf takes its format without parentheses: sprintf \"format\", values (the engine reports ERROR "
             "3894, missing format string)",peek().begin);
        return std::nullopt;
    }
    if(peek().type!=Token::String && peek().type!=Token::Identifier) {
        fail("sprintf needs a format text after it (engine ERROR 3894)",peek().begin);
        return std::nullopt;
    }
    auto format=prefix();
    if(!format) return std::nullopt;
    QVector<Expr> values;
    while(isOp(",")) {
        take();
        auto value=expression(EQUATION);
        if(!value) return std::nullopt;
        values.append(*value);
    }
    const int end=values.isEmpty()?format->end:values.last().end;
    auto result=sprintfExpr(*format,values,keyword.text);
    result.begin=keyword.begin; result.end=end;
    return result;
}

std::optional<Expr> Parser::prefix()
{
    const auto token=peek();
    switch(token.type) {
    case Token::Number: {
        take();
        auto result=number(token.text);
        result.begin=token.begin; result.end=token.end;
        if(result.numberClass.isEmpty()) {
            fail("'"+token.text+"' is not one Evolver numeric token",token.begin);
            return std::nullopt;
        }
        return result;
    }
    case Token::String: {
        take(); auto result=string(token.text);
        result.begin=token.begin; result.end=token.end;
        // 21h: successive literals are one text (quotation_concat).
        if(peek().type!=Token::String) return result;
        QVector<Expr> parts={result};
        while(peek().type==Token::String) {
            const auto next=take();
            auto part=string(next.text);
            part.begin=next.begin; part.end=next.end;
            parts.append(part);
        }
        auto joined=concat(parts);
        joined.begin=token.begin; joined.end=parts.last().end;
        return joined;
    }
    case Token::Identifier:
        if(isWord("not")) {
            take(); auto operand=expression(COMPARE);
            if(!operand) return std::nullopt;
            auto result=unary(token.text,*operand);
            result.begin=token.begin; result.end=operand->end; return result;
        }
        // 21z: eprint binds tighter than every operator (%nonassoc EPRINT_
        // last in src/command.yac), so its operand is one prefix operand.
        if(isWord("eprint")) {
            take();
            if(peek().type==Token::String) {
                fail("eprint prints a number, not a text (engine error 2886, Syntax: EPRINT expression)",
                     peek().begin);
                return std::nullopt;
            }
            auto operand=expression(PRIMARY);
            if(!operand) return std::nullopt;
            if(typeOf(*operand)==ValueType::String) {
                fail("eprint prints a number, not a text (engine error 2886, Syntax: EPRINT expression)",token.begin);
                return std::nullopt;
            }
            auto result=unary("eprint",*operand);
            if(token.text!="eprint") result.spelling=token.text;
            result.begin=token.begin; result.end=operand->end; return result;
        }
        return identifier();
    case Token::Backquote: {
        int k=position+1;
        while(k<tokens.size() && tokens[k].type!=Token::Backquote && tokens[k].type!=Token::End) ++k;
        if(tokens[k].type!=Token::Backquote) { fail("Unterminated backquoted command",token.begin); return std::nullopt; }
        auto result=node(Kind::Opaque,text.mid(token.begin,tokens[k].end-token.begin));
        result.coverageId="program.exec"; result.begin=token.begin; result.end=tokens[k].end;
        position=k+1; return result;
    }
    case Token::Operator:
        if(token.text=="(") {
            take(); auto inner=expression(EQUATION);
            if(!inner) return std::nullopt;
            if(!isOp(")")) { fail("Missing ')'",peek().begin); return std::nullopt; }
            // 21h: a string expression is never parenthesized (measured:
            // print (sprintf "%d", 3) is ERROR 2401).
            if(typeOf(*inner)==ValueType::String) {
                fail("A text cannot be put in parentheses (the engine reports ERROR 2401, missing closing "
                     "parenthesis)",token.begin);
                return std::nullopt;
            }
            take(); return inner;
        }
        if(token.text=="-" || token.text=="+" || token.text=="!") {
            take();
            auto operand=expression(token.text=="!"?COMPARE:POWER);
            if(!operand) return std::nullopt;
            auto result=unary(token.text,*operand);
            result.begin=token.begin; result.end=operand->end; return result;
        }
        break;
    case Token::End:
        fail("The expression ends where an operand is needed",token.begin);
        return std::nullopt;
    default: break;
    }
    fail("Unexpected '"+token.text+"'",token.begin);
    return std::nullopt;
}

int Parser::binaryLevel(const Token &token,QString *op,bool *right) const
{
    *right=false;
    if(token.type==Token::Identifier) {
        const auto key=lower(token.text);
        if(key=="and") { *op="&&"; return AND; }
        if(key=="or") { *op="||"; return OR; }
        if(key=="mod") { *op="%"; return MULTIPLY; }
        if(key=="idiv" || key=="imod") { *op=key; return MULTIPLY; }
        return 0;
    }
    if(token.type!=Token::Operator) return 0;
    const auto &t=token.text;
    if(t=="=") {
        if(context.where==Context::Command) { *op="=="; *right=true; return COMPARE; }
        *op="="; return EQUATION;
    }
    if(t=="?") { *op="?"; *right=true; return CONDITIONAL; }
    if(t=="||") { *op=t; return OR; }
    if(t=="&&") { *op=t; return AND; }
    if(t=="==" || t=="!=" || t=="<" || t==">" || t=="<=" || t==">=") { *op=t; *right=true; return COMPARE; }
    if(t=="+" || t=="-") { *op=t; return ADD; }
    if(t=="*" || t=="/" || t=="%") { *op=t; return MULTIPLY; }
    if(t=="^") { *op=t; return POWER; }
    return 0;
}

std::optional<Expr> Parser::expression(int minimum)
{
    auto left=prefix();
    if(!left) return std::nullopt;
    for(;;) {
        QString op; bool right=false;
        const auto token=peek();
        // 21g: an element's array attribute before dot_product.
        if(token.type==Token::Identifier && lower(token.text)=="dot_product" &&
           (left->kind==Kind::Attribute || left->kind==Kind::Opaque)) {
            take();
            auto rhs=arrayOperand();
            if(!rhs) return std::nullopt;
            const int begin=left->begin;
            left=special(token.text,{*left,*rhs});
            left->begin=begin; left->end=rhs->end;
            continue;
        }
        const int level=binaryLevel(token,&op,&right);
        if(level==0 || level<minimum) break;
        take();
        if(op=="?") {
            auto then=expression(EQUATION);
            if(!then) return std::nullopt;
            if(!isOp(":")) { fail("A conditional needs ':' after its first branch",peek().begin); return std::nullopt; }
            take();
            auto otherwise=expression(CONDITIONAL);
            if(!otherwise) return std::nullopt;
            const int begin=left->begin;
            left=conditional(*left,*then,*otherwise);
            left->begin=begin; left->end=otherwise->end;
            continue;
        }
        auto rhs=expression(right?level:level+1);
        if(!rhs) return std::nullopt;
        const int begin=left->begin;
        auto combined=binary(op,*left,*rhs);
        if(token.type==Token::Identifier || (token.text=="=" && op=="=="))
            combined.spelling=token.text;
        combined.begin=begin; combined.end=rhs->end;
        left=combined;
    }
    return left;
}

ParseResult Parser::run()
{
    ParseResult result;
    tokenize();
    for(const auto &t: tokens) if(t.type==Token::Bad) {
        result.diagnostics.append({Diagnostic::Error,"syntax","Unrecognized text '"+t.text+"'",{},"expression"});
        result.errorOffset=t.begin; return result;
    }
    auto expr=expression(EQUATION);
    if(!expr && failure.isEmpty()) fail("Incomplete expression",0);
    if(expr && peek().type!=Token::End)
        fail("Unexpected '"+peek().text+"' after a complete expression",peek().begin);
    if(!failure.isEmpty()) {
        result.diagnostics.append({Diagnostic::Error,"syntax",failure,{},"expression"});
        result.errorOffset=failureAt; return result;
    }
    assignIds(*expr);
    result.expr=expr;
    return result;
}

} // namespace

ParseResult parse(const QString &text,const Context &context)
{
    return Parser(text,context).run();
}

// ---- emission and display ----------------------------------------------------

namespace {

int levelOf(const Expr &e)
{
    switch(e.kind) {
    case Kind::Unary: return e.text=="!"?NOT:e.text=="eprint"?PRIMARY:NEGATE;
    case Kind::Binary: {
        if(e.text=="=") return EQUATION;
        if(const auto *info=findOperator(e.text,true)) return info->precedence;
        return PRIMARY;
    }
    case Kind::Conditional: return CONDITIONAL;
    // 21g: written with the precedence of '*' (DOT_ in src/command.yac), so
    // it is parenthesized under '^', a unary sign or as a right operand.
    // 21v: a membership test binds between a comparison and '+'.
    case Kind::Special: return e.text=="dot_product"?MULTIPLY:membershipTest(e.text)?COMPARE:PRIMARY;
    default: return PRIMARY;
    }
}

bool rightAssociative(const QString &op)
{
    const auto *info=findOperator(op,true);
    return info && info->rightAssociative;
}

struct Printer {
    bool pretty=false;
    // 21c: nodes whose imported spelling is kept, by AuthorId.
    const QHash<AuthorId,QPair<Expr,QString>> *kept=nullptr;

    QString op(const Expr &e) const {
        if(!pretty) {
            if(e.kind==Kind::Binary && !e.spelling.isEmpty() && e.spelling!="=") return e.spelling;
            if(e.kind==Kind::Unary && !e.spelling.isEmpty()) return e.spelling;
            return e.text;
        }
        static const QHash<QString,QString> symbols={
            {"*",QString::fromUtf8("·")},{"<=",QString::fromUtf8("≤")},
            {">=",QString::fromUtf8("≥")},{"!=",QString::fromUtf8("≠")},
            {"==","="},{"&&",QString::fromUtf8("∧")},{"||",QString::fromUtf8("∨")},
            {"%","mod"},{"idiv","div"},{"imod","imod"},{"=","="}};
        if(e.kind==Kind::Unary) return e.text=="!"?QString::fromUtf8("¬"):
                                       e.text=="-"?QString::fromUtf8("−"):e.text;
        return symbols.value(e.text,e.text);
    }

    QString wrap(const Expr &child,bool parens) const {
        const auto body=print(child);
        return parens?"("+body+")":body;
    }

    QString print(const Expr &e) const {
        if(kept) {
            const auto found=kept->constFind(e.authorId);
            if(found!=kept->constEnd() && structurallyEqual(e,found->first) &&
               e.spelling==found->first.spelling) return found->second;
        }
        switch(e.kind) {
        case Kind::Hole: return pretty?QString::fromUtf8("□"):QString("<?>");
        case Kind::Number: case Kind::String: case Kind::Opaque: case Kind::Symbol:
            return e.text;
        case Kind::Constant:
            if(pretty && e.text=="pi") return QString::fromUtf8("π");
            return e.spelling.isEmpty()?e.text:e.spelling;
        case Kind::InternalVariable: return e.spelling.isEmpty()?e.text:e.spelling;
        case Kind::Attribute:
            // 21i: the relative form's element is its ElementRef child.
            if(!e.children.isEmpty() && e.children[0].kind==Kind::ElementRef)
                return print(e.children[0])+"."+e.text;
            if(!e.element.isEmpty())
                return (e.spelling.isEmpty()?e.element:e.spelling)+"["+print(e.children.value(0))+"]."+e.text;
            return e.qualifier.isEmpty()?e.text:e.qualifier+"."+e.text;
        case Kind::ElementRef: {
            const auto word=e.spelling.isEmpty()?e.element:e.spelling;
            if(e.text=="name") return e.qualifier;
            if(e.text=="indexed") return word+"["+print(e.children.value(0))+"]";
            return print(e.children.value(0))+"."+word+"["+print(e.children.value(1))+"]";
        }
        case Kind::IndexedAttribute: {
            QString out=print(e.children.value(0));
            for(int i=1;i<e.children.size();++i) out+="["+print(e.children[i])+"]";
            return out;
        }
        case Kind::QuantityValue: {
            if(!e.generator.isEmpty()) return e.generator+" "+e.qualifier;
            return e.qualifier+"."+(e.spelling.isEmpty()?e.text:e.spelling);
        }
        case Kind::Unary: {
            const auto &operand=e.children.value(0);
            bool parens=levelOf(operand)<levelOf(e) ||
                (operand.kind==Kind::Unary);
            // 21z: eprint -3 and eprint eprint 3 read as written (measured).
            if(e.text=="eprint") parens=operand.kind!=Kind::Unary && levelOf(operand)<PRIMARY;
            if(e.text=="!" && (operand.kind==Kind::Binary || operand.kind==Kind::Conditional)) parens=true;
            const auto symbol=op(e);
            return symbol+(symbol.size()>1 && symbol.at(0).isLetter()?" ":"")+wrap(operand,parens);
        }
        case Kind::Binary: {
            const int level=levelOf(e);
            const bool right=rightAssociative(e.text) && e.text!="=";
            const auto &l=e.children.value(0),&r=e.children.value(1);
            const bool lp=levelOf(l)<level || (levelOf(l)==level && right);
            const bool rp=levelOf(r)<level || (levelOf(r)==level && !right) ||
                          (e.text=="^" && r.kind==Kind::Unary);
            return wrap(l,lp)+" "+op(e)+" "+wrap(r,rp);
        }
        case Kind::Conditional: {
            const auto &t=e.children.value(0),&a=e.children.value(1),&b=e.children.value(2);
            if(pretty) return "if "+print(t)+" then "+print(a)+" else "+print(b);
            return wrap(t,levelOf(t)<=CONDITIONAL)+" ? "+wrap(a,levelOf(a)<=CONDITIONAL)+
                   " : "+wrap(b,levelOf(b)<CONDITIONAL);
        }
        case Kind::FunctionCall: {
            QStringList arguments;
            for(const auto &child: e.children) arguments<<print(child);
            return e.text+"("+arguments.join(", ")+")";
        }
        case Kind::ArrayElement: {
            QString text=e.text;
            for(const auto &child: e.children) text+="["+print(child)+"]";
            return text;
        }
        case Kind::Call: {
            QStringList arguments;
            for(const auto &child: e.children) arguments<<print(child);
            if(pretty && e.text=="sqrt" && e.children.size()==1)
                return QString::fromUtf8("√(")+arguments.value(0)+")";
            if(pretty && e.text=="abs" && e.children.size()==1) return "|"+arguments.value(0)+"|";
            return (e.spelling.isEmpty()?e.text:e.spelling)+"("+arguments.join(", ")+")";
        }
        case Kind::ArrayName: case Kind::StringVariable: return e.text;
        case Kind::StringExpr: {
            // 21h: adjacent literals are separated by one space; sprintf's
            // format follows the keyword and its values follow commas.
            QStringList parts;
            for(const auto &child: e.children) parts<<print(child);
            if(e.text=="concat") return parts.join(' ');
            const auto name=e.spelling.isEmpty()?e.text:e.spelling;
            if(e.text=="sprintf") return name+" "+parts.join(", ");
            return name;
        }
        case Kind::Special: {
            // 21g: usrN is its lexeme; the rest keep their keyword spelling.
            if(userFunctionNumber(e.text)>=0) return e.text;
            const auto name=e.spelling.isEmpty()?e.text:e.spelling;
            if(e.text=="dot_product") {
                const auto &l=e.children.value(0),&r=e.children.value(1);
                return wrap(l,levelOf(l)<MULTIPLY)+(pretty?QString::fromUtf8(" • "):" "+name+" ")+wrap(r,levelOf(r)<=MULTIPLY);
            }
            if(e.text=="valid_element")
                return name+"("+(e.generator.isEmpty()?e.element:e.generator)+"["+print(e.children.value(0))+"])";
            if(e.text=="new_body") return name;   // 21w: no argument list
            if(membershipTest(e.text)) {
                // 21v: `on_constraint 1`, `ee.on_constraint 1`.
                const auto &argument=e.children.value(0);
                return (e.hasOrigin?print(e.children.last())+".":QString())+name+" "+
                       wrap(argument,levelOf(argument)<ADD);
            }
            QStringList arguments;
            for(const auto &child: e.children) arguments<<print(child);
            return name+"("+arguments.join(", ")+")";
        }
        case Kind::Aggregate: {
            QString generator=e.generator;
            if(const auto *origin=aggregateOrigin(e))
                generator=print(*origin)+(e.generator.isEmpty()?QString():"."+e.generator);
            if(!e.binding.isEmpty()) generator+=" "+e.binding;
            if(e.hasPredicate) generator+=(pretty?" | ":" where ")+print(e.children.value(1));
            const auto name=e.spelling.isEmpty()?e.text:e.spelling;
            if(pretty) {
                const auto head=e.text=="sum"?QString::fromUtf8("Σ"):
                                e.text=="count"?QString("#"):e.text;
                return head+"["+generator+"]("+print(e.children.value(0))+")";
            }
            return name+"("+generator+", "+print(e.children.value(0))+")";
        }
        }
        return QString();
    }
};

void describeInto(const Expr &e,int depth,QStringList &lines)
{
    static const QHash<int,QString> names={
        {int(Kind::Hole),"Hole"},{int(Kind::Number),"Number"},{int(Kind::String),"String"},
        {int(Kind::Constant),"Constant"},{int(Kind::Symbol),"Symbol"},
        {int(Kind::InternalVariable),"InternalVariable"},{int(Kind::Attribute),"Attribute"},
        {int(Kind::Unary),"Unary"},{int(Kind::Binary),"Binary"},
        {int(Kind::Conditional),"Conditional"},{int(Kind::Call),"Call"},
        {int(Kind::Aggregate),"Aggregate"},{int(Kind::Opaque),"Opaque"},
        {int(Kind::FunctionCall),"FunctionCall"},{int(Kind::ArrayElement),"ArrayElement"},
        {int(Kind::Special),"Special"},{int(Kind::ArrayName),"ArrayName"},
        {int(Kind::StringExpr),"StringExpr"},{int(Kind::StringVariable),"StringVariable"},
        {int(Kind::ElementRef),"ElementRef"},{int(Kind::IndexedAttribute),"IndexedAttribute"},
        {int(Kind::QuantityValue),"QuantityValue"}};
    QString line=QString(depth*2,' ')+names.value(int(e.kind))+" "+e.text;
    if(e.kind==Kind::Number) line+=" ["+e.numberClass+"]";
    if(e.kind==Kind::Constant)
        if(const auto *c=findColor(e.text)) line+=" [color "+QString::number(c->value)+"]";
    if(e.kind==Kind::InternalVariable)
        if(const auto *v=findInternalVariable(e.text)) line+=" ["+v->mutability+"]";
    if(!e.element.isEmpty()) line+=" of "+e.element;
    if(!e.qualifier.isEmpty()) line+=" of "+e.qualifier;
    if(e.kind==Kind::Special && e.text=="dot_product") line+=" [infix]";
    if(e.kind==Kind::Special && userFunctionNumber(e.text)>=0) line+=" [user function "+
                                                                  QString::number(userFunctionNumber(e.text))+"]";
    if(e.kind==Kind::QuantityValue && !e.generator.isEmpty()) line+=" [total]";
    if(e.kind==Kind::Aggregate) line+=" over "+e.generator+(e.binding.isEmpty()?"":" "+e.binding)+
                                       (e.hasPredicate?" where":"")+(e.hasOrigin?" [of an element]":"");
    if(!e.coverageId.isEmpty()) line+=" ("+e.coverageId+")";
    if(!e.spelling.isEmpty()) line+=" spelled '"+e.spelling+"'";
    lines<<line;
    for(const auto &child: e.children) describeInto(child,depth+1,lines);
}

} // namespace

QString emitSource(const Expr &expr,bool listSafe)
{
    const auto text=Printer{false}.print(expr);
    // A space or a leading sign would split one datafile list item in two.
    if(listSafe && (text.contains(' ') || text.startsWith('-') || text.startsWith('+')))
        return "("+text+")";
    return text;
}

QString emitPreserving(const Expr &expr,const QHash<AuthorId,QPair<Expr,QString>> &kept,bool listSafe)
{
    Printer printer{false};
    printer.kept=&kept;
    const auto text=printer.print(expr);
    if(listSafe && (text.contains(' ') || text.startsWith('-') || text.startsWith('+')))
        return "("+text+")";
    return text;
}

QString display(const Expr &expr) { return Printer{true}.print(expr); }

QString describe(const Expr &expr)
{
    QStringList lines; describeInto(expr,0,lines); return lines.join('\n');
}

bool structurallyEqual(const Expr &a,const Expr &b)
{
    if(a.kind!=b.kind || a.text!=b.text || a.element!=b.element || a.qualifier!=b.qualifier ||
       lower(a.generator)!=lower(b.generator) || a.binding!=b.binding ||
       a.hasPredicate!=b.hasPredicate || a.hasOrigin!=b.hasOrigin || a.children.size()!=b.children.size()) return false;
    for(int i=0;i<a.children.size();++i)
        if(!structurallyEqual(a.children[i],b.children[i])) return false;
    return true;
}

// ---- types and validation -----------------------------------------------------

ValueType typeOf(const Expr &e)
{
    switch(e.kind) {
    case Kind::Hole: case Kind::Opaque: case Kind::ArrayName: case Kind::ElementRef: return ValueType::Unknown;
    case Kind::String: case Kind::StringExpr: case Kind::StringVariable: return ValueType::String;
    case Kind::Special: {
        const auto *info=findSpecial(e.text);
        return info?info->result:membershipTest(e.text)?ValueType::Boolean:ValueType::Numeric;
    }
    case Kind::Unary: return e.text=="!"?ValueType::Boolean:ValueType::Numeric;
    case Kind::Binary:
        if(const auto *info=findOperator(e.text,true)) return info->result;
        return ValueType::Unknown;
    case Kind::Conditional: {
        const auto a=typeOf(e.children.value(1)),b=typeOf(e.children.value(2));
        return a==b?a:ValueType::Numeric;
    }
    default: return ValueType::Numeric;
    }
}

QString typeName(ValueType type)
{
    switch(type) {
    case ValueType::Numeric: return "numeric";
    case ValueType::Boolean: return "boolean";
    case ValueType::String: return "string";
    default: return "unknown";
    }
}

namespace {

struct Validator {
    const Context &context;
    QList<Diagnostic> out;
    QVector<QPair<QString,QString>> scope;   // binding -> element
    const Expr *root=nullptr;
    bool wholeArrayOk=false;   // 21i: inside a whole-array operand
    bool datafile() const { return context.where!=Context::Command; }

    void error(const Expr &e,const QString &code,const QString &message,
               Diagnostic::Severity severity=Diagnostic::Error) {
        out.append({severity,code,message,e.authorId,"expression"});
    }
    void numeric(const Expr &parent,const Expr &child,const QString &role) {
        if(typeOf(child)!=ValueType::String) return;
        // 21h, measured: the engine has no string operator or comparison;
        // "a" == "a", s + 1 and s < t are SYNTAX ERROR 2333.
        const bool operation=parent.kind==Kind::Binary || parent.kind==Kind::Unary || parent.kind==Kind::Conditional;
        error(child,"type_mismatch","A string cannot be the "+role+" of "+
              (parent.kind==Kind::Call?parent.text+"()":"'"+parent.text+"'")+
              "; a numeric or boolean value is required"+
              (operation?QString(" (Evolver has no string operators or comparisons: engine SYNTAX ERROR 2333)"):
                         QString()));
    }
    // 21h: whether the engine's sprintf/printf accepts `value` for %s
    // (src/evalmore.c; ERROR 3111 otherwise, measured).
    static bool formatArgument(const Expr &value) {
        switch(value.kind) {
        case Kind::String: case Kind::StringVariable: return true;
        case Kind::StringExpr:
            if(value.text=="sprintf") return value.children.size()==1;
            if(const auto *form=findStringForm(value.text)) return form->formatArgument;
            return false;
        default: return false;
        }
    }
    void stringExpr(const Expr &e) {
        if(e.text=="concat") {
            for(const auto &part: e.children)
                if(part.kind!=Kind::String && part.kind!=Kind::Hole)
                    error(part,"concat_part","Only quoted texts are joined by writing them side by side; a variable, "
                          "sprintf or keyword next to a text is engine SYNTAX ERROR 2333. Use sprintf \"%s%s\", a, b");
                else visit(part);
            if(e.children.size()<2) error(e,"arity","Adjacent texts need at least two quoted texts");
            return;
        }
        if(e.text!="sprintf") {
            if(!findStringForm(e.text)) error(e,"unknown_string","'"+e.text+"' is not a string expression");
            if(!e.children.isEmpty()) error(e,"arity",e.text+" takes no operand");
            return;
        }
        if(e.children.isEmpty()) { error(e,"arity","sprintf needs a format (engine ERROR 3894)"); return; }
        const auto &format=e.children[0];
        visit(format);
        if(format.kind!=Kind::Hole && typeOf(format)!=ValueType::String) {
            if(format.kind==Kind::Symbol)
                error(format,"sprintf_format","'"+format.text+"' is not known to hold a text here; sprintf's format "
                      "must be a text (engine ERROR 3894 otherwise)",
                      context.allowUnknownSymbols?Diagnostic::Warning:Diagnostic::Error);
            else error(format,"sprintf_format","sprintf's format must be a text, such as \"%g\\n\" (engine ERROR "
                       "3894, missing format string)");
        }
        const int values=e.children.size()-1;
        for(int i=1;i<e.children.size();++i) {
            const auto &value=e.children[i];
            visit(value);
            // The value list is right-recursive: an inner sprintf with
            // values takes every value after it.
            if(value.kind==Kind::StringExpr && value.text=="sprintf" && value.children.size()>1 &&
               i+1<e.children.size())
                error(value,"sprintf_nested","An sprintf with values takes every value after it in the list, so the "
                      "engine would not read this list as shown; assign it to a string variable first");
        }
        const auto fixed=constantString(format);
        if(!fixed) {
            if(format.kind!=Kind::Hole)
                error(format,"sprintf_dynamic","The format is computed when the command runs, so its conversions are "
                      "checked by the engine then (ERROR 2044, 3111)",Diagnostic::Warning);
            return;
        }
        int used=0;
        for(const auto &c: formatConversions(*fixed)) {
            if(c.kind==FormatConversion::Incomplete) {
                error(format,"sprintf_conversion","The format ends in '"+c.text+"' without a conversion letter; the "
                      "engine drops it (measured: sprintf \"abc%\", 1 gives abc). Write %% for a percent sign");
                continue;
            }
            if(c.kind==FormatConversion::Unrecognized) {
                error(format,"sprintf_conversion","The engine does not recognize the conversion '"+c.text+"': it "
                      "takes no value and prints whatever the C library makes of it (measured: %i gives 0, %c "
                      "nothing, %ld the letter d). Use %d, %u, %o, %x, %X, %f, %g, %e, %E, %G or %s");
                continue;
            }
            ++used;
            if(used>values) continue;
            const auto &value=e.children[used];
            if(value.kind==Kind::Hole) continue;
            const auto type=typeOf(value);
            if(c.kind==FormatConversion::String) {
                if(formatArgument(value)) continue;
                if(type==ValueType::String)
                    error(value,"sprintf_argument",QString("Conversion %1 (%2) is given %3, which the engine does not "
                          "accept for %s (ERROR 3111, measured); assign it to a string variable first")
                          .arg(used).arg(c.text).arg(value.kind==Kind::StringExpr && value.text=="sprintf"?
                          QString("an sprintf with values"):value.text));
                else if(value.kind==Kind::Symbol)
                    error(value,"sprintf_argument",QString("Conversion %1 (%2) needs a text; '%3' is not known to hold "
                          "one here (engine ERROR 3111 if it holds a number)").arg(used).arg(c.text).arg(value.text),
                          context.allowUnknownSymbols?Diagnostic::Warning:Diagnostic::Error);
                else
                    error(value,"sprintf_argument",QString("Conversion %1 (%2) needs a text, but the value is a "
                          "number (engine ERROR 3111, string format does not have string argument)")
                          .arg(used).arg(c.text));
            } else if(type==ValueType::String) {
                error(value,"sprintf_argument",QString("Conversion %1 (%2) prints a number, but the value is a text: "
                      "the engine prints a number made from the text's address, not the text, and reports no error "
                      "(measured: %d of \"x\" gives 0). Use %s").arg(used).arg(c.text));
            }
        }
        if(used>values)
            error(e,"sprintf_arity",QString("The format has %1 conversion(s) but sprintf gives %2 value(s) (engine "
                  "ERROR 2044, format string has more formats than arguments)").arg(used).arg(values));
        else if(used<values)
            error(e,"sprintf_arity",QString("The format has %1 conversion(s) but sprintf gives %2 value(s); the "
                  "engine evaluates the extra values and prints nothing for them (measured)").arg(used).arg(values),
                  Diagnostic::Warning);
    }
    // 21i: the element an ElementRef names, checked as the engine parses
    // it; empty when unknown or wrong (the error is reported).
    QString elementOf(const Expr &ref) {
        if(ref.kind!=Kind::ElementRef) { visit(ref); return QString(); }
        if(datafile()) {
            error(ref,"attribute_context","Elements do not exist while the datafile is read; element references "
                  "belong in commands");
            return QString();
        }
        if(ref.text=="name") {
            for(int i=scope.size()-1;i>=0;--i) if(scope[i].first==ref.qualifier) return scope[i].second;
            error(ref,"attribute_scope","'"+ref.qualifier+"' is not an element name bound by an enclosing foreach "
                  "or aggregate here; the engine reads an unexpected new identifier (engine error 2381)");
            return QString();
        }
        const auto &index=ref.children.value(ref.text=="sub"?1:0);
        visit(index); numeric(ref,index,"index");
        if(ref.text=="indexed") {
            // INDEXED_ELEMENT_: a negative number is the element reversed.
            if(index.kind==Kind::Number && index.text.toDouble()==0)
                error(index,"element_index","An element number is not 0 (engine error 2228)");
            return ref.element;
        }
        const auto parent=elementOf(ref.children.value(0));
        if(index.kind==Kind::Number && index.text.toDouble()<=0)
            error(index,"element_index","A subelement index starts at 1 (engine error 2229)");
        if(index.kind==Kind::Unary && index.text=="-")
            error(index,"element_index","A subelement index must be positive (engine error 2229)");
        if(parent.isEmpty()) return ref.element;
        const auto problem=subelementIndexProblem(parent,ref.element);
        if(!problem.isEmpty()) { error(ref,"subelement",problem.left(1).toUpper()+problem.mid(1)); return QString(); }
        if(parent=="facet" && ref.element=="body" && index.kind==Kind::Number && index.text.toDouble()>2)
            error(index,"element_index","A facet has bodies 1 (front) and 2 (back) only (engine error 1287)");
        if(parent=="edge" && ref.element=="vertex" && index.kind==Kind::Number && index.text.toDouble()>2)
            error(index,"element_index","A linear edge has vertices 1 and 2 (engine error 1280 past its "
                  "vertices)",Diagnostic::Warning);
        return ref.element;
    }
    // The extra attribute `name` names in this context, if any.
    const ExtraAttributeInfo *extra(const QString &name) const {
        for(const auto &x: context.extraAttributes) if(x.name.compare(name,Qt::CaseInsensitive)==0) return &x;
        return nullptr;
    }
    // Number of indexes an attribute takes: 0 a scalar, -1 unknown.
    int attributeDimensions(const Expr &e) const {
        if(isCoordinate(e.text)) return 0;
        if(const auto *info=findAttribute(e.text)) return info->dimensions;
        if(const auto *x=extra(e.text)) return x->dimensions;
        if(context.quantities.contains(e.text,Qt::CaseInsensitive) ||
           context.methodInstances.contains(e.text,Qt::CaseInsensitive)) return 0;
        return -1;
    }
    void attribute(const Expr &e,bool indexed=false) {
        const auto *info=findAttribute(e.text);
        QString element;
        const bool relative=!e.children.isEmpty() && e.children[0].kind==Kind::ElementRef;
        if(relative) {
            element=elementOf(e.children[0]);
            if(element.isEmpty()) return;
        } else if(!e.element.isEmpty()) {
            element=e.element;
            if(datafile())
                error(e,"attribute_context","Element attributes do not exist while the datafile is read");
        } else if(!e.qualifier.isEmpty()) {
            for(int i=scope.size()-1;i>=0;--i) if(scope[i].first==e.qualifier) { element=scope[i].second; break; }
            if(element.isEmpty()) {
                error(e,"attribute_scope","'"+e.qualifier+"' is not an element name bound by an enclosing foreach "
                      "or aggregate here; the engine reads an unexpected new identifier (engine error 2381)");
                return;
            }
        } else if(!scope.isEmpty()) {
            element=scope.last().second;
        } else if((context.where==Context::ConstraintFormula || context.where==Context::MethodIntegrand) &&
                  isCoordinate(e.text)) {
            const int axis=coordinateIndex(e.text);
            const int limit=context.where==Context::MethodIntegrand && context.integrandCoordinates>0
                            ?context.integrandCoordinates:context.spaceDimension;
            if(limit>0 && axis>limit)
                error(e,"coordinate_dimension","'"+e.text+"' is coordinate "+QString::number(axis)+
                      ", but the "+(limit==context.spaceDimension?QString("model has"):QString("integrand has"))+
                      " only "+QString::number(limit)+" coordinates (x1..x"+QString::number(limit)+")");
            return;
        } else if(context.where==Context::QuantityFunction && isCoordinate(e.text)) {
            error(e,"function_coordinate","A compound quantity's function reads global values, not coordinates: '"+
                  e.text+"' is SYNTAX ERROR 1447 and the datafile is refused (DATAFILE ERROR 1741, measured); use "
                  "method instances' values, such as name.value");
            return;
        } else if(context.where==Context::BoundaryComponent && isCoordinate(e.text)) {
            error(e,"boundary_coordinate","A boundary coordinate function depends only on its "
                  "parameters p1..p"+QString::number(qMax(1,context.boundaryParameters))+
                  "; '"+e.text+"' is a space coordinate");
            return;
        } else if(indexed) {
            // Measured: an indexed extra attribute with no element in scope
            // is read from element 1 without an error (print newx[1] printed
            // vertex[1].newx[1]).
            error(e,"attribute_scope","'"+e.text+"[...]' has no element here: the engine silently reads element 1's "
                  "value (measured, no error). Name the element, such as vertex[1]."+e.text+"[1], or use it inside "
                  "an aggregate or foreach");
            return;
        } else {
            error(e,"attribute_scope","'"+e.text+"' is an element attribute: use it inside an aggregate "
                  "or foreach, or of one element such as vertex[1]."+e.text+" (engine error 1896, missing element)");
            return;
        }
        // Whole array attributes are values only where the engine prints
        // or sizes an array; in an operation they are SYNTAX ERROR 2333.
        const int dimensions=attributeDimensions(e);
        if(!indexed && dimensions>0 && &e!=root && !wholeArrayOk)
            error(e,"array_attribute","'"+e.text+"' is an array attribute: give its index, such as "+e.text+"[1] "
                  "(a whole array in an operation is engine SYNTAX ERROR 2333)");
        if(element.isEmpty()) return;
        if(boundaryParameterIndex(e.text)>0) {
            if(element!="vertex")
                error(e,"attribute_element","'"+e.text+"' is a vertex's boundary parameter, not an attribute of a "+
                      element);
            return;
        }
        if(info) {
            if(!info->elements.contains(element))
                error(e,"attribute_element","'"+e.text+"' is not an attribute of a "+element+"; it applies to "+
                      info->elements.join(", ")+(info->error.isEmpty()?QString():" (engine error "+info->error+")"));
            else if(isCoordinate(e.text) && context.spaceDimension>0 && coordinateIndex(e.text)>context.spaceDimension)
                error(e,"coordinate_dimension","'"+e.text+"' is coordinate "+QString::number(coordinateIndex(e.text))+
                      " but the model has "+QString::number(context.spaceDimension)+" (engine error 2475)");
            else if(info->name=="dihedral" && !context.representation.isEmpty()) {
                if(context.representation=="simplex")
                    error(e,"attribute_model","dihedral requires STRING or SOAPFILM (engine error 1467)");
                else if(context.representation=="soapfilm" && element!="edge")
                    error(e,"attribute_element","soap-film dihedral requires an edge (engine error 1465)");
                else if(context.representation=="string" && element!="vertex")
                    error(e,"attribute_element","string dihedral requires a vertex (engine error 1466)");
            }
            else if(info->name=="midv")
                error(e,"attribute_model","midv exists only in the quadratic model; in a linear or Lagrange model "
                      "the engine reports ERROR 2066",Diagnostic::Warning);
            return;
        }
        if(const auto *x=extra(e.text)) {
            if(!x->element.isEmpty() && x->element!=element)
                error(e,"attribute_element","'"+e.text+"' is a "+x->element+" extra attribute, not a "+element+
                      " attribute (engine error 3678)");
            return;
        }
        // A quantity or method instance name reads the element's own
        // contribution (0 where the method does not apply; measured).
        if(context.quantities.contains(e.text,Qt::CaseInsensitive) ||
           context.methodInstances.contains(e.text,Qt::CaseInsensitive)) return;
        error(e,"attribute_unknown","'"+e.text+"' is not a built-in attribute, a known extra attribute or a "
              "quantity; the engine checks the name (an unknown one is engine error 3573)",
              context.allowUnknownSymbols?Diagnostic::Warning:Diagnostic::Error);
    }
    void indexedAttribute(const Expr &e) {
        const auto &base=e.children.value(0);
        if(base.kind!=Kind::Attribute) {
            if(base.kind!=Kind::Hole) error(base,"attribute_index","Only an attribute takes an index here");
            visit(base);
            return;
        }
        if(!base.element.isEmpty() && (base.children.isEmpty() || base.children[0].kind!=Kind::ElementRef)) {
            visit(base.children.value(0)); numeric(base,base.children.value(0),"index");
        }
        attribute(base,true);
        const int given=e.children.size()-1;
        const int dimensions=attributeDimensions(base);
        if(isCoordinate(base.text)) {
            if(given!=1) error(e,"attribute_index","A coordinate takes one index, as in x[2] (engine error 2568)");
        } else if(dimensions==0) {
            error(e,"attribute_index","'"+base.text+"' is not an array attribute; it takes no index (engine error "
                  "1498, illegal subscript)");
        } else if(dimensions>0 && given!=dimensions) {
            error(e,"attribute_index",QString("'%1' takes %2 index(es); this has %3 (engine error 3268)")
                  .arg(base.text).arg(dimensions).arg(given));
        }
        for(int i=1;i<e.children.size();++i) {
            const auto &index=e.children[i];
            visit(index); numeric(e,index,"index");
            if((index.kind==Kind::Number && index.text.toDouble()<1) || (index.kind==Kind::Unary && index.text=="-"))
                error(index,"attribute_index","An attribute index starts at 1 (engine error 2238)");
            if(isCoordinate(base.text) && index.kind==Kind::Number && context.spaceDimension>0 &&
               index.text.toDouble()>context.spaceDimension)
                error(index,"attribute_index","x["+index.text+"] is past the space dimension "+
                      QString::number(context.spaceDimension)+" (engine error 2061)");
        }
    }
    void quantityValue(const Expr &e) {
        const auto *info=findQuantityAttribute(e.text);
        const bool quantity=context.quantities.contains(e.qualifier,Qt::CaseInsensitive);
        const bool instance=context.methodInstances.contains(e.qualifier,Qt::CaseInsensitive);
        bool parameter=false;
        for(const auto &name: context.parameters) if(name.compare(e.qualifier,Qt::CaseInsensitive)==0) parameter=true;
        if(!info) {
            error(e,"quantity_attribute","'"+e.text+"' is not a quantity attribute; a quantity has value, modulus, "
                  "pressure, target, tolerance, volconst, fixed, energy, info_only, conserved (engine error 3819)");
            return;
        }
        if(!e.generator.isEmpty()) {
            if(datafile())
                error(e,"quantity_context","'total' is not a datafile keyword (engine errors 2381, 1351); write "
                      +e.qualifier+".value in a command");
            if(instance && !quantity)
                error(e,"quantity_owner","'total' takes a named quantity; '"+e.qualifier+"' is a method instance: "
                      "write "+e.qualifier+".value (engine error 2385)");
        }
        if(datafile() && !info->datafile && context.where!=Context::QuantityFunction)
            error(e,"quantity_context",e.qualifier+".value is computed from the surface, which a datafile value "
                  "cannot read: the CLI ends in a parameter value and never finishes in a constraint formula "
                  "(measured). Read it in a command");
        const bool forParameter=info->owners.contains("parameter");
        if(quantity && !info->owners.contains("quantity"))
            error(e,"quantity_attribute","'"+e.qualifier+"' is a quantity; it has no "+e.text+" (engine error 3819)");
        else if(instance && !quantity && !info->owners.contains("method_instance"))
            error(e,"quantity_attribute","'"+e.qualifier+"' is a method instance; it has only value and modulus "
                  "(engine error 3907)");
        else if(!quantity && !instance && forParameter) {
            if(!parameter)
                error(e,"unknown_symbol","'"+e.qualifier+"' is not a declared parameter or variable",
                      context.allowUnknownSymbols?Diagnostic::Warning:Diagnostic::Error);
        } else if(!quantity && !instance) {
            if(parameter)
                error(e,"quantity_attribute","'"+e.qualifier+"' is a variable; a variable has only pdelta and pscale "
                      "(engine error 3817)");
            else
                error(e,"unknown_quantity","'"+e.qualifier+"' is not a quantity or method instance known here; the "
                      "engine checks the name",context.allowUnknownSymbols?Diagnostic::Warning:Diagnostic::Error);
        }
    }
    // 21g: a whole-array operand of a special function.  `dimensions` is the
    // number of indexes the engine requires (0: any), `code` its error.
    void arrayOperand(const Expr &parent,const Expr &child,int dimensions,const QString &code) {
        if(child.kind==Kind::Attribute || child.kind==Kind::Opaque) {
            wholeArrayOk=true; visit(child); wholeArrayOk=false; return;
        }
        if(child.kind==Kind::Hole) { visit(child); return; }
        if(child.kind!=Kind::ArrayName) {
            error(child,"array_operand",parent.text+" needs a whole array here: the name of an array, without an "
                  "index (engine error "+code+")");
            return;
        }
        // The largest known dimension count wins: an engine-published array
        // (0, unknown) does not hide the program's own definition.
        int found=-2;
        for(const auto &a: context.arrays)
            if(a.first.compare(child.text,Qt::CaseInsensitive)==0) found=qMax(found,a.second);
        if(found==-2)
            error(child,"unknown_array","'"+child.text+"' is not an array defined before this point; the engine "
                  "reads it as an unexpected new identifier (engine error 2381)",
                  context.allowUnknownSymbols?Diagnostic::Warning:Diagnostic::Error);
        else if(dimensions>0 && found>0 && found!=dimensions)
            error(child,"array_dimensions","'"+child.text+"' has "+QString::number(found)+" dimension"+
                  (found==1?"":"s")+"; "+parent.text+" needs "+(dimensions==1?QString("a one-dimensional"):
                  QString("a two-dimensional"))+" array (engine error "+code+")");
    }
    void special(const Expr &e) {
        if(const int number=userFunctionNumber(e.text); number>=0) {
            // Measured: usr0 is SYNTAX ERROR 1448; usr3 and above are
            // accepted by the parser but lie past this build's userfunc[]
            // table; a user function reads x, y, z and the engine passes
            // them only to constraint formulas and method integrands (a
            // command, a parameter value and an aggregate crash the CLI: an
            // access violation, exit code 0xC0000005 on Windows).
            if(!e.children.isEmpty()) error(e,"arity",e.text+" takes no argument list (it reads the coordinates)");
            if(number<1)
                error(e,"user_function_number","'"+e.text+"' is not a user function number (engine SYNTAX ERROR "
                      "1448, invalid user function number)");
            else if(number>userFunctions().size())
                error(e,"user_function_build",QString("This engine's src/userfunc.c provides usr1..usr%1; '%2' lies "
                      "past its table (the engine's parser accepts it and would call past the table)")
                      .arg(userFunctions().size()).arg(e.text));
            else if(!userFunctionContext(context.where))
                error(e,"user_function_context","'"+e.text+"' is a function of the coordinates x, y, z; the engine "
                      "passes them only in a constraint formula or a method integrand. Here the engine would crash "
                      "(measured: print "+e.text+", a parameter value and an aggregate end the CLI with an access "
                      "violation)");
            else if(context.spaceDimension>0 && context.spaceDimension<3)
                error(e,"coordinate_dimension","'"+e.text+"' reads x, y and z, but the model has only "+
                      QString::number(context.spaceDimension)+" coordinates");
            return;
        }
        if(membershipTest(e.text)) {
            // 21v: a test of the element in scope, or of the element named.
            if(datafile()) {
                error(e,"attribute_context","'"+e.text+"' tests an element; elements do not exist while the "
                      "datafile is read");
                return;
            }
            QString element;
            if(e.hasOrigin) element=elementOf(e.children.last());
            else if(!scope.isEmpty()) element=scope.last().second;
            else error(e,"attribute_scope","'"+e.text+"' tests the element of an enclosing foreach, aggregate or "
                       "where; there is none here (engine error 2381)");
            const auto &argument=e.children.value(0);
            const bool quantity=e.text=="on_quantity";
            if(quantity || e.text=="on_method_instance") {
                // Measured: an undeclared name is 4004 / 3813 ("need ... name").
                const auto &names=quantity?context.quantities:context.methodInstances;
                const bool name=argument.kind==Kind::Symbol || argument.kind==Kind::Attribute;
                if(!name || (!names.contains(argument.text,Qt::CaseInsensitive) && !context.allowUnknownSymbols))
                    error(argument,"membership_name","'"+e.text+"' takes the name of a "+
                          (quantity?QString("quantity"):QString("method instance"))+" the model declares (engine "
                          "error "+(quantity?QString("4004"):QString("3813"))+")");
            } else visit(argument);
            // Measured on fe/mound.fe for every element type (21v engine-rules.txt).
            // on_quantity of a facetedge ends the CLI (a segmentation fault).
            static const QHash<QString,QPair<QStringList,QString>> applies={
                {"on_constraint",{{"vertex","edge","facet"},"1272"}},{"hit_constraint",{{"vertex"},"1273"}},
                {"on_boundary",{{"vertex","edge","facet"},"1274"}},
                {"on_quantity",{{"vertex","edge","facet","body"},"none: the CLI crashes, measured"}}};
            if(!element.isEmpty() && applies.contains(e.text) && !applies.value(e.text).first.contains(element))
                error(e,"membership_element","'"+e.text+"' tests "+applies.value(e.text).first.join(", ")+
                      " elements, not a "+element+" (engine error "+applies.value(e.text).second+")");
            return;
        }
        if(const auto *creation=findCreation(e.text)) {
            // 21w: element creation, measured on the CLI.
            if(datafile())
                error(e,"creation_context","'"+e.text+"' creates an element; only a command can (elements do not "
                      "exist while the datafile is read)");
            const int n=e.children.size();
            if(creation->name=="new_body" && n>0)
                error(e,"arity","new_body takes no argument list (engine error 2333)");
            else if(creation->name=="new_edge" && n!=2)
                error(e,"arity",QString("new_edge takes the tail and head vertex ids, not %1 value%2 (engine error "
                      "2388)").arg(n).arg(n==1?"":"s"));
            else if((creation->name=="new_vertex" || creation->name=="new_facet") && n<1)
                error(e,"arity",creation->name+" needs at least one value (engine error "+
                      (creation->name=="new_vertex"?QString("2387"):QString("2389"))+")");
            else if(creation->name=="new_vertex" && context.spaceDimension>0 && n!=context.spaceDimension)
                error(e,"arity",QString("new_vertex needs exactly %1 coordinates here, one per space dimension, not "
                      "%2 (engine error 2217)").arg(context.spaceDimension).arg(n));
            for(const auto &child: e.children) {
                visit(child);
                if(typeOf(child)==ValueType::String)
                    error(child,"type_mismatch",creation->name+" takes numbers, not a string");
            }
            return;
        }
        const auto *info=findSpecial(e.text);
        if(!info) { error(e,"unknown_function","'"+e.text+"' is not a built-in special function"); return; }
        if(info->statement) {
            error(e,"special_statement",info->name+" is a command, not a value: use a Program block (in an "
                  "expression the engine reports ERROR 2385)");
            return;
        }
        if(e.children.size()!=info->operands.size()) {
            error(e,"arity",QString("%1 takes %2 operand%3, not %4").arg(info->name).arg(info->operands.size())
                  .arg(info->operands.size()==1?"":"s").arg(e.children.size()));
            return;
        }
        for(int i=0;i<e.children.size();++i) {
            const auto &child=e.children[i];
            const auto &kind=info->operands[i];
            if(kind=="array") {
                if(info->name=="dot_product") arrayOperand(e,child,1,"3329");
                else if(info->name=="matrix_determinant") arrayOperand(e,child,2,"3219");
                else arrayOperand(e,child,2,i==0?"3870":"3871");
            } else if(kind=="sized" && child.kind==Kind::ArrayName) {
                // An array, or an array extra attribute or string variable
                // the builder does not know: the engine decides (3816).
                bool known=false;
                for(const auto &a: context.arrays) known|=a.first.compare(child.text,Qt::CaseInsensitive)==0;
                for(const auto &p: context.parameters) known|=p.compare(child.text,Qt::CaseInsensitive)==0;
                if(!known)
                    error(child,"sizeof_operand","'"+child.text+"' is not an array known here; sizeof takes an "
                          "array, an array extra attribute or a string (engine error 3816 otherwise)",
                          Diagnostic::Warning);
            } else if(kind=="sized" || kind=="string") {
                visit(child);
                const bool stringLike=typeOf(child)==ValueType::String || child.kind==Kind::Symbol ||
                                      child.kind==Kind::FunctionCall || child.kind==Kind::Hole;
                if(!stringLike)
                    error(child,"string_operand",kind=="sized"?
                          QString("sizeof takes an array, an array extra attribute or a string, not a number "
                                  "(engine error 3816)"):
                          QString("is_defined takes a quoted name, such as \"side\" (engine error 3814)"));
            } else {
                visit(child);
                if(typeOf(child)==ValueType::String)
                    error(child,"type_mismatch",info->name+" takes a number, not a string (engine error "+
                          info->errors.section(',',0,0).trimmed()+")");
            }
        }
        if(info->name=="valid_element" && elementOfGenerator(e.element).isEmpty())
            error(e,"element_type","'"+e.element+"' is not an element type (engine error 3904)");
    }
    void visit(const Expr &e) {
        switch(e.kind) {
        case Kind::Special: special(e); return;
        case Kind::StringExpr: stringExpr(e); return;
        case Kind::StringVariable: return;
        case Kind::ArrayName:
            // Reached only outside a special function's operand.
            error(e,"array_whole","'"+e.text+"' names a whole array, which is an operand of a matrix function; "
                  "use one element name[i] as a value (engine error 3756)");
            return;
        case Kind::Hole:
            error(e,"incomplete","An operand is still empty"); return;
        case Kind::Number:
            if(e.numberClass.isEmpty() || classifyNumber(e.text)!=e.numberClass)
                error(e,"invalid_number","'"+e.text+"' is not one Evolver numeric literal");
            // src/datafile.lex accepts a D exponent but converts the lexeme
            // with atof(): measured in V06, Windows reads 1.5D+2 as 150 and
            // glibc as 1.5.  The lexeme is kept; the user is told.
            else if(e.numberClass=="real" && e.text.contains(QRegularExpression("[Dd]")))
                error(e,"exponent_portability","'"+e.text+"' uses a D exponent, which the engine's C "
                      "library may read differently (Windows: 150 for 1.5D+2, glibc: 1.5); use E for a "
                      "portable value",Diagnostic::Warning);
            return;
        case Kind::String: return;
        case Kind::Constant: return;
        case Kind::InternalVariable: {
            // 21f: measured on the CLI.  gap_constant/spring_constant lex as
            // a setting token and cannot be read (print: ERROR 2385); an
            // MPI-only name is ERROR 1208 in this build.
            const auto *info=findInternalVariable(e.spelling.isEmpty()?e.text:e.spelling);
            const auto shown=e.spelling.isEmpty()?e.text:e.spelling;
            if(!info) { error(e,"unknown_internal","'"+shown+"' is not an internal variable"); return; }
            if(!info->guard.isEmpty())
                error(e,"internal_guard","'"+shown+"' exists only in an engine built with "+info->guard+
                      "; this engine reports ERROR 1208 reading it");
            else if(info->mutability=="set_only")
                error(e,"internal_set_only","'"+shown+"' is a setting that can be assigned (`"+shown+
                      " := value`) but not read in an expression (engine ERROR 2385)");
            return;
        }
        case Kind::Symbol: {
            const int parameter=boundaryParameterIndex(e.text);
            if(parameter>0 || (e.text.size()==2 && e.text[0].toLower()=='p' && e.text[1]=='0')) {
                if(context.where==Context::BoundaryComponent) {
                    if(parameter<1 || parameter>context.boundaryParameters)
                        error(e,"boundary_parameter","'"+e.text+"' is not a parameter of this boundary; it "
                              "has "+QString::number(context.boundaryParameters)+" parameter"+
                              (context.boundaryParameters==1?"":"s")+" (p1..p"+
                              QString::number(context.boundaryParameters)+")");
                    return;
                }
                if(datafile()) {
                    error(e,"boundary_parameter","'"+e.text+"' is a boundary parameter; only a parametric "
                          "boundary's coordinate functions can use p1..p9");
                    return;
                }
            }
            bool known=false;
            for(const auto &name: context.parameters) if(name.compare(e.text,Qt::CaseInsensitive)==0) known=true;
            if(!known) error(e,"unknown_symbol","'"+e.text+"' is not a declared parameter or variable",
                             context.allowUnknownSymbols?Diagnostic::Warning:Diagnostic::Error);
            return;
        }
        case Kind::Attribute:
            if(!e.element.isEmpty()) { visit(e.children.value(0)); numeric(e,e.children.value(0),"index"); }
            attribute(e); return;
        case Kind::IndexedAttribute: indexedAttribute(e); return;
        case Kind::QuantityValue: quantityValue(e); return;
        case Kind::ElementRef:
            elementOf(e);
            error(e,"element_value","An element is not a value by itself: choose one of its attributes (engine "
                  "error 3574, missing attribute)");
            return;
        case Kind::Unary:
            if(e.children.size()!=1) { error(e,"arity","'"+e.text+"' takes one operand"); return; }
            visit(e.children[0]); numeric(e,e.children[0],"operand"); return;
        case Kind::Binary:
            if(e.children.size()!=2) { error(e,"arity","'"+e.text+"' takes two operands"); return; }
            if(e.text=="=" && context.where!=Context::ConstraintFormula)
                error(e,"equation_context","A formula equation belongs in a datafile constraint");
            else if(e.text=="=" && context.where==Context::ConstraintFormula && &e!=root)
                error(e,"equation_context","A constraint formula has at most one '=', at its top level");
            visit(e.children[0]); visit(e.children[1]);
            numeric(e,e.children[0],"left operand"); numeric(e,e.children[1],"right operand");
            return;
        case Kind::Conditional:
            if(e.children.size()!=3) { error(e,"arity","A conditional has a test and two branches"); return; }
            for(const auto &child: e.children) visit(child);
            numeric(e,e.children[0],"test");
            // 21h: a conditional is a numeric expression (rexpr); strings
            // are not rexpr in src/command.yac (measured: 1 ? "a" : "b" is
            // ERROR 3824).
            for(int i=1;i<3;++i)
                if(typeOf(e.children[i])==ValueType::String)
                    error(e.children[i],"type_mismatch","A conditional chooses between numbers; a text branch is "
                          "engine ERROR 3824 (conditional expression syntax). Use if ... then ... else blocks");
            return;
        case Kind::Call: {
            const auto *info=findFunction(e.text);
            if(!info) { error(e,"unknown_function","'"+e.text+"' is not a registered math function"); return; }
            if(e.children.size()!=info->arity)
                error(e,"arity",info->name+" takes "+QString::number(info->arity)+" argument"+
                      (info->arity==1?"":"s")+", not "+QString::number(e.children.size()));
            for(const auto &child: e.children) { visit(child); numeric(e,child,"argument"); }
            return;
        }
        case Kind::Aggregate: {
            if(!aggregateFunctions().contains(e.text))
                error(e,"unknown_aggregate","'"+e.text+"' is not an aggregate function");
            const auto *origin=aggregateOrigin(e);
            QString element;
            if(origin) {
                // 21v: the origin is read in the enclosing scope, before the
                // aggregate names its generated element.
                if(origin->kind!=Kind::ElementRef) {
                    error(e,"generator","The element an aggregate runs through is not an element"); return;
                }
                const auto parent=elementOf(*origin);
                if(!e.generator.isEmpty()) {
                    element=elementOfGenerator(e.generator);
                    if(element.isEmpty()) {
                        error(e,"generator","'"+e.generator+"' is not an element generator"); return;
                    }
                    if(!parent.isEmpty()) {
                        const auto problem=subelementProblem(parent,element,false);
                        if(!problem.isEmpty()) error(e,"subelement",problem.left(1).toUpper()+problem.mid(1));
                    }
                } else element=parent;
            } else {
                element=elementOfGenerator(e.generator);
                if(element.isEmpty()) {
                    error(e,"generator","'"+e.generator+"' is not an element generator"); return;
                }
            }
            if(datafile())
                error(e,"aggregate_context","Aggregates over elements are commands, not datafile values");
            if(e.children.size()<1+(e.hasPredicate?1:0)+(origin?1:0)) {
                error(e,"arity","An aggregate needs an expression"); return;
            }
            scope.append({e.binding,element});
            if(e.hasPredicate) { visit(e.children.value(1)); numeric(e,e.children.value(1),"where condition"); }
            visit(e.children[0]); numeric(e,e.children[0],"expression");
            scope.removeLast();
            return;
        }
        case Kind::Opaque:
            error(e,"opaque","Not converted to a visual node; owned by coverage row "+e.coverageId+
                  ". The engine validates this text.",Diagnostic::Warning);
            return;
        case Kind::FunctionCall: {
            if(datafile()) error(e,"function_context","A user-defined function is called in commands, not in "
                                 "datafile values");
            int arity=-2;
            for(const auto &f: context.functions) if(f.first.compare(e.text,Qt::CaseInsensitive)==0) arity=f.second;
            if(arity==-2)
                error(e,"unknown_function","'"+e.text+"' is not a function defined before this point; the "
                      "engine reads it as an unexpected new identifier (engine error 2381)",
                      context.allowUnknownSymbols?Diagnostic::Warning:Diagnostic::Error);
            else if(arity>=0 && arity!=e.children.size())
                error(e,"arity","Function '"+e.text+"' needs "+QString::number(arity)+" argument"+
                      (arity==1?"":"s")+"; the call has "+QString::number(e.children.size())+" (engine error 2620)");
            for(const auto &child: e.children) { visit(child); numeric(e,child,"argument"); }
            return;
        }
        case Kind::ArrayElement: {
            int dimensions=-2;
            for(const auto &a: context.arrays) if(a.first.compare(e.text,Qt::CaseInsensitive)==0) dimensions=a.second;
            if(dimensions==-2)
                error(e,"unknown_array","'"+e.text+"' is not an array defined before this point; the engine "
                      "reads it as an unexpected new identifier (engine error 2381)",
                      context.allowUnknownSymbols?Diagnostic::Warning:Diagnostic::Error);
            else if(dimensions>0 && dimensions!=e.children.size())
                error(e,"array_indexes","Array '"+e.text+"' needs "+QString::number(dimensions)+" index"+
                      (dimensions==1?"":"es")+"; this has "+QString::number(e.children.size())+" (engine error 3268)");
            for(const auto &child: e.children) {
                visit(child); numeric(e,child,"index");
                // Indexing starts at 1 (engine error 2238 for 0, measured).
                if(child.kind==Kind::Number && child.text.toDouble()<1)
                    error(child,"array_index_positive","An array index starts at 1; "+child.text+
                          " is not positive (engine error 2238)");
                if(child.kind==Kind::Unary && child.text=="-")
                    error(child,"array_index_positive","An array index must be positive (engine error 2238)");
            }
            return;
        }
        }
    }
};

void collectOpaque(const Expr &e,QStringList &rows)
{
    if(e.kind==Kind::Opaque && !rows.contains(e.coverageId)) rows<<e.coverageId;
    for(const auto &child: e.children) collectOpaque(child,rows);
}

} // namespace

QList<Diagnostic> validate(const Expr &expr,const Context &context)
{
    Validator validator{context,{},context.elements,&expr};
    validator.visit(expr);
    // 21z: an eprint value has no datatype (src/yexparse.c EPRINT_), so the
    // engine refuses it as an operand (ERROR 3711, measured for + * - ^ and
    // sqrt()).  Measured where it is kept: the whole value of a command
    // field, an aggregate's body, a user function or procedure argument, an
    // element or array index, a conditional's test and another eprint.
    std::function<void(const Expr &,const Expr *,int)> eprints=[&](const Expr &e,const Expr *parent,int index) {
        if(e.kind==Kind::Unary && e.text=="eprint") {
            if(context.where!=Context::Command)
                validator.error(e,"eprint_context","eprint prints while a command runs; it belongs in commands, "
                                "not in a datafile value");
            else if(parent) {
                const bool kept=(parent->kind==Kind::Unary && parent->text=="eprint") ||
                                (parent->kind==Kind::Aggregate && index==0) ||
                                parent->kind==Kind::FunctionCall || parent->kind==Kind::ArrayElement ||
                                parent->kind==Kind::ElementRef ||
                                (parent->kind==Kind::Attribute && !parent->element.isEmpty()) ||
                                (parent->kind==Kind::Conditional && index==0);
                static const QStringList comparisons={"==","!=","<",">","<=",">="};
                if(!kept && parent->kind==Kind::Binary && comparisons.contains(parent->text))
                    validator.error(e,"eprint_operand","An eprint value has no datatype, so a comparison of it is "
                                    "unreliable (measured: where eprint id < 2 selected every vertex). Put eprint "
                                    "around the whole test, for example eprint (id < 2)");
                else if(!kept)
                    validator.error(e,"eprint_operand","An eprint value has no datatype, so the engine refuses it as "
                                    "an operand of '"+parent->text+"' (ERROR 3711, operand datatype is not numeric; "
                                    "measured). Use eprint on the whole value, for example print eprint x");
            }
        }
        for(int i=0;i<e.children.size();++i) eprints(e.children[i],&e,i);
    };
    eprints(expr,nullptr,-1);
    if(context.where!=Context::Command && typeOf(expr)==ValueType::String)
        validator.error(expr,"type_mismatch","A datafile value must be numeric");
    return validator.out;
}

bool hasErrors(const QList<Diagnostic> &diagnostics)
{
    return std::any_of(diagnostics.begin(),diagnostics.end(),
                       [](const Diagnostic &d) { return d.severity==Diagnostic::Error; });
}

QStringList opaqueCoverage(const Expr &expr)
{
    QStringList rows; collectOpaque(expr,rows); return rows;
}

const Expr *at(const Expr &root,const Path &path)
{
    const Expr *current=&root;
    for(int index: path) {
        if(index<0 || index>=current->children.size()) return nullptr;
        current=&current->children[index];
    }
    return current;
}

Expr *at(Expr &root,const Path &path)
{
    Expr *current=&root;
    for(int index: path) {
        if(index<0 || index>=current->children.size()) return nullptr;
        current=&current->children[index];
    }
    return current;
}

// ---- builder --------------------------------------------------------------------

Builder::Builder()
{
    auto start=hole(); assignIds(start);
    states.append({start,{},"New expression"});
}

void Builder::push(Expr root,Path selection,const QString &action)
{
    assignIds(root);
    states.resize(cursor+1);
    states.append({std::move(root),std::move(selection),action});
    cursor=states.size()-1;
    constexpr int limit=256;
    if(states.size()>limit) { states.remove(0,states.size()-limit); cursor=states.size()-1; }
}

void Builder::select(const Path &path)
{
    if(at(root(),path)) states[cursor].selection=path;
}

void Builder::reset(Expr root,const QString &action)
{
    spelled.clear();
    assignIds(root);
    states={{std::move(root),{},action}};
    cursor=0;
}

bool Builder::replaceSelected(Expr replacement,const QString &action)
{
    auto next=root();
    auto *target=at(next,selection());
    if(!target) return false;
    *target=std::move(replacement);
    push(next,selection(),action);
    return true;
}

bool Builder::setLiteral(const QString &lexeme)
{
    const auto trimmed=lexeme.trimmed();
    if(!classifyNumber(trimmed).isEmpty()) return replaceSelected(number(trimmed),"Set literal "+trimmed);
    if((trimmed.startsWith('-') || trimmed.startsWith('+')) && !classifyNumber(trimmed.mid(1)).isEmpty())
        return replaceSelected(unary(trimmed.left(1),number(trimmed.mid(1))),"Set literal "+trimmed);
    return false;
}

bool Builder::wrapUnary(const QString &op)
{
    if(!findOperator(lower(op)=="not"?QString("!"):op,false) || !selected()) return false;
    return replaceSelected(unary(op,*selected()),"Apply "+op);
}

bool Builder::wrapBinary(const QString &op,bool selectionOnLeft)
{
    const auto key=lower(op);
    const QString canonical=key=="and"?"&&":key=="or"?"||":key=="mod"?"%":key;
    if(!findOperator(canonical,true) || !selected()) return false;
    auto current=*selected();
    auto combined=selectionOnLeft?binary(op,current,hole()):binary(op,hole(),current);
    if(!replaceSelected(combined,"Combine with "+op)) return false;
    auto path=selection(); path.append(selectionOnLeft?1:0);
    states[cursor].selection=path;
    return true;
}

bool Builder::wrapCall(const QString &function)
{
    const auto *info=findFunction(function);
    if(!info || !selected()) return false;
    QVector<Expr> arguments={*selected()};
    while(arguments.size()<info->arity) arguments.append(hole());
    if(!replaceSelected(call(info->name,arguments),"Apply "+info->name)) return false;
    if(info->arity>1) { auto path=selection(); path.append(1); states[cursor].selection=path; }
    return true;
}

bool Builder::wrapConditional()
{
    if(!selected()) return false;
    if(!replaceSelected(conditional(*selected(),hole(),hole()),"Make conditional")) return false;
    auto path=selection(); path.append(1); states[cursor].selection=path;
    return true;
}

bool Builder::wrapAggregate(const QString &function,const QString &generator,
                            const QString &binding,bool withPredicate)
{
    if(!aggregateFunctions().contains(lower(function)) || elementOfGenerator(generator).isEmpty() ||
       !selected()) return false;
    std::optional<Expr> predicate;
    if(withPredicate) predicate=hole();
    if(!replaceSelected(aggregate(lower(function),generator,*selected(),predicate,binding),
                        "Aggregate "+lower(function)+" over "+generator)) return false;
    if(withPredicate) { auto path=selection(); path.append(1); states[cursor].selection=path; }
    return true;
}

bool Builder::wrapFunctionCall(const QString &name,int arity)
{
    if(name.trimmed().isEmpty() || !selected() || arity<0) return false;
    QVector<Expr> arguments;
    if(arity>0) arguments.append(*selected());
    while(arguments.size()<arity) arguments.append(hole());
    if(!replaceSelected(functionCall(name,arguments),"Call "+name)) return false;
    if(arity>1) { auto path=selection(); path.append(1); states[cursor].selection=path; }
    return true;
}

bool Builder::wrapArrayElement(const QString &name,int dimensions)
{
    if(name.trimmed().isEmpty() || !selected() || dimensions<1) return false;
    QVector<Expr> indices={*selected()};
    while(indices.size()<dimensions) indices.append(hole());
    if(!replaceSelected(arrayElement(name,indices),"Index "+name)) return false;
    if(dimensions>1) { auto path=selection(); path.append(1); states[cursor].selection=path; }
    return true;
}

bool Builder::wrapCreation(const QString &name,int operands)
{
    // 21w: the selection is the first operand, the rest are holes;
    // new_body replaces the selection.
    const auto *info=findCreation(name);
    if(!info || !selected()) return false;
    if(info->name=="new_body") return replaceSelected(special(info->name,{}),"Insert new_body");
    const int count=info->name=="new_edge"?2:qMax(1,operands);
    QVector<Expr> list={*selected()};
    while(list.size()<count) list.append(hole());
    if(!replaceSelected(special(info->name,list),"Apply "+info->name)) return false;
    for(int i=0;i<list.size();++i)
        if(list[i].kind==Kind::Hole) { auto path=selection(); path.append(i); states[cursor].selection=path; break; }
    return true;
}

bool Builder::wrapSpecial(const QString &name,const QString &element)
{
    if(!selected()) return false;
    if(userFunctionNumber(name)>0) return replaceSelected(userFunction(name),"Insert "+name);

    const auto *info=findSpecial(name);
    if(!info || info->statement) return false;
    // The selection is the first operand; a name becomes a whole array where
    // an array is needed.  The rest are holes.
    auto first=*selected();
    if(info->operands.value(0)=="array" && first.kind==Kind::Symbol) first=arrayName(first.text);
    QVector<Expr> operands={first};
    while(operands.size()<info->operands.size()) operands.append(hole());
    const QString type=info->operands.value(0)=="element"?(element.isEmpty()?QString("vertex"):element):QString();
    if(!replaceSelected(special(info->name,operands,type),"Apply "+info->name)) return false;
    for(int i=0;i<operands.size();++i)
        if(operands[i].kind==Kind::Hole) { auto path=selection(); path.append(i); states[cursor].selection=path; break; }
    return true;
}

bool Builder::wrapString(const QString &form)
{
    const auto *info=findStringForm(form);
    if(!info || !selected()) return false;
    const auto current=*selected();
    auto selectFirstHole=[&] {
        const auto *made=selected();
        for(int i=0;made && i<made->children.size();++i)
            if(made->children[i].kind==Kind::Hole) {
                auto path=selection(); path.append(i); states[cursor].selection=path; break;
            }
        return true;
    };
    if(info->name=="sprintf") {
        // The selection is the format; a fixed format gets one empty value
        // per conversion the engine reads.
        QVector<Expr> values;
        if(const auto fixed=constantString(current))
            for(const auto &c: formatConversions(*fixed))
                if(c.kind!=FormatConversion::Unrecognized && c.kind!=FormatConversion::Incomplete) values.append(hole());
        return replaceSelected(sprintfExpr(current,values),"Apply sprintf") && selectFirstHole();
    }
    if(info->name=="concat") {
        QVector<Expr> parts;
        if(current.kind==Kind::StringExpr && current.text=="concat") parts=current.children;
        else parts={current};
        parts.append(hole());
        return replaceSelected(concat(parts),"Join texts") && selectFirstHole();
    }
    return replaceSelected(stringKeyword(info->name),"Insert "+info->name);
}

bool Builder::addOperand()
{
    // The selected sprintf or concat, or the nearest one above the selection.
    auto path=selection();
    for(;;) {
        const auto *e=at(root(),path);
        if(e && e->kind==Kind::StringExpr && (e->text=="sprintf" || e->text=="concat")) break;
        if(path.isEmpty()) return false;
        path.removeLast();
    }
    auto next=root();
    auto *target=at(next,path);
    target->children.append(hole());
    auto selected=path; selected.append(target->children.size()-1);
    push(next,selected,target->text=="sprintf"?"Add sprintf value":"Add text");
    return true;
}

namespace {

// 21i: the element an attribute is of, as an ElementRef (none for a bare
// attribute of the element in scope).
std::optional<Expr> elementOfAttribute(const Expr &a)
{
    if(!a.children.isEmpty() && a.children[0].kind==Kind::ElementRef) return a.children[0];
    if(!a.element.isEmpty()) return indexedElement(a.spelling.isEmpty()?a.element:a.spelling,a.children.value(0));
    if(!a.qualifier.isEmpty()) return elementName(a.qualifier);
    return std::nullopt;
}

} // namespace

bool Builder::ofElement(Expr ref)
{
    auto path=selection();
    const auto *e=selected();
    if(e && e->kind==Kind::IndexedAttribute) { path.append(0); e=at(root(),path); }
    if(!e || ref.kind!=Kind::ElementRef) return false;
    // 21v: a selected aggregate runs through the subelements of `ref`
    // (ff.edges, edge[1].vertices), keeping its function, generator word,
    // name, predicate and value.
    if(e->kind==Kind::Aggregate) {
        auto next=root();
        auto *target=at(next,path);
        if(target->hasOrigin) target->children.last()=ref;
        else { target->hasOrigin=true; target->children.append(ref); }
        push(next,path,"Aggregate through "+emitSource(ref));
        return true;
    }
    if(e->kind!=Kind::Attribute) return false;
    auto next=root();
    *at(next,path)=attributeOf(ref,e->text);
    push(next,path,"Attribute of "+emitSource(ref));
    return true;
}

bool Builder::throughSubelement(const QString &element)
{
    auto path=selection();
    const auto *e=selected();
    if(e && e->kind==Kind::IndexedAttribute) { path.append(0); e=at(root(),path); }
    // 21v: one more indexed step on the element a selected aggregate runs
    // through (ff.vertex[<index>].edges); the index is a hole.
    if(e && e->kind==Kind::Aggregate && e->hasOrigin && !elementOfGenerator(element).isEmpty()) {
        auto next=root();
        auto *target=at(next,path);
        target->children.last()=subelement(target->children.last(),element,hole());
        auto selected=path; selected<<(target->children.size()-1)<<1;
        push(next,selected,"Aggregate through "+element+" subelement");
        return true;
    }
    if(!e || e->kind!=Kind::Attribute || elementOfGenerator(element).isEmpty()) return false;
    const auto base=elementOfAttribute(*e);
    if(!base) return false;
    auto next=root();
    *at(next,path)=attributeOf(subelement(*base,element,hole()),e->text);
    auto selected=path; selected<<0<<1;
    push(next,selected,"Through "+element+" subelement");
    return true;
}

bool Builder::addAttributeIndex()
{
    auto path=selection();
    const auto *e=selected();
    if(!e) return false;
    auto next=root();
    auto *target=at(next,path);
    if(e->kind==Kind::Attribute) {
        *target=indexedAttribute(*e,{hole()});
        path.append(1);
    } else if(e->kind==Kind::IndexedAttribute) {
        target->children.append(hole());
        path.append(target->children.size()-1);
    } else return false;
    push(next,path,"Index attribute");
    return true;
}

bool Builder::clearSelected() { return replaceSelected(hole(),"Clear operand"); }

bool Builder::importText(const QString &text,const Context &context,QList<Diagnostic> *diagnostics)
{
    auto result=parse(text,context);
    if(diagnostics) *diagnostics=result.diagnostics;
    if(!result.expr) return false;
    // 21c: remember how each imported node was written.
    std::function<void(const Expr &)> remember=[&](const Expr &e) {
        if(e.begin>=0 && e.end>e.begin && !e.authorId.isEmpty())
            spelled.insert(e.authorId,{e,text.mid(e.begin,e.end-e.begin)});
        for(const auto &child: e.children) remember(child);
    };
    remember(*result.expr);
    return replaceSelected(*result.expr,"Import text");
}

bool Builder::selectNextHole()
{
    std::function<bool(const Expr &,Path &)> find=[&](const Expr &e,Path &path) {
        if(e.kind==Kind::Hole) return true;
        for(int i=0;i<e.children.size();++i) {
            path.append(i);
            if(find(e.children[i],path)) return true;
            path.removeLast();
        }
        return false;
    };
    Path path;
    if(!find(root(),path)) return false;
    states[cursor].selection=path;
    return true;
}

bool Builder::undo() { if(!canUndo()) return false; --cursor; return true; }
bool Builder::redo() { if(!canRedo()) return false; ++cursor; return true; }

QStringList Builder::history() const
{
    QStringList list; for(const auto &state: states) list<<state.action; return list;
}

} // namespace Expressions
} // namespace Authoring
