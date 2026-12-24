#include "programdocument.h"

#include "expression.h"
#include "programsource.h"
#include "../actions.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <cmath>
#include <optional>

namespace Authoring {

namespace {

struct KeywordRow { const char *name; const char *table; };
const KeywordRow keywordRows[]={
#include "keywordcatalog.inc"
};

// Registry actions a program block may not hold.  `export.graphics_menu`
// makes the engine ask questions on the prompt, which a program read from a
// file answers with its own following lines; `startup.load` replaces the
// model the rest of the program was written against.  21aa: both are
// program blocks of their own (the graphics menu block with its answers, the
// load file block), which keep those lines and that transition explicit.
const QHash<QString,QString> &refusedActions()
{
    static const QHash<QString,QString> list={
        {"export.graphics_menu","it opens the engine's interactive graphics-file menu, which reads the program's "
                                "following lines as its answers; use the graphics output menu block, which holds "
                                "them"},
        {"startup.load","loading a datafile ends the program and replaces its model; use the load file block, "
                        "which states that effect and updates the model origin"}};
    return list;
}

void issue(QList<Diagnostic> &list,const QString &code,const QString &message,
           const AuthorId &id={},const QString &field={},
           Diagnostic::Severity severity=Diagnostic::Error)
{
    Diagnostic d; d.severity=severity; d.code=code; d.message=message; d.authorId=id; d.field=field;
    list.append(d);
}

void collectSymbols(const Expressions::Expr &expr,QStringList &names)
{
    if(expr.kind==Expressions::Kind::Symbol) names<<expr.text;
    for(const auto &child: expr.children) collectSymbols(child,names);
}

void renameSymbols(Expressions::Expr &expr,const QString &from,const QString &to)
{
    if(expr.kind==Expressions::Kind::Symbol && expr.text.compare(from,Qt::CaseInsensitive)==0) {
        expr.text=to; expr.spelling.clear();
    }
    for(auto &child: expr.children) renameSymbols(child,from,to);
}

// Rename the qualifier of name.attr references to one element binding.  An
// aggregate inside that binds the same name again shadows it.
void renameQualifier(Expressions::Expr &expr,const QString &from,const QString &to)
{
    if(expr.kind==Expressions::Kind::Aggregate && expr.binding==from) {
        // 21v: the element an aggregate runs through is outside its scope.
        if(expr.hasOrigin && !expr.children.isEmpty()) renameQualifier(expr.children.last(),from,to);
        return;
    }
    if(expr.kind==Expressions::Kind::Attribute && expr.qualifier==from) expr.qualifier=to;
    if(expr.kind==Expressions::Kind::ElementRef && expr.text=="name" && expr.qualifier==from) expr.qualifier=to;
    for(auto &child: expr.children) renameQualifier(child,from,to);
}

const QList<QPair<Statement::Kind,QString>> &kindNames()
{
    static const QList<QPair<Statement::Kind,QString>> list={
        {Statement::Kind::Action,"action"},{Statement::Kind::Assignment,"assignment"},
        {Statement::Kind::Print,"print"},{Statement::Kind::Printf,"printf"},
        {Statement::Kind::Block,"block"},{Statement::Kind::If,"if"},{Statement::Kind::While,"while"},
        {Statement::Kind::DoWhile,"do_while"},{Statement::Kind::For,"for"},{Statement::Kind::Foreach,"foreach"},
        {Statement::Kind::SetAttribute,"set_attribute"},{Statement::Kind::ElementAssign,"element_assign"},
        {Statement::Kind::ElementVerb,"element_verb"},{Statement::Kind::Break,"break"},
        {Statement::Kind::Continue,"continue"},
        {Statement::Kind::Procedure,"procedure"},{Statement::Kind::Function,"function"},
        {Statement::Kind::Local,"local"},{Statement::Kind::DefineArray,"define_array"},
        {Statement::Kind::DefineAttribute,"define_attribute"},
        {Statement::Kind::DefineConstraint,"define_constraint"},
        {Statement::Kind::Return,"return"},{Statement::Kind::Call,"call"},
        {Statement::Kind::Command,"command"},{Statement::Kind::Opaque,"opaque"},
        {Statement::Kind::FixNamed,"fix_named"},
        {Statement::Kind::Abort,"abort"},{Statement::Kind::Quit,"quit"},   // 21z
        {Statement::Kind::File,"file"},{Statement::Kind::Exec,"exec"},{Statement::Kind::Report,"report"},
        {Statement::Kind::GraphicsMenu,"graphics_menu"},{Statement::Kind::Subcommand,"subcommand"},   // 21aa
        {Statement::Kind::Runtime,"runtime"}};   // 21ac1
    return list;
}

QString kindName(Statement::Kind kind)
{
    for(const auto &k: kindNames()) if(k.first==kind) return k.second;
    return "action";
}

std::optional<Statement::Kind> kindFromName(const QString &name)
{
    for(const auto &k: kindNames()) if(k.second==name) return k.first;
    return std::nullopt;
}

QString sourceName(ElementSelector::Source source)
{
    switch(source) {
    case ElementSelector::Source::All: return "all";
    case ElementSelector::Source::Index: return "index";
    case ElementSelector::Source::Relative: return "relative";
    case ElementSelector::Source::Bound: return "bound";
    case ElementSelector::Source::Path: return "path";
    }
    return "all";
}

std::optional<ElementSelector::Source> sourceFromName(const QString &name)
{
    if(name=="all") return ElementSelector::Source::All;
    if(name=="index") return ElementSelector::Source::Index;
    if(name=="relative") return ElementSelector::Source::Relative;
    if(name=="bound") return ElementSelector::Source::Bound;
    if(name=="path") return ElementSelector::Source::Path;
    return std::nullopt;
}

const QStringList assignOperators={":=","::=","+=","-=","*=","/="};
const QStringList ordinaryAssignOperators={":=","+=","-=","*=","/="};
const QStringList elementTypes={"vertex","edge","facet","body","facetedge"};

// Kinds a for loop's initializer or increment may be.
bool simpleKind(Statement::Kind kind)
{
    return kind==Statement::Kind::Action || kind==Statement::Kind::Assignment || kind==Statement::Kind::Print ||
           kind==Statement::Kind::Printf || kind==Statement::Kind::ElementAssign;
}

void walk(const QVector<Statement> &list,const std::function<void(const Statement &)> &visit)
{
    for(const auto &s: list) {
        visit(s);
        walk(s.init,visit); walk(s.step,visit); walk(s.body,visit); walk(s.elseBody,visit);
    }
}

void walkMutable(QVector<Statement> &list,const std::function<void(Statement &)> &visit)
{
    for(auto &s: list) {
        visit(s);
        walkMutable(s.init,visit); walkMutable(s.step,visit); walkMutable(s.body,visit); walkMutable(s.elseBody,visit);
    }
}

bool containsId(const QVector<Statement> &list,const AuthorId &id)
{
    bool found=false;
    walk(list,[&](const Statement &s) { found|=s.authorId==id; });
    return found;
}

// Fill missing or already-used AuthorIds in a subtree with fresh ones.
void freshIds(QVector<Statement> &list,QSet<QString> &used)
{
    for(auto &s: list) {
        if(!isAuthorId(s.authorId) || used.contains(s.authorId)) s.authorId=newAuthorId();
        used.insert(s.authorId);
        freshIds(s.init,used); freshIds(s.step,used); freshIds(s.body,used); freshIds(s.elseBody,used);
    }
}

const QStringList dataTypes={"real","integer"};
const QStringList variableTypes={"real","integer","string"};

// The roles of program-wide names (one entity per name, V11/V12).
bool globalRole(const QString &role)
{
    return role=="global" || role=="procedure" || role=="function" || role=="command";
}

bool callableRole(const QString &role)
{
    return role=="procedure" || role=="function" || role=="command";
}

// A block that binds its `variable` to a callable by defining it.
bool definesCallable(const Statement &s)
{
    return s.isDefinition() || s.kind==Statement::Kind::Command;
}

// An Action's registry spec, with the bare single-letter template in place
// of the explicit one when the block keeps that spelling (V12 import).
std::optional<ActionSpec> effectiveSpec(const Statement &s)
{
    const auto *spec=Actions::find(s.actionId);
    if(!spec) return std::nullopt;
    ActionSpec effective=*spec;
    if(s.spelling=="letter" && !spec->letterTemplate.isEmpty()) effective.commandTemplate=spec->letterTemplate;
    // A generated solve is read while its datafile loads, which clears every
    // redefinition, so its bare g is the built-in one and the files stay as they were.
    if(s.spelling=="letter" && s.actionId=="evolve.converge") effective.commandTemplate.replace("'g'","g");
    return effective;
}

// Names an opaque block may create or read (identifiers outside strings and
// comments), so a later block that reads one is not refused as reading an
// unknown name: the opaque text is the engine's to judge.
QStringList opaqueNames(const QString &text)
{
    QStringList names;
    static const QRegularExpression token("\"(?:[^\"\\\\]|\\\\.)*\"|//[^\\n]*|/\\*.*?\\*/|[A-Za-z_][A-Za-z0-9_]*",
                                          QRegularExpression::DotMatchesEverythingOption);
    auto it=token.globalMatch(text);
    while(it.hasNext()) {
        const auto m=it.next().captured(0);
        if(m.isEmpty() || m.startsWith('"') || m.startsWith('/')) continue;
        if(!names.contains(m,Qt::CaseInsensitive)) names<<m;
    }
    return names;
}

// Locals and parameters in scope, innermost frame last (V11).  A compound
// block's body, an if's else body and a definition's body each open a frame
// (src/command.yac commandblock begin_local_scope); a definition's parameters
// are one more frame outside its body (init_local_scope, begin_local_scope).
// A local joins its frame after its own block, so a use before the
// declaration still names the global (measured).
struct Frames {
    QVector<QVector<const ProgramVariable *>> stack;
    const ProgramVariable *find(const QString &name) const {
        for(int i=stack.size()-1;i>=0;--i)
            for(int j=stack[i].size()-1;j>=0;--j)
                if(stack[i][j]->name.compare(name,Qt::CaseInsensitive)==0) return stack[i][j];
        return nullptr;
    }
};

// Every expression text of a block with its field role (V11 adds indices).
QVector<QPair<QString,QString>> fieldsOf(const Statement &s)
{
    QVector<QPair<QString,QString>> fields;
    if(!s.expression.isEmpty()) fields.append({"expression",s.expression});
    // 21aa: a graphics menu's answers are prompt lines, not expressions.
    if(s.kind!=Statement::Kind::GraphicsMenu)
        for(int i=0;i<s.values.size();++i) fields.append({"value:"+QString::number(i),s.values[i]});
    for(int i=0;i<s.indices.size();++i) fields.append({"index:"+QString::number(i),s.indices[i]});
    for(int i=0;i<s.attributeIndices.size();++i)
        fields.append({"attribute_index:"+QString::number(i),s.attributeIndices[i]});
    if(!s.condition.isEmpty()) fields.append({"condition",s.condition});
    if(!s.selector.index.isEmpty()) fields.append({"index",s.selector.index});
    for(int i=0;i<s.selector.steps.size();++i)
        if(!s.selector.steps[i].index.isEmpty()) fields.append({"step_index:"+QString::number(i),s.selector.steps[i].index});
    if(!s.selector.where.isEmpty()) fields.append({"where",s.selector.where});
    if(!s.target.isEmpty()) fields.append({"target",s.target});   // 21z
    return fields;
}

// Names an expression reads: symbols, user function calls and array elements.
void collectNames(const Expressions::Expr &expr,QStringList &symbols,QStringList &calls,QStringList &arrays)
{
    // 21g: sizeof(name) takes an array, an array extra attribute or a string
    // variable; the engine's token decides, so the name is not judged here.
    if(expr.kind==Expressions::Kind::Special && expr.text=="sizeof" &&
       expr.children.value(0).kind==Expressions::Kind::ArrayName) return;
    // 21g: a whole array named as a matrix function's operand.
    if(expr.kind==Expressions::Kind::ArrayName) arrays<<expr.text;
    if(expr.kind==Expressions::Kind::Symbol || expr.kind==Expressions::Kind::StringVariable) symbols<<expr.text;
    if(expr.kind==Expressions::Kind::FunctionCall) calls<<expr.text;
    if(expr.kind==Expressions::Kind::ArrayElement) arrays<<expr.text;
    for(const auto &child: expr.children) collectNames(child,symbols,calls,arrays);
}

// True when an expression holds only literals and operators (a constant
// array dimension).
bool constantExpression(const Expressions::Expr &expr)
{
    using K=Expressions::Kind;
    if(expr.kind!=K::Number && expr.kind!=K::Unary && expr.kind!=K::Binary && expr.kind!=K::Constant &&
       !(expr.kind==K::Call)) return false;
    for(const auto &child: expr.children) if(!constantExpression(child)) return false;
    return true;
}

} // namespace

// ---- measured element rules --------------------------------------------------

const QList<ElementVerbInfo> &elementVerbs()
{
    // Measured on fe/cube.fe with `verb type where id == 1` for every type
    // (planning/gui/validation/V10-native/engine-rules.txt; facetedge and
    // histogram in 21v, planning/gui/validation/21v-selectors/engine-rules.txt;
    // the pops, averages, t1_edgeswap and show_expr in 21w,
    // planning/gui/validation/21w-elementops/engine-rules.txt).
    static const QStringList all={"vertex","edge","facet","body","facetedge"};
    static const QList<ElementVerbInfo> list={
        {"list",all,"","print each element"},
        {"refine",{"edge","facet"},"1241","Can refine only edges or facets"},
        {"delete",{"edge","facet"},"1392","Can delete only edges or facets"},
        {"fix",{"vertex","edge","facet","facetedge"},"2230","Cannot FIX bodies; set the body's target instead"},
        {"unfix",{"vertex","edge","facet","facetedge"},"2881","Cannot UNFIX bodies; unset the body's target instead"},
        {"dissolve",all,"","remove elements that bound nothing"},
        {"vertex_average",{"vertex"},"1238","Can vertex_average only vertices"},
        {"raw_vertex_average",{"vertex"},"1238","Can vertex_average only vertices"},
        {"rawest_vertex_average",{"vertex"},"1238","Can vertex_average only vertices"},
        {"equiangulate",{"edge"},"2501","Can edgeswap only edges"},
        {"edgeswap",{"edge"},"1394","Can edgeswap only edges"},
        {"t1_edgeswap",{"edge"},"3657","Can t1_edgeswap only edges","string","3910"},
        {"pop",{"vertex","edge"},"2433","Can pop only edges or vertices"},
        {"pop_edge_to_tri",{"edge"},"2807","Can pop_edge_to_tri only edges"},
        {"pop_tri_to_edge",{"facet"},"2804","Can pop_tri_to_edge only facets"},
        {"pop_quad_to_quad",{"facet"},"2809","Can pop_quad_to_quad only facets"},
        {"reverse_orientation",{"edge","facet"},"4392","Can reverse_orientation only edges or facets"},
        {"show_expr",all,"","show only these elements in the display (the predicate stays until the next "
         "show_expr)"},
        // 21ac3: show sets the same predicate, then opens the graphics
        // command prompt unless autodisplay is on (refusedElementVerb() outside
        // a command definition).
        {"show",all,"","show only these elements and redraw; without autodisplay the engine then waits at its "
         "graphics command prompt"},
        {"histogram",all,"","print a 20-bin histogram of a value"},
        {"loghistogram",all,"","print a histogram of a value in logarithmic bins"}};
    return list;
}

QString refusedElementVerb(const QString &verb)
{
    // Measured: `show edges` sets the display predicate and then enters the
    // graphics command prompt, which reads the program's next line as a
    // graphics command (WARNING 1044) and ends a command file there.
    if(verb.compare("show",Qt::CaseInsensitive)==0)
        return "'show element_gen' enters the graphics command prompt, which reads the next line of the program "
               "as a graphics command (measured: WARNING 1044, and the rest of the program is lost); use show_expr, "
               "which sets the same display predicate";
    return QString();
}

const QList<ElementAttributeInfo> &elementAttributes()
{
    // src/command.yac set_attrib, setattrib and unsetattrib, measured with
    // `set type attribute value where id == 1`, `unset type attribute where
    // id == 1` and `type[1].attribute := 1` for every element type (V10;
    // planning/gui/validation/21w-elementops/engine-rules.txt).
    static const QStringList all={"vertex","edge","facet","body","facetedge"};
    auto a=[](const char *name,QStringList set,bool value,const char *code,const char *summary,QStringList unset,
              const char *unsetCode,QStringList assign,const char *assignCode,int indexes=0,const char *refused="",
              bool unsetValue=false) {
        ElementAttributeInfo info;
        info.name=QLatin1String(name); info.elements=set; info.takesValue=value; info.code=QLatin1String(code);
        info.summary=QLatin1String(summary); info.unsetElements=unset; info.unsetCode=QLatin1String(unsetCode);
        info.assignElements=assign; info.assignCode=QLatin1String(assignCode); info.indexes=indexes;
        info.setRefused=QLatin1String(refused); info.unsetValue=unsetValue;
        return info;
    };
    // unset of a valued attribute is ERROR 3988 (illegal command syntax);
    // name.attr := of a flag or a read-only attribute is ERROR 3574.
    static const char *noUnset="3988";
    static const char *noAssign="3574";
    static const QList<ElementAttributeInfo> list={
        a("x",{"vertex"},true,"1482","Coordinates only for vertices",{},noUnset,{"vertex"},"1482",1),
        a("y",{"vertex"},true,"1482","Coordinates only for vertices",{},noUnset,{"vertex"},"1482"),
        a("z",{"vertex"},true,"1482","Coordinates only for vertices",{},noUnset,{"vertex"},"1482"),
        a("w",{"vertex"},true,"1482","Coordinates only for vertices (w needs space dimension 4: ERROR 2543)",{},
          noUnset,{"vertex"},"1482"),
        a("p1",{"vertex"},true,"1483","Boundary parameters only for vertices",{},noUnset,{"vertex"},"1483"),
        a("p2",{"vertex"},true,"1483","Boundary parameters only for vertices",{},noUnset,{"vertex"},"1483"),
        a("color",{"edge","facet"},true,"1487","Color only for edges or facets",{},noUnset,{"edge","facet"},"1487"),
        a("frontcolor",{"facet"},true,"1304","Front or back color only for facets",{},noUnset,{"facet"},"1304"),
        a("backcolor",{"facet"},true,"1304","Front or back color only for facets",{},noUnset,{"facet"},"1304"),
        a("density",{"edge","facet","body","facetedge"},true,"1493","No density for vertices",all,"",
          {"edge","facet","body","facetedge"},"1493"),
        a("tension",{"edge","facet","body","facetedge"},true,"1493","No density for vertices (tension is density)",
          all,"",{"edge","facet","body","facetedge"},"1493"),
        a("opacity",{"facet"},true,"1485","Opacity only for facets",{},noUnset,{"facet"},"1485"),
        a("tag",{"facet"},true,"1484","Tag only for facets",{},noUnset,{"facet"},"1484"),
        a("target",{"body"},true,"1489","Target volume only for bodies",all,"",{"body"},"1489"),
        a("volume",{"body"},true,"1490","Target volume only for bodies (set volume sets the target)",all,"",
          {"body"},"1490"),
        a("pressure",{"body"},true,"1492","Pressure only for bodies",all,"",{"body"},"1492"),
        a("volconst",{"body"},true,"1488","Volconst only for bodies",{},noUnset,{"body"},"1488"),
        a("frontbody",{"facet"},true,"1308","Frontbody or backbody only for facets",{"facet"},"2056",{"facet"},"1308"),
        a("backbody",{"facet"},true,"1308","Frontbody or backbody only for facets",{"facet"},"2056",{"facet"},"1308"),
        a("original",all,true,"","",{},noUnset,all,""),
        a("phase",all,true,"","",{},noUnset,all,""),
        a("orientation",all,true,"","",{},noUnset,all,""),
        a("wrap",{"edge"},true,"2239","Wrap only for edges",{},noUnset,{"edge"},"2239"),
        a("constraint",all,true,"","",{"vertex","edge","facet"},"1292",all,"",0,"",true),
        a("boundary",{"vertex","edge","facet"},true,"3376","Bad element type for boundary",all,"",{},"2033",0,"",true),
        a("fixed",all,false,"","",all,"",{},noAssign),
        a("no_refine",{"edge","facet"},false,"1395","No_refine only applies to edges or facets",all,"",{},noAssign),
        a("bare",all,false,"","",all,"",{},noAssign),
        a("noncontent",{"edge","facet"},false,"2902","Noncontent only applies to edges or facets (and not in "
          "everything_quantities mode: ERROR 2484)",all,"",{},noAssign),
        a("nodisplay",{"facet"},false,"1265","No_display only applies to facets",all,"",{},noAssign),
        a("hit_partner",{"vertex"},false,"3001","Hit_partner only applies to vertices",all,"",{},noAssign),
        a("no_transform",{"edge","facet"},false,"3033","No_transform only applies to edges or facets",all,"",{},noAssign),
        a("no_hessian_normal",all,false,"","",all,"",{},noAssign),
        a("centerofmass",{"body"},false,"","",{"body"},"5881",{},noAssign),
        a("axial_point",all,false,"","",all,"",{},noAssign),
        a("tetra_point",all,false,"","",all,"",{},noAssign),
        a("triple_point",all,false,"","",all,"",{},noAssign),
        a("bodies",{},false,"","",{"facet"},"1294",{},noAssign,0,
          "only unset takes 'bodies' (it removes a facet from both of its bodies)")};
    return list;
}

bool extraAttributeName(const QString &name)
{
    static const QRegularExpression identifier("^[A-Za-z_][A-Za-z0-9_]*$");
    if(!identifier.match(name).hasMatch() || findElementAttribute(name)) return false;
    if(Expressions::coordinateIndex(name)>0 || Expressions::boundaryParameterIndex(name)>0) return false;
    const auto lower=name.toLower();
    for(const auto &row: keywordRows) if(lower==QLatin1String(row.name)) return false;
    return true;
}

const ElementVerbInfo *findElementVerb(const QString &verb)
{
    for(const auto &v: elementVerbs()) if(v.verb==verb) return &v;
    return nullptr;
}

const ElementAttributeInfo *findElementAttribute(const QString &name)
{
    for(const auto &a: elementAttributes()) if(a.name==name) return &a;
    return nullptr;
}

QString subelementProblem(const QString &parent,const QString &child,bool simplex)
{
    // src/yexparse.c INIT_SUBELEMENT_ and the evaluator's "not yet" errors,
    // measured for every pair on fe/cube.fe and fe/simplex3.fe
    // (planning/gui/validation/21v-selectors/engine-rules.txt).
    struct Refusal { QString parent,child,code,message; bool simplexOnly; };
    static const QList<Refusal> refusals={
        {"vertex","vertex","1403","Cannot do vertices of vertex",false},
        {"vertex","facetedge","1403","Cannot do vertices of vertex",false},
        {"vertex","body","1216","Can't do vertex bodies yet",false},
        {"vertex","edge","1402","Vertex edge iterator not valid in simplex model",true},
        {"edge","edge","1406","Cannot do edges of edge",false},
        {"edge","body","1405","Edge body iterator not valid in simplex model",true},
        {"edge","body","1217","Can't do edge bodies yet",false},
        {"edge","facet","1404","Edge facet iterator not valid in simplex model",true},
        {"facet","facet","1409","Cannot do facets of facet",false},
        {"facet","facetedge","3755","Cannot do facetedges of facet",false},
        {"facet","edge","1407","Facet edge iterator not valid in simplex model",true},
        {"facet","body","1408","Facet body iterator not valid in simplex model",true},
        {"body","vertex","1214","Can't do body vertices yet",false},
        {"body","edge","1215","Can't do body edges yet",false},
        {"body","body","1410","Internal error: Bad INIT_ELEMENT_ type",false},
        {"body","facetedge","1410","Internal error: Bad INIT_ELEMENT_ type",false},
        {"facetedge","vertex","3914","Facetedge can only have edge or facet subelement",false},
        {"facetedge","body","3914","Facetedge can only have edge or facet subelement",false},
        {"facetedge","facetedge","3914","Facetedge can only have edge or facet subelement",false}};
    static const QStringList types={"vertex","edge","facet","body","facetedge"};
    if(!types.contains(parent)) return "'"+parent+"' is not an element type";
    if(!types.contains(child)) return "'"+child+"' is not an element type";
    for(const auto &r: refusals)
        if(r.parent==parent && r.child==child && (!r.simplexOnly || simplex)) {
            QStringList allowed;
            for(const auto &c: types) {
                bool refused=false;
                for(const auto &o: refusals)
                    refused|=o.parent==parent && o.child==c && (!o.simplexOnly || simplex);
                if(!refused) allowed<<c;
            }
            return "a "+parent+" generates only its "+(allowed.isEmpty()?QString("nothing"):allowed.join(", "))+
                   (simplex && r.simplexOnly?" in the simplex model":QString())+" (engine error "+r.code+": "+
                   r.message+")";
        }
    return QString();
}

// ---- 21v selectors ------------------------------------------------------------

ElementSelector ElementSelector::normalized() const
{
    ElementSelector out=*this;
    if(source!=Source::Path) { out.steps.clear(); return out; }
    if(steps.isEmpty()) return out;
    out.element=steps.last().element;
    out.index.clear();
    if(parent.isEmpty() && steps.size()==1) {
        out.source=Source::Index;
        out.index=steps.first().index;
        out.steps.clear();
    } else if(!parent.isEmpty() && steps.size()==1 && steps.first().index.trimmed().isEmpty()) {
        out.source=Source::Relative;
        out.steps.clear();
    }
    return out;
}

bool ElementSelector::single() const
{
    switch(source) {
    case Source::Index: case Source::Bound: return true;
    case Source::Path: return !steps.isEmpty() && !steps.last().index.trimmed().isEmpty();
    default: return false;
    }
}

// ---- document ----------------------------------------------------------------

ProgramDocument ProgramDocument::empty()
{
    ProgramDocument program;
    program.authorId=newAuthorId();
    return program;
}

const ProgramVariable *ProgramDocument::variable(const AuthorId &id) const
{
    for(const auto &v: variables) if(v.authorId==id) return &v;
    return nullptr;
}

const ProgramVariable *ProgramDocument::variableNamed(const QString &name) const
{
    for(const auto &v: variables)
        if(v.role!="local" && v.role!="parameter" && v.name.compare(name,Qt::CaseInsensitive)==0) return &v;
    return nullptr;
}

namespace {

// Walk `list` (the parent's slot) in parse order with the scopes, stopping
// at position `index` of the target container.  Returns true when found.
bool frameAt(const ProgramDocument &doc,const QVector<Statement> &list,const AuthorId &parent,const QString &slot,
             const AuthorId &targetParent,const QString &targetSlot,int targetIndex,Frames &frames)
{
    for(int i=0;i<=list.size();++i) {
        if(parent==targetParent && slot==targetSlot && i==targetIndex) return true;
        if(i==list.size()) break;
        const auto &s=list[i];
        if(s.kind==Statement::Kind::For) {
            if(frameAt(doc,s.init,s.authorId,"init",targetParent,targetSlot,targetIndex,frames)) return true;
            if(frameAt(doc,s.step,s.authorId,"step",targetParent,targetSlot,targetIndex,frames)) return true;
        }
        // 21aa: backquoted commands run in a local scope of their own
        // (src/command.yac backquote: begin_local_scope).
        if(s.backquoted()) {
            frames.stack.append(QVector<const ProgramVariable *>());
            if(frameAt(doc,s.init,s.authorId,"init",targetParent,targetSlot,targetIndex,frames)) return true;
            frames.stack.removeLast();
        }
        if(s.isCompound()) {
            if(s.isDefinition()) {
                QVector<const ProgramVariable *> parameters;
                for(const auto &id: s.parameters) if(const auto *p=doc.variable(id)) parameters.append(p);
                frames.stack.append(parameters);
            }
            frames.stack.append(QVector<const ProgramVariable *>());
            if(frameAt(doc,s.body,s.authorId,"body",targetParent,targetSlot,targetIndex,frames)) return true;
            frames.stack.removeLast();
            if(s.kind==Statement::Kind::If) {
                frames.stack.append(QVector<const ProgramVariable *>());
                if(frameAt(doc,s.elseBody,s.authorId,"else",targetParent,targetSlot,targetIndex,frames)) return true;
                frames.stack.removeLast();
            }
            if(s.isDefinition()) frames.stack.removeLast();
        }
        if(s.kind==Statement::Kind::Local && !frames.stack.isEmpty()) {
            if(const auto *v=doc.variable(s.variable)) frames.stack.last().append(v);
            for(const auto &id: s.parameters)
                if(const auto *v=doc.variable(id)) frames.stack.last().append(v);
        }
    }
    return false;
}

}

const ProgramVariable *ProgramDocument::resolve(const QString &name,const AuthorId &parent,const QString &slot,
                                                int index) const
{
    Frames frames;
    if(frameAt(*this,statements,{},"body",parent,slot,index,frames))
        if(const auto *local=frames.find(name)) return local;
    return variableNamed(name);
}

const ProgramVariable *ProgramDocument::resolveAt(const QString &name,const AuthorId &block) const
{
    const auto path=pathOf(block);
    if(!path) return variableNamed(name);
    return resolve(name,path->parent,path->slot,path->index);
}

const Statement *ProgramDocument::definitionOf(const AuthorId &callable) const
{
    const Statement *found=nullptr;
    walk(statements,[&](const Statement &s) {
        if(definesCallable(s) && s.variable==callable && (!found || (found->prototype && !s.prototype))) found=&s;
    });
    return found;
}

QVector<const Statement *> ProgramDocument::definitionsOf(const AuthorId &callable) const
{
    QVector<const Statement *> found;
    walk(statements,[&](const Statement &s) { if(definesCallable(s) && s.variable==callable) found.append(&s); });
    return found;
}

int ProgramDocument::arrayDimensions(const AuthorId &id) const
{
    int dimensions=0;
    walk(statements,[&](const Statement &s) {
        if(!dimensions && s.kind==Statement::Kind::DefineArray && s.variable==id) dimensions=int(s.values.size());
    });
    return dimensions;
}

QStringList ProgramDocument::stringVariables() const
{
    QStringList names;
    walk(statements,[&](const Statement &s) {
        if(s.kind!=Statement::Kind::Assignment || !s.internal.isEmpty() || !s.indices.isEmpty() ||
           s.assignOperator!=":=") return;
        const auto *v=variable(s.variable);
        if(!v || v->role!="global" || arrayDimensions(v->authorId)>0) return;
        Expressions::Context context;
        context.allowUnknownSymbols=true;
        context.strings=names;
        const auto parsed=Expressions::parse(s.expression,context);
        const bool text=parsed.expr && Expressions::typeOf(*parsed.expr)==Expressions::ValueType::String;
        // ERROR 6002 leaves an existing string unchanged.
        if(text && !names.contains(v->name,Qt::CaseInsensitive)) names<<v->name;
    });
    return names;
}

QVector<ProgramDocument::ExpressionField> ProgramDocument::expressionFields() const
{
    QVector<ExpressionField> fields;
    using Elements=QVector<QPair<QString,QString>>;
    auto add=[&](const Statement &s,const QString &field,const QString &text,const Elements &elements) {
        if(!text.trimmed().isEmpty()) fields.append({&s,field,text,elements});
    };
    std::function<void(const QVector<Statement> &,const Elements &)> visit=
        [&](const QVector<Statement> &list,const Elements &elements) {
        for(const auto &s: list) {
            auto inner=elements;
            const bool opens=s.kind==Statement::Kind::Foreach || s.kind==Statement::Kind::SetAttribute ||
                             s.kind==Statement::Kind::ElementVerb;
            if(opens) inner.append({s.selector.binding,s.selector.element});
            add(s,"expression",s.expression,
                s.kind==Statement::Kind::SetAttribute || s.kind==Statement::Kind::ElementVerb?inner:elements);
            if(s.kind!=Statement::Kind::GraphicsMenu)   // 21aa: prompt answers, not expressions
                for(const auto &value: s.values) add(s,"value",value,elements);
            for(const auto &index: s.indices) add(s,"index",index,elements);
            for(const auto &index: s.attributeIndices) add(s,"attribute index",index,elements);   // 21w
            add(s,"selector index",s.selector.index,elements);
            for(const auto &step: s.selector.steps) add(s,"selector index",step.index,elements);
            add(s,"where",s.selector.where,opens?inner:elements);
            add(s,"condition",s.condition,elements);
            add(s,"target",s.target,elements);   // 21z
            visit(s.init,elements); visit(s.step,elements);
            visit(s.body,s.kind==Statement::Kind::Foreach?inner:elements);
            visit(s.elseBody,elements);
        }
    };
    visit(statements,{});
    return fields;
}

QString ProgramDocument::signature(const AuthorId &callable) const
{
    const auto *v=variable(callable);
    const auto *def=definitionOf(callable);
    if(!v) return QString();
    if(v->role=="command") return (v->name.size()==1?"letter ":"command ")+v->name;
    QStringList parameters;
    if(def) for(const auto &id: def->parameters)
        if(const auto *p=variable(id)) parameters<<p->type+" "+p->name;
    const QString head=v->role=="function"?"function "+(def?def->dataType:v->type)+" "+v->name:"procedure "+v->name;
    return head+" ( "+(parameters.isEmpty()?QString():parameters.join(", ")+" ")+")";
}

QString ProgramDocument::scopeDescription(const ProgramVariable &v) const
{
    if(v.role=="local") return find(v.owner)?"local of block "+label(v.owner)+" to the end of its enclosing block":
                                 QString("local whose declaration was deleted");
    if(v.role=="parameter") {
        const auto *def=find(v.owner);
        const auto *callable=def?variable(def->variable):nullptr;
        return v.type+" parameter of "+(callable?callable->name:QString("?"))+" (block "+label(v.owner)+")";
    }
    if(callableRole(v.role)) {
        const auto defs=definitionsOf(v.authorId);
        QString text=(v.role=="command" && v.name.size()==1?QString("single letter redefined"):v.role)+
                     " defined by block "+label(v.owner);
        for(int i=1;i<defs.size();++i) text+=(i==1?", redefined by block ":", ")+label(defs[i]->authorId);
        return text;
    }
    const int dims=arrayDimensions(v.authorId);
    return dims>0?QString("global array, %1 dimension%2").arg(dims).arg(dims==1?"":"s"):QString("global");
}

int ProgramDocument::statementIndex(const AuthorId &id) const
{
    if(id.isEmpty()) return -1;
    for(int i=0;i<statements.size();++i) {
        if(statements[i].authorId==id) return i;
        QVector<Statement> one{statements[i]};
        if(containsId(one,id)) return i;
    }
    return -1;
}

namespace {

const Statement *findIn(const QVector<Statement> &list,const AuthorId &id)
{
    for(const auto &s: list) {
        if(s.authorId==id) return &s;
        for(const auto *slot: {&s.init,&s.step,&s.body,&s.elseBody})
            if(const auto *found=findIn(*slot,id)) return found;
    }
    return nullptr;
}

bool pathIn(const QVector<Statement> &list,const AuthorId &parent,const QString &slot,const AuthorId &id,
            StatementPath &path)
{
    for(int i=0;i<list.size();++i) {
        const auto &s=list[i];
        if(s.authorId==id) { path.parent=parent; path.slot=slot; path.index=i; return true; }
        if(pathIn(s.init,s.authorId,"init",id,path) || pathIn(s.step,s.authorId,"step",id,path) ||
           pathIn(s.body,s.authorId,"body",id,path) || pathIn(s.elseBody,s.authorId,"else",id,path))
            return true;
    }
    return false;
}

}

namespace {

// Mutable lookup.  Iterating the vectors non-const detaches each level of
// implicitly shared storage on the way down, so a write through the result
// changes this document only, never an Undo state that shares its data.
Statement *findInMutable(QVector<Statement> &list,const AuthorId &id)
{
    for(auto &s: list) {
        if(s.authorId==id) return &s;
        for(auto *slot: {&s.init,&s.step,&s.body,&s.elseBody})
            if(auto *found=findInMutable(*slot,id)) return found;
    }
    return nullptr;
}

}

const Statement *ProgramDocument::find(const AuthorId &id) const { return findIn(statements,id); }
Statement *ProgramDocument::find(const AuthorId &id) { return findInMutable(statements,id); }

std::optional<StatementPath> ProgramDocument::pathOf(const AuthorId &id) const
{
    StatementPath path;
    if(pathIn(statements,{},"body",id,path)) return path;
    return std::nullopt;
}

const QVector<Statement> *ProgramDocument::container(const AuthorId &parent,const QString &slot) const
{
    if(parent.isEmpty()) return slot=="body"?&statements:nullptr;
    const auto *s=find(parent);
    if(!s) return nullptr;
    if(slot=="body" && s->isCompound()) return &s->body;
    if(slot=="else" && s->kind==Statement::Kind::If) return &s->elseBody;
    if((slot=="init" || slot=="step") && s->kind==Statement::Kind::For) return slot=="init"?&s->init:&s->step;
    if(slot=="init" && s->kind==Statement::Kind::Assignment) return &s->init;   // 21aa: backquoted commands
    return nullptr;
}

QVector<Statement> *ProgramDocument::container(const AuthorId &parent,const QString &slot)
{
    if(parent.isEmpty()) return slot=="body"?&statements:nullptr;
    auto *s=find(parent);    // detaches the path to the parent
    if(!s) return nullptr;
    if(slot=="body" && s->isCompound()) return &s->body;
    if(slot=="else" && s->kind==Statement::Kind::If) return &s->elseBody;
    if((slot=="init" || slot=="step") && s->kind==Statement::Kind::For) return slot=="init"?&s->init:&s->step;
    if(slot=="init" && s->kind==Statement::Kind::Assignment) return &s->init;   // 21aa: backquoted commands
    return nullptr;
}

QVector<const Statement *> ProgramDocument::ancestors(const AuthorId &id) const
{
    QVector<const Statement *> chain;
    auto path=pathOf(id);
    while(path && !path->parent.isEmpty()) {
        const auto *parent=find(path->parent);
        if(!parent) break;
        chain.prepend(parent);
        path=pathOf(path->parent);
    }
    return chain;
}

QVector<ProgramDocument::Row> ProgramDocument::rows() const
{
    QVector<Row> result;
    std::function<void(const QVector<Statement> &,int,const QString &,const AuthorId &)> add=
        [&](const QVector<Statement> &list,int depth,const QString &slot,const AuthorId &parent) {
        for(const auto &s: list) {
            result.append({&s,depth,slot,parent});
            add(s.init,depth+1,"init",s.authorId);
            add(s.step,depth+1,"step",s.authorId);
            add(s.body,depth+1,"body",s.authorId);
            add(s.elseBody,depth+1,"else",s.authorId);
        }
    };
    add(statements,0,"body",{});
    return result;
}

QString ProgramDocument::label(const AuthorId &id) const
{
    const auto path=pathOf(id);
    if(!path) return QString();
    if(path->parent.isEmpty()) return QString::number(path->index+1);
    const auto parent=label(path->parent);
    if(path->slot=="body") return parent+"."+QString::number(path->index+1);
    if(path->slot=="else") return parent+".else."+QString::number(path->index+1);
    // 21aa: an assignment's backquoted commands, "3.init.1".
    if(path->slot=="init") if(const auto *owner=find(path->parent); owner && owner->kind==Statement::Kind::Assignment)
        return parent+".init."+QString::number(path->index+1);
    return parent+"."+path->slot;
}

QVector<QPair<QString,QString>> ProgramDocument::expressionFields(const Statement &s)
{
    return fieldsOf(s);
}

bool ProgramDocument::hasErrors(const QList<Diagnostic> &diagnostics)
{
    for(const auto &d: diagnostics) if(d.severity==Diagnostic::Error) return true;
    return false;
}

QString ProgramDocument::variableNameProblem(const QString &name)
{
    static const QRegularExpression identifier("^[A-Za-z_][A-Za-z0-9_]*$");
    if(name.isEmpty()) return "Enter a variable name";
    if(!identifier.match(name).hasMatch())
        return "'"+name+"' is not an Evolver identifier (a letter or underscore, then letters, digits or "
               "underscores)";
    if(name.size()==1)
        return "'"+name+"' is a single letter, which Evolver reads as a single-letter command, not a variable "
               "(engine error 3672)";
    static const QRegularExpression goCount("^g[0-9]+$");
    if(goCount.match(name).hasMatch())
        return "'"+name+"' is read as the g command with a count, not a variable (engine error 2333)";
    if(Expressions::coordinateIndex(name)>0 || Expressions::boundaryParameterIndex(name)>0)
        return "'"+name+"' is a coordinate or parameter name";
    const auto lower=name.toLower();
    for(const auto &row: keywordRows)
        if(lower==QLatin1String(row.name)) {
            const QString table=QLatin1String(row.table);
            const QString what=table=="command_keywords"?"a command keyword":
                               table=="togglenames"?"a toggle":
                               table=="colornames"?"a color name":
                               table=="internal_variables"?"an internal variable":
                               table=="const_expr_keywords"?"a constant":"a math function";
            return "'"+name+"' is "+what+" in src/datafile.lex "+table+"; the lexer reads it as that, "
                   "never as a program variable";
        }
    return QString();
}

QString ProgramDocument::bindingNameProblem(const QString &name)
{
    // An element name must lex as a new identifier (NEWIDENT_ in
    // element_gen); a keyword, attribute or internal variable is engine
    // error 3988 there (measured: `foreach vertex total_area do`).
    auto problem=variableNameProblem(name);
    if(problem.isEmpty() && Expressions::findAttribute(name))
        problem="'"+name+"' is an element attribute keyword";
    if(problem.isEmpty()) return QString();
    return problem.replace("never as a program variable","never as an element name")+
           " (as an element name: engine error 3988)";
}

QStringList ProgramDocument::attributeTargets(const QString &ownerKind)
{
    if(ownerKind=="quantity") return {"target","modulus","tolerance","volconst"};
    if(ownerKind=="method_instance") return {"modulus"};
    if(ownerKind=="variable") return {"pdelta","pscale"};
    return {};
}

QString ProgramDocument::attributeTargetProblem(const QString &owner,const QString &ownerKind,
                                                const QString &attribute,const QString &op)
{
    // Measured on the Windows CLI (21x-targets): a wrong attribute or ::= is
    // the grammar's error rule for the owner.
    const auto a=attribute.toLower();
    const bool ordinary=QStringList{":=","+=","-=","*=","/="}.contains(op);
    if(ownerKind=="quantity") {
        if(!attributeTargets(ownerKind).contains(a))
            return "'"+owner+"' is a quantity; an assignment sets its target, modulus, tolerance or volconst, not "+
                   attribute+" (engine error 3372)";
        if(!ordinary) return "'"+op+"' cannot assign a quantity attribute; use := += -= *= /= (engine error 3372)";
    } else if(ownerKind=="method_instance") {
        if(a!="modulus")
            return "'"+owner+"' is a method instance; an assignment sets only its modulus, not "+attribute+
                   " (engine error 3379)";
        if(!ordinary) return "'"+op+"' cannot assign a method instance modulus; use := += -= *= /= (engine error 3379)";
    } else if(ownerKind=="variable") {
        if(a!="pdelta" && a!="pscale")
            return "'"+owner+"' is a variable; an assignment sets only its pdelta or pscale, not "+attribute+
                   " (engine error 3384)";
        if(!ordinary) return "'"+op+"' cannot assign a variable's "+a+"; use := += -= *= /= (engine error 3988)";
    } else {
        return "'"+owner+"' is not a quantity, method instance or variable (engine error 2380)";
    }
    return QString();
}

QString ProgramDocument::attributeTargetManual(const QString &ownerKind,const QString &attribute)
{
    const auto a=attribute.toLower();
    if(ownerKind=="method_instance") return "quants.htm#instance modulus";
    if(ownerKind=="variable") return a=="pdelta"?"datafile.htm#pdelta":"datafile.htm#pscale";
    if(QStringList{"target","modulus","tolerance","volconst"}.contains(a)) return "quants.htm#quantity "+a;
    return "commands.htm#assignment";
}

QString ProgramDocument::outputManual(const Statement &s)
{
    // 21z: doc/commands.htm and doc/misc.htm anchors.
    if(s.kind==Statement::Kind::Abort) return "commands.htm#abort";
    if(s.kind==Statement::Kind::Quit) return "commands.htm#quit";
    if(!s.redirect.isEmpty()) return "commands.htm#redirection";
    if(s.kind==Statement::Kind::Printf)
        return s.verb=="errprintf"?"commands.htm#errprintf":
               s.verb=="binary_printf"?"commands.htm#binary_printf":"commands.htm#printf";
    if(s.kind==Statement::Kind::Print && s.expression.contains("eprint",Qt::CaseInsensitive)) return "misc.htm#eprint";
    return "commands.htm#print";
}

QString ProgramDocument::flowEffect(const Statement &s)
{
    // 21z: measured on the CLI (planning/gui/validation/21z-output/engine-rules.txt)
    // and in the real engine (--verify-output).
    if(s.kind==Statement::Kind::Abort)
        return "abort ends the whole program run at once: the rest of the program, the procedure, loop or "
               "command it is in and any file that read this one are not run, and the engine reports ERROR 3234 "
               "(command aborted) naming this line. Output already written stays; definitions after it are not "
               "read. The model is kept and the engine is ready for the next command.";
    if(s.kind==Statement::Kind::Quit)
        return "'"+s.verb+"' ends the model: the engine drops the surface, stops reading the program and waits "
               "for a new datafile, so no later block runs. The command-line Evolver exits at this point. Use "
               "abort to stop only the program.";
    return QString();
}

QString ProgramDocument::declarationNameProblem(const QString &name,const QString &role)
{
    // A parameter or local is read by the argident/localid rules, a callable
    // by procedurename/functionname: each needs a new identifier, and a
    // keyword there is a syntax error (measured: `real length` 3605, a math
    // function name 3704).
    // V12: a command is a new identifier (`name := {`), or a single letter
    // redefined with `x :::= {` (measured: `:::=` after a longer name is
    // error 2380, `:=` after a single letter 3660).
    if(role=="command" && name.size()==1 && name.at(0).isLetter() && name.at(0).unicode()<128) return QString();
    auto problem=variableNameProblem(name);
    if(problem.isEmpty() && (role=="parameter" || role=="local") && Expressions::findAttribute(name))
        problem="'"+name+"' is an element attribute keyword (engine error 3605 as a parameter)";
    if(problem.isEmpty()) return QString();
    const QString code=role=="function"?"3704":role=="procedure"?"3706":role=="parameter"?"3605":role=="command"?"2380":"2614";
    return problem.replace("never as a program variable","never as a "+role+" name")+
           " (as a "+role+" name: engine error "+code+")";
}

QString ProgramDocument::selectorSource(const ElementSelector &sel,bool withWhere) const
{
    QString text;
    switch(sel.source) {
    case ElementSelector::Source::All: text=sel.element; break;
    case ElementSelector::Source::Index: text=sel.element+"["+sel.index.trimmed()+"]"; break;
    case ElementSelector::Source::Relative:
    case ElementSelector::Source::Bound: {
        const auto *parent=find(sel.parent);
        const auto name=parent?parent->selector.binding:QString();
        text=sel.source==ElementSelector::Source::Bound?name:name+"."+sel.element;
        break;
    }
    case ElementSelector::Source::Path: {
        QStringList parts;
        if(!sel.parent.isEmpty()) {
            const auto *parent=find(sel.parent);
            parts<<(parent?parent->selector.binding:QString());
        }
        for(const auto &step: sel.steps)
            parts<<(step.index.trimmed().isEmpty()?step.element:step.element+"["+step.index.trimmed()+"]");
        text=parts.join('.');
        break;
    }
    }
    if(!sel.binding.isEmpty() && sel.source!=ElementSelector::Source::Bound) text+=" "+sel.binding;
    if(withWhere && !sel.where.trimmed().isEmpty()) text+=" where "+sel.where.trimmed();
    return text;
}

QString ProgramDocument::statementSource(const Statement &s,QString *error) const
{
    auto fail=[&](const QString &why) { if(error) *error=why; return QString(); };
    auto selectorProblem=[&](const ElementSelector &sel)->QString {
        if(sel.source==ElementSelector::Source::Index && sel.index.trimmed().isEmpty())
            return "The element index is empty";
        if(sel.source==ElementSelector::Source::Relative || sel.source==ElementSelector::Source::Bound ||
           (sel.source==ElementSelector::Source::Path && !sel.parent.isEmpty())) {
            const auto *parent=find(sel.parent);
            if(!parent || parent->kind!=Statement::Kind::Foreach || parent->selector.binding.isEmpty())
                return "The selector names no enclosing named element";
        }
        if(sel.source==ElementSelector::Source::Path) {
            if(sel.steps.isEmpty()) return "The subelement path has no steps";
            for(int i=0;i<sel.steps.size();++i) {
                if(sel.steps[i].element.isEmpty()) return "A step of the subelement path has no element type";
                if(i+1<sel.steps.size() && sel.steps[i].index.trimmed().isEmpty())
                    return "Every step of a subelement path but the last needs an index";
            }
            if(sel.parent.isEmpty() && sel.steps.first().index.trimmed().isEmpty())
                return "A subelement path starts at an enclosing element or at one element by number";
        }
        return QString();
    };
    // 21aa: a redirection after any simple command (src/command.yac `command
    // REDIRECT_ stringexpr`); print and printf add their own below, and a
    // braced block's goes on its closing line.
    if(!s.redirect.isEmpty() && s.kind!=Statement::Kind::Print && s.kind!=Statement::Kind::Printf &&
       s.kind!=Statement::Kind::Block) {
        Statement plain=s;
        plain.redirect.clear(); plain.target.clear();
        const auto text=statementSource(plain,error);
        if(text.isEmpty()) return text;
        if(!Statement::redirectable(s.kind)) return fail("This block cannot be redirected");
        if(s.redirect!=">>" && s.redirect!=">>>" && s.redirect!="|")
            return fail("Choose append (>>), overwrite (>>>) or pipe (|)");
        if(s.target.trimmed().isEmpty())
            return fail(s.redirect=="|"?"The pipe names no command":"The redirection names no file");
        return text+" "+s.redirect+" "+s.target.trimmed();
    }
    switch(s.kind) {
    case Statement::Kind::File: {
        // 21aa: read, load, permload, addload, dump, logfile, keylogfile,
        // system, chdir, postscript, ooglfile, binary_off_file, shell.
        if(!fileVerbs().contains(s.verb)) return fail("Choose the file command");
        if((s.verb=="logfile" || s.verb=="keylogfile") && (s.spelling=="off" || s.spelling=="on"))
            return s.verb+" "+s.spelling;
        if(s.expression.trimmed().isEmpty()) {
            if(s.verb=="dump" || s.verb=="read" || s.verb=="shell") return s.verb;
            return fail(s.verb=="system"?"The system block names no command":
                        s.verb=="chdir"?"The chdir block names no directory":"The "+s.verb+" block names no file");
        }
        if(s.verb=="shell") return fail("shell takes no argument");
        return s.verb+" "+s.expression.trimmed();
    }
    case Statement::Kind::Exec:
        if(s.expression.trimmed().isEmpty()) return fail("The exec block has no command text");
        if(s.verb=="task_exec") {
            if(s.condition.trimmed().isEmpty()) return fail("The task_exec block has no task number");
            return "task_exec "+s.condition.trimmed()+", "+s.expression.trimmed();
        }
        if(s.verb!="exec" && s.verb!="parallel_exec" && !s.verb.isEmpty())
            return fail("Choose exec, parallel_exec or task_exec");
        return (s.verb.isEmpty()?QString("exec"):s.verb)+" "+s.expression.trimmed();
    case Statement::Kind::Report: {
        if(!reportVerbs().contains(s.verb)) return fail("Choose the report");
        if(s.verb=="constraint" || s.verb=="boundary") {
            if(s.expression.trimmed().isEmpty()) return fail("Name the "+s.verb+" by number or name");
            return "list "+s.verb+" "+s.expression.trimmed();
        }
        if(s.verb=="quantity" || s.verb=="method_instance") {
            if(s.callee.trimmed().isEmpty()) return fail("Name the "+QString(s.verb=="quantity"?"quantity":
                                                                        "method instance"));
            return "list "+s.verb+" "+s.callee.trimmed();
        }
        return "list "+(s.spelling=="attribute"?QString("attribute"):s.verb);
    }
    case Statement::Kind::GraphicsMenu:
        // The menu choice and answers are the lines after this one.
        if(menuPrompts(s.verb).isEmpty() && s.verb!="0") return fail("Choose a graphics format");
        if(s.spelling=="numbered") return "P "+s.verb;
        return s.spelling=="quoted"?QString("'P'"):QString("P");
    case Statement::Kind::Subcommand: return "subcommand";
    case Statement::Kind::Runtime: {
        // 21ac1: the form exactly as the engine spells it.
        const auto *command=runtimeCommand(s.verb);
        if(!command) return fail("Choose the runtime command");
        const auto count=s.condition.trimmed();
        if(command->argument=="count" && count.isEmpty()) return fail(s.verb+" needs a repeat count here");
        if((command->argument=="count" || command->argument=="repeat") && !count.isEmpty()) return s.verb+" "+count;
        if(command->argument=="state" && (s.spelling=="on" || s.spelling=="off")) return s.verb+" "+s.spelling;
        if(command->argument=="state" && !s.spelling.isEmpty()) return fail("Choose on, off or the bare form");
        return s.verb;
    }
    case Statement::Kind::Action: {
        const auto spec=effectiveSpec(s);
        if(!spec) return fail("'"+s.actionId+"' is not an action in the registry");
        QString problem;
        const auto text=Actions::preview(*spec,s.arguments,&problem);
        if(text.isEmpty()) return fail(problem.isEmpty()?"The action's parameters are not complete":problem);
        return text;
    }
    case Statement::Kind::Assignment: {
        if(s.attributeTarget()) {
            if(s.callee.trimmed().isEmpty()) return fail("The assignment names no quantity, method instance or variable");
            if(s.expression.trimmed().isEmpty()) return fail("The assignment has no value");
            return s.callee+"."+s.attribute+" "+s.assignOperator+" "+s.expression.trimmed();
        }
        if(!s.internal.isEmpty()) {
            if(s.expression.trimmed().isEmpty()) return fail("The assignment has no value");
            return s.internal+" "+s.assignOperator+" "+s.expression.trimmed();
        }
        const auto *v=variable(s.variable);
        if(!v) return fail("The assignment names no variable");
        if(s.expression.trimmed().isEmpty()) return fail("The assignment has no value");
        QString target=v->name;
        for(const auto &index: s.indices) {
            if(index.trimmed().isEmpty()) return fail("An array index is empty");
            target+="["+index.trimmed()+"]";
        }
        // 21aa: backquoted commands before the value, on the same line
        // (measured: a newline inside the backquotes is engine error 3805).
        QString commands;
        if(!s.init.isEmpty()) {
            QStringList parts;
            for(const auto &part: s.init) {
                if(part.isCompound()) return fail("Backquoted commands are simple commands, one line each");
                QString problem;
                const auto text=statementSource(part,&problem);
                if(text.isEmpty()) return fail(problem);
                if(text.contains('\n')) return fail("Backquoted commands must fit on one line (engine error 3805)");
                parts<<text;
            }
            commands="`"+parts.join("; ")+"`, ";
        }
        return target+" "+s.assignOperator+" "+commands+s.expression.trimmed();
    }
    case Statement::Kind::Procedure:
    case Statement::Kind::Function: {
        const auto *v=variable(s.variable);
        if(!v) return fail("The definition names no callable");
        QStringList parameters;
        for(const auto &id: s.parameters) {
            const auto *p=variable(id);
            if(!p) return fail("A parameter no longer exists");
            parameters<<p->type+" "+p->name;
        }
        const QString list="( "+(parameters.isEmpty()?QString():parameters.join(", ")+" ")+")";
        if(s.kind==Statement::Kind::Procedure) return "procedure "+v->name+" "+list+(s.prototype?";":" {");
        if(s.dataType.isEmpty()) return fail("Choose the function's return type");
        return "function "+s.dataType+" "+v->name+" "+list+(s.prototype?";":" {");
    }
    case Statement::Kind::Local: {
        const auto *v=variable(s.variable);
        if(!v) return fail("The local block names no variable");
        QStringList names{v->name};
        for(const auto &id: s.parameters) {
            const auto *next=variable(id);
            if(!next) return fail("A local name no longer exists");
            names<<next->name;
        }
        return "local "+names.join(", ");
    }
    case Statement::Kind::DefineArray: {
        const auto *v=variable(s.variable);
        if(!v) return fail("The define block names no array");
        if(s.dataType.isEmpty()) return fail("Choose the element type");
        QString text="define "+v->name+" "+s.dataType;
        for(const auto &size: s.values) {
            if(size.trimmed().isEmpty()) return fail("A dimension is empty");
            text+="["+size.trimmed()+"]";
        }
        return text;
    }
    case Statement::Kind::DefineAttribute: {
        if(!elementTypes.contains(s.verb) || s.attribute.trimmed().isEmpty() || s.dataType.isEmpty())
            return fail("Choose an element, attribute name and datatype");
        QString text="define "+s.verb+" attribute "+s.attribute+" "+s.dataType;
        for(const auto &size: s.values) {
            if(size.trimmed().isEmpty()) return fail("An attribute dimension is empty");
            text+="["+size.trimmed()+"]";
        }
        return text;
    }
    case Statement::Kind::DefineConstraint:
        if(s.attribute.trimmed().isEmpty() || s.expression.trimmed().isEmpty())
            return fail("Enter a constraint name and formula");
        return "define constraint "+s.attribute+" formula: "+s.expression.trimmed();
    case Statement::Kind::Return:
        return s.expression.trimmed().isEmpty()?QString("return"):"return "+s.expression.trimmed();
    case Statement::Kind::Call: {
        QString name=s.callee;
        bool command=s.verb=="command";
        if(name.isEmpty()) {
            const auto *v=variable(s.variable);
            if(!v) return fail("The call names no procedure");
            name=v->name;
            command=v->role=="command";
        }
        if(command) {
            // A command runs without an argument list; `name N` repeats it.
            if(!s.values.isEmpty()) return fail("A command takes no arguments; give a repeat count instead");
            return s.condition.trimmed().isEmpty()?name:name+" "+s.condition.trimmed();
        }
        QStringList arguments;
        for(const auto &value: s.values) {
            if(value.trimmed().isEmpty()) return fail("An argument is empty");
            arguments<<value.trimmed();
        }
        return name+"("+arguments.join(", ")+")";
    }
    case Statement::Kind::Print:
    case Statement::Kind::Printf: {
        QString text;
        if(s.kind==Statement::Kind::Print) {
            if(s.expression.trimmed().isEmpty()) return fail("The print block has no value");
            text="print "+s.expression.trimmed();
        } else {
            if(!s.verb.isEmpty() && s.verb!="errprintf" && s.verb!="binary_printf")
                return fail("Choose printf, errprintf or binary_printf");
            text=(s.verb.isEmpty()?QString("printf"):s.verb)+" \""+s.format+"\"";
            for(const auto &value: s.values) text+=", "+value.trimmed();
        }
        // 21z: output redirection (src/command.yac command REDIRECT_ ...).
        if(!s.redirect.isEmpty()) {
            if(s.redirect!=">>" && s.redirect!=">>>" && s.redirect!="|")
                return fail("Choose append (>>), overwrite (>>>) or pipe (|)");
            if(s.target.trimmed().isEmpty())
                return fail(s.redirect=="|"?"The pipe names no command":"The redirection names no file");
            text+=" "+s.redirect+" "+s.target.trimmed();
        }
        return text;
    }
    case Statement::Kind::Abort: return "abort";
    case Statement::Kind::Quit:
        if(s.verb!="quit" && s.verb!="exit" && s.verb!="bye") return fail("Choose quit, exit or bye");
        return s.verb;
    case Statement::Kind::Block: return "{";
    case Statement::Kind::If:
        if(s.condition.trimmed().isEmpty()) return fail("The if block has no test");
        return "if "+s.condition.trimmed()+" then {";
    case Statement::Kind::While:
        if(s.condition.trimmed().isEmpty()) return fail("The while loop has no test");
        return "while "+s.condition.trimmed()+" do {";
    case Statement::Kind::DoWhile: return "do {";
    case Statement::Kind::For: {
        QString init,step,problem;
        if(!s.init.isEmpty()) { init=statementSource(s.init.first(),&problem); if(init.isEmpty()) return fail(problem); }
        if(!s.step.isEmpty()) { step=statementSource(s.step.first(),&problem); if(step.isEmpty()) return fail(problem); }
        return "for ( "+(init.isEmpty()?QString():init+" ")+"; "+
               (s.condition.trimmed().isEmpty()?QString():s.condition.trimmed()+" ")+"; "+
               (step.isEmpty()?QString():step+" ")+") {";
    }
    case Statement::Kind::Foreach: {
        const auto problem=selectorProblem(s.selector);
        if(!problem.isEmpty()) return fail(problem);
        return "foreach "+selectorSource(s.selector)+" do {";
    }
    case Statement::Kind::SetAttribute: {
        const auto problem=selectorProblem(s.selector);
        if(!problem.isEmpty()) return fail(problem);
        if(s.attribute.isEmpty()) return fail("Choose the attribute");
        QString text=(s.verb=="unset"?"unset ":"set ")+selectorSource(s.selector,false)+" "+s.attribute;
        // 21w: quantity/method_instance membership takes a name, an extra
        // attribute always takes a value, unset constraint/boundary a number.
        if(s.attribute=="quantity" || s.attribute=="method_instance") {
            if(s.callee.trimmed().isEmpty()) return fail("Choose the quantity or method instance");
            // A bare name (`set facet q`) leaves out the keyword.
            if(s.spelling=="bare") text.chop(s.attribute.size()+1);
            text+=" "+s.callee.trimmed();
        } else {
            for(const auto &index: s.attributeIndices) {
                if(index.trimmed().isEmpty()) return fail("An attribute index is empty");
                text+="["+index.trimmed()+"]";
            }
            const auto *info=findElementAttribute(s.attribute);
            const bool value=info?(s.verb=="unset"?info->unsetValue:info->takesValue):s.verb!="unset";
            if(value) {
                if(s.expression.trimmed().isEmpty()) return fail("The set block has no value");
                text+=" "+s.expression.trimmed();
            }
        }
        if(!s.selector.where.trimmed().isEmpty()) text+=" where "+s.selector.where.trimmed();
        return text;
    }
    case Statement::Kind::ElementAssign: {
        const auto problem=selectorProblem(s.selector);
        if(!problem.isEmpty()) return fail(problem);
        if(s.attribute.isEmpty()) return fail("Choose the attribute");
        if(s.expression.trimmed().isEmpty()) return fail("The assignment has no value");
        ElementSelector target=s.selector; target.binding.clear(); target.where.clear();
        QString attribute=s.attribute;
        for(const auto &index: s.attributeIndices) {
            if(index.trimmed().isEmpty()) return fail("An attribute index is empty");
            attribute+="["+index.trimmed()+"]";
        }
        return selectorSource(target,false)+"."+attribute+" "+s.assignOperator+" "+s.expression.trimmed();
    }
    case Statement::Kind::ElementVerb: {
        const auto problem=selectorProblem(s.selector);
        if(!problem.isEmpty()) return fail(problem);
        if(s.verb.isEmpty()) return fail("Choose the operation");
        if(s.verb=="histogram" || s.verb=="loghistogram") {
            if(s.expression.trimmed().isEmpty()) return fail("The histogram has no value");
            return s.verb+"("+selectorSource(s.selector)+", "+s.expression.trimmed()+")";
        }
        return s.verb+" "+selectorSource(s.selector);
    }
    case Statement::Kind::Break:
    case Statement::Kind::Continue: {
        const QString word=s.kind==Statement::Kind::Break?"break":"continue";
        return s.levels==1?word:word+" "+QString::number(s.levels);
    }
    case Statement::Kind::Command: {
        const auto *v=variable(s.variable);
        if(!v) return fail("The command block names no command");
        // 21ac3: a definition without braces is one line, `name := command`.
        if(s.bareCommand()) {
            if(v->name.size()==1)
                return fail("A single letter is redefined with :::= and braces (engine error 3660)");
            if(s.body.size()!=1) return fail("A definition without braces holds exactly one command");
            QString inner;
            const auto body=statementSource(s.body.first(),&inner);
            if(body.isEmpty()) return fail(inner);
            return v->name+" := "+body;
        }
        return v->name+(v->name.size()==1?" :::= {":s.spelling=="permanent"?" ::= {":" := {");
    }
    case Statement::Kind::Opaque:
        if(s.text.trimmed().isEmpty()) return fail("The kept text is empty");
        return s.text;
    case Statement::Kind::FixNamed:
        if(s.verb!="fix" && s.verb!="unfix" && s.verb!="set") return fail("Choose fix, unfix or a role");
        if(s.callee.trimmed().isEmpty()) return fail("Choose the quantity or parameter");
        if(s.verb=="set") {
            if(!QStringList{"energy","fixed","conserved","info_only"}.contains(s.spelling))
                return fail("Choose energy, fixed, conserved or info_only");
            return "set "+s.callee.trimmed()+" "+s.spelling;
        }
        return s.verb+" "+s.callee.trimmed();
    }
    return fail("Unknown block kind");
}

QString ProgramDocument::describe(const Statement &s) const
{
    QString error;
    const auto text=statementSource(s,&error);
    const auto shown=text.isEmpty()?"("+error+")":text;
    switch(s.kind) {
    case Statement::Kind::Action: {
        const auto *spec=Actions::find(s.actionId);
        return (spec?spec->title:s.actionId)+": "+shown;
    }
    case Statement::Kind::Assignment: return "Assign: "+shown;
    case Statement::Kind::Print:
        return (s.redirect.isEmpty()?"Print: ":s.redirect=="|"?"Print to a command: ":"Print to a file: ")+shown;
    case Statement::Kind::Printf:
        return (s.verb=="errprintf"?"Print formatted to standard error: ":
                s.verb=="binary_printf"?"Print binary: ":"Print formatted: ")+
               (s.redirect.isEmpty()?QString():s.redirect=="|"?"(to a command) ":"(to a file) ")+shown;
    case Statement::Kind::Abort: return "Abort the program: "+shown;
    case Statement::Kind::Quit: return "Quit (ends the model): "+shown;
    case Statement::Kind::Block:
        return s.condition.trimmed().isEmpty()?"Block: { ... }":"Repeat "+s.condition.trimmed()+" times: { ... } "+
               s.condition.trimmed();
    case Statement::Kind::If: return "If: "+shown+(s.hasElse?" ... } else { ...":"");
    case Statement::Kind::While: return "While: "+shown;
    case Statement::Kind::DoWhile: return "Do ... while "+s.condition.trimmed();
    case Statement::Kind::For: return "For: "+shown;
    case Statement::Kind::Foreach: return "For each: "+shown;
    case Statement::Kind::SetAttribute: return (s.verb=="unset"?"Unset: ":"Set: ")+shown;
    case Statement::Kind::ElementAssign: return "Element attribute: "+shown;
    case Statement::Kind::ElementVerb: return "Element operation: "+shown;
    case Statement::Kind::Break: return "Break: "+shown;
    case Statement::Kind::Continue: return "Continue: "+shown;
    case Statement::Kind::Procedure: return (s.prototype?"Procedure prototype: ":"Define procedure: ")+shown;
    case Statement::Kind::Function: return (s.prototype?"Function prototype: ":"Define function: ")+shown;
    case Statement::Kind::Local: return "Local variable: "+shown;
    case Statement::Kind::DefineArray: return "Define variable or array: "+shown;
    case Statement::Kind::DefineAttribute: return "Define element attribute: "+shown;
    case Statement::Kind::DefineConstraint: return "Define constraint: "+shown;
    case Statement::Kind::Return: return "Return: "+shown;
    case Statement::Kind::Call: {
        const auto *v=variable(s.variable);
        if(v && v->role=="command") return "Run command: "+shown;
        if(!s.callee.isEmpty() && s.verb=="command") return "Run engine command: "+shown;
        if(!s.callee.isEmpty() && s.verb=="builtin") {
            if(const auto *geometry=geometryCommand(s.callee)) return geometry->title+": "+shown;   // 21ac2
            return "Multiply matrices (built in): "+shown;
        }
        return (s.callee.isEmpty()?"Call procedure: ":"Call engine procedure: ")+shown;
    }
    case Statement::Kind::Command: {
        const auto *v=variable(s.variable);
        if(s.bareCommand()) return "Define command without braces: "+shown;   // 21ac3
        return (v && v->name.size()==1?"Redefine single letter: ":"Define command: ")+shown+" ... }";
    }
    case Statement::Kind::FixNamed:
        if(s.verb=="set") return "Set quantity role: "+shown;   // Task 52a
        return (s.verb=="unfix"?"Unfix quantity or parameter: ":"Fix quantity or parameter: ")+shown;
    case Statement::Kind::Opaque:
        return "Kept as written, not visually editable ("+s.coverage+"): "+
               s.text.simplified().left(90)+(s.text.simplified().size()>90?" ...":"");
    // 21aa
    case Statement::Kind::File: {
        static const QHash<QString,QString> titles={
            {"read","Read a command file"},{"load","Load a datafile (ends the program)"},
            {"permload","Load a datafile and continue"},{"addload","Add a datafile's elements"},
            {"dump","Dump the surface"},{"logfile","Transcript log"},{"keylogfile","Keystroke log"},
            {"system","Run a system command"},{"chdir","Change directory"},{"postscript","Write PostScript"},
            {"ooglfile","Write OOGL"},{"binary_off_file","Write binary OFF"},{"shell","System shell"}};
        return titles.value(s.verb,"File command")+": "+shown;
    }
    case Statement::Kind::Exec: return (s.verb.isEmpty()?QString("exec"):s.verb)+": "+shown;
    case Statement::Kind::Report: return "Report: "+shown;
    case Statement::Kind::GraphicsMenu: {
        QStringList answers;
        if(s.spelling!="numbered") answers<<s.verb;
        answers<<QStringList(s.values.begin(),s.values.end());
        return "Graphics output menu: "+shown+" answering "+answers.join(" | ");
    }
    case Statement::Kind::Subcommand: return "Subcommand prompt: "+shown+" ... q";
    case Statement::Kind::Runtime: {
        const auto *command=runtimeCommand(s.verb);
        return (command?command->title:QString("Runtime command"))+": "+shown;
    }
    }
    return text;
}

// ---- 21aa file, exec, report and menu blocks ---------------------------------------

const QStringList &ProgramDocument::fileVerbs()
{
    static const QStringList verbs={"read","load","permload","addload","dump","logfile","keylogfile","system",
                                    "chdir","postscript","ooglfile","binary_off_file","shell"};
    return verbs;
}

const QStringList &ProgramDocument::reportVerbs()
{
    // src/command.yac: LIST_ TOPINFO_, BOTTOMINFO_, ATTRIBUTE_, PROCEDURES_,
    // CONSTRAINT_ rexpr, BOUNDARY_ rexpr, QUANTITY_ name, METHOD_INSTANCE_ name.
    static const QStringList verbs={"topinfo","bottominfo","attributes","procedures","constraint","boundary",
                                    "quantity","method_instance"};
    return verbs;
}

const QList<ProgramDocument::RuntimeCommand> &ProgramDocument::runtimeCommands()
{
    // src/command.yac: SINGLE_LETTER_ [rexpr] (g, U, r, u, V), RECALC_, TOGGLENAME_
    // [toggle] (a bare toggle is ON_), HESSIAN_SEEK_ and REORDER_STORAGE_.
    // Effects measured on the CLI with fe/cube.fe and fe/twointor.fe
    // (planning/gui/validation/21ac1-runtime/engine-rules.txt).
    static const QList<RuntimeCommand> list={
        {"g","Iterate (g [count])","repeat","single.htm#g",
         "g runs one iteration of the current solver and prints its area, energy and scale line. With a count "
         "expression (g steps) it runs that many iterations. Run iterations (g 5) is the registry operation with "
         "a literal count."},
        {"U","Flip conjugate gradient (U)","repeat","single.htm#U",
         "U flips conjugate gradient: on if it was off, off if it was on, and prints 'Conjugate gradient now ON. "
         "(was off)'. With a repeat count it flips that many times (U 2 leaves the mode as it was)."},
        {"r","Refine N times (r N)","count","single.htm#r",
         "r N refines the whole mesh N times, printing the element counts and memory after each refinement "
         "(r 2 takes cube.fe from 14 to 194 vertices). Refine whole mesh (r) is the registry operation for one."},
        {"u","Equiangulate N times (u N)","count","single.htm#u",
         "u N equiangulates the whole mesh N times and prints 'Edges switched in equiangulation: n' after each "
         "pass. Equiangulate (u) is the registry operation for one."},
        {"V","Vertex average N times (V N)","count","single.htm#V",
         "V N averages vertices N times and prints 'Vertex averaging done.' after each pass. Vertex averaging (V) "
         "is the registry operation for one."},
        {"recalc","Recalculate (recalc)","none","commands.htm#recalc",
         "recalc recomputes every energy, quantity and constraint value for the current coordinates and prints "
         "nothing; use it after changing a variable that the engine does not track."},
        {"quiet","Quiet output (quiet)","state","toggle.htm#quiet",
         "quiet on (or bare quiet) stops the echo of commands and the iteration and refinement reports; print and "
         "printf still print. quiet off restores them and prints 'Quiet OFF. (was on)'."},
        {"autodisplay","Engine display on (autodisplay)","none","toggle.htm#autodisplay",
         "A bare autodisplay is autodisplay on: it prints 'Autodisplay ON. (was off)'. Engine display (autodisplay "
         "on/off) is the registry operation."},
        {"conj_grad","Conjugate gradient on (conj_grad)","none","toggle.htm#conj_grad",
         "A bare conj_grad is conj_grad on: it prints 'Conjugate gradient now ON. (was ...)' and restarts the "
         "direction history. Conjugate gradient (conj_grad on/off) is the registry operation."},
        {"hessian_seek","Hessian seek, bound 1 (hessian_seek)","none","commands.htm#hessian_seek",
         "A bare hessian_seek seeks along the Newton direction with the default bound 1 and prints an iteration "
         "line; Hessian seek... (hessian_seek bound) is the registry operation with a bound."},
        {"reorder_storage","Reorder element storage (reorder_storage)","none","commands.htm#reorder_storage",
         "reorder_storage sorts element storage by the vertex_order_key, edge_order_key, facet_order_key, "
         "body_order_key and facetedge_order_key attributes (fe/reorder.cmd defines them); without them it is "
         "ERROR 2188 and the program ends."},
        {"clipped","Clip to the unit cell (clipped)","none","toggle.htm#clipped",
         "clipped is clipped_cells: the torus display is clipped to the fundamental region. On a model that is not "
         "a torus it is only WARNING 1254."}};
    return list;
}

const ProgramDocument::RuntimeCommand *ProgramDocument::runtimeCommand(const QString &verb)
{
    for(const auto &c: runtimeCommands()) if(c.verb==verb) return &c;
    return nullptr;
}

const QList<ProgramDocument::GeometryCommand> &ProgramDocument::geometryCommands()
{
    // src/command.yac vcommand rules; src/evalmore.c evaluates them and
    // src/utility.c wrap_vertex.  Effects and errors measured on the CLI
    // (planning/gui/validation/21ac2-geometry/engine-rules.txt).
    static const QList<GeometryCommand> list={
        {"wrap_vertex","Wrap vertex (wrap_vertex)","vertex","Vertex number","Wrap code","3808",
         "commands.htm#wrap_vertex",
         "wrap_vertex(v, w) moves vertex v by symmetry group element w and changes the wraps of its edges so the "
         "surface stays the same. On a torus a wrap code holds 6 bits per period: 1 and 31 are +1 and -1 in the "
         "first, 64 and 1984 in the second, 4096 and 126976 in the third. A wrap of 0, or a model without a torus "
         "or symmetry group, does nothing. The engine does not check v: 0 or a negative number wraps vertex "
         "|v-1|+1 instead and an unused number does nothing, all without a message."},
        {"vertex_merge","Merge vertices (vertex_merge)","vertex","First vertex (kept)","Second vertex (merged)",
         "3885","commands.htm#vertex_merge",
         "vertex_merge(v1, v2) merges vertex v2 into v1: v2's edges end at v1 and v2 is deleted. Vertices joined "
         "by an edge should not be merged. 0 or an unused number is ERROR 3886 (first) or 3916 (second) and ends "
         "the program; the same vertex twice is WARNING 3882."},
        {"edge_merge","Merge edges (edge_merge)","edge","First edge (kept, signed)","Second edge (merged, signed)",
         "3637","commands.htm#edge_merge",
         "edge_merge(e1, e2) merges edge e2 into e1 side by side: the tails are merged and so are the heads, so "
         "the signs (oid) choose which ends meet. Edges already joined by a facet should not be merged. 0 or an "
         "unused number is ERROR 3878 (first) or 3912 (second) and ends the program; the same edge twice is "
         "WARNING 3887."},
        {"facet_merge","Merge facets (facet_merge)","facet","First facet (kept, signed)",
         "Second facet (merged, signed)","3607","commands.htm#facet_merge",
         "facet_merge(f1, f2) merges soap-film facet f2 into f1, pairing their vertices as close as the signs "
         "allow; the body between them is squeezed out. 0 or an unused number is ERROR 3880 (first) or 3879 "
         "(second) and ends the program; the same facet twice is WARNING 3889."}};
    return list;
}

const ProgramDocument::GeometryCommand *ProgramDocument::geometryCommand(const QString &name)
{
    const auto key=name.toLower();
    for(const auto &c: geometryCommands()) if(c.verb==key) return &c;
    return nullptr;
}

QString ProgramDocument::bareCommandProblem(const Statement &body)
{
    // 21ac3: src/command.yac `newlvalue vcommand`.  The engine accepts any
    // vcommand there (measured: transform_depth 2 is not one, ERROR 2382);
    // the editor types the forms of the sample corpus without braces.
    if(body.kind==Statement::Kind::ElementVerb && (body.verb=="show" || body.verb=="show_expr")) return QString();
    if(body.kind==Statement::Kind::Action &&
       (body.actionId=="display.transform_expr" || body.actionId=="display.transforms"))
        return QString();
    return "Without braces the editor defines a command of one view command: show, show_expr, transform_expr or "
           "transforms; put other commands in braces, which the engine reads the same";
}

QString ProgramDocument::bareCommandEffect(const Statement &body)
{
    // Measured on the CLI with fe/phelanc.fe
    // (planning/gui/validation/21ac3-transforms/engine-rules.txt).
    if(body.kind==Statement::Kind::ElementVerb && body.verb=="show")
        return "Running the command sets which "+body.selector.element+"s the display shows (all of them without "
               "a where condition; dump writes it as show_expr) and redraws. Without autodisplay the engine then "
               "waits at its graphics command prompt, which reads the next line of a command file as a graphics "
               "command (WARNING 1044 for each unknown letter) until q; a torus model asks how to display the "
               "cell first. With autodisplay on there is no prompt.";
    if(body.kind==Statement::Kind::ElementVerb && body.verb=="show_expr")
        return "Running the command sets which "+body.selector.element+"s the display shows (all of them without "
               "a where condition) and redraws, with no prompt.";
    if(body.kind==Statement::Kind::Action && body.actionId=="display.transform_expr")
        return "Running the command generates the view transforms from the word: each letter is one of the "
               "datafile's view_transform_generators (a, b, ...), and transform_count becomes the number of "
               "distinct products (fe/phelanc.fe: abc gives 8, abcdef 27, the empty word 1). A letter past the "
               "generators is ERROR 2602 and keeps the old list. It does not turn transforms on.";
    if(body.kind==Statement::Kind::Action && body.actionId=="display.transforms")
        return "Running the command turns the drawing of the view transforms "+
               QString(body.arguments.value("state")=="off"?"off":"on")+" and prints \"Transform showing "+
               QString(body.arguments.value("state")=="off"?"OFF":"ON")+".\" with the old state; the "
               "transform list and transform_count stay.";
    return bareCommandProblem(body);
}

QStringList ProgramDocument::menuPrompts(const QString &choice)
{
    // The prompts src/display.c do_gfile() asks after the choice, in order,
    // measured on the CLI (21aa-files/engine-rules.txt).
    if(choice=="1" || choice=="2") return {"picture file name (the engine adds .quad)"};
    if(choice=="3") return {"show grid lines? (y/n)","do colors? (y/n)","do labels? (i ids, o originals, n none)",
                            "file name (the engine adds .ps)"};
    if(choice=="4") return {"triangle file name"};
    if(choice=="5") return {"file name without a suffix (the engine writes .mdl and .def)"};
    if(choice=="6") return {"OFF file name"};
    if(choice=="7") return {"binary OFF file name (supply your own extension)"};
    return {};
}

QString ProgramDocument::fileManual(const Statement &s)
{
    // doc/commands.htm, doc/single.htm and doc/graphics.htm anchors.
    switch(s.kind) {
    case Statement::Kind::File:
        if(s.verb=="postscript") return "commands.htm#postscript command";
        if(s.verb=="shell") return "commands.htm#shell";
        return "commands.htm#"+s.verb;
    case Statement::Kind::Exec: return s.verb=="parallel_exec"?"commands.htm#parallel_exec":
                                       s.verb=="task_exec"?"commands.htm#task_exec":"commands.htm#exec";
    case Statement::Kind::Report:
        return s.verb=="topinfo"?"commands.htm#list topinfo":s.verb=="bottominfo"?"commands.htm#list bottominfo":
               s.verb=="attributes"?"commands.htm#list attributes":s.verb=="procedures"?"commands.htm#list procedures":
               "commands.htm#list";
    case Statement::Kind::GraphicsMenu: return "single.htm#P";
    case Statement::Kind::Subcommand: return "commands.htm#subcommand";
    case Statement::Kind::Runtime:
        if(const auto *command=runtimeCommand(s.verb)) return command->manual;
        return "single.htm#single letter";
    case Statement::Kind::Call:   // 21ac2
        if(s.verb=="builtin")
            if(const auto *geometry=geometryCommand(s.callee)) return geometry->manual;
        break;
    // 21ac3: a definition without braces and the view commands it holds.
    case Statement::Kind::Command: if(s.bareCommand()) return "commands.htm#command definition"; break;
    case Statement::Kind::ElementVerb:
        if(s.verb=="show" || s.verb=="show_expr") return "commands.htm#"+s.verb;
        break;
    case Statement::Kind::Action:
        if(s.actionId=="display.transform_expr") return "commands.htm#transform_expr";
        if(s.actionId=="display.transforms") return "toggle.htm#transforms";
        break;
    case Statement::Kind::Assignment: return "syntax.htm#backquote";
    default: break;
    }
    return "commands.htm#redirection";
}

QString ProgramDocument::fileEffect(const Statement &s)
{
    // 21ac3: a definition without braces states what running it does.
    if(s.bareCommand()) {
        if(s.body.size()==1) return "name := command defines a command of that one command (no braces; the "
                                    "shortest complete command is the body). "+bareCommandEffect(s.body.first());
        return "name := command defines a command of one command written without braces: add show, show_expr, "
               "transform_expr or transforms inside it.";
    }
    if((s.kind==Statement::Kind::ElementVerb && (s.verb=="show" || s.verb=="show_expr")) ||
       (s.kind==Statement::Kind::Action && (s.actionId=="display.transform_expr" || s.actionId=="display.transforms")))
        return bareCommandEffect(s);
    // Measured on the CLI (planning/gui/validation/21aa-files/engine-rules.txt)
    // and in the real engine (--verify-file-commands).
    if(s.kind==Statement::Kind::File) {
        if(s.verb=="read") return "read runs the named command file at this point, then the program continues. A "
                                  "missing file is ERROR 1355 and ends the program.";
        if(s.verb=="load") return "load ends the program here: the engine drops the surface, loads the datafile and "
                                  "runs its read section. Nothing after this block runs, variables the program "
                                  "assigned with := are forgotten (::= ones stay), and a missing file leaves no model.";
        if(s.verb=="permload") return "permload loads the datafile and continues only inside a permanent command run "
                                      "from the prompt; from a program file every use is ERROR 3364 (measured), "
                                      "after which the datafile is not loaded.";
        if(s.verb=="addload") return "addload adds the datafile's elements to this surface, renumbered, and does "
                                     "not run its read section; the program continues. A missing file is ERROR 5432.";
        if(s.verb=="dump") return "dump writes the live surface as a datafile (with no name, to the datafile name "
                                  "plus .dmp) and prints 'Dumping to ...'.";
        if(s.verb=="logfile" || s.verb=="keylogfile")
            return s.spelling=="off"?s.verb+" off stops the log.":
                   s.spelling=="on"?s.verb+" on resumes the last named log; with none it is ERROR 2206.":
                   s.verb=="logfile"?QString("logfile appends everything the engine reads and prints to the file "
                                             "until logfile off."):
                   QString("keylogfile records typed input only; commands read from a program are not recorded.");
        if(s.verb=="system") return "system runs the text in the system shell (cmd.exe on Windows) and waits; the "
                                    "GUI engine reports the CRT return status in the transcript; the CLI discards it.";
        if(s.verb=="chdir") return "chdir changes the engine's directory: later relative file names, in this program "
                                   "and after it, resolve there. A missing directory is ERROR 1116.";
        if(s.verb=="shell") return "shell starts an interactive system shell that reads the engine's own input "
                                   "(measured: the rest of the input went to the shell); it is refused in a program.";
        return s.verb+" writes the current display to the named file.";
    }
    if(s.kind==Statement::Kind::Exec && s.verb=="parallel_exec")
        return "This build runs parallel_exec on task 0 only; an MPI build runs it on all tasks.";
    if(s.kind==Statement::Kind::Exec && s.verb=="task_exec")
        return "This build accepts task_exec only for task 0 (engine error 3169 otherwise); an MPI build can name "
               "another task up to mpi_maxtask (errors 3167/3168 for an invalid task).";
    if(s.kind==Statement::Kind::Exec)
        return "exec parses and runs the text as a command at this point. It sees global variables but not this "
               "block's locals or parameters (ERROR 2381); an error or abort in it ends the whole program.";
    if(s.kind==Statement::Kind::Report)
        return "list "+s.verb+" prints the report to standard output.";
    if(s.kind==Statement::Kind::Runtime) {
        const auto *command=runtimeCommand(s.verb);
        return command?command->effect:QString("Choose the runtime command.");
    }
    if(s.kind==Statement::Kind::Call && s.verb=="builtin")   // 21ac2
        if(const auto *geometry=geometryCommand(s.callee)) return geometry->effect;
    if(s.kind==Statement::Kind::GraphicsMenu)
        return "P opens the graphics output menu, which reads its choice and answers from the program's next "
               "lines. The block keeps them together; a torus model or a zoomed view asks one more question first, "
               "which these answers do not give.";
    if(s.kind==Statement::Kind::Subcommand)
        return "subcommand runs its commands at a nested prompt until q. load there is only a warning (3634); an "
               "error there leaves the engine at the Subcommand prompt waiting for typed input.";
    if(s.backquoted())
        return "The backquoted commands run before the value is computed. Measured engine limits: only a plain := of "
               "a scalar variable, as the last command of its block; anything after it in the same command runs "
               "twice, and the commands' locals end with them.";
    return QString();
}

QVector<const Statement *> ProgramDocument::modelLoads() const
{
    QVector<const Statement *> loads;
    walk(statements,[&](const Statement &s) {
        if(s.kind==Statement::Kind::File && (s.verb=="load" || s.verb=="permload")) loads.append(&s);
    });
    return loads;
}

// ---- validation ------------------------------------------------------------------

namespace {

struct ElementScope { AuthorId owner; QString binding; QString element; };

struct Checker {
    Checker(const ProgramDocument &d,const QStringList &p,const QVector<EngineSymbol> &e,QList<Diagnostic> &o)
        :doc(d),parameters(p),engine(e),out(o) {}
    const ProgramDocument &doc;
    QStringList parameters;
    const QVector<EngineSymbol> &engine;
    QList<Diagnostic> &out;
    QStringList assigned;          // global variables created so far, in parse order
    QHash<QString,AuthorId> onlyConditional;   // lower name -> block that created it inside a guarded body
    QVector<ElementScope> scopes;
    int loops=0,guarded=0,repeats=0,depth=-1;
    int commandBodies=0;   // 21ac3: inside a command definition's body
    QSet<QString> bindings;        // every element name the program binds (lower case)
    // V11 scopes and definitions, in parse order.
    Frames frames;
    QVector<const Statement *> callables;      // definitions being read, innermost last
    QSet<AuthorId> defined;                    // callables whose header has been read
    // V12: the definition in effect for each callable (a redefinition
    // replaces the body and signature from where it is read, measured).
    QHash<AuthorId,const Statement *> current;
    QHash<AuthorId,int> arrays;                // arrays defined so far -> dimensions
    QSet<AuthorId> stringArrays;
    QHash<AuthorId,QStringList> extents;

    void checkBound(const Statement &s,const AuthorId &id,int axis,const QString &index,const QString &field) {
        bool fixed=false,literal=false;
        const int size=extents.value(id).value(axis).toInt(&fixed);
        const int value=index.toInt(&literal);
        if(fixed && literal && value>size)
            issue(out,"array_bound",QString("Index %1 exceeds dimension %2 of size %3")
                  .arg(value).arg(axis+1).arg(size),s.authorId,field);
    }
    QStringList opaque;                        // names an opaque block may create (V12)
    // 21h: globals that hold a string at this point (lower case).  `:=` of a
    // string makes a new global a string variable and `:=` of a number
    // makes it numeric again (measured on the CLI).
    QSet<QString> strings;
    QSet<AuthorId> numericLocals;
    QSet<AuthorId> permanentGlobals;
    bool simplex=false;            // 21v: the target model is a simplex model
    QString representation;        // 21w: string, soapfilm or simplex (empty: unknown)
    QVector<Expressions::ExtraAttributeInfo> declared;   // 21w: extra attributes the program defines
    bool declaredRead=false;


    QVector<QPair<QString,QString>> elementContext() const {
        QVector<QPair<QString,QString>> list;
        for(const auto &scope: scopes) list.append({scope.binding,scope.element});
        return list;
    }
    QString where(const AuthorId &id) const { return "block "+doc.label(id); }
    const EngineSymbol *engineSymbol(const QString &name) const {
        for(const auto &symbol: engine) if(symbol.name.compare(name,Qt::CaseInsensitive)==0) return &symbol;
        return nullptr;
    }
    // What `name` means here: a local or parameter in scope, else a program
    // global or callable.
    // 21g: matrix_multiply(A, B, C) stores A*B in C (src/command.yac
    // vcommand, src/matrix.c matrix_multiply_command).  Each argument is a
    // whole array; measured errors: an argument that is not an array
    // 3793/3792/3791 (first/second/third), C the same as A 3866 or B 3867,
    // dimensions other than 2x2x2, 1x2x1 or 2x1x1 3869.
    // 21ac2: wrap_vertex, vertex_merge, edge_merge, facet_merge.  Each
    // argument is a numeric expression; a literal or `x.id`/`x.oid` form is
    // checked against what the engine does with it (measured, see
    // ProgramDocument::geometryCommands()).
    void geometryCall(const Statement &s,const ProgramDocument::GeometryCommand &command) {
        if(s.values.size()!=2) {
            issue(out,"call_arity",QString("%1 takes two numbers: %2 and %3; the block has %4 (engine error %5)")
                  .arg(command.verb,command.first.toLower(),command.second.toLower()).arg(s.values.size())
                  .arg(command.syntaxError),s.authorId,"callee");
            return;
        }
        const bool wrap=command.verb=="wrap_vertex";
        static const QRegularExpression literal("^([-+]?)\\s*(\\d+(?:\\.\\d*)?|\\.\\d+)$");
        static const QRegularExpression pathId("\\.\\s*(vertex|edge|facet|body)\\s*\\[[^\\]]*\\]\\s*\\.\\s*o?id$",
                                               QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression indexId("^-?\\s*(vertex|edge|facet|body)\\s*\\[[^\\]]*\\]\\s*\\.\\s*o?id$",
                                                QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression boundId("^-?\\s*([A-Za-z_][A-Za-z0-9_]*)\\s*\\.\\s*o?id$",
                                                QRegularExpression::CaseInsensitiveOption);
        QVector<std::optional<double>> numbers;
        for(int i=0;i<2;++i) {
            const auto field="value:"+QString::number(i);
            const auto text=s.values[i].trimmed();
            const auto role=(i==0?command.first:command.second).toLower();
            expression(s,s.values[i],field,false);
            if(text.isEmpty()) { numbers.append(std::nullopt); continue; }
            const bool element=!(wrap && i==1);
            // A number: the engine truncates it to a whole number.
            if(const auto m=literal.match(text); m.hasMatch()) {
                const double value=(m.captured(1)=="-"?-1:1)*m.captured(2).toDouble();
                numbers.append(value);
                const auto whole=std::trunc(value);
                if(whole!=value)
                    issue(out,"geometry_fraction",QString("The engine truncates %1 to %2 (measured)").arg(text)
                          .arg(whole),s.authorId,field,Diagnostic::Warning);
                if(!element) {
                    if(whole==0)
                        issue(out,"wrap_identity","A wrap code of 0 leaves the vertex where it is: wrap_vertex does "
                              "nothing (measured)",s.authorId,field,Diagnostic::Warning);
                } else if(command.element=="vertex" && whole<1) {
                    if(wrap || whole<0)
                        issue(out,"geometry_vertex",QString("Vertex numbers start at 1; the engine does not check "
                              "this one and acts on vertex %1 instead, without a message (measured)")
                              .arg(qAbs(whole-1)+1),s.authorId,field);
                    else
                        issue(out,"geometry_vertex",QString("Vertex numbers start at 1 (engine error %1)")
                              .arg(i==0?"3886":"3916"),s.authorId,field);
                } else if(whole==0) {
                    const bool edge=command.element=="edge";
                    issue(out,"geometry_element",QString("0 names no %1 (engine error %2)").arg(command.element)
                          .arg(edge?(i==0?"3878":"3912"):(i==0?"3880":"3879")),s.authorId,field);
                }
                continue;
            }
            numbers.append(std::nullopt);
            if(!element) continue;
            // x.id, x.oid, type[n].id or a path ending in one: the element
            // type it numbers.
            QString named;
            if(const auto m=pathId.match(text); m.hasMatch()) named=m.captured(1).toLower();
            else if(const auto m=indexId.match(text); m.hasMatch()) named=m.captured(1).toLower();
            else if(const auto m=boundId.match(text); m.hasMatch())
                for(const auto &scope: elementContext())
                    if(scope.first.compare(m.captured(1),Qt::CaseInsensitive)==0) named=scope.second;
            if(!named.isEmpty() && named!=command.element)
                issue(out,"geometry_element_type","'"+text+"' numbers "+(named=="edge"?"an ":"a ")+named+"; "+
                      command.verb+" reads it as the "+role+", "+(command.element=="edge"?"an ":"a ")+
                      command.element+" number",s.authorId,field,Diagnostic::Warning);
        }
        if(!wrap && numbers[0] && numbers[1]) {
            const double a=std::trunc(*numbers[0]),b=std::trunc(*numbers[1]);
            static const QMap<QString,QString> same={{"vertex","3882"},{"edge","3887"},{"facet","3889"}};
            if(a==b)
                issue(out,"geometry_same",QString("Both arguments name the same %1 (engine warning %2)")
                      .arg(command.element,same.value(command.element)),s.authorId,"value:1",Diagnostic::Warning);
            else if(a==-b)
                issue(out,"geometry_same",QString("This merges %1 %2 with its own reverse; the engine does it "
                      "without a message (measured)").arg(command.element).arg(qAbs(a)),s.authorId,"value:1",
                      Diagnostic::Warning);
        }
    }
    void builtinCall(const Statement &s) {
        if(const auto *geometry=ProgramDocument::geometryCommand(s.callee)) { geometryCall(s,*geometry); return; }
        const auto *info=Expressions::findSpecial(s.callee);
        if(!info || !info->statement) {
            issue(out,"unknown_builtin","'"+s.callee+"' is not a built-in command",s.authorId,"callee");
            return;
        }
        if(s.values.size()!=3) {
            issue(out,"call_arity",QString("matrix_multiply takes three arrays: first, second and the result; the "
                  "block has %1 (engine error 3790)").arg(s.values.size()),s.authorId,"callee");
            return;
        }
        static const QRegularExpression name("^[A-Za-z_][A-Za-z0-9_]*$");
        static const QStringList codes={"3793","3792","3791"};
        static const QStringList roles={"first","second","result"};
        QVector<int> dims(3,-1);
        QStringList names;
        for(int i=0;i<3;++i) {
            const auto field="value:"+QString::number(i);
            const auto text=s.values[i].trimmed();
            names<<text.toLower();
            if(!name.match(text).hasMatch()) {
                issue(out,"array_operand","The "+roles[i]+" argument of matrix_multiply must be the name of a whole "
                      "array, without an index (engine error "+codes[i]+")",s.authorId,field);
                continue;
            }
            if(const auto *v=lookup(text); v && arrays.contains(v->authorId)) dims[i]=arrays.value(v->authorId);
            else if(const auto *symbol=engineSymbol(text); symbol && symbol->kind=="array") dims[i]=0;
            else issue(out,"array_before_define","'"+text+"' is not an array defined by an earlier block (the "+
                       roles[i]+" argument of matrix_multiply; engine error "+codes[i]+")",s.authorId,field);
        }
        if(!names[0].isEmpty() && names[0]==names[2])
            issue(out,"matrix_same","matrix_multiply: the result must be a different array from the first (engine "
                  "error 3866)",s.authorId,"value:2");
        if(!names[1].isEmpty() && names[1]==names[2])
            issue(out,"matrix_same","matrix_multiply: the result must be a different array from the second (engine "
                  "error 3867)",s.authorId,"value:2");
        if(dims[0]>0 && dims[1]>0 && dims[2]>0) {
            const bool ok=(dims[0]==2 && dims[1]==2 && dims[2]==2) || (dims[0]==1 && dims[1]==2 && dims[2]==1) ||
                          (dims[0]==2 && dims[1]==1 && dims[2]==1);
            if(!ok)
                issue(out,"array_dimensions",QString("matrix_multiply needs dimensions 2, 2, 2 (matrix times matrix), "
                      "1, 2, 1 or 2, 1, 1 (vector and matrix); these arrays have %1, %2, %3 (engine error 3869)")
                      .arg(dims[0]).arg(dims[1]).arg(dims[2]),s.authorId,"callee");
        }
    }
    // 21x-targets: "quantity", "method_instance", "variable" or empty
    // (unknown), in the engine lexer's order.
    QString targetOwnerKind(const QString &name) const {
        for(const auto &symbol: engine)
            if(symbol.kind=="quantity" && symbol.name.compare(name,Qt::CaseInsensitive)==0) return "quantity";
        for(const auto &symbol: engine)
            if(symbol.kind=="method_instance" && symbol.name.compare(name,Qt::CaseInsensitive)==0)
                return "method_instance";
        for(const auto &symbol: engine)
            if((symbol.kind=="variable" || symbol.kind=="string") && symbol.name.compare(name,Qt::CaseInsensitive)==0)
                return "variable";
        if(parameters.contains(name,Qt::CaseInsensitive) || assigned.contains(name,Qt::CaseInsensitive))
            return "variable";
        if(const auto *v=lookup(name); v && !callableRole(v->role)) return "variable";
        return QString();
    }
    const ProgramVariable *lookup(const QString &name) const {
        if(const auto *local=frames.find(name)) return local;
        return doc.variableNamed(name);
    }
    QString describeEntity(const ProgramVariable &v) const {
        if(v.role=="local") return doc.find(v.owner)?"the local declared by "+where(v.owner):
                                     "the local '"+v.name+"' whose declaration was deleted";
        if(v.role=="parameter") {
            const auto *def=doc.find(v.owner);
            const auto *callable=def?doc.variable(def->variable):nullptr;
            return "parameter '"+v.name+"' of "+(callable?callable->name:QString("?"));
        }
        return "the global '"+v.name+"'";
    }

    void expression(const Statement &s,const QString &text,const QString &field,bool allowString,
                    const std::optional<ElementScope> &extra={},bool required=true,bool allowArrays=false) {
        if(text.trimmed().isEmpty()) {
            if(required) issue(out,"empty_expression","The "+field+" is empty",s.authorId,field);
            return;
        }
        Expressions::Context context;
        context.where=Expressions::Context::Command;
        context.parameters=parameters+assigned+opaque;
        for(const auto &frame: frames.stack) for(const auto *v: frame) context.parameters<<v->name;
        for(auto it=arrays.cbegin();it!=arrays.cend();++it)
            if(const auto *v=doc.variable(it.key())) context.parameters<<v->name;
        for(const auto &id: defined) {
            const auto *v=doc.variable(id);
            const auto *def=current.value(id);
            if(v && v->role=="function" && def) context.functions.append({v->name,int(def->parameters.size())});
        }
        for(auto it=arrays.cbegin();it!=arrays.cend();++it)
            if(const auto *v=doc.variable(it.key())) if(lookup(v->name)==v) context.arrays.append({v->name,it.value()});
        for(const auto &symbol: engine) {
            if(symbol.kind=="function") context.functions.append({symbol.name,symbol.argumentCount});
            else if(symbol.kind=="array") context.arrays.append({symbol.name,0});
            else if(symbol.kind=="variable") context.parameters<<symbol.name;
            else if(symbol.kind=="string") { context.parameters<<symbol.name; context.strings<<symbol.name; }
            else if(symbol.kind=="quantity") context.quantities<<symbol.name;              // 21i
            else if(symbol.kind=="method_instance") context.methodInstances<<symbol.name;  // 21i
            else if(symbol.kind=="extra_attribute")                                       // 21i
                context.extraAttributes.append({symbol.name,symbol.argumentTypes.value(0),qMax(0,symbol.argumentCount),
                                                symbol.argumentTypes.value(1)});
        }
        context.allowUnknownSymbols=true;
        for(const auto &name: strings) context.strings<<name;
        context.elements=elementContext();
        if(extra) context.elements.append({extra->binding,extra->element});
        // An element name used outside the block that binds it.  The parser
        // would take name.attr for an unknown quantity; the engine reports
        // an unexpected new identifier (measured, 2381).
        QSet<QString> visible;
        for(const auto &e: context.elements) if(!e.first.isEmpty()) visible.insert(e.first.toLower());
        for(const auto &name: bindings) {
            if(visible.contains(name)) continue;
            const QRegularExpression use("(^|[^A-Za-z0-9_.])"+QRegularExpression::escape(name)+"\\s*\\.",
                                         QRegularExpression::CaseInsensitiveOption);
            if(use.match(text).hasMatch()) {
                issue(out,"binding_scope","'"+name+"' names an element only inside the block that binds it; "
                      "here it is out of scope (engine error 2381, unexpected new identifier)",s.authorId,field);
                return;
            }
        }
        const auto parsed=Expressions::parse(text,context);
        if(!parsed.expr) {
            issue(out,"expression_syntax","The "+field+" is not an Evolver expression: "+
                  parsed.diagnostics.value(0).message,s.authorId,field);
            return;
        }
        context.printSlice=s.kind==Statement::Kind::Print && field=="expression";
        std::function<void(const Expressions::Expr &)> bounds=[&](const Expressions::Expr &e) {
            if(e.kind==Expressions::Kind::ArrayElement) {
                if(const auto *array=lookup(e.text))
                    for(int i=0;i<e.children.size();++i) {
                        const auto &index=e.children[i];
                        if(index.kind==Expressions::Kind::Number)
                            checkBound(s,array->authorId,i,index.text,field);
                    }
            }
            for(const auto &child: e.children) bounds(child);
        };
        if(!extents.isEmpty()) bounds(*parsed.expr);
        for(auto d: Expressions::validate(*parsed.expr,context)) {
            // A program callable or array read before its block is reported
            // below with the reason; the generic warning would repeat it.
            if((d.code=="unknown_function" || d.code=="unknown_array") && d.severity==Diagnostic::Warning) {
                const auto *v=doc.variableNamed(d.message.section('\'',1,1));
                if(v) continue;
            }
            d.authorId=s.authorId; d.field=field; out.append(d);
        }
        if(!allowString && Expressions::typeOf(*parsed.expr)==Expressions::ValueType::String)
            issue(out,"expression_type","The "+field+" must be numeric, not a string",s.authorId,field);
        QStringList symbols,calls,indexed;
        collectNames(*parsed.expr,symbols,calls,indexed);
        // A local or parameter name read where it is not in scope: the
        // parser reads a new identifier (measured, 2381).
        auto outOfScope=[&](const QString &name) {
            for(const auto &v: doc.variables)
                if((v.role=="local" || v.role=="parameter") && v.name.compare(name,Qt::CaseInsensitive)==0 &&
                   !parameters.contains(name,Qt::CaseInsensitive) && !engineSymbol(name)) {
                    issue(out,"local_scope","'"+name+"' is "+describeEntity(v)+", which is not in scope here; the "
                          "engine reads an unexpected new identifier (engine error 2381)",s.authorId,field);
                    return true;
                }
            return false;
        };
        for(const auto &name: symbols) {
            const auto *v=lookup(name);
            if(!v) { outOfScope(name); continue; }
            if(v->role=="local" || v->role=="parameter") {
                if(arrays.contains(v->authorId) && !allowArrays)
                    issue(out,"array_whole","'"+name+"' is an array; use one element name[i] here (a whole "
                          "array is only printed or assigned to another array; engine error 3756)",s.authorId,field);
                continue;
            }
            if(v->role=="procedure" || v->role=="command") {
                issue(out,"procedure_in_expression","'"+name+"' is a "+v->role+", which is a command, not a value "
                      "(engine error 2333)",s.authorId,field);
                continue;
            }
            if(v->role=="function") {
                issue(out,"function_arguments","Function '"+name+"' needs its argument list, even when empty "
                      "(engine error 2870)",s.authorId,field);
                continue;
            }
            if(doc.arrayDimensions(v->authorId)>0) {
                if(!arrays.contains(v->authorId))
                    issue(out,"array_before_define","Array '"+name+"' is read before its define block (engine "
                          "error 2381)",s.authorId,field);
                else if(!allowArrays)
                    issue(out,"array_whole","'"+name+"' is an array; use one element name[i] here (a whole "
                          "array is only printed or assigned to another array; engine error 3756)",s.authorId,field);
                continue;
            }
            if(!assigned.contains(v->name,Qt::CaseInsensitive))
                issue(out,"used_before_assignment","Variable '"+v->name+"' is read before any earlier block "
                      "assigns it; Evolver rejects an unknown identifier (engine error 2381)",s.authorId,field);
            else if(onlyConditional.contains(v->name.toLower()))
                issue(out,"conditional_assignment","Variable '"+v->name+"' is so far assigned only inside "+
                      where(onlyConditional.value(v->name.toLower()))+"'s guarded body, which may not run. "
                      "Evolver creates the variable when it reads the program, so until then it reads 0 "
                      "(measured)",s.authorId,field,Diagnostic::Warning);
        }
        for(const auto &name: calls) {
            const auto *v=doc.variableNamed(name);
            if(!v) continue;
            if(v->role=="procedure" || v->role=="command")
                issue(out,"procedure_in_expression","'"+name+"' is a "+v->role+", which is called as a command "
                      "block, not in an expression (engine error 2333; 3893 in a printf argument list, measured)",
                      s.authorId,field);
            else if(v->role=="function" && !defined.contains(v->authorId))
                issue(out,"call_before_definition","Function '"+name+"' is called before its definition block "
                      "(block "+doc.label(v->owner)+"); the engine reads an unexpected new identifier (engine error "
                      "2381)",s.authorId,field);
            else if(v->role=="function" && current.value(v->authorId) && current.value(v->authorId)->prototype &&
                    guarded==0)
                issue(out,"prototype_without_body","Function '"+name+"' has only a prototype here; execute its "
                      "body before calling it (engine error 2622)",s.authorId,field);
            else if(v->role!="function")
                issue(out,"not_a_function","'"+name+"' is a variable, not a function",s.authorId,field);
        }
        for(const auto &name: indexed) {
            const auto *v=lookup(name);
            if(!v) { outOfScope(name); continue; }
            if(!arrays.contains(v->authorId))
                issue(out,"array_before_define","'"+name+"' is indexed, but no earlier block in scope defines it "
                      "as an array (engine error 2381)",s.authorId,field);
        }
    }

    // 21h: whether an expression text is a string expression here.
    bool stringValued(const QString &text) const {
        Expressions::Context context;
        context.allowUnknownSymbols=true;
        for(const auto &name: strings) context.strings<<name;
        for(const auto &symbol: engine) if(symbol.kind=="string") context.strings<<symbol.name;
        const auto parsed=Expressions::parse(text,context);
        return parsed.expr && Expressions::typeOf(*parsed.expr)==Expressions::ValueType::String;
    }
    // 21h: `name := text`, measured on the CLI: only := takes a text (s +=
    // "x" is ERROR 3988), and a text into a variable that holds a number
    // gives 6003. The reverse assignment gives 6002.
    void stringAssignment(const Statement &s,const ProgramVariable &v) {
        if(s.assignOperator!=":=" && s.assignOperator!="::=") {
            issue(out,"string_assign_operator","Only := or ::= assigns a text; '"+s.assignOperator+"' with a text is engine "
                  "ERROR 3988 (illegal command syntax)",s.authorId,"operator");
            return;
        }
        const auto key=v.name.toLower();
        if(strings.contains(key)) return;
        // A string the engine already holds, not yet reassigned here.
        if(const auto *symbol=engineSymbol(v.name); symbol && symbol->kind=="string" &&
           !assigned.contains(v.name,Qt::CaseInsensitive)) return;
        const bool numeric=assigned.contains(v.name,Qt::CaseInsensitive) ||
                           parameters.contains(v.name,Qt::CaseInsensitive) ||
                           (engineSymbol(v.name) && engineSymbol(v.name)->kind=="variable");
        if(numeric)
            issue(out,"string_into_number","'"+v.name+"' holds a number here; assigning a text to a numeric "
                  "variable is refused (6003). Use a new name for the text",
                  s.authorId,"expression");
    }

    void assign(const Statement &s,const ProgramVariable &v) {
        if(!assigned.contains(v.name,Qt::CaseInsensitive)) {
            assigned<<v.name;
            if(guarded>0) onlyConditional.insert(v.name.toLower(),s.authorId);
        } else if(guarded==0) onlyConditional.remove(v.name.toLower());
    }

    // 21w: the element type a set or element operation acts on (the
    // enclosing element's for a Bound selector).
    QString elementOf(const ElementSelector &sel,const std::optional<ElementScope> &opened) const {
        if(sel.source==ElementSelector::Source::Bound) return opened?opened->element:QString();
        return sel.element;
    }
    // The where predicate of a Bound selector, which selector() does not read.
    void boundWhere(const Statement &s) {
        if(s.selector.source==ElementSelector::Source::Bound && !s.selector.where.trimmed().isEmpty())
            expression(s,s.selector.where,"where",false);
    }
    // 21w: a user extra attribute set or assigned on `element`: when the
    // engine knows the model's extra attributes, the measured errors for
    // another element type (1479 scalar, 3678 array) and an undeclared name.
    void extraAttribute(const Statement &s,const QString &name,const QString &element,int indexes,
                        const QString &how) {
        // An attribute the program itself declares (`define vertex attribute
        // newx real[3]`, kept text), else one the engine publishes.
        if(!declaredRead) {
            walk(doc.statements,[&](const Statement &x) {
                if(x.kind==Statement::Kind::Opaque) declared+=Expressions::extraAttributesIn(x.text);
            });
            declaredRead=true;
        }
        QString owner; int dims=-1;
        for(const auto &d: declared)
            if(d.name.compare(name,Qt::CaseInsensitive)==0) { owner=d.element; dims=d.dimensions; }
        if(dims<0) {
            bool any=false;
            for(const auto &symbol: engine) any|=symbol.kind=="extra_attribute";
            if(!any) return;
            const auto *symbol=engineSymbol(name);
            if(!symbol || symbol->kind!="extra_attribute") {
                issue(out,"extra_attribute","'"+name+"' is not an extra attribute of the model ("+
                      (how=="set"?QString("engine error 2532"):QString("the engine refuses the assignment"))+
                      "); declare it with define "+(element.isEmpty()?QString("vertex"):element)+" attribute "+name+
                      " real",s.authorId,"attribute",Diagnostic::Warning);
                return;
            }
            owner=symbol->argumentTypes.value(0);
            dims=qMax(0,symbol->argumentCount);
        }
        if(!element.isEmpty() && !owner.isEmpty() && owner!=element)
            issue(out,"attribute_element",dims>0?"'"+name+"' is a "+owner+" attribute, not "+element+
                  " (engine error 3678)":"Invalid extra attribute name '"+name+"' for a "+element+": it is a "+
                  owner+" attribute (engine error 1479)",s.authorId,"attribute");
        if(indexes>dims)
            issue(out,"attribute_index",QString("'%1' has %2 index%3; the block gives %4").arg(name).arg(dims)
                  .arg(dims==1?"":"es").arg(indexes),s.authorId,"attribute");
    }

    // `allowBound`: the selector may name the enclosing element itself.
    // Returns the element scope the selector opens (its element and name).
    std::optional<ElementScope> selector(const Statement &s,const ElementSelector &sel,bool allowBound,
                                         bool opensScope) {
        if(!elementTypes.contains(sel.element)) {
            issue(out,"selector_element","'"+sel.element+"' is not an element type (vertex, edge, facet, body, "
                  "facetedge)",s.authorId,"selector");
            return std::nullopt;
        }
        // The enclosing named element a relative selector starts at.
        auto enclosing=[&]() -> const ElementScope * {
            const ElementScope *parent=nullptr;
            for(const auto &scope: scopes) if(scope.owner==sel.parent) parent=&scope;
            if(!parent) {
                const auto *owner=doc.find(sel.parent);
                issue(out,"selector_scope",owner?"The selector names the element of "+where(sel.parent)+
                          ", which does not enclose this block; the engine rejects the unbound name (error 2404 "
                          "in a foreach, 2381 elsewhere)":
                          "The selector names an element block that no longer exists",s.authorId,"selector");
                return nullptr;
            }
            if(parent->binding.isEmpty()) {
                issue(out,"selector_unnamed",where(sel.parent)+" does not name its element; give it a name so "
                      "an inner block can refer to it",s.authorId,"selector");
                return nullptr;
            }
            return parent;
        };
        switch(sel.source) {
        case ElementSelector::Source::All: break;
        case ElementSelector::Source::Index:
            expression(s,sel.index,"index",false);
            break;
        case ElementSelector::Source::Bound:
            if(!allowBound) {
                issue(out,"selector_source","Only an element attribute assignment can act on the enclosing "
                      "element itself",s.authorId,"selector");
                return std::nullopt;
            }
            [[fallthrough]];
        case ElementSelector::Source::Relative: {
            const auto *parent=enclosing();
            if(!parent) return std::nullopt;
            if(sel.source==ElementSelector::Source::Bound) {
                if(sel.element!=parent->element)
                    issue(out,"selector_element","'"+parent->binding+"' is a "+parent->element+", not a "+
                          sel.element,s.authorId,"selector");
                return ElementScope{s.authorId,QString(),parent->element};
            }
            const auto problem=subelementProblem(parent->element,sel.element,simplex);
            if(!problem.isEmpty())
                issue(out,"selector_subelement","'"+parent->binding+"."+sel.element+"': "+problem,
                      s.authorId,"selector");
            break;
        }
        case ElementSelector::Source::Path: {
            // 21v: parent.type[i]...type or type[i].type[j]...type; each index
            // is read in the enclosing scopes, before the generated element.
            QString previous,text;
            if(!sel.parent.isEmpty()) {
                const auto *parent=enclosing();
                if(!parent) return std::nullopt;
                previous=parent->element;
                text=parent->binding;
            }
            if(sel.steps.isEmpty()) {
                issue(out,"selector_path","The subelement path has no steps",s.authorId,"selector");
                return std::nullopt;
            }
            for(int i=0;i<sel.steps.size();++i) {
                const auto &step=sel.steps[i];
                const bool indexed=!step.index.trimmed().isEmpty();
                if(!elementTypes.contains(step.element)) {
                    issue(out,"selector_element","'"+step.element+"' is not an element type",s.authorId,"selector");
                    return std::nullopt;
                }
                if(i+1<sel.steps.size() && !indexed)
                    issue(out,"selector_path","'"+step.element+"' lists elements, so nothing can follow it; give "
                          "it an index to go on through one of them (engine error 3988, illegal command syntax)",
                          s.authorId,"step_index:"+QString::number(i));
                if(i==0 && previous.isEmpty() && !indexed)
                    issue(out,"selector_path","A path starts at an enclosing element or at one element by number, "
                          "such as "+step.element+"[1] (engine error 3988, illegal command syntax)",
                          s.authorId,"step_index:0");
                if(indexed) expression(s,step.index,"step_index:"+QString::number(i),false);
                if(!previous.isEmpty()) {
                    const auto problem=subelementProblem(previous,step.element,simplex);
                    if(!problem.isEmpty())
                        issue(out,"selector_subelement","'"+(text.isEmpty()?previous:text)+"."+step.element+"': "+
                              problem,s.authorId,"selector");
                    // A literal index past an edge's two vertices (measured:
                    // ERROR 1280, index exceeds the number of vertices).
                    bool ok=false;
                    const int n=step.index.trimmed().toInt(&ok);
                    if(ok && previous=="edge" && step.element=="vertex" && n>2)
                        issue(out,"selector_index","An edge has 2 vertices; index "+QString::number(n)+
                              " is past them (engine error 1280)",s.authorId,"step_index:"+QString::number(i),
                              Diagnostic::Warning);
                }
                text=(text.isEmpty()?QString():text+".")+step.element+(indexed?"["+step.index.trimmed()+"]":"");
                previous=step.element;
            }
            if(sel.steps.last().element!=sel.element)
                issue(out,"selector_element","The path generates "+sel.steps.last().element+" elements, not "+
                      sel.element,s.authorId,"selector");
            break;
        }
        }
        if(!sel.binding.isEmpty()) {
            const auto problem=ProgramDocument::bindingNameProblem(sel.binding);
            if(!problem.isEmpty()) issue(out,"binding_name",problem,s.authorId,"binding");
            if(doc.variableNamed(sel.binding) || parameters.contains(sel.binding,Qt::CaseInsensitive))
                issue(out,"binding_variable","'"+sel.binding+"' is already a variable; an element name must be "
                      "new (engine error 1893, name already in use as variable name)",s.authorId,"binding");
            for(const auto &scope: scopes)
                if(scope.binding.compare(sel.binding,Qt::CaseInsensitive)==0)
                    issue(out,"binding_shadow","'"+sel.binding+"' already names the element of enclosing "+
                          where(scope.owner)+"; an inner block must use a different name (engine error 3988)",
                          s.authorId,"binding");
        }
        ElementScope opened{s.authorId,sel.binding,sel.element};
        expression(s,sel.where,"where",false,opened,false);
        Q_UNUSED(opensScope);
        return opened;
    }

    void body(const QVector<Statement> &list) {
        ++depth;
        for(const auto &part: list) statement(part);
        --depth;
    }
    // A command block with its own local scope.
    void block(const QVector<Statement> &list) {
        frames.stack.append(QVector<const ProgramVariable *>());
        body(list);
        frames.stack.removeLast();
    }

    void definition(const Statement &s) {
        const bool function=s.kind==Statement::Kind::Function;
        const QString word=function?"function":"procedure";
        const auto *v=doc.variable(s.variable);
        if(!v || !callableRole(v->role)) {
            issue(out,"unknown_callable","The "+word+" block names no "+word,s.authorId,"name");
            return;
        }
        if(v->role!=word) {
            // Measured: `function real pp` after `procedure pp` is 3704.
            issue(out,"redefinition_kind","'"+v->name+"' is already a "+v->role+" ("+where(v->owner)+"); a "+word+
                  " cannot redefine it (engine error "+QString(function?"3704":"3706")+")",s.authorId,"name");
            return;
        }
        if(const auto *earlier=current.value(v->authorId)) {
            // Measured: the later body replaces the earlier one; calls read
            // before it ran the earlier body, calls from here on run this one,
            // and a call with the earlier argument count is then error 2623.
            if(earlier->parameters.size()!=s.parameters.size())
                issue(out,"redefinition_signature","Redefines '"+v->name+"' of "+where(earlier->authorId)+" with "+
                      QString::number(s.parameters.size())+" parameter(s) instead of "+
                      QString::number(earlier->parameters.size())+"; from here on every call, including calls "
                      "inside earlier procedures, needs the new count (engine error 2623, measured)",
                      s.authorId,"name",Diagnostic::Warning);
        }
        if(depth>0)
            issue(out,"definition_nested","A "+word+" is defined at the top level of the program, not inside "
                  "another block",s.authorId,"statement");
        if(function && !dataTypes.contains(s.dataType))
            issue(out,"return_type","A function returns real or integer",s.authorId,"return_type");
        if(Expressions::findFunction(v->name))
            issue(out,"callable_name","'"+v->name+"' is a math function; the definition needs a new name (engine "
                  "error "+QString(function?"3704":"3706")+")",s.authorId,"name");
        if(assigned.contains(v->name,Qt::CaseInsensitive) || arrays.contains(v->authorId))
            issue(out,"callable_name","'"+v->name+"' is already a variable when this block is read; the "
                  "definition needs a new name (engine error "+QString(function?"3704":"3706")+")",
                  s.authorId,"name");
        if(const auto *symbol=engineSymbol(v->name); symbol && symbol->kind!="procedure" && symbol->kind!="function")
            issue(out,"callable_name","The engine already knows '"+v->name+"' as a "+symbol->kind+
                  "; the definition needs a new name (engine error "+QString(function?"3704":"3706")+")",
                  s.authorId,"name",Diagnostic::Warning);
        QVector<const ProgramVariable *> parameterFrame;
        QSet<QString> names;
        for(int i=0;i<s.parameters.size();++i) {
            const auto *p=doc.variable(s.parameters[i]);
            const QString field="parameter:"+QString::number(i);
            if(!p || p->role!="parameter" || p->owner!=s.authorId) {
                issue(out,"parameter_binding","Parameter "+QString::number(i+1)+" of "+v->name+" is missing",
                      s.authorId,field);
                continue;
            }
            const auto problem=ProgramDocument::declarationNameProblem(p->name,"parameter");
            if(!problem.isEmpty()) issue(out,"parameter_name",problem,s.authorId,field);
            if(names.contains(p->name.toLower()))
                issue(out,"parameter_duplicate","Two parameters of "+v->name+" are named '"+p->name+
                      "' (engine error 2613, local variable already declared in current block)",s.authorId,field);
            names.insert(p->name.toLower());
            if(!dataTypes.contains(p->type))
                issue(out,"parameter_type","Parameter '"+p->name+"' is real or integer",s.authorId,field);
            parameterFrame.append(p);
        }
        // The header is read before the body, so the body may call the
        // callable recursively (measured).
        defined.insert(v->authorId);
        current.insert(v->authorId,&s);
        if(s.prototype) return;
        frames.stack.append(parameterFrame);
        callables.append(&s);
        const int savedLoops=loops,savedRepeats=repeats;
        loops=0; repeats=0;
        ++guarded;
        block(s.body);
        --guarded;
        loops=savedLoops; repeats=savedRepeats;
        callables.removeLast();
        frames.stack.removeLast();
        if(function) {
            bool value=false;
            walk(s.body,[&](const Statement &inner) {
                value|=inner.kind==Statement::Kind::Return && !inner.expression.trimmed().isEmpty();
            });
            if(!value)
                issue(out,"function_no_return","Function '"+v->name+"' never returns a value; its result is "
                      "undefined (measured: without 'return value' the engine returned a stale number)",
                      s.authorId,"body");
        }
    }

    // ---- 21z ------------------------------------------------------------------
    // A value's type as the engine reads it (a text or a number).
    Expressions::ValueType valueType(const QString &text) {
        Expressions::Context context;
        context.where=Expressions::Context::Command;
        context.allowUnknownSymbols=true;
        for(const auto &name: strings) context.strings<<name;
        for(const auto &symbol: engine) if(symbol.kind=="string") context.strings<<symbol.name;
        context.elements=elementContext();
        const auto parsed=Expressions::parse(text,context);
        return parsed.expr?Expressions::typeOf(*parsed.expr):Expressions::ValueType::Unknown;
    }
    // Whether an expression holds an eprint.
    bool eprintIn(const QString &text) {
        if(!text.contains("eprint",Qt::CaseInsensitive)) return false;
        Expressions::Context context;
        context.where=Expressions::Context::Command;
        context.allowUnknownSymbols=true;
        for(const auto &name: strings) context.strings<<name;
        context.elements=elementContext();
        const auto parsed=Expressions::parse(text,context);
        if(!parsed.expr) return false;
        std::function<bool(const Expressions::Expr &)> has=[&](const Expressions::Expr &e) {
            if(e.kind==Expressions::Kind::Unary && e.text=="eprint") return true;
            return std::any_of(e.children.begin(),e.children.end(),has);
        };
        return has(*parsed.expr);
    }
    // Measured: an eprint in a loop test or a repeat count corrupts the
    // engine's evaluation stack (while: ERROR 5243 or 1298 after printing
    // stale numbers; repeat count: ERROR 1387).  A where predicate that is
    // one eprint works.
    void eprintInTests(const Statement &s) {
        const bool tested=s.kind==Statement::Kind::While || s.kind==Statement::Kind::DoWhile ||
                          s.kind==Statement::Kind::For || s.kind==Statement::Kind::Block;
        if(tested && eprintIn(s.condition))
            issue(out,"eprint_test",QString("An eprint in a %1 corrupts the engine's evaluation stack (measured: "
                  "ERROR 5243 or 1298 in a while test, ERROR 1387 in a repeat count); print the value in the body "
                  "instead").arg(s.kind==Statement::Kind::Block?"repeat count":"loop test"),s.authorId,"condition");
    }
    // Output redirection and the output channel of a print or printf block.
    void output(const Statement &s) {
        const bool binary=s.kind==Statement::Kind::Printf && s.verb=="binary_printf";
        if(s.redirect.isEmpty()) {
            if(binary)
                issue(out,"binary_transcript","binary_printf writes raw bytes to standard output, which the GUI "
                      "shows as transcript text; redirect it to a file (>> or >>>) to keep the bytes",
                      s.authorId,"verb",Diagnostic::Warning);
            return;
        }
        if(s.redirect!=">>" && s.redirect!=">>>" && s.redirect!="|") {
            issue(out,"redirect_kind","Choose append (>>), overwrite (>>>) or pipe (|)",s.authorId,"redirect");
            return;
        }
        const QString code=s.redirect==">>"?"2331":s.redirect==">>>"?"2332":"2330";
        if(s.target.trimmed().isEmpty()) {
            issue(out,"redirect_target",QString(s.redirect=="|"?"The pipe names no command":
                  "The redirection names no file")+" (engine error "+code+")",s.authorId,"target");
            return;
        }
        expression(s,s.target,"target",true);
        if(valueType(s.target)==Expressions::ValueType::Numeric)
            issue(out,"redirect_target","A redirection names its "+QString(s.redirect=="|"?"command":"file")+
                  " with a text: a quoted name, a string variable or sprintf (engine error "+code+", "
                  "redirection must be to quoted string or string expression)",s.authorId,"target");
        if(s.kind==Statement::Kind::Printf && s.verb=="errprintf")
            issue(out,"redirect_stderr","errprintf writes to standard error, not to the redirection: the engine "
                  "creates or empties the file and it stays empty (measured)",s.authorId,"redirect",
                  Diagnostic::Warning);
        if(s.kind==Statement::Kind::Print && eprintIn(s.expression))
            issue(out,"redirect_eprint","print of an eprint value with a redirection ends the engine with an "
                  "access violation (measured); use printf, or print the value without eprint",
                  s.authorId,"expression");
        if(s.redirect=="|")
            issue(out,"redirect_pipe","A pipe runs the command in the system shell (cmd.exe on Windows) with the "
                  "output as its input, with every side effect of that command",s.authorId,"target",
                  Diagnostic::Warning);
    }
    // binary_printf conversions as src/evalmore.c reads them: %c one byte,
    // %d %u %o %x %X %p two bytes (four with l), %f %g %e %E %G four bytes
    // (eight with l), %s a text without its null.
    void binaryFormat(const Statement &s) {
        const auto format=Expressions::decodeString("\""+s.format+"\"");
        int used=0;
        for(int i=0;i<format.size();++i) {
            if(format.at(i)!='%') continue;
            int j=i+1;
            while(j<format.size() && (!format.at(j).isLetter() || format.at(j)=='l')) ++j;
            if(j>=format.size()) {
                issue(out,"binary_conversion","The format ends in '"+format.mid(i)+"' without a conversion letter",
                      s.authorId,"format");
                break;
            }
            const auto text=format.mid(i,j-i+1);
            const QChar letter=format.at(j);
            if(text.startsWith("%%")) {
                issue(out,"binary_conversion","binary_printf has no %% escape: the engine reads '"+text+"' as one "
                      "conversion (src/evalmore.c)",s.authorId,"format");
                i=j; continue;
            }
            const bool text_=letter=='s';
            if(!text_ && !QString("cduoxXpfgeEG").contains(letter)) {
                issue(out,"binary_conversion","binary_printf does not recognize '"+text+"': it takes no value and "
                      "writes nothing (src/evalmore.c). Use %c, %d, %ld, %f, %lf or %s",s.authorId,"format");
                i=j; continue;
            }
            ++used;
            if(used<=s.values.size()) {
                const auto type=valueType(s.values[used-1]);
                if(text_ && type==Expressions::ValueType::Numeric)
                    issue(out,"binary_argument",QString("Conversion %1 (%2) needs a text, but the value is a number "
                          "(engine ERROR 3212, string format does not have string argument)").arg(used).arg(text),
                          s.authorId,"value:"+QString::number(used-1));
                else if(!text_ && type==Expressions::ValueType::String)
                    issue(out,"binary_argument",QString("Conversion %1 (%2) writes a number, but the value is a "
                          "text; use %s").arg(used).arg(text),s.authorId,"value:"+QString::number(used-1));
            }
            i=j;
        }
        if(used!=s.values.size())
            issue(out,"binary_arity",QString("The format has %1 conversion(s) but binary_printf gives %2 value(s) "
                  "(engine ERROR 5624)").arg(used).arg(s.values.size()),s.authorId,"format");
    }

    void statement(const Statement &s) {
        eprintInTests(s);   // 21z
        switch(s.kind) {
        case Statement::Kind::Action: {
            const auto *spec=Actions::find(s.actionId);
            if(!spec) { issue(out,"unknown_action","'"+s.actionId+"' is not an action in the registry",s.authorId,"action"); break; }
            if(refusedActions().contains(s.actionId)) {
                issue(out,"action_not_in_programs","'"+spec->title+"' cannot be a program block: "+
                      refusedActions().value(s.actionId),s.authorId,"action");
                break;
            }
            for(const auto &p: spec->parameters) {
                if(!Actions::applies(p,s.arguments)) continue;
                const auto problem=Actions::validate(p,s.arguments.value(p.id),s.arguments);
                if(!problem.isEmpty())
                    issue(out,"action_argument",spec->title+" - "+p.label+": "+problem,s.authorId,"argument:"+p.id);
            }
            QString problem;
            if(Actions::preview(*spec,s.arguments,&problem).isEmpty() && !problem.isEmpty())
                issue(out,"action_incomplete",spec->title+": "+problem,s.authorId,"action");
            break;
        }
        case Statement::Kind::Assignment: {
            // 21aa: backquoted commands run before the value.
            if(s.backquoted()) {
                if(s.attributeTarget() || !s.internal.isEmpty())
                    issue(out,"backquote_target","Backquoted commands can only give a program variable its value "
                          "(an element or internal attribute: engine ERROR 1298, measured)",s.authorId,"variable");
                backquote(s);
            }
            if(s.attributeTarget()) {
                // 21x-targets: the owner's kind decides the attributes, as
                // the engine's lexer (QUANTITY_NAME_, METHOD_NAME_, IDENT_)
                // and grammar do; each refusal cites the measured error.
                const auto kind=targetOwnerKind(s.callee);
                if(kind.isEmpty()) {
                    issue(out,"unknown_target_owner","'"+s.callee+"' is not a quantity, method instance or variable "
                          "known here; the engine checks the name (an unknown one is engine error 2380)",
                          s.authorId,"variable",Diagnostic::Warning);
                    if(!ordinaryAssignOperators.contains(s.assignOperator))
                        issue(out,"assign_operator","'"+s.assignOperator+"' is not an assignment operator here ("+
                              ordinaryAssignOperators.join(" ")+")",s.authorId,"operator");
                } else {
                    const auto problem=ProgramDocument::attributeTargetProblem(s.callee,kind,s.attribute,
                                                                              s.assignOperator);
                    if(!problem.isEmpty()) issue(out,"target_attribute",problem,s.authorId,"attribute");
                }
                if(!s.indices.isEmpty())
                    issue(out,"target_indexed","A quantity, method instance or variable attribute takes no index",
                          s.authorId,"variable");
                expression(s,s.expression,"expression",false);
                break;
            }
            if(!s.internal.isEmpty()) {
                // 21f: an internal variable, checked as the engine does
                // (measured on the CLI: read-only is SYNTAX ERROR 1414).
                const auto *info=Expressions::findInternalVariable(s.internal);
                if(!info) {
                    issue(out,"unknown_internal","'"+s.internal+"' is not an internal variable",s.authorId,"variable");
                    break;
                }
                if(!ordinaryAssignOperators.contains(s.assignOperator))
                    issue(out,"assign_operator","'"+s.assignOperator+"' is not an assignment operator ("+
                          ordinaryAssignOperators.join(" ")+")",s.authorId,"operator");
                if(!s.indices.isEmpty())
                    issue(out,"internal_indexed","An internal variable is not an array",s.authorId,"variable");
                QString warning;
                const auto problem=Expressions::internalAssignmentProblem(*info,s.internal,&warning);
                if(!problem.isEmpty())
                    issue(out,info->guard.isEmpty()?"internal_read_only":"internal_guard",problem,s.authorId,"variable");
                else if(!warning.isEmpty())
                    issue(out,"internal_warning","'"+s.internal+"': "+warning,s.authorId,"variable",Diagnostic::Warning);
                expression(s,s.expression,"expression",false);
                break;
            }
            const auto *v=doc.variable(s.variable);
            if(!v) { issue(out,"unknown_variable","The assignment names no program variable",s.authorId,"variable"); break; }
            if(!assignOperators.contains(s.assignOperator))
                issue(out,"assign_operator","'"+s.assignOperator+"' is not an assignment operator ("+
                      assignOperators.join(" ")+")",s.authorId,"operator");
            if(s.assignOperator=="::=") {
                if(v->role!="global")
                    issue(out,"permanent_local","Only a global can use ::=; a local or parameter is not "
                          "permanent (engine syntax error)",s.authorId,"operator");
                else if(assigned.contains(v->name,Qt::CaseInsensitive) && !permanentGlobals.contains(v->authorId))
                    issue(out,"permanent_after_transient","'"+v->name+"' is already transient; the engine "
                          "refuses a later ::= (syntax error)",s.authorId,"operator");
                else permanentGlobals.insert(v->authorId);
            } else if(permanentGlobals.contains(v->authorId))
                issue(out,"transient_after_permanent","'"+v->name+"' is permanent; the engine refuses a "
                      "later nonpermanent assignment (syntax error)",s.authorId,"operator");
            if(callableRole(v->role)) {
                issue(out,"assign_callable","'"+v->name+"' is a "+v->role+"; it cannot be assigned (engine error "+
                      QString(v->role=="command"?"2383":"2871")+")",s.authorId,"variable");
                break;
            }
            // The block is bound to one entity; the engine binds the name to
            // whatever it denotes here.  They must agree.
            const auto *resolved=lookup(v->name);
            if(resolved!=v) {
                if(v->role=="local" || v->role=="parameter")
                    issue(out,"binding_scope","The assignment is bound to "+describeEntity(*v)+", which is not in "
                          "scope here; the engine would assign a global named '"+v->name+"' instead",
                          s.authorId,"variable");
                else if(resolved)
                    issue(out,"binding_shadowed","The assignment is bound to the global '"+v->name+"', but here the "
                          "name means "+describeEntity(*resolved)+", which the engine assigns instead",
                          s.authorId,"variable");
            }
            const bool array=arrays.contains(v->authorId);
            if(!s.indices.isEmpty()) {
                if(!array)
                    issue(out,"array_before_define","'"+v->name+"' is indexed, but no earlier block in scope defines "
                          "it as an array (engine error 2380)",s.authorId,"variable");
                else if(arrays.value(v->authorId)!=s.indices.size())
                    issue(out,"array_indexes","Array '"+v->name+"' needs "+QString::number(arrays.value(v->authorId))+
                          " index(es); the assignment gives "+QString::number(s.indices.size())+" (engine error 3267)",
                          s.authorId,"variable");
                for(int i=0;i<s.indices.size();++i) {
                    expression(s,s.indices[i],"index:"+QString::number(i),false);
                    checkBound(s,v->authorId,i,s.indices[i],"index:"+QString::number(i));
                    bool ok=false; const double literal=s.indices[i].trimmed().toDouble(&ok);
                    if(ok && literal<1)
                        issue(out,"array_index_positive","An array index starts at 1; "+s.indices[i].trimmed()+
                              " is not positive (engine error 2238)",s.authorId,"index:"+QString::number(i));
                }
            } else if(!array && doc.arrayDimensions(v->authorId)>0 && v->role=="global") {
                issue(out,"array_before_define","Array '"+v->name+"' is assigned before its define block",
                      s.authorId,"variable");
            }
            if(s.assignOperator!=":=" && s.assignOperator!="::=" && v->role=="global" && !array && !assigned.contains(v->name,Qt::CaseInsensitive))
                issue(out,"used_before_assignment",s.assignOperator+" reads '"+v->name+"' before any earlier "
                      "block assigns it",s.authorId,"operator");
            // 21h: a plain global may take a string expression.
            const bool scalarGlobal=v->role=="global" && !array && s.indices.isEmpty() &&
                                    doc.arrayDimensions(v->authorId)==0;
            const bool text=stringValued(s.expression);
            const bool stringElement=array && !s.indices.isEmpty() && stringArrays.contains(v->authorId);
            if(stringElement && (!text || s.assignOperator!=":="))
                issue(out,"string_element","Assign text with := to a string array element",s.authorId,"expression");
            if(!text && scalarGlobal && s.assignOperator==":=" &&
               (strings.contains(v->name.toLower()) ||
                (engineSymbol(v->name) && engineSymbol(v->name)->kind=="string")))
                issue(out,"number_into_string","Cannot assign a number to a string variable (engine ERROR 6002)",
                      s.authorId,"expression");
            if(text && scalarGlobal) stringAssignment(s,*v);
            else if(text && (v->role=="parameter" || numericLocals.contains(v->authorId)))
                issue(out,"string_into_number","'"+v->name+"' already holds a number; assigning a text to it "
                      "is refused (6003)",s.authorId,"expression");
            // A whole array takes a scalar or another whole array (measured).
            if(array && s.indices.isEmpty()) {
                static const QRegularExpression product(
                    "^\\s*([A-Za-z_][A-Za-z0-9_]*)\\s*\\*\\s*([A-Za-z_][A-Za-z0-9_]*)\\s*$");
                const auto match=product.match(s.expression);
                if(match.hasMatch()) {
                    const auto *left=lookup(match.captured(1)),*right=lookup(match.captured(2));
                    if(left && right && arrays.contains(left->authorId) && arrays.contains(right->authorId)) {
                        // Direct multiplication contracts the last and first axes.
                        // Unlike matrix_multiply, either operand may be the destination.
                        auto shape=extents.value(left->authorId);
                        auto rhs=extents.value(right->authorId);
                        const auto dest=extents.value(v->authorId);
                        auto mismatch=[](const QString &a,const QString &b) {
                            bool x=false,y=false;
                            const int m=a.toInt(&x),n=b.toInt(&y);
                            return x && y && m!=n;
                        };
                        bool bad=mismatch(shape.takeLast(),rhs.takeFirst());
                        shape+=rhs;
                        bad|=shape.size()!=dest.size();
                        for(int i=0;i<shape.size();++i) bad|=mismatch(shape[i],dest.value(i));
                        if(bad || stringArrays.contains(left->authorId) || stringArrays.contains(right->authorId)
                           || stringArrays.contains(v->authorId))
                            issue(out,"array_product","Use numeric arrays with matching inner dimensions and "
                                  "a destination matching the remaining dimensions",s.authorId,"expression");
                    }
                }
            }
            expression(s,s.expression,"expression",text && (scalarGlobal || stringElement || (!array && v->role=="local")),{},true,
                       array && s.indices.isEmpty());
            if(scalarGlobal) {
                if(text && (s.assignOperator==":=" || s.assignOperator=="::=")) strings.insert(v->name.toLower());
            }
            if(v->role=="local" && s.indices.isEmpty()) {
                if(text) strings.insert(v->name.toLower());
                else { numericLocals.insert(v->authorId); strings.remove(v->name.toLower()); }
            }
            if(v->role=="global" && !array && doc.arrayDimensions(v->authorId)==0) assign(s,*v);
            break;
        }
        case Statement::Kind::Print: {
            expression(s,s.expression,"expression",true,{},true,true);
            output(s);
            break;
        }
        case Statement::Kind::Printf: {
            const QString verb=s.verb.isEmpty()?QString("printf"):s.verb;
            if(verb!="printf" && verb!="errprintf" && verb!="binary_printf")
                issue(out,"format_verb","Choose printf, errprintf or binary_printf",s.authorId,"verb");
            if(s.format.contains('\n') || s.format.contains('\r'))
                issue(out,"format_newline","A "+verb+" format is one line; write a newline as \\n",s.authorId,"format");
            bool quoted=false;
            for(int i=0;i<s.format.size();++i) {
                if(s.format.at(i)=='\\') { ++i; continue; }
                if(s.format.at(i)=='"') {
                    issue(out,"format_quote","A quote inside the format must be written \\q",s.authorId,"format");
                    quoted=true;
                    break;
                }
            }
            const bool escape=s.format.endsWith('\\') && !s.format.endsWith("\\\\");
            if(escape) issue(out,"format_escape","The format ends in an unfinished escape",s.authorId,"format");
            const auto valueStart=out.size();
            for(int i=0;i<s.values.size();++i)
                expression(s,s.values[i],"value:"+QString::number(i),true);
            // The parser diagnoses an inner sprintf before the outer verb.
            bool nestedArity=false;
            for(auto i=valueStart;i<out.size();++i) nestedArity|=out[i].code=="sprintf_arity";
            if(nestedArity) { output(s); break; }
            if(quoted || escape) { output(s); break; }
            if(verb=="binary_printf") binaryFormat(s);
            else {
                // 21z (D-086): printf and errprintf format as sprintf does
                // (one src/evalmore.c routine), so their conversions and
                // values get sprintf's measured checks.
                QString combined="sprintf \""+s.format+"\"";
                for(const auto &v: s.values) combined+=", "+v.trimmed();
                QList<Diagnostic> found;
                std::swap(found,out);
                expression(s,combined,"format",false);
                std::swap(found,out);
                for(auto d: found) {
                    // Only the format's own findings: each value was checked above.
                    if(!d.code.startsWith("sprintf_")) continue;
                    d.code.replace("sprintf_","format_");   // the block's own codes (format_arity, ...)
                    d.message.replace("but sprintf gives",QString("but %1 gives").arg(verb));
                    if(d.code=="format_arity") d.message.replace("ERROR 1926",verb=="printf"?"ERROR 1933":"ERROR 1934");
                    d.field="format"; d.authorId=s.authorId;
                    out.append(d);
                }
            }
            output(s);
            break;
        }
        case Statement::Kind::Abort:
            // 21z: valid anywhere; the Program dock states its measured
            // effect (flowEffect()).
            break;
        case Statement::Kind::Quit:
            if(s.verb!="quit" && s.verb!="exit" && s.verb!="bye")
                issue(out,"quit_spelling","Choose quit, exit or bye",s.authorId,"verb");
            issue(out,"quit_effect",ProgramDocument::flowEffect(s),s.authorId,"statement",Diagnostic::Warning);
            break;
        case Statement::Kind::Block: {
            const bool repeated=!s.condition.trimmed().isEmpty();
            if(repeated) expression(s,s.condition,"condition",false);
            if(s.body.isEmpty())
                issue(out,"empty_body","The block is empty",s.authorId,"body",Diagnostic::Warning);
            // A repeat count may be 0, so its body is guarded; it is not a
            // loop for break and continue.
            guarded+=repeated; repeats+=repeated;
            block(s.body);
            guarded-=repeated; repeats-=repeated;
            break;
        }
        case Statement::Kind::If:
            expression(s,s.condition,"condition",false);
            ++guarded;
            block(s.body);
            if(!s.hasElse && !s.elseBody.isEmpty())
                issue(out,"else_hidden","The if block holds else blocks but has no else branch",s.authorId,"else");
            block(s.elseBody);
            --guarded;
            break;
        case Statement::Kind::While:
            expression(s,s.condition,"condition",false);
            ++guarded; ++loops;
            block(s.body);
            --guarded; --loops;
            break;
        case Statement::Kind::DoWhile:
            // The body runs at least once and is read before the test.
            ++loops;
            block(s.body);
            --loops;
            expression(s,s.condition,"condition",false);
            break;
        case Statement::Kind::For: {
            for(const auto *slot: {&s.init,&s.step}) {
                if(slot->size()>1)
                    issue(out,"for_part","A for loop has at most one "+QString(slot==&s.init?"initializer":"increment")+
                          " command",s.authorId,slot==&s.init?"init":"step");
                for(const auto &part: *slot)
                    if(!simpleKind(part.kind))
                        issue(out,"for_part","The "+QString(slot==&s.init?"initializer":"increment")+" of a for loop "
                              "must be one simple command (assignment, operation or print), not a block",
                              part.authorId,"statement");
            }
            // Parse order: initializer, test, increment, body.
            ++depth; for(const auto &part: s.init) statement(part); --depth;
            if(s.condition.trimmed().isEmpty())
                issue(out,"for_forever","The for loop has no test; it runs until a break",s.authorId,"condition",
                      Diagnostic::Warning);
            else expression(s,s.condition,"condition",false);
            ++guarded; ++loops;
            ++depth; for(const auto &part: s.step) statement(part); --depth;
            block(s.body);
            --guarded; --loops;
            break;
        }
        case Statement::Kind::Foreach: {
            if(s.selector.source==ElementSelector::Source::Bound) {
                issue(out,"selector_source","A foreach loops over a generator, not the enclosing element itself",
                      s.authorId,"selector");
                break;
            }
            const auto opened=selector(s,s.selector,false,true);
            if(!opened) break;
            scopes.append(*opened);
            ++guarded; ++loops;
            block(s.body);
            --guarded; --loops;
            scopes.removeLast();
            break;
        }
        case Statement::Kind::SetAttribute: {
            // 21w: every set_attrib/setattrib/unsetattrib keyword, extra
            // attributes, quantity and method instance membership, and the
            // enclosing element itself as the target (measured rules in
            // elementAttributes()).
            const bool unset=s.verb=="unset";
            if(s.verb!="set" && !unset)
                issue(out,"set_mode","A set block is 'set' or 'unset'",s.authorId,"verb");
            const auto opened=selector(s,s.selector,true,true);
            const QString element=elementOf(s.selector,opened);
            auto withScope=[&](const std::function<void()> &f) {
                if(opened) scopes.append(*opened);
                f();
                if(opened) scopes.removeLast();
            };
            if(s.attribute=="quantity" || s.attribute=="method_instance") {
                const bool quantity=s.attribute=="quantity";
                if(s.callee.trimmed().isEmpty()) {
                    issue(out,"set_name","Choose the "+QString(quantity?"quantity":"method instance")+" to "+
                          s.verb,s.authorId,"name");
                    break;
                }
                if(!QRegularExpression("^[A-Za-z_][A-Za-z0-9_]*$").match(s.callee.trimmed()).hasMatch()) {
                    issue(out,"set_name","'"+s.callee+"' is not a name",s.authorId,"name");
                    break;
                }
                // A bare name the model declares as an extra attribute: the
                // engine reads `unset vertex vx` as an extra attribute without
                // unset (3988) and `set vertex vx` as one without a value (2532).
                if(s.spelling=="bare")
                    if(const auto *symbol=engineSymbol(s.callee.trimmed()); symbol && symbol->kind=="extra_attribute") {
                        issue(out,unset?"unset_attribute":"set_value",unset?
                              "'"+s.callee+"' is an extra attribute, which cannot be unset (engine error 3988, "
                              "illegal command syntax)":
                              "'"+s.callee+"' is an extra attribute; set it with a value (engine error 2532)",
                              s.authorId,"name");
                        break;
                    }

                // Measured: a name the model does not declare is ERROR 2532.
                // A bare name may be either (the lexer's token decides).
                // Only when the engine publishes names of that kind.
                bool published=false;
                for(const auto &e: engine)
                    published|=e.kind=="quantity" || e.kind=="method_instance";
                if(published) {
                    const auto *symbol=engineSymbol(s.callee.trimmed());
                    const bool bare=s.spelling=="bare" && symbol &&

                                    (symbol->kind=="quantity" || symbol->kind=="method_instance");
                    if(!bare && (!symbol || symbol->kind!=(quantity?QString("quantity"):QString("method_instance"))))
                        issue(out,"set_name","'"+s.callee+"' is not a "+(quantity?QString("named quantity"):
                              QString("method instance"))+" of the model (engine error 2532)",s.authorId,"name",
                              Diagnostic::Warning);
                }
                if(!s.expression.trimmed().isEmpty())
                    issue(out,"set_value","Adding an element to a "+QString(quantity?"quantity":"method instance")+
                          " takes no value",s.authorId,"expression");
                if(!s.attributeIndices.isEmpty())
                    issue(out,"attribute_index","'"+s.attribute+"' takes no index",s.authorId,"attribute");
                withScope([&] { boundWhere(s); });
                break;
            }
            if(s.attribute.trimmed().isEmpty()) { issue(out,"set_attribute","Choose the attribute",s.authorId,"attribute"); break; }
            const auto *info=findElementAttribute(s.attribute);
            bool needsValue=false;
            if(info) {
                // SET_CENTEROFMASS_NODE writes get_body_cm() without checking the owner.
                if(!unset && info->name=="centerofmass" && !element.isEmpty() && element!="body") {
                    issue(out,"attribute_element","Only bodies have centerofmass storage",s.authorId,"attribute");
                    break;
                }
                if(unset) {
                    if(info->unsetElements.isEmpty()) {
                        issue(out,"unset_attribute","'"+s.attribute+"' cannot be unset; set it to another value "
                              "instead (engine error "+info->unsetCode+", illegal command syntax)",s.authorId,
                              "attribute");
                        break;
                    }
                    if(!element.isEmpty() && !info->unsetElements.contains(element))
                        issue(out,"attribute_element","'"+s.attribute+"' cannot be unset on a "+element+
                              " (engine error "+info->unsetCode+")",s.authorId,"attribute");
                    needsValue=info->unsetValue;
                } else {
                    if(!info->setRefused.isEmpty()) {
                        issue(out,"set_attribute","'"+s.attribute+"': "+info->setRefused,s.authorId,"attribute");
                        break;
                    }
                    if(!element.isEmpty() && !info->elements.contains(element))
                        issue(out,"attribute_element","'"+s.attribute+"' cannot be set on a "+element+": "+
                              info->summary+" (engine error "+info->code+")",s.authorId,"attribute");
                    needsValue=info->takesValue;
                }
                if(s.attributeIndices.size()>info->indexes)
                    issue(out,"attribute_index",info->indexes==0?"'"+s.attribute+"' takes no index":
                          QString("'%1' takes one index, the coordinate number").arg(s.attribute),s.authorId,
                          "attribute");
            } else {
                // A user extra attribute: set only, always with a value.
                if(!extraAttributeName(s.attribute)) {
                    issue(out,"set_attribute","'"+s.attribute+"' is not an attribute the engine can set: neither a "
                          "set keyword nor a user extra attribute name",s.authorId,"attribute");
                    break;
                }
                if(unset) {
                    issue(out,"unset_attribute","An extra attribute cannot be unset; set it to a value instead "
                          "(engine error 3988, illegal command syntax)",s.authorId,"attribute");
                    break;
                }
                extraAttribute(s,s.attribute,element,s.attributeIndices.size(),"set");
                // Measured: set of an indexed extra attribute with a where
                // clause ends the CLI (no error, the process exits).
                if(!s.attributeIndices.isEmpty() && !s.selector.where.trimmed().isEmpty())
                    issue(out,"set_index_where","The engine ends (the CLI exits, measured) on set of an indexed "
                          "extra attribute with a where clause; loop over the elements with a foreach and set the "
                          "named element without where",s.authorId,"where");
                needsValue=true;
            }
            for(int i=0;i<s.attributeIndices.size();++i) {
                if(s.attributeIndices[i].trimmed().isEmpty())
                    issue(out,"attribute_index","An attribute index is empty",s.authorId,"attribute_index:"+QString::number(i));
                else expression(s,s.attributeIndices[i],"attribute_index:"+QString::number(i),false);
            }
            withScope([&] {
                if(needsValue) {
                    if(s.expression.trimmed().isEmpty())
                        issue(out,"set_value","The "+s.verb+" block has no value for '"+s.attribute+"'",s.authorId,
                              "expression");
                    else expression(s,s.expression,"expression",false);
                } else if(!s.expression.trimmed().isEmpty())
                    issue(out,"set_value","'"+s.attribute+"' takes no value here",s.authorId,"expression");
                boundWhere(s);
            });
            break;
        }
        case Statement::Kind::ElementAssign: {
            if(!s.selector.single()) {
                issue(out,"selector_source","An element attribute assignment names one element: an enclosing "
                      "foreach's element, element[index] or a path ending in an index such as "
                      "edge[1].vertex[2]",s.authorId,"selector");
                break;
            }
            if(!ordinaryAssignOperators.contains(s.assignOperator))
                issue(out,"assign_operator","'"+s.assignOperator+"' is not an assignment operator ("+
                      ordinaryAssignOperators.join(" ")+")",s.authorId,"operator");
            QString element=s.selector.element;
            if(s.selector.source==ElementSelector::Source::Bound)
                for(const auto &scope: scopes) if(scope.owner==s.selector.parent) element=scope.element;
            const auto *info=findElementAttribute(s.attribute);
            if(info) {
                if(info->assignElements.isEmpty()) {
                    issue(out,"set_attribute","'"+s.attribute+"' cannot be assigned"+
                          (info->takesValue?QString():QString(": it is a flag; use a set or unset block"))+
                          " (engine error "+info->assignCode+")",s.authorId,"attribute");
                    break;
                }
                if(!info->assignElements.contains(element))
                    issue(out,"attribute_element","'"+s.attribute+"' cannot be set on a "+element+": "+info->summary+
                          " (engine error "+info->assignCode+")",s.authorId,"attribute");
                if(s.attributeIndices.size()>info->indexes)
                    issue(out,"attribute_index",info->indexes==0?"'"+s.attribute+"' takes no index":
                          QString("'%1' takes one index, the coordinate number").arg(s.attribute),s.authorId,
                          "attribute");
            } else if(Expressions::findAttribute(s.attribute)) {
                // Read-only attributes (id, length, area, valence, ...).
                issue(out,"set_attribute","'"+s.attribute+"' is read only (engine error 3574, missing attribute)",
                      s.authorId,"attribute");
                break;
            } else if(!extraAttributeName(s.attribute)) {
                issue(out,"set_attribute","'"+s.attribute+"' is not an assignable attribute",s.authorId,"attribute");
                break;
            } else extraAttribute(s,s.attribute,element,s.attributeIndices.size(),"assign");
            selector(s,s.selector,true,false);
            for(int i=0;i<s.attributeIndices.size();++i) {
                if(s.attributeIndices[i].trimmed().isEmpty())
                    issue(out,"attribute_index","An attribute index is empty",s.authorId,"attribute_index:"+QString::number(i));
                else expression(s,s.attributeIndices[i],"attribute_index:"+QString::number(i),false);
            }
            expression(s,s.expression,"expression",false);
            break;
        }
        case Statement::Kind::ElementVerb: {
            if(const auto refused=refusedElementVerb(s.verb); !refused.isEmpty()) {
                // 21ac3: in a command definition the show is what the command
                // does when it is run; its graphics prompt is measured.
                if(commandBodies==0) {
                    issue(out,"element_verb",refused,s.authorId,"verb");
                    break;
                }
                issue(out,"show_prompt","Running this command opens the graphics command prompt unless autodisplay "
                      "is on; from a command file the prompt reads the next line as a graphics command (measured: "
                      "WARNING 1044). Turn autodisplay on first, or use show_expr",s.authorId,"verb",
                      Diagnostic::Warning);
            }
            const auto *info=findElementVerb(s.verb);
            if(!info) {
                issue(out,"element_verb","'"+s.verb+"' is not an element operation",s.authorId,"verb");
                break;
            }
            if(s.selector.source==ElementSelector::Source::Bound &&
               (s.verb=="histogram" || s.verb=="loghistogram")) {
                issue(out,"selector_source","A histogram takes a generator",s.authorId,"selector");
                break;
            }
            const auto opened=selector(s,s.selector,true,true);
            const QString element=elementOf(s.selector,opened);
            if(opened) { scopes.append(*opened); boundWhere(s); scopes.removeLast(); }
            if(!element.isEmpty() && !info->elements.contains(element))
                issue(out,"verb_element","'"+s.verb+"' cannot act on a "+element+": "+info->summary+
                      " (engine error "+info->code+")",s.authorId,"verb");
            if(!info->model.isEmpty() && !representation.isEmpty() && representation!=info->model)
                issue(out,"verb_model","'"+s.verb+"' works only in the "+info->model+" model; the target model is "+
                      representation+" (engine error "+info->modelCode+")",s.authorId,"verb");
            // 21v: a histogram's value is read with the generated element in
            // scope, as an aggregate's.
            if(s.verb=="histogram" || s.verb=="loghistogram") {
                if(s.expression.trimmed().isEmpty())
                    issue(out,"histogram_value","The histogram has no value (engine error 2402)",s.authorId,
                          "expression");
                else {
                    if(opened) scopes.append(*opened);
                    expression(s,s.expression,"expression",false);
                    if(opened) scopes.removeLast();
                }
            } else if(!s.expression.trimmed().isEmpty())
                issue(out,"verb_value","'"+s.verb+"' takes no value",s.authorId,"expression");
            break;
        }
        case Statement::Kind::Break:
        case Statement::Kind::Continue: {
            const QString word=s.kind==Statement::Kind::Break?"break":"continue";
            if(s.levels<1)
                issue(out,"flow_levels","'"+word+"' leaves at least one loop",s.authorId,"levels");
            else if(loops<1)
                issue(out,"flow_outside_loop","'"+word+"' is only valid inside a while, do, for or foreach loop"+
                      QString(repeats>0?"; a repeated block { ... } N is not a loop":"")+
                      QString(!callables.isEmpty()?"; a loop around a call does not count inside the procedure":"")+
                      " (engine error 1388)",s.authorId,"levels");
            else if(s.levels>loops)
                issue(out,"flow_too_deep",QString("'%1 %2' leaves %2 loops, but only %3 enclose it (engine error 1389)")
                      .arg(word).arg(s.levels).arg(loops),s.authorId,"levels");
            break;
        }
        // ---- V11 -----------------------------------------------------------------
        case Statement::Kind::Procedure:
        case Statement::Kind::Function:
            definition(s);
            break;
        case Statement::Kind::Local: {
            const auto *first=doc.variable(s.variable);
            if(!first || first->role!="local" || first->owner!=s.authorId) {
                issue(out,"unknown_variable","The local block names no local variable",s.authorId,"variable");
                break;
            }
            if(frames.stack.isEmpty()) {
                issue(out,"local_top_level","A local declaration at the top level covers only its own line; the "
                      "next block would read or create a global '"+first->name+"' (measured). Put it inside a block, "
                      "procedure or function",s.authorId,"variable");
                break;
            }
            QVector<AuthorId> names{s.variable}; names+=s.parameters;
            for(int i=0;i<names.size();++i) {
                const auto *v=doc.variable(names[i]);
                const QString field=i?"local:"+QString::number(i-1):"variable";
                if(!v || v->role!="local" || v->owner!=s.authorId) {
                    issue(out,"unknown_variable","A local name has no local variable",s.authorId,field);
                    continue;
                }
                const auto problem=ProgramDocument::declarationNameProblem(v->name,"local");
                if(!problem.isEmpty()) issue(out,"local_name",problem,s.authorId,field);
                for(const auto *other: frames.stack.last())
                    if(other->name.compare(v->name,Qt::CaseInsensitive)==0)
                        issue(out,"local_duplicate","'"+v->name+"' is already declared in this block by "+
                              (other->role=="parameter"?"its parameter list":where(other->owner))+
                              " (engine error 2613)",s.authorId,field);
                if(const auto *outer=lookup(v->name); outer && (outer->role=="local" || outer->role=="parameter"))
                    issue(out,"local_shadows","From here to the end of the block '"+v->name+"' means this local, not "+
                          describeEntity(*outer),s.authorId,field,Diagnostic::Warning);
                frames.stack.last().append(v);
            }
            break;
        }
        case Statement::Kind::DefineArray: {
            const auto *v=doc.variable(s.variable);
            if(!v) { issue(out,"unknown_variable","The define block names no array",s.authorId,"variable"); break; }
            if(!variableTypes.contains(s.dataType))
                issue(out,"array_type","A variable or array holds real, integer or string values",s.authorId,"type");
            const bool scalar=s.values.isEmpty();
            if(v->role=="procedure" || v->role=="function") {
                issue(out,"array_name","'"+v->name+"' is a "+v->role+"; an array needs another name (engine error "
                      "2379)",s.authorId,"variable");
                break;
            }
            if(lookup(v->name)!=v) {
                if(v->role=="local")
                    issue(out,"binding_scope","The define block is bound to "+describeEntity(*v)+", which is not in "
                          "scope here; the engine would define a global array named '"+v->name+"'",
                          s.authorId,"variable");
                else issue(out,"binding_shadowed","The define block is bound to the global '"+v->name+"', but here "
                           "the name means "+describeEntity(*lookup(v->name))+", which the engine defines instead",
                           s.authorId,"variable");
            }
            for(int i=0;i<s.values.size();++i) {
                const QString field="value:"+QString::number(i);
                expression(s,s.values[i],field,false);
                if(v->role=="local") {
                    Expressions::Context context; context.where=Expressions::Context::Command;
                    context.allowUnknownSymbols=true;
                    const auto parsed=Expressions::parse(s.values[i],context);
                    if(parsed.expr && !constantExpression(*parsed.expr))
                        issue(out,"array_local_dynamic","A local array's dimension must be a constant here: with a "
                              "size read from a variable or parameter the engine mishandles the array's storage "
                              "(measured: engine error 3209 when the call ends, or 2046 when a later call still sees "
                              "the earlier size). Use a constant size or a global array",s.authorId,field);
                }
            }
            if(!scalar && v->role=="global" && assigned.contains(v->name,Qt::CaseInsensitive) && !arrays.contains(v->authorId))
                issue(out,"array_from_variable","'"+v->name+"' is already an ordinary variable; the engine refuses "
                      "to make it an array (engine error 3289)",s.authorId,"variable");
            if(!scalar && arrays.contains(v->authorId) && arrays.value(v->authorId)!=s.values.size())
                issue(out,"array_redimension","Array '"+v->name+"' was defined with "+
                      QString::number(arrays.value(v->authorId))+" dimension(s); do not resize with a different "
                      "number of dimensions (manual)",s.authorId,"type");
            else if(!scalar) {
                arrays.insert(v->authorId,int(s.values.size()));
                extents.insert(v->authorId,s.values);
                if(s.dataType=="string") stringArrays.insert(v->authorId);
                else stringArrays.remove(v->authorId);
            }
            if(scalar && v->role=="global") {
                assign(s,*v);
                if(s.dataType=="string") strings.insert(v->name.toLower());
                else strings.remove(v->name.toLower());
            }
            break;
        }
        case Statement::Kind::DefineAttribute: {
            if(!elementTypes.contains(s.verb))
                issue(out,"attribute_element","Choose an element type",s.authorId,"element");
            if(s.attribute.trimmed().isEmpty())
                issue(out,"attribute_name","Enter an attribute name",s.authorId,"attribute");
            if(!QStringList{"real","integer","string"}.contains(s.dataType))
                issue(out,"attribute_type","Choose a supported attribute datatype",s.authorId,"type");
            for(int i=0;i<s.values.size();++i)
                expression(s,s.values[i],"value:"+QString::number(i),false);
            declared.append({s.attribute,s.verb,int(s.values.size()),s.dataType});
            break;
        }
        case Statement::Kind::DefineConstraint:
            if(s.attribute.trimmed().isEmpty() || s.expression.trimmed().isEmpty())
                issue(out,"constraint_formula","Enter a constraint name and formula",s.authorId,"expression");
            break;
        case Statement::Kind::Return:
            if(callables.isEmpty())
                issue(out,"return_top_level","Outside a procedure or function, return only ends the current "
                      "top-level command (measured)",s.authorId,"statement",Diagnostic::Warning);
            else if(callables.last()->kind==Statement::Kind::Function && s.expression.trimmed().isEmpty())
                issue(out,"return_value","A function returns a value: 'return' without one leaves the result "
                      "undefined (measured)",s.authorId,"expression");
            else if(callables.last()->kind==Statement::Kind::Procedure && !s.expression.trimmed().isEmpty())
                issue(out,"return_discarded","A procedure has no result; the engine evaluates and discards this "
                      "value (measured)",s.authorId,"expression",Diagnostic::Warning);
            if(!s.expression.trimmed().isEmpty()) expression(s,s.expression,"expression",false);
            break;
        case Statement::Kind::Call: {
            // 21g: matrix_multiply(A, B, C), a built-in command.
            if(s.verb=="builtin") { builtinCall(s); break; }
            const auto *bound=s.callee.isEmpty()?doc.variable(s.variable):nullptr;
            const bool command=(bound && bound->role=="command") || (!s.callee.isEmpty() && s.verb=="command");
            if(command) {
                if(!s.values.isEmpty())
                    issue(out,"command_arguments","A command takes no argument list; a number after it is a repeat "
                          "count",s.authorId,"callee");
                if(!s.condition.trimmed().isEmpty()) expression(s,s.condition,"condition",false);
            }
            if(!s.callee.isEmpty() && command) {
                const auto *symbol=engineSymbol(s.callee);
                if(doc.variableNamed(s.callee))
                    issue(out,"call_engine_shadowed","'"+s.callee+"' is defined by this program; run the program's "
                          "command",s.authorId,"callee");
                else if(!symbol)
                    issue(out,"call_unknown","The engine publishes no command '"+s.callee+"'; an unknown name is "
                          "engine error 2380",s.authorId,"callee",Diagnostic::Warning);
                else if(symbol->kind=="function")
                    issue(out,"call_function","'"+s.callee+"' is a function; it is used in an expression (engine "
                          "error 3988)",s.authorId,"callee");
                else if(symbol->kind!="procedure")
                    issue(out,"call_not_procedure","'"+s.callee+"' is a "+symbol->kind+", not a command",
                          s.authorId,"callee");
            } else if(bound && bound->role=="command") {
                if(!defined.contains(bound->authorId))
                    issue(out,"call_before_definition","Command '"+bound->name+"' runs before its definition ("+
                          where(bound->owner)+"); the engine does not know the name yet (engine error 2380)",
                          s.authorId,"callee");
            } else if(!s.callee.isEmpty()) {
                const auto *symbol=engineSymbol(s.callee);
                if(doc.variableNamed(s.callee))
                    issue(out,"call_engine_shadowed","'"+s.callee+"' is defined by this program; call the program's "
                          "procedure",s.authorId,"callee");
                else if(!symbol)
                    issue(out,"call_unknown","The engine publishes no procedure '"+s.callee+"'; a call of an "
                          "unknown name is engine error 2380",s.authorId,"callee",Diagnostic::Warning);
                else if(symbol->kind=="function")
                    issue(out,"call_function","'"+s.callee+"' is a function; it is used in an expression, not "
                          "called as a command (engine error 3988)",s.authorId,"callee");
                else if(symbol->kind!="procedure")
                    issue(out,"call_not_procedure","'"+s.callee+"' is a "+symbol->kind+", not a procedure",
                          s.authorId,"callee");
                else if(symbol->argumentCount==0)
                    issue(out,"call_ambiguous","The engine publishes '"+s.callee+"' without a distinction "
                          "between a command macro and a zero-argument procedure. This block uses the "
                          "procedure form; Check asks the engine whether name() is accepted",s.authorId,
                          "callee",Diagnostic::Warning);
                else if(symbol->argumentCount>0 && symbol->argumentCount!=s.values.size())
                    issue(out,"call_arity",QString("Procedure '%1' needs %2 argument(s); the call has %3 (engine "
                          "error 2623)").arg(s.callee).arg(symbol->argumentCount).arg(s.values.size()),
                          s.authorId,"callee");
            } else {
                const auto *v=doc.variable(s.variable);
                if(!v) issue(out,"unknown_callable","The call names no procedure",s.authorId,"callee");
                else if(v->role=="function")
                    issue(out,"call_function","'"+v->name+"' is a function; use it in an expression (engine error "
                          "3988)",s.authorId,"callee");
                else if(v->role!="procedure")
                    issue(out,"call_not_procedure","'"+v->name+"' is not a procedure",s.authorId,"callee");
                else if(const auto *first=doc.definitionOf(v->authorId); !first)
                    issue(out,"call_no_definition","Procedure '"+v->name+"' has no definition block",s.authorId,
                          "callee");
                else if(!defined.contains(v->authorId))
                    issue(out,"call_before_definition","Procedure '"+v->name+"' is called before its definition "
                          "(block "+doc.label(first->authorId)+"); the engine does not know the name yet (engine "
                          "error 2380)",s.authorId,"callee");
                else if(current.value(v->authorId) && current.value(v->authorId)->prototype && guarded==0)
                    issue(out,"prototype_without_body","Procedure '"+v->name+"' has only a prototype here; "
                          "execute its body before calling it (engine error 2622)",s.authorId,"callee");
                else if(const auto *def=current.value(v->authorId); def && def->parameters.size()!=s.values.size())
                    issue(out,"call_arity",QString("Procedure '%1' needs %2 argument(s); the call has %3 (engine "
                          "error 2623)").arg(v->name).arg(def->parameters.size()).arg(s.values.size()),
                          s.authorId,"callee");
            }
            for(int i=0;i<s.values.size();++i) expression(s,s.values[i],"value:"+QString::number(i),false);
            break;
        }
        // ---- V12 -----------------------------------------------------------------
        case Statement::Kind::Command: {
            const auto *v=doc.variable(s.variable);
            if(!v || v->role!="command") {
                issue(out,"unknown_callable","The command block names no command",s.authorId,"name");
                break;
            }
            const auto problem=ProgramDocument::declarationNameProblem(v->name,"command");
            if(!problem.isEmpty()) issue(out,"callable_name",problem,s.authorId,"name");
            if(s.spelling=="permanent" && v->name.size()==1)
                issue(out,"permanent_letter","A permanent command needs a multi-character name; single-letter "
                      ":::= redefinitions are cleared by load",s.authorId,"name");
            if(assigned.contains(v->name,Qt::CaseInsensitive) || arrays.contains(v->authorId))
                issue(out,"callable_name","'"+v->name+"' is already a variable when this block is read; it cannot "
                      "become a command (engine error 3899)",s.authorId,"name");
            if(const auto *symbol=engineSymbol(v->name); symbol && symbol->kind!="procedure")
                issue(out,"callable_name","The engine already knows '"+v->name+"' as a "+symbol->kind,
                      s.authorId,"name",Diagnostic::Warning);
            // 21ac3: a definition without braces, `name := command`.  Measured:
            // a name already a variable is ERROR 2376, a single letter 3660.
            if(s.bareCommand()) {
                if(v->name.size()==1)
                    issue(out,"bare_command","A single letter is redefined with :::= and braces (engine error 3660)",
                          s.authorId,"name");
                if(s.body.size()!=1)
                    issue(out,"bare_command",QString("A definition without braces holds exactly one command; it has %1")
                          .arg(s.body.size()),s.authorId,"body");
                else if(const auto problem=ProgramDocument::bareCommandProblem(s.body.first()); !problem.isEmpty())
                    issue(out,"bare_command",problem,s.body.first().authorId,"kind");
            }
            // The body runs only when the command is run; it may run the
            // command itself.
            defined.insert(v->authorId);
            current.insert(v->authorId,&s);
            const int savedLoops=loops,savedRepeats=repeats;
            loops=0; repeats=0;
            ++guarded; ++commandBodies;
            block(s.body);
            --guarded; --commandBodies;
            loops=savedLoops; repeats=savedRepeats;
            break;
        }
        case Statement::Kind::FixNamed: {
            // 21w: FIX_ QUANTITY_NAME_ / FIX_ IDENT_ (an optimizing
            // parameter).  Measured: a method instance or an unknown name is
            // ERROR 2398.
            if(s.verb!="fix" && s.verb!="unfix" && s.verb!="set")
                issue(out,"fix_mode","The block is 'fix', 'unfix' or a quantity role",s.authorId,"verb");
            // Task 52a: `set NAME role` takes a named quantity only (SET_
            // QUANTITY_NAME_); the role is one of four (engine error 1736).
            if(s.verb=="set" && !QStringList{"energy","fixed","conserved","info_only"}.contains(s.spelling))
                issue(out,"quantity_role","The role must be energy, fixed, conserved or info_only (engine error "
                      "1736)",s.authorId,"role");
            const auto name=s.callee.trimmed();
            static const QRegularExpression identifier("^[A-Za-z_][A-Za-z0-9_]*$");
            if(name.isEmpty()) { issue(out,"fix_name","Choose the quantity or parameter",s.authorId,"name"); break; }
            if(!identifier.match(name).hasMatch()) {
                issue(out,"fix_name","'"+name+"' is not a name",s.authorId,"name");
                break;
            }
            static const QStringList words={"vertex","vertices","edge","edges","facet","facets","body","bodies",
                                            "facetedge","facetedges"};
            if(words.contains(name.toLower())) {
                issue(out,"fix_name","'"+name+"' is an element type; use an element operation block to fix "
                      "elements",s.authorId,"name");
                break;
            }
            const auto *symbol=engineSymbol(name);
            if(s.verb=="set") {
                if(symbol && symbol->kind!="quantity")
                    issue(out,"fix_name","'"+name+"' is not a named quantity; only a named quantity takes a role",
                          s.authorId,"name");
                else if(!engine.isEmpty() && !symbol)
                    issue(out,"fix_name","'"+name+"' is not a named quantity the engine knows",s.authorId,"name",
                          Diagnostic::Warning);
                break;
            }
            if(symbol && symbol->kind=="method_instance")
                issue(out,"fix_name","'"+name+"' is a method instance; only a named quantity or an optimizing "
                      "parameter can be fixed (engine error 2398)",s.authorId,"name");
            else if(!engine.isEmpty() && !symbol && !parameters.contains(name,Qt::CaseInsensitive))
                issue(out,"fix_name","'"+name+"' is not a named quantity or parameter the engine knows (engine "
                      "error 2398)",s.authorId,"name",Diagnostic::Warning);
            break;
        }
        case Statement::Kind::Opaque:
            issue(out,"opaque_block","Kept exactly as written: this built-in syntax has no visual editor yet "

                  "(coverage "+(s.coverage.isEmpty()?QString("roundtrip.opaque"):s.coverage)+"); the engine judges "
                  "it when the program is checked or run",s.authorId,"statement",Diagnostic::Warning);
            for(const auto &name: opaqueNames(s.text))
                if(ProgramDocument::variableNameProblem(name).isEmpty() && !opaque.contains(name,Qt::CaseInsensitive))
                    opaque<<name;
            break;
        case Statement::Kind::File: fileCommand(s); break;
        case Statement::Kind::Exec: execCommand(s); break;
        case Statement::Kind::Report: report(s); break;
        case Statement::Kind::GraphicsMenu: menu(s); break;
        case Statement::Kind::Subcommand: subcommand(s); break;
        case Statement::Kind::Runtime: runtime(s); break;
        }
        // 21aa: a redirection of any other command (print and printf check
        // their own above).
        if(!s.redirect.isEmpty() && s.kind!=Statement::Kind::Print && s.kind!=Statement::Kind::Printf) {
            if(!Statement::redirectable(s.kind))
                issue(out,"redirect_kind","This block cannot be redirected",s.authorId,"redirect");
            else {
                output(s);
                if(s.kind==Statement::Kind::Assignment || s.kind==Statement::Kind::SetAttribute)
                    issue(out,"redirect_empty","This command prints nothing: the redirection only creates or empties "
                          "the file (measured)",s.authorId,"redirect",Diagnostic::Warning);
                if(s.kind==Statement::Kind::GraphicsMenu)
                    issue(out,"redirect_menu","The menu's own text goes to the file; its answers are still read from "
                          "the program's next lines (measured)",s.authorId,"redirect",Diagnostic::Warning);
            }
        }
    }

    // ---- 21aa ---------------------------------------------------------------------
    bool logfileNamed=false,keylogfileNamed=false;
    bool inSubcommand=false;

    // The engine error for a numeric argument, by command (src/command.yac).
    static QString numericCode(const QString &verb) {
        static const QHash<QString,QString> codes={
            {"read","2346"},{"load","4373"},{"permload","2544"},{"addload","4544"},{"dump","4374"},
            {"logfile","2338"},{"keylogfile","2419"},{"system","2350"},{"chdir","2352"},{"postscript","3361"},
            {"ooglfile","2339"},{"binary_off_file","4339"},{"exec","2351"}};
        return codes.value(verb);
    }
    // A string argument (a file, directory or command text).
    void stringArgument(const Statement &s,const QString &verb,const QString &what) {
        expression(s,s.expression,"expression",true);
        if(valueType(s.expression)==Expressions::ValueType::Numeric)
            issue(out,"file_target",verb+" names its "+what+" with a text: a quoted name, a string variable or "
                  "sprintf (engine error "+numericCode(verb)+")",s.authorId,"expression");
    }
    // The decoded text of a quoted literal target, or nothing.
    std::optional<QString> literal(const QString &text) const {
        const auto parsed=Expressions::parse(text.trimmed());
        if(!parsed.expr || parsed.expr->kind!=Expressions::Kind::String) return std::nullopt;
        return Expressions::decodeString(parsed.expr->text);
    }
    void fileCommand(const Statement &s) {
        if(!ProgramDocument::fileVerbs().contains(s.verb)) {
            issue(out,"file_verb","Choose the file command",s.authorId,"verb");
            return;
        }
        const bool toggle=(s.verb=="logfile" || s.verb=="keylogfile") && !s.spelling.isEmpty();
        if(toggle && s.spelling!="off" && s.spelling!="on")
            issue(out,"file_toggle",s.verb+" takes on or off",s.authorId,"verb");
        if(s.verb=="shell") {
            issue(out,"file_shell","shell starts an interactive system shell that reads the engine's own input "
                  "(measured on the CLI: the rest of the input went to the shell and the program never resumed); "
                  "use system with the command to run",s.authorId,"verb");
            return;
        }
        if(s.expression.trimmed().isEmpty() && !toggle) {
            if(s.verb=="read")
                issue(out,"file_bare","read without a file name does nothing (measured)",s.authorId,"expression",
                      Diagnostic::Warning);
            else if(s.verb=="logfile" || s.verb=="keylogfile") {
                if(!(s.verb=="logfile"?logfileNamed:keylogfileNamed))
                    issue(out,"file_log_unnamed",s.verb+" without a file name resumes the last named log; with none "
                          "it is engine ERROR 2206 (missing log file name)",s.authorId,"expression");
            } else if(s.verb!="dump")
                issue(out,"file_target",QString("The %1 block names no %2 (engine error %3)").arg(s.verb,
                      s.verb=="system"?"command":s.verb=="chdir"?"directory":"file",numericCode(s.verb)),
                      s.authorId,"expression");
        } else if(!toggle) {
            const QString what=s.verb=="system"?"command":s.verb=="chdir"?"directory":"file";
            stringArgument(s,s.verb,what);
            if(const auto text=literal(s.expression); text && s.verb=="chdir" && text->endsWith('\\'))
                issue(out,"file_backslash","A directory name ending in a backslash escapes the closing quote; use "
                      "'/' as the separator",s.authorId,"expression");
        }
        if(s.verb=="logfile" && !s.expression.trimmed().isEmpty()) logfileNamed=true;
        if(s.verb=="keylogfile" && !s.expression.trimmed().isEmpty()) keylogfileNamed=true;
        if(toggle && s.spelling=="on" && !(s.verb=="logfile"?logfileNamed:keylogfileNamed))
            issue(out,"file_log_unnamed",s.verb+" on resumes the last named log; with none it is engine ERROR 2206 "
                  "(missing log file name)",s.authorId,"verb");
        if(s.verb=="permload")
            issue(out,"file_permload","permload is refused whenever a program runs it: every use measured on this "
                  "engine, from a program file, a permanent command or the prompt, is ERROR 3364 (calling permload "
                  "in non-permanent command) and loads nothing. Use load as the program's last block",
                  s.authorId,"verb");
        if(s.verb=="load") {
            if(inSubcommand)
                issue(out,"file_load_subcommand","load inside a subcommand is only a warning (engine 3634, can't "
                      "reload in a subcommand): no datafile is loaded",s.authorId,"verb");
            else issue(out,"file_load",ProgramDocument::fileEffect(s),s.authorId,"verb",Diagnostic::Warning);
        }
        if(s.verb=="system")
            issue(out,"file_system","system runs the command in the system shell (cmd.exe on Windows) with every "
                  "side effect of that command",s.authorId,"expression",Diagnostic::Warning);
        if(s.verb=="chdir")
            issue(out,"file_chdir","chdir changes the engine's working directory for the rest of the session; "
                  "later relative file names resolve there",s.authorId,"expression",Diagnostic::Warning);
        if(s.verb=="keylogfile" && !toggle)
            issue(out,"file_keylog","keylogfile records typed input only: the commands of this program are not "
                  "recorded (measured: the file stays empty)",s.authorId,"verb",Diagnostic::Warning);
    }
    // 21ac1: a built-in runtime command form.
    void runtime(const Statement &s) {
        const auto *command=ProgramDocument::runtimeCommand(s.verb);
        if(!command) {
            issue(out,"runtime_verb","Choose the runtime command",s.authorId,"verb");
            return;
        }
        const auto count=s.condition.trimmed();
        if(command->argument=="count" && count.isEmpty())
            issue(out,"runtime_count",s.verb+" needs a repeat count here (a bare "+s.verb+" is Refine whole mesh)",
                  s.authorId,"condition");
        if(!count.isEmpty()) {
            if(command->argument!="count" && command->argument!="repeat")
                issue(out,"runtime_count",s.verb+" takes no repeat count",s.authorId,"condition");
            else expression(s,s.condition,"condition",false);
        }
        if(!s.spelling.isEmpty() && (command->argument!="state" || (s.spelling!="on" && s.spelling!="off")))
            issue(out,"runtime_state","Choose on, off or the bare form",s.authorId,"toggle");
        // A single letter the program redefines runs that definition instead.
        if(s.verb.size()==1)
            if(const auto *v=doc.variableNamed(s.verb); v && v->role=="command")
                issue(out,"runtime_redefined","This program redefines '"+s.verb+"' (block "+doc.label(v->owner)+
                      "); the bare letter runs that definition, not the built-in command",s.authorId,"verb",
                      Diagnostic::Warning);
    }
    void execCommand(const Statement &s) {
        if(s.expression.trimmed().isEmpty()) {
            issue(out,"exec_target","The exec block has no command text (engine error 2351)",s.authorId,"expression");
            return;
        }
        stringArgument(s,s.verb.isEmpty()?QString("exec"):s.verb,"command");
        if(s.verb=="task_exec") {
            if(s.condition.trimmed().isEmpty())
                issue(out,"parallel_task","Name the task number",s.authorId,"task");
            else {
                expression(s,s.condition,"task",false);
                if(s.condition.trimmed()!="0")
                    issue(out,"parallel_capability","This engine has no MPI tasks. Only task 0 is available "
                          "(engine error 3169)",s.authorId,"task");
            }
        }
        // A literal text is read here as the engine will read it.
        if(const auto text=literal(s.expression)) {
            const auto inner=importProgramText(text->toUtf8());
            if(!inner.valid) {
                const auto message=inner.diagnostics.isEmpty()?QString("it is not a command"):
                                   inner.diagnostics.first().message;
                issue(out,"exec_text","The exec text is not a valid command: "+message+" (the engine reports a "
                      "syntax error and ends the program, measured)",s.authorId,"expression");
            }
            if(text->contains('\n'))
                issue(out,"exec_newline","The exec text is one command line; a newline inside it is engine error "
                      "2333 (separate commands with ';')",s.authorId,"expression");
            // The text runs outside this block's scope (measured 2381).
            for(const auto &name: opaqueNames(*text))
                if(const auto *v=lookup(name); v && (v->role=="local" || v->role=="parameter"))
                    issue(out,"exec_scope","The exec text uses "+describeEntity(*v)+", which it cannot see: exec "
                          "runs the text as a new command with only global names (engine error 2381, measured)",
                          s.authorId,"expression");
        }
    }
    void report(const Statement &s) {
        if(!ProgramDocument::reportVerbs().contains(s.verb)) {
            issue(out,"report_verb","Choose the report",s.authorId,"verb");
            return;
        }
        if(s.verb=="constraint" || s.verb=="boundary") {
            if(s.expression.trimmed().isEmpty())
                issue(out,"report_argument","Name the "+s.verb+" by number or name",s.authorId,"expression");
            else expression(s,s.expression,"expression",false);
        }
        if((s.verb=="quantity" || s.verb=="method_instance") && s.callee.trimmed().isEmpty())
            issue(out,"report_argument","Name the "+QString(s.verb=="quantity"?"quantity":"method instance")+
                  " (an unknown name is engine error 1899)",s.authorId,"name");
        if(s.verb=="quantity" || s.verb=="method_instance")
            if(const auto *symbol=engineSymbol(s.callee.trimmed()); !engine.isEmpty() &&
               (!symbol || symbol->kind!=s.verb))
                issue(out,"report_argument","'"+s.callee.trimmed()+"' is not a "+
                      QString(s.verb=="quantity"?"quantity":"method instance")+" the engine knows (engine error "
                      "1899)",s.authorId,"name",Diagnostic::Warning);
    }
    void menu(const Statement &s) {
        static const QStringList choices={"0","1","2","3","4","5","6","7"};
        if(depth>0 && !inSubcommand)
            issue(out,"menu_nested","The menu reads its answers from the input lines after the whole enclosing "
                  "command, not from the next lines of this block (measured); put it at the top level",
                  s.authorId,"statement");
        if(!choices.contains(s.verb)) {
            issue(out,"menu_choice","Choose a graphics format (0 cancels)",s.authorId,"verb");
            return;
        }
        if(s.spelling=="numbered" && s.verb=="0")
            issue(out,"menu_choice","P 0 is not a menu choice; use a format number",s.authorId,"verb");
        const auto prompts=ProgramDocument::menuPrompts(s.verb);
        if(s.values.size()!=prompts.size())
            issue(out,"menu_answers",QString("Choice %1 asks %2 question(s) after the choice; the block gives %3 "
                  "answer(s). A missing answer takes the program's next line, an extra one runs as a command")
                  .arg(s.verb).arg(prompts.size()).arg(s.values.size()),s.authorId,"values");
        for(int i=0;i<s.values.size();++i) {
            const auto answer=s.values[i];
            const QString field="value:"+QString::number(i);
            if(answer.contains('\n') || answer.contains('\r'))
                issue(out,"menu_answer","An answer is one line",s.authorId,field);
            else if(answer.trimmed().isEmpty())
                issue(out,"menu_answer","An answer is empty",s.authorId,field);
            if(s.verb=="3" && i<2 && !QStringList{"y","n"}.contains(answer.trimmed().toLower()))
                issue(out,"menu_answer","Answer y or n",s.authorId,field);
            if(s.verb=="3" && i==2 && !QStringList{"i","o","n"}.contains(answer.trimmed().toLower()))
                issue(out,"menu_answer","Answer i (ids), o (originals) or n (none)",s.authorId,field);
            // src/filgraph.c, src/softimag.c: the answered name's buffer.
            if(i+1==prompts.size() && answer.toUtf8().size()>(s.verb=="5"?95:195))
                issue(out,"menu_answer",QString("The engine reads the file name into %1 bytes; this one has %2")
                      .arg(s.verb=="5"?100:200).arg(answer.toUtf8().size()),s.authorId,field);
        }
        for(const auto &v: doc.variables)
            if(v.role=="command" && v.name=="P")
                issue(out,"menu_redefined","This program redefines P, so the line runs its command instead of the "
                      "menu and the answers run as commands (measured)",s.authorId,"statement");
        issue(out,"menu_plan",ProgramDocument::fileEffect(s),s.authorId,"statement",Diagnostic::Warning);
    }
    void subcommand(const Statement &s) {
        if(depth>0 && !inSubcommand)
            issue(out,"subcommand_nested","A subcommand reads its commands from the input lines after the whole "
                  "enclosing command (measured); put it at the top level",s.authorId,"statement");
        if(s.body.isEmpty())
            issue(out,"empty_body","The subcommand runs no commands",s.authorId,"body",Diagnostic::Warning);
        issue(out,"subcommand_error","An error inside a subcommand leaves the engine at its Subcommand prompt "
              "waiting for typed input; the rest of the program does not run (measured)",s.authorId,"statement",
              Diagnostic::Warning);
        // Each command is read at the nested prompt like a top-level line.
        const int savedDepth=depth;
        const bool saved=inSubcommand;
        depth=-1; inSubcommand=true;
        body(s.body);
        depth=savedDepth; inSubcommand=saved;
    }
    // A backquoted assignment, checked against the 2.70a CLI.
    void backquote(const Statement &s) {
        if(!ordinaryAssignOperators.contains(s.assignOperator))
            issue(out,"backquote_operator","Backquoted commands require an ordinary assignment operator ("+
                  ordinaryAssignOperators.join(" ")+")",s.authorId,"operator");
        if(stringValued(s.expression))
            issue(out,"backquote_text","The value after backquoted commands must be a number (engine ERROR 3805)",
                  s.authorId,"expression");
        for(const auto &part: s.init)
            if(part.isCompound() || part.kind==Statement::Kind::GraphicsMenu ||
               part.kind==Statement::Kind::Subcommand || part.kind==Statement::Kind::Opaque)
                issue(out,"backquote_command","Backquoted commands are simple one-line commands",part.authorId,
                      "statement");
        frames.stack.append(QVector<const ProgramVariable *>());
        ++depth;
        for(const auto &part: s.init) statement(part);
        --depth;
        frames.stack.removeLast();
    }
};

}

QList<Diagnostic> ProgramDocument::validate(const QStringList &modelParameters,
                                            const QVector<EngineSymbol> &engineSymbols,
                                            const QString &representation) const
{
    QList<Diagnostic> result;
    if(!isAuthorId(authorId)) issue(result,"invalid_id","The program has no valid AuthorId");
    QSet<QString> ids,names;
    for(const auto &v: variables) {
        if(!isAuthorId(v.authorId) || ids.contains(v.authorId))
            issue(result,"invalid_id","Variable '"+v.name+"' has a missing or duplicate AuthorId",v.authorId);
        ids.insert(v.authorId);
        const bool global=globalRole(v.role);
        const auto problem=v.role=="global"?variableNameProblem(v.name):declarationNameProblem(v.name,v.role);
        if(!problem.isEmpty()) issue(result,"variable_name",problem,v.authorId,"name");
        if(!QStringList({"global","local","parameter","procedure","function","command"}).contains(v.role))
            issue(result,"variable_role","'"+v.name+"' has an unknown role '"+v.role+"'",v.authorId,"name");
        if(global) {
            if(names.contains(v.name.toLower()))
                issue(result,"duplicate_variable","Two variables, arrays or callables are named '"+v.name+
                      "' (a redefinition binds the same entity)",v.authorId,"name");
            names.insert(v.name.toLower());
        }
        if(v.role=="global" && modelParameters.contains(v.name,Qt::CaseInsensitive))
            issue(result,"assigns_parameter","'"+v.name+"' is a model parameter; assigning it changes the "
                  "parameter's value in the simulation",v.authorId,"name",Diagnostic::Warning);
        if(callableRole(v.role) && modelParameters.contains(v.name,Qt::CaseInsensitive))
            issue(result,"callable_name","'"+v.name+"' is a model parameter; the definition needs a new name",
                  v.authorId,"name");
    }

    Checker checker(*this,modelParameters,engineSymbols,result);
    checker.simplex=representation.compare("simplex",Qt::CaseInsensitive)==0;
    checker.representation=representation.toLower();
    QSet<QString> statementIds;
    walk(statements,[&](const Statement &s) {
        if(!isAuthorId(s.authorId) || statementIds.contains(s.authorId))
            issue(result,"invalid_id","A block has a missing or duplicate AuthorId",s.authorId);
        statementIds.insert(s.authorId);
        if(s.kind==Statement::Kind::Foreach && !s.selector.binding.isEmpty())
            checker.bindings.insert(s.selector.binding.toLower());
        if((s.kind==Statement::Kind::SetAttribute || s.kind==Statement::Kind::ElementVerb) &&
                !s.selector.binding.isEmpty())
            checker.bindings.insert(s.selector.binding.toLower());
    });
    for(const auto &v: variables)
        if(v.role=="global" && checker.bindings.contains(v.name.toLower()))
            issue(result,"variable_binding","Variable '"+v.name+"' has the same name as a generated element; "
                  "Evolver refuses the element name once the variable exists (engine error 1893) and reads the "
                  "variable as the element inside the loop",v.authorId,"name");
    checker.body(statements);

    for(const auto &v: variables) {
        if(v.role!="global") continue;
        bool used=false;
        walk(statements,[&](const Statement &s) {
            used|=(s.kind==Statement::Kind::Assignment || s.kind==Statement::Kind::DefineArray) && s.variable==v.authorId;
        });
        if(!used) issue(result,"unassigned_variable","Variable '"+v.name+"' is never assigned",v.authorId,"name",
                        Diagnostic::Warning);
    }
    return result;
}

// ---- emission ----------------------------------------------------------------------

namespace {

struct Emitter {
    const ProgramDocument &doc;
    ProgramEmission &e;
    int line;

    void append(const QString &text) { e.source.append(text.toUtf8()); }

    // Record `value`'s bytes inside the line that starts at `lineBegin`,
    // searching from character `from` of `text`.  Returns the character
    // offset just after it (or `from` when absent).
    int field(const AuthorId &id,const QString &role,const QString &text,qsizetype lineBegin,int prefix,
              const QString &value,int from) {
        const auto valueText=value.trimmed();
        if(valueText.isEmpty()) return from;
        const int at=text.indexOf(valueText,from);
        if(at<0) return from;
        const auto begin=lineBegin+prefix+text.left(at).toUtf8().size();
        e.fields.append({id,role,begin,begin+valueText.toUtf8().size(),line});
        return at+int(valueText.size());
    }

    // 21v: the index of each step of a Path selector ("step_index:i").
    int stepFields(const Statement &s,const QString &text,qsizetype lineBegin,int prefix,int from) {
        const auto &sel=s.selector;
        if(sel.source!=ElementSelector::Source::Path) return from;
        int next=from;
        for(int i=0;i<sel.steps.size();++i) {
            const auto &step=sel.steps[i];
            if(step.index.trimmed().isEmpty()) continue;
            const int open=text.indexOf(step.element+"[",next);
            if(open<0) break;
            next=field(s.authorId,"step_index:"+QString::number(i),text,lineBegin,prefix,step.index.trimmed(),
                       open+int(step.element.size())+1);
        }
        return next;
    }

    void selectorFields(const Statement &s,const QString &text,qsizetype lineBegin,int prefix,int from) {
        const auto &sel=s.selector;
        const auto generator=doc.selectorSource(sel,false);
        const int at=text.indexOf(generator,from);
        if(at>=0) {
            const auto begin=lineBegin+prefix+text.left(at).toUtf8().size();
            e.fields.append({s.authorId,"selector",begin,begin+generator.toUtf8().size(),line});
        }
        int next=at>=0?at:from;
        if(sel.source==ElementSelector::Source::Index) next=field(s.authorId,"index",text,lineBegin,prefix,sel.index,next);
        next=stepFields(s,text,lineBegin,prefix,next);
        if(!sel.binding.isEmpty() && sel.source!=ElementSelector::Source::Bound && at>=0) {
            // The generator text ends with " <binding>".
            const int b=at+int(generator.size()-sel.binding.size());
            const auto begin=lineBegin+prefix+text.left(b).toUtf8().size();
            e.fields.append({s.authorId,"binding",begin,begin+sel.binding.toUtf8().size(),line});
            next=b+int(sel.binding.size());
        }
        if(!sel.where.trimmed().isEmpty()) {
            const int w=text.indexOf(" where ",next);
            if(w>=0) field(s.authorId,"where",text,lineBegin,prefix,sel.where,w+7);
        }
    }

    // One emitted line owned by `id`, with its fields.
    void simpleFields(const Statement &s,const QString &text,qsizetype lineBegin,int prefix) {
        switch(s.kind) {
        case Statement::Kind::Action: {
            e.fields.append({s.authorId,"action",lineBegin+prefix,lineBegin+prefix+text.toUtf8().size(),line});
            if(const auto *spec=Actions::find(s.actionId))
                for(const auto &p: spec->parameters)
                    if(Actions::applies(p,s.arguments) && !s.arguments.value(p.id).trimmed().isEmpty())
                        field(s.authorId,"argument:"+p.id,text,lineBegin,prefix,
                              Actions::substitute(p,s.arguments.value(p.id)),0);
            break;
        }
        case Statement::Kind::Assignment: {
            const auto *v=doc.variable(s.variable);
            int at=field(s.authorId,"variable",text,lineBegin,prefix,
                         s.attributeTarget()?s.callee:!s.internal.isEmpty()?s.internal:v?v->name:QString(),0);
            if(s.attributeTarget()) at=field(s.authorId,"attribute",text,lineBegin,prefix,s.attribute,at);
            for(int i=0;i<s.indices.size();++i)
                at=field(s.authorId,"index:"+QString::number(i),text,lineBegin,prefix,s.indices[i],at);
            at=field(s.authorId,"operator",text,lineBegin,prefix,s.assignOperator,at);
            // 21aa: each backquoted command's text, then the value after "`, ".
            if(!s.init.isEmpty()) {
                for(const auto &part: s.init) {
                    QString problem;
                    const auto partText=doc.statementSource(part,&problem);
                    const int where=partText.isEmpty()?-1:int(text.indexOf(partText,at));
                    if(where<0) continue;
                    const auto b=lineBegin+prefix+text.left(where).toUtf8().size();
                    e.fields.append({part.authorId,"init",b,b+partText.toUtf8().size(),line});
                    at=where+int(partText.size());
                }
                const int close=text.indexOf("`, ",at);
                if(close>=0) at=close+3;
            }
            field(s.authorId,"expression",text,lineBegin,prefix,s.expression,at);
            break;
        }
        case Statement::Kind::Local: {
            const auto *v=doc.variable(s.variable);
            int at=field(s.authorId,"variable",text,lineBegin,prefix,v?v->name:QString(),6);
            for(int i=0;i<s.parameters.size();++i) {
                const auto *next=doc.variable(s.parameters[i]);
                at=field(s.authorId,"local:"+QString::number(i),text,lineBegin,prefix,
                         next?next->name:QString(),at);
            }
            break;
        }
        case Statement::Kind::DefineArray: {
            const auto *v=doc.variable(s.variable);
            int at=field(s.authorId,"variable",text,lineBegin,prefix,v?v->name:QString(),7);
            at=field(s.authorId,"type",text,lineBegin,prefix,s.dataType,at);
            for(int i=0;i<s.values.size();++i)
                at=field(s.authorId,"value:"+QString::number(i),text,lineBegin,prefix,s.values[i],at);
            break;
        }
        case Statement::Kind::DefineAttribute: {
            int at=field(s.authorId,"element",text,lineBegin,prefix,s.verb,7);
            at=field(s.authorId,"attribute",text,lineBegin,prefix,s.attribute,at);
            at=field(s.authorId,"type",text,lineBegin,prefix,s.dataType,at);
            for(int i=0;i<s.values.size();++i)
                at=field(s.authorId,"value:"+QString::number(i),text,lineBegin,prefix,s.values[i],at);
            break;
        }
        case Statement::Kind::DefineConstraint:
            field(s.authorId,"attribute",text,lineBegin,prefix,s.attribute,18);
            field(s.authorId,"expression",text,lineBegin,prefix,s.expression,text.indexOf("formula:")+8);
            break;
        case Statement::Kind::Return:
            field(s.authorId,"expression",text,lineBegin,prefix,s.expression,6);
            break;
        case Statement::Kind::Call: {
            const auto *v=doc.variable(s.variable);
            int at=field(s.authorId,"callee",text,lineBegin,prefix,s.callee.isEmpty()?(v?v->name:QString()):s.callee,0);
            for(int i=0;i<s.values.size();++i)
                at=field(s.authorId,"value:"+QString::number(i),text,lineBegin,prefix,s.values[i],at);
            if(!s.condition.trimmed().isEmpty()) field(s.authorId,"condition",text,lineBegin,prefix,s.condition,at);
            break;
        }
        case Statement::Kind::Print:
        case Statement::Kind::Printf: {
            int at=0;
            if(s.kind==Statement::Kind::Print) at=field(s.authorId,"expression",text,lineBegin,prefix,s.expression,5);
            else {
                const QString verb=s.verb.isEmpty()?QString("printf"):s.verb;
                field(s.authorId,"verb",text,lineBegin,prefix,verb,0);
                at=field(s.authorId,"format",text,lineBegin,prefix,s.format,int(verb.size())+2);
                for(int i=0;i<s.values.size();++i)
                    at=field(s.authorId,"value:"+QString::number(i),text,lineBegin,prefix,s.values[i],at);
            }
            // 21z: the redirection after the command.
            if(!s.redirect.isEmpty()) {
                at=field(s.authorId,"redirect",text,lineBegin,prefix,s.redirect,at);
                field(s.authorId,"target",text,lineBegin,prefix,s.target,at);
            }
            break;
        }
        case Statement::Kind::Quit:
            field(s.authorId,"verb",text,lineBegin,prefix,s.verb,0);
            break;
        case Statement::Kind::SetAttribute: {
            field(s.authorId,"verb",text,lineBegin,prefix,s.verb,0);
            selectorFields(s,text,lineBegin,prefix,s.verb.size());
            const auto generator=doc.selectorSource(s.selector,false);
            int at=field(s.authorId,"attribute",text,lineBegin,prefix," "+s.attribute,
                         text.indexOf(generator)+int(generator.size()));
            for(int i=0;i<s.attributeIndices.size();++i)
                at=field(s.authorId,"attribute_index:"+QString::number(i),text,lineBegin,prefix,
                         s.attributeIndices[i].trimmed(),at);
            if(!s.callee.trimmed().isEmpty()) at=field(s.authorId,"name",text,lineBegin,prefix,s.callee.trimmed(),at);
            field(s.authorId,"expression",text,lineBegin,prefix,s.expression,at);
            break;
        }
        case Statement::Kind::ElementAssign: {
            ElementSelector target=s.selector; target.binding.clear(); target.where.clear();
            const auto generator=doc.selectorSource(target,false);
            e.fields.append({s.authorId,"selector",lineBegin+prefix,
                             lineBegin+prefix+generator.toUtf8().size(),line});
            if(s.selector.source==ElementSelector::Source::Index)
                field(s.authorId,"index",text,lineBegin,prefix,s.selector.index,0);
            stepFields(s,text,lineBegin,prefix,0);
            int at=field(s.authorId,"attribute",text,lineBegin,prefix,"."+s.attribute,int(generator.size()));
            for(int i=0;i<s.attributeIndices.size();++i)
                at=field(s.authorId,"attribute_index:"+QString::number(i),text,lineBegin,prefix,
                         s.attributeIndices[i].trimmed(),at);
            at=field(s.authorId,"operator",text,lineBegin,prefix,s.assignOperator,at);
            field(s.authorId,"expression",text,lineBegin,prefix,s.expression,at);
            break;
        }
        case Statement::Kind::ElementVerb:
            field(s.authorId,"verb",text,lineBegin,prefix,s.verb,0);
            selectorFields(s,text,lineBegin,prefix,s.verb.size());
            if(s.verb=="histogram" || s.verb=="loghistogram")
                field(s.authorId,"expression",text,lineBegin,prefix,s.expression.trimmed(),
                      text.lastIndexOf(", "+s.expression.trimmed()+")")+2);
            break;
        case Statement::Kind::Break:
        case Statement::Kind::Continue:
            if(s.levels!=1) field(s.authorId,"levels",text,lineBegin,prefix,QString::number(s.levels),0);
            break;
        case Statement::Kind::FixNamed: {
            const int at=field(s.authorId,"verb",text,lineBegin,prefix,s.verb,0);
            const int named=field(s.authorId,"name",text,lineBegin,prefix,s.callee.trimmed(),at);
            if(s.verb=="set") field(s.authorId,"role",text,lineBegin,prefix,s.spelling,named);
            break;
        }
        // 21aa
        case Statement::Kind::File: {
            const int at=field(s.authorId,"verb",text,lineBegin,prefix,s.verb,0);
            if(!s.spelling.isEmpty()) field(s.authorId,"toggle",text,lineBegin,prefix,s.spelling,at);
            else field(s.authorId,"expression",text,lineBegin,prefix,s.expression,at);
            break;
        }
        case Statement::Kind::Exec:
            if(s.verb=="task_exec") {
                const int at=field(s.authorId,"task",text,lineBegin,prefix,s.condition,9);
                field(s.authorId,"expression",text,lineBegin,prefix,s.expression,at+1);
            } else
                field(s.authorId,"expression",text,lineBegin,prefix,s.expression,
                      s.verb=="parallel_exec"?13:5);
            break;
        case Statement::Kind::Report: {
            const int at=field(s.authorId,"verb",text,lineBegin,prefix,s.verb,5);
            if(!s.expression.trimmed().isEmpty()) field(s.authorId,"expression",text,lineBegin,prefix,s.expression,at);
            if(!s.callee.trimmed().isEmpty()) field(s.authorId,"name",text,lineBegin,prefix,s.callee,at);
            break;
        }
        case Statement::Kind::GraphicsMenu:
            if(s.spelling=="numbered") field(s.authorId,"verb",text,lineBegin,prefix,s.verb,1);
            break;
        case Statement::Kind::Runtime: {   // 21ac1
            const int at=field(s.authorId,"verb",text,lineBegin,prefix,s.verb,0);
            if(!s.condition.trimmed().isEmpty()) field(s.authorId,"condition",text,lineBegin,prefix,s.condition,at);
            else if(!s.spelling.isEmpty()) field(s.authorId,"toggle",text,lineBegin,prefix,s.spelling,at);
            break;
        }

        default: break;
        }
        // 21aa: the redirection after any other command.
        if(!s.redirect.isEmpty() && s.kind!=Statement::Kind::Print && s.kind!=Statement::Kind::Printf) {
            const auto tail=" "+s.redirect+" "+s.target.trimmed();
            const int at=text.lastIndexOf(tail);
            if(at>=0) {
                field(s.authorId,"redirect",text,lineBegin,prefix,s.redirect,at);
                field(s.authorId,"target",text,lineBegin,prefix,s.target,at+1+int(s.redirect.size()));
            }
        }
    }

    // 21aa: a graphics menu's answer lines follow its P line exactly as the
    // prompts read them: no indentation, terminator or AuthorId comment.
    void answers(const Statement &s) {
        QStringList lines;
        if(s.spelling!="numbered") lines<<s.verb;
        lines<<QStringList(s.values.begin(),s.values.end());
        for(int i=0;i<lines.size();++i) {
            const auto begin=e.source.size();
            append(lines[i]);
            const QString role=s.spelling!="numbered" && i==0?"verb":"value:"+QString::number(s.spelling!="numbered"?i-1:i);
            if(!lines[i].isEmpty()) e.fields.append({s.authorId,role,begin,e.source.size(),line});
            append("\n");
            e.spans.append({s.authorId,"answer",begin,e.source.size(),line});
            ++line;
        }
    }

    void writeLine(const AuthorId &id,const QString &role,int depth,const QString &text,const QString &terminator,
                   const Statement *fieldsOf) {
        const auto begin=e.source.size();
        const QString indent(depth*2,' ');
        append(indent+text+terminator);
        if(fieldsOf) simpleFields(*fieldsOf,text,begin,indent.toUtf8().size());
        // 21aa: backquoted commands share their assignment's line, so their
        // AuthorIds ride on its comment as a for loop's parts do.
        QString ids=id;
        if(fieldsOf && fieldsOf->kind==Statement::Kind::Assignment)
            for(const auto &part: fieldsOf->init) ids+=" init "+part.authorId;
        append("  // @author "+ids+"\n");
        e.spans.append({id,role,begin,e.source.size(),line});
        ++line;
    }

    // `lines`: the commands are read one line each at a prompt (a
    // subcommand's), like the top level: no terminator, no separator.
    void list(const QVector<Statement> &statements,int depth,bool lines=false) {
        for(const auto &s: statements) block(s,depth,lines);
    }

    // V12: an opaque block's exact text, which may span lines; every line it
    // covers is the block's statement line and the AuthorId comment follows
    // its last line.
    void opaque(const Statement &s,int depth,const QString &terminator) {
        const auto lines=s.text.split('\n');
        const QString indent(depth*2,' ');
        for(int i=0;i<lines.size();++i) {
            const auto begin=e.source.size();
            append((i==0?indent:QString())+lines[i]);
            if(i+1<lines.size()) {
                append("\n");
                e.spans.append({s.authorId,"statement",begin,e.source.size(),line});
                ++line;
            } else {
                append(terminator+"  // @author "+s.authorId+"\n");
                e.spans.append({s.authorId,"statement",begin,e.source.size(),line});
                ++line;
            }
        }
    }

    void block(const Statement &s,int depth,bool lines=false) {
        const bool top=depth==0;
        const QString terminator=top || lines?QString():QString(";");
        QString error;
        const auto text=doc.statementSource(s,&error);
        if(s.kind==Statement::Kind::Opaque && !text.isEmpty()) {
            opaque(s,depth,terminator);
        } else if(s.bareCommand() && !text.isEmpty()) {
            // 21ac3: `name := command` on one line, the command's fields and
            // AuthorId on it too.
            const auto begin=e.source.size();
            const QString indent(depth*2,' ');
            append(indent+text+terminator);
            const int prefix=indent.toUtf8().size();
            const auto *v=doc.variable(s.variable);
            field(s.authorId,"name",text,begin,prefix,v?v->name:QString(),0);
            const auto &inner=s.body.first();
            QString problem;
            const auto innerText=doc.statementSource(inner,&problem);
            const auto head=text.left(text.size()-innerText.size());
            simpleFields(inner,innerText,begin,prefix+int(head.toUtf8().size()));
            append("  // @author "+s.authorId+" body "+inner.authorId+"\n");
            e.spans.append({s.authorId,"statement",begin,e.source.size(),line});
            ++line;
        } else if(s.kind==Statement::Kind::GraphicsMenu && !text.isEmpty()) {
            // 21aa: the P line, then its answers.
            writeLine(s.authorId,"statement",depth,text,QString(),&s);
            answers(s);
        } else if(!s.isCompound()) {
            if(text.isEmpty()) writeLine(s.authorId,"statement",depth,"// incomplete block: "+error,QString(),nullptr);
            else writeLine(s.authorId,"statement",depth,text,terminator,&s);
        } else {
            // Header.  The opening brace keeps the parser reading the lines
            // that follow as one command (src/lexyy.c yywrap, brace_depth).
            if(text.isEmpty()) {
                // An incomplete header still opens a brace so the inner blocks
                // keep their structure; Check and Run are blocked anyway.
                writeLine(s.authorId,"statement",depth,"{ // incomplete block: "+error,QString(),nullptr);
            } else {
                const auto begin=e.source.size();
                const QString indent(depth*2,' ');
                append(indent+text);
                const int prefix=indent.toUtf8().size();
                switch(s.kind) {
                case Statement::Kind::If:
                case Statement::Kind::While:
                    field(s.authorId,"condition",text,begin,prefix,s.condition,3);
                    break;
                case Statement::Kind::For: {
                    int at=6;
                    QString problem;
                    if(!s.init.isEmpty()) {
                        const auto part=doc.statementSource(s.init.first(),&problem);
                        const int where=text.indexOf(part,at);
                        if(where>=0) {
                            const auto b=begin+prefix+text.left(where).toUtf8().size();
                            e.fields.append({s.init.first().authorId,"init",b,b+part.toUtf8().size(),line});
                            at=where+int(part.size());
                        }
                    }
                    at=field(s.authorId,"condition",text,begin,prefix,s.condition,text.indexOf(';',at));
                    if(!s.step.isEmpty()) {
                        const auto part=doc.statementSource(s.step.first(),&problem);
                        const int where=text.indexOf(part,text.indexOf(';',at));
                        if(where>=0) {
                            const auto b=begin+prefix+text.left(where).toUtf8().size();
                            e.fields.append({s.step.first().authorId,"step",b,b+part.toUtf8().size(),line});
                        }
                    }
                    break;
                }
                case Statement::Kind::Foreach:
                    selectorFields(s,text,begin,prefix,7);
                    break;
                case Statement::Kind::Command: {
                    const auto *v=doc.variable(s.variable);
                    field(s.authorId,"name",text,begin,prefix,v?v->name:QString(),0);
                    break;
                }
                case Statement::Kind::Procedure:
                case Statement::Kind::Function: {
                    int at=s.kind==Statement::Kind::Function?9:10;
                    if(s.kind==Statement::Kind::Function)
                        at=field(s.authorId,"return_type",text,begin,prefix,s.dataType,at);
                    const auto *v=doc.variable(s.variable);
                    at=field(s.authorId,"name",text,begin,prefix,v?v->name:QString(),at);
                    for(int i=0;i<s.parameters.size();++i) {
                        const auto *p=doc.variable(s.parameters[i]);
                        if(!p) continue;
                        // "type name": the span covers the name.
                        at=field(s.authorId,"parameter:"+QString::number(i),text,begin,prefix,p->name,
                                 text.indexOf(p->type+" "+p->name,at)+int(p->type.size())+1);
                    }
                    break;
                }
                default: break;
                }
                // 21b: a for loop's initializer and increment share its
                // header line, so their AuthorIds ride on its comment.
                QString ids=s.authorId;
                if(s.kind==Statement::Kind::For) {
                    if(!s.init.isEmpty()) ids+=" init "+s.init.first().authorId;
                    if(!s.step.isEmpty()) ids+=" step "+s.step.first().authorId;
                }
                append("  // @author "+ids+"\n");
                e.spans.append({s.authorId,"statement",begin,e.source.size(),line});
                ++line;
            }
            list(s.body,depth+1,s.kind==Statement::Kind::Subcommand);
            if(s.kind==Statement::Kind::If && (s.hasElse || !s.elseBody.isEmpty())) {
                // `} else {` on one line: a newline after a top-level `}`
                // ends the command and a following `else` is engine error 2335.
                writeLine(s.authorId,"else",depth,"} else {",QString(),nullptr);
                list(s.elseBody,depth+1);
            }
            QString close="}";
            if(s.kind==Statement::Kind::Block && !s.condition.trimmed().isEmpty()) close+=" "+s.condition.trimmed();
            if(s.kind==Statement::Kind::DoWhile) close+=" while "+s.condition.trimmed();
            // 21aa: a braced block's redirection follows its closing brace;
            // a subcommand ends with q on a line of its own.
            if(s.kind==Statement::Kind::Block && !s.redirect.isEmpty())
                close+=" "+s.redirect+" "+s.target.trimmed();
            if(s.kind==Statement::Kind::Subcommand) close="q";
            const auto begin=e.source.size();
            const QString indent(depth*2,' ');
            append(indent+close+(s.kind==Statement::Kind::Subcommand?QString():terminator));
            const int prefix=indent.toUtf8().size();
            if(s.kind==Statement::Kind::Block || s.kind==Statement::Kind::DoWhile)
                field(s.authorId,"condition",close,begin,prefix,s.condition,1);
            if(s.kind==Statement::Kind::Block && !s.redirect.isEmpty()) {
                const int at=close.lastIndexOf(" "+s.redirect+" ");
                field(s.authorId,"redirect",close,begin,prefix,s.redirect,at);
                field(s.authorId,"target",close,begin,prefix,s.target,at+1+int(s.redirect.size()));
            }
            append("  // @author "+s.authorId+"\n");
            e.spans.append({s.authorId,"close",begin,e.source.size(),line});
            ++line;
        }
        if(top) {
            const auto separator=e.source.size();
            append("\n");
            e.spans.append({s.authorId,"separator",separator,e.source.size(),line});
            ++line;
        }
    }
};

}

ProgramEmission ProgramDocument::emitProgram(bool header,int firstLine) const
{
    ProgramEmission e;
    e.firstLine=firstLine;
    Emitter emitter{*this,e,firstLine};
    if(header) {
        const auto begin=e.source.size();
        emitter.append("// Generated by Surface Evolver GUI program document v1\n");
        e.spans.append({authorId,"header",begin,e.source.size(),emitter.line++});
        const auto idBegin=e.source.size();
        emitter.append("// @program "+authorId+"\n\n");
        e.spans.append({authorId,"header",idBegin,e.source.size(),emitter.line});
        emitter.line+=2;
    }
    emitter.list(statements,0);
    return e;
}

ProgramEmission ProgramDocument::emitCommandFile() const { return emitProgram(true,1); }
ProgramEmission ProgramDocument::emitReadSection(int firstLine) const { return emitProgram(false,firstLine); }

QByteArray ProgramDocument::emitDatafile(const QByteArray &modelSource,ProgramEmission *program) const
{
    // A datafile has at most one read section and it runs to the end of the
    // file, so the program is appended to it: after the datafile's own read
    // commands when it has them (fe/cube.fe defines macros there), or after
    // a new `read` line.  The program starts on the line after the last one.
    QByteArray source=modelSource;
    if(!source.isEmpty() && !source.endsWith('\n')) source.append('\n');
    static const QRegularExpression readLine("(^|\\n)[ \\t]*read[ \\t]*(//[^\\n]*)?\\r?\\n",
                                             QRegularExpression::CaseInsensitiveOption);
    if(!readLine.match(QString::fromUtf8(source)).hasMatch()) source.append("read\n");
    const int firstLine=int(source.count('\n'))+1;
    auto body=emitReadSection(firstLine);
    for(auto &span: body.spans) { span.byteBegin+=source.size(); span.byteEnd+=source.size(); }
    for(auto &span: body.fields) { span.byteBegin+=source.size(); span.byteEnd+=source.size(); }
    source.append(body.source);
    body.source=source;
    if(program) *program=body;
    return source;
}

QByteArray ProgramDocument::emitDatafile(const ModelDocument &model,ProgramEmission *program) const
{
    return emitDatafile(model.emitCanonical().source,program);
}

bool ProgramDocument::sourceDetail(const QString &message,QString *file,int *line)
{
    static const QRegularExpression detail("\\(source file (.+), line (\\d+)\\)");
    const auto match=detail.match(message);
    if(!match.hasMatch()) return false;
    if(file) *file=match.captured(1).trimmed();
    if(line) *line=match.captured(2).toInt();
    return true;
}

ProgramLocation ProgramDocument::locate(const ProgramEmission &emission,int line,int detailLine) const
{
    ProgramLocation where;
    auto spanAt=[&](int target)->const GeneratedSpan * {
        for(const auto &span: emission.spans)
            if(span.line==target && span.role!="header") return &span;
        return nullptr;
    };
    auto fill=[&](const GeneratedSpan &span) {
        where.statement=span.authorId;
        where.index=statementIndex(span.authorId);
        where.label=label(span.authorId);
        where.exact=true;
    };
    if(detailLine>0) {
        if(const auto *inner=spanAt(detailLine)) {
            fill(*inner);
            const auto *outer=spanAt(line);
            if(outer && outer->authorId==inner->authorId && inner->role=="statement") {
                where.explanation=QString("line %1 follows block %2's statement (line %3, which the engine's message "
                                          "names); the engine reports an error there once it has read the statement's "
                                          "newline").arg(line).arg(where.label).arg(detailLine);
                return where;
            }
            where.explanation=QString("line %1 is block %2's %3; the engine read ")
                                  .arg(detailLine).arg(where.label,inner->role=="statement"?"statement":inner->role+" line")+
                (outer?"block "+label(outer->authorId)+QString(" whole and reports the error after it (line %1), naming "
                     "the inner line in its message").arg(line):
                 QString("the enclosing command whole and reports the error at line %1, naming the inner line in its "
                         "message").arg(line));
            return where;
        }
    }
    if(const auto *span=spanAt(line)) {
        fill(*span);
        const auto *s=find(span->authorId);
        if(span->role=="statement")
            where.explanation=QString("line %1 is block %2's statement").arg(line).arg(where.label);
        else if(span->role=="else")
            where.explanation=QString("line %1 is block %2's else line").arg(line).arg(where.label);
        else if(span->role=="close")
            where.explanation=QString("line %1 closes block %2").arg(line).arg(where.label);
        else if(s && s->isCompound())
            where.explanation=QString("line %1 follows block %2's closing line; the engine runs a compound "
                                      "block after reading it whole and reports a runtime error there").arg(line)
                                  .arg(where.label);
        else
            where.explanation=QString("line %1 follows block %2's statement; the engine reports an error there once "
                                      "it has read the statement's newline").arg(line).arg(where.label);
        return where;
    }
    // Outside every block: a construct the parser read past (an unclosed
    // bracket continues onto the following lines).  The nearest block that
    // starts before the line is named, and the answer is marked approximate.
    int best=-1;
    for(const auto &span: emission.spans)
        if(span.role=="statement" && span.line<line && span.line>best) {
            best=span.line; where.statement=span.authorId;
        }
    if(best>=0) {
        where.index=statementIndex(where.statement);
        where.label=label(where.statement);
        where.explanation=QString("line %1 is outside every block; nearest preceding block %2 (approximate)")
                          .arg(line).arg(where.label);
    } else where.explanation=QString("line %1 is outside every block").arg(line);
    return where;
}

// ---- persistence -----------------------------------------------------------------

namespace {

QJsonArray statementsToJson(const QVector<Statement> &list);

QJsonObject statementToJson(const Statement &s)
{
    QJsonObject o{{"author_id",s.authorId},{"kind",kindName(s.kind)}};
    auto selector=[&] {
        QJsonObject sel{{"element",s.selector.element},{"source",sourceName(s.selector.source)}};
        if(!s.selector.index.isEmpty()) sel.insert("index",s.selector.index);
        if(!s.selector.parent.isEmpty()) sel.insert("parent",s.selector.parent);
        if(!s.selector.binding.isEmpty()) sel.insert("binding",s.selector.binding);
        if(!s.selector.where.isEmpty()) sel.insert("where",s.selector.where);
        // 21v: a path's steps, each an element and an optional index.
        if(!s.selector.steps.isEmpty()) {
            QJsonArray steps;
            for(const auto &step: s.selector.steps) {
                QJsonObject o{{"element",step.element}};
                if(!step.index.isEmpty()) o.insert("index",step.index);
                steps.append(o);
            }
            sel.insert("steps",steps);
        }
        o.insert("selector",sel);
    };
    // 21z: an output redirection (print and printf blocks).
    if(!s.redirect.isEmpty()) { o.insert("redirect",s.redirect); o.insert("target",s.target); }
    switch(s.kind) {
    case Statement::Kind::Action: {
        o.insert("action_id",s.actionId);
        QJsonObject args;
        for(auto it=s.arguments.cbegin();it!=s.arguments.cend();++it) args.insert(it.key(),it.value());
        o.insert("arguments",args);
        if(!s.spelling.isEmpty()) o.insert("spelling",s.spelling);
        break;
    }
    case Statement::Kind::Assignment: {
        if(s.attributeTarget()) { o.insert("callee",s.callee); o.insert("attribute",s.attribute); }
        else if(s.internal.isEmpty()) o.insert("variable",s.variable);
        else o.insert("internal",s.internal);
        o.insert("operator",s.assignOperator);
        o.insert("expression",s.expression);
        if(!s.indices.isEmpty()) {
            QJsonArray indices; for(const auto &i: s.indices) indices.append(i);
            o.insert("indices",indices);
        }
        if(!s.init.isEmpty()) o.insert("init",statementsToJson(s.init));   // 21aa: backquoted commands
        break;
    }
    // 21aa
    case Statement::Kind::File:
        o.insert("verb",s.verb);
        if(!s.expression.isEmpty()) o.insert("expression",s.expression);
        if(!s.spelling.isEmpty()) o.insert("spelling",s.spelling);
        break;
    case Statement::Kind::Exec:
        o.insert("expression",s.expression);
        if(!s.verb.isEmpty()) o.insert("verb",s.verb);
        if(!s.condition.isEmpty()) o.insert("condition",s.condition);
        break;
    case Statement::Kind::Report:
        o.insert("verb",s.verb);
        if(!s.expression.isEmpty()) o.insert("expression",s.expression);
        if(!s.callee.isEmpty()) o.insert("callee",s.callee);
        break;
    case Statement::Kind::GraphicsMenu: {
        o.insert("verb",s.verb);
        QJsonArray values; for(const auto &v: s.values) values.append(v);
        o.insert("values",values);
        if(!s.spelling.isEmpty()) o.insert("spelling",s.spelling);
        break;
    }
    case Statement::Kind::Subcommand:
        o.insert("body",statementsToJson(s.body));
        break;
    case Statement::Kind::Runtime:   // 21ac1
        o.insert("verb",s.verb);
        if(!s.condition.isEmpty()) o.insert("condition",s.condition);
        if(!s.spelling.isEmpty()) o.insert("spelling",s.spelling);
        break;
    case Statement::Kind::Procedure:
    case Statement::Kind::Function: {
        o.insert("variable",s.variable);
        if(s.prototype) o.insert("prototype",true);
        QJsonArray parameters; for(const auto &p: s.parameters) parameters.append(p);
        o.insert("parameters",parameters);
        if(s.kind==Statement::Kind::Function) o.insert("data_type",s.dataType);
        o.insert("body",statementsToJson(s.body));
        break;
    }
    case Statement::Kind::Local: {
        o.insert("variable",s.variable);
        QJsonArray locals; for(const auto &id: s.parameters) locals.append(id);
        if(!locals.isEmpty()) o.insert("parameters",locals);
        break;
    }
    case Statement::Kind::DefineArray: {
        o.insert("variable",s.variable); o.insert("data_type",s.dataType);
        QJsonArray values; for(const auto &v: s.values) values.append(v);
        o.insert("values",values);
        break;
    }
    case Statement::Kind::DefineAttribute: {
        o.insert("element",s.verb); o.insert("attribute",s.attribute); o.insert("data_type",s.dataType);
        QJsonArray values; for(const auto &v: s.values) values.append(v);
        o.insert("values",values);
        break;
    }
    case Statement::Kind::DefineConstraint:
        o.insert("attribute",s.attribute); o.insert("expression",s.expression); break;
    case Statement::Kind::Return:
        if(!s.expression.isEmpty()) o.insert("expression",s.expression);
        break;
    case Statement::Kind::Call: {
        if(s.callee.isEmpty()) o.insert("variable",s.variable); else o.insert("callee",s.callee);
        QJsonArray values; for(const auto &v: s.values) values.append(v);
        o.insert("values",values);
        // V12 optional fields: a command call's form and repeat count.
        if(!s.verb.isEmpty()) o.insert("verb",s.verb);
        if(!s.condition.isEmpty()) o.insert("repeat",s.condition);
        break;
    }
    case Statement::Kind::Command:
        o.insert("variable",s.variable);
        if(!s.spelling.isEmpty()) o.insert("spelling",s.spelling);
        o.insert("body",statementsToJson(s.body));
        break;
    case Statement::Kind::Opaque:
        o.insert("text",s.text);
        o.insert("coverage",s.coverage);
        break;
    case Statement::Kind::Print:
        o.insert("expression",s.expression);
        break;
    case Statement::Kind::Printf: {
        if(!s.verb.isEmpty()) o.insert("verb",s.verb);   // 21z
        o.insert("format",s.format);
        QJsonArray values; for(const auto &v: s.values) values.append(v);
        o.insert("values",values);
        break;
    }
    case Statement::Kind::Abort: break;
    case Statement::Kind::Quit: o.insert("verb",s.verb); break;
    case Statement::Kind::Block:
        if(!s.condition.isEmpty()) o.insert("repeat",s.condition);
        o.insert("body",statementsToJson(s.body));
        break;
    case Statement::Kind::If:
        o.insert("condition",s.condition);
        o.insert("body",statementsToJson(s.body));
        if(s.hasElse || !s.elseBody.isEmpty()) o.insert("else",statementsToJson(s.elseBody));
        break;
    case Statement::Kind::While:
    case Statement::Kind::DoWhile:
        o.insert("condition",s.condition);
        o.insert("body",statementsToJson(s.body));
        break;
    case Statement::Kind::For:
        o.insert("init",statementsToJson(s.init));
        o.insert("condition",s.condition);
        o.insert("step",statementsToJson(s.step));
        o.insert("body",statementsToJson(s.body));
        break;
    case Statement::Kind::Foreach:
        selector();
        o.insert("body",statementsToJson(s.body));
        break;
    case Statement::Kind::SetAttribute:
        o.insert("verb",s.verb); selector(); o.insert("attribute",s.attribute);
        if(!s.expression.isEmpty()) o.insert("expression",s.expression);
        if(!s.attributeIndices.isEmpty()) {                                       // 21w
            QJsonArray a; for(const auto &i: s.attributeIndices) a.append(i);
            o.insert("attribute_indices",a);
        }
        if(!s.callee.isEmpty()) o.insert("callee",s.callee);                     // 21w: quantity, method
        if(!s.spelling.isEmpty()) o.insert("spelling",s.spelling);               // 21w: a bare name

        break;
    case Statement::Kind::ElementAssign:
        selector(); o.insert("attribute",s.attribute); o.insert("operator",s.assignOperator);
        o.insert("expression",s.expression);
        if(!s.attributeIndices.isEmpty()) {                                       // 21w
            QJsonArray a; for(const auto &i: s.attributeIndices) a.append(i);
            o.insert("attribute_indices",a);
        }
        break;
    case Statement::Kind::ElementVerb:
        o.insert("verb",s.verb); selector();
        if(!s.expression.isEmpty()) o.insert("expression",s.expression);   // 21v: histogram value
        break;
    case Statement::Kind::Break:
    case Statement::Kind::Continue:
        o.insert("levels",s.levels);
        break;
    case Statement::Kind::FixNamed:
        o.insert("verb",s.verb); o.insert("callee",s.callee);
        if(!s.spelling.isEmpty()) o.insert("spelling",s.spelling);               // Task 52a: the role
        break;
    }
    return o;
}

QJsonArray statementsToJson(const QVector<Statement> &list)
{
    QJsonArray array;
    for(const auto &s: list) array.append(statementToJson(s));
    return array;
}

bool statementsFromJson(const QJsonArray &array,QVector<Statement> &list,QString *problem)
{
    for(const auto &value: array) {
        const auto o=value.toObject();
        const auto kind=kindFromName(o.value("kind").toString());
        if(!kind) { *problem="Unknown block kind '"+o.value("kind").toString()+"'"; return false; }
        Statement s;
        s.authorId=o.value("author_id").toString();
        s.kind=*kind;
        s.actionId=o.value("action_id").toString();
        const auto args=o.value("arguments").toObject();
        for(auto it=args.begin();it!=args.end();++it) s.arguments.insert(it.key(),it.value().toString());
        s.variable=o.value("variable").toString();
        s.internal=o.value("internal").toString();
        if(o.contains("operator")) s.assignOperator=o.value("operator").toString();
        s.expression=o.value("expression").toString();
        s.format=o.value("format").toString();
        for(const auto &v: o.value("values").toArray()) s.values.append(v.toString());
        s.condition=o.contains("repeat")?o.value("repeat").toString():o.value("condition").toString();
        s.verb=o.value("verb").toString();
        s.attribute=o.value("attribute").toString();
        for(const auto &i: o.value("attribute_indices").toArray()) s.attributeIndices.append(i.toString());
        s.levels=o.value("levels").toInt(1);
        for(const auto &p: o.value("parameters").toArray()) s.parameters.append(p.toString());
        s.dataType=o.value("data_type").toString();
        s.prototype=o.value("prototype").toBool();
        for(const auto &i: o.value("indices").toArray()) s.indices.append(i.toString());
        s.callee=o.value("callee").toString();
        s.spelling=o.value("spelling").toString();
        s.text=o.value("text").toString();
        s.coverage=o.value("coverage").toString();
        s.redirect=o.value("redirect").toString();   // 21z
        s.target=o.value("target").toString();
        if(o.contains("selector")) {
            const auto sel=o.value("selector").toObject();
            s.selector.element=sel.value("element").toString();
            const auto source=sourceFromName(sel.value("source").toString("all"));
            if(!source) { *problem="Unknown selector source '"+sel.value("source").toString()+"'"; return false; }
            s.selector.source=*source;
            s.selector.index=sel.value("index").toString();
            s.selector.parent=sel.value("parent").toString();
            s.selector.binding=sel.value("binding").toString();
            s.selector.where=sel.value("where").toString();
            for(const auto &v: sel.value("steps").toArray()) {
                const auto step=v.toObject();
                s.selector.steps.append({step.value("element").toString(),step.value("index").toString()});
            }
        }
        s.hasElse=o.contains("else");
        if(!statementsFromJson(o.value("body").toArray(),s.body,problem) ||
           !statementsFromJson(o.value("else").toArray(),s.elseBody,problem) ||
           !statementsFromJson(o.value("init").toArray(),s.init,problem) ||
           !statementsFromJson(o.value("step").toArray(),s.step,problem))
            return false;
        list.append(s);
    }
    return true;
}

}

QJsonObject ProgramDocument::toJson() const
{
    QJsonArray vars;
    for(const auto &v: variables) {
        QJsonObject o{{"author_id",v.authorId},{"name",v.name}};
        // V11 fields are written only when they differ from a V09 global.
        if(v.role!="global") o.insert("role",v.role);
        if(!v.type.isEmpty()) o.insert("type",v.type);
        if(!v.owner.isEmpty()) o.insert("owner",v.owner);
        vars.append(o);
    }
    return QJsonObject{{"format_version",FormatVersion},{"kind","evolver-program"},{"author_id",authorId},
                       {"variables",vars},{"top_level",statementsToJson(statements)}};
}

QByteArray ProgramDocument::serialize() const
{
    return QJsonDocument(toJson()).toJson(QJsonDocument::Indented);
}

std::optional<ProgramDocument> ProgramDocument::deserialize(const QByteArray &bytes,QList<Diagnostic> *diagnostics)
{
    QList<Diagnostic> local;
    auto fail=[&](const QString &code,const QString &message) {
        issue(local,code,message);
        if(diagnostics) *diagnostics=local;
        return std::nullopt;
    };
    QJsonParseError error;
    const auto json=QJsonDocument::fromJson(bytes,&error);
    if(error.error!=QJsonParseError::NoError || !json.isObject())
        return fail("invalid_document","Program document JSON is invalid at byte "+QString::number(error.offset)+
                    ": "+error.errorString());
    const auto root=json.object();
    if(root.value("kind").toString()!="evolver-program")
        return fail("wrong_kind","This JSON is not an Evolver program document");
    if(root.value("format_version").toInt(-1)!=FormatVersion)
        return fail("unsupported_format","Program document format_version must be 1");
    ProgramDocument program;
    program.authorId=root.value("author_id").toString();
    if(!isAuthorId(program.authorId)) return fail("invalid_id","The program's author_id is not a canonical UUID");
    for(const auto &value: root.value("variables").toArray()) {
        const auto o=value.toObject();
        ProgramVariable v;
        v.authorId=o.value("author_id").toString(); v.name=o.value("name").toString();
        v.role=o.value("role").toString("global"); v.type=o.value("type").toString();
        v.owner=o.value("owner").toString();
        program.variables.append(v);
    }
    QString problem;
    if(!statementsFromJson(root.value("top_level").toArray(),program.statements,&problem))
        return fail("unknown_block",problem);
    QSet<QString> ids;
    for(const auto &v: program.variables) {
        if(!isAuthorId(v.authorId) || ids.contains(v.authorId))
            return fail("invalid_id","Variable '"+v.name+"' has a missing or duplicate AuthorId");
        ids.insert(v.authorId);
    }
    bool ok=true; QString why;
    walk(program.statements,[&](const Statement &s) {
        if(!ok) return;
        if(!isAuthorId(s.authorId) || ids.contains(s.authorId)) { ok=false; why="invalid_id"; return; }
        ids.insert(s.authorId);
        const bool binds=(s.kind==Statement::Kind::Assignment && s.internal.isEmpty() && !s.attributeTarget()) || s.kind==Statement::Kind::Local ||
                         s.kind==Statement::Kind::DefineArray || definesCallable(s) ||
                         (s.kind==Statement::Kind::Call && s.callee.isEmpty());
        if(binds && !program.variable(s.variable)) { ok=false; why="unknown_variable"; }
        for(const auto &p: s.parameters) if(!program.variable(p)) { ok=false; why="unknown_variable"; }
    });
    if(!ok)
        return fail(why,why=="invalid_id"?"A block has a missing or duplicate AuthorId":
                        "A block names a variable, parameter or callable the document does not declare");
    if(diagnostics) *diagnostics=local;
    return program;
}

// ---- ProgramEditor -----------------------------------------------------------

ProgramEditor::ProgramEditor()
{
    states.append({ProgramDocument::empty(),"New program",QByteArray()});
    markSaved();
}

void ProgramEditor::newProgram()
{
    states={{ProgramDocument::empty(),"New program",QByteArray()}};
    cursor=0;
    markSaved();
}

bool ProgramEditor::load(const QByteArray &json,QString *why)
{
    QList<Diagnostic> diagnostics;
    const auto program=ProgramDocument::deserialize(json,&diagnostics);
    if(!program) { if(why) *why=diagnostics.value(0).message; return false; }
    states={{*program,"Open program",QByteArray()}};
    cursor=0;
    markSaved();
    return true;
}

QByteArray ProgramEditor::source() const
{
    return canonical()?program().emitCommandFile().source:states[cursor].text;
}

ProgramEmission ProgramEditor::emission() const
{
    if(canonical()) return program().emitCommandFile();
    const auto key=states[cursor].text+'\0'+program().serialize();
    if(key==cachedKey) return cachedEmission;
    ProgramImportOptions options;
    options.hint=&program();
    const auto result=importProgramText(states[cursor].text,options);
    cachedKey=key;
    cachedEmission=result.emission;
    cachedEmission.source=states[cursor].text;
    return cachedEmission;
}

QByteArray ProgramEditor::datafile(const QByteArray &modelSource,ProgramEmission *emitted) const
{
    if(canonical()) return program().emitDatafile(modelSource,emitted);
    // As ProgramDocument::emitDatafile: after the datafile's own read
    // commands, or after a new `read` line.
    QByteArray source=modelSource;
    if(!source.isEmpty() && !source.endsWith('\n')) source.append('\n');
    if(readSectionStart(source)<0) source.append("read\n");
    const int firstLine=int(source.count('\n'))+1;
    ProgramImportOptions options;
    options.hint=&program();
    options.firstLine=firstLine;
    auto body=importProgramText(states[cursor].text,options).emission;
    body.source=states[cursor].text;
    if(!body.source.endsWith('\n')) body.source.append('\n');
    for(auto &span: body.spans) { span.byteBegin+=source.size(); span.byteEnd+=source.size(); }
    for(auto &span: body.fields) { span.byteBegin+=source.size(); span.byteEnd+=source.size(); }
    source.append(body.source);
    body.source=source;
    if(emitted) *emitted=body;
    return source;
}

bool ProgramEditor::importText(const QByteArray &bytes,const QString &action,QString *why,
                               QList<SourceDiagnostic> *diagnostics,int firstLine)
{
    ProgramImportOptions options;
    options.hint=&program();
    options.firstLine=firstLine;
    const auto result=importProgramText(bytes,options);
    if(diagnostics) *diagnostics=result.diagnostics;
    if(!result.valid) {
        if(why) *why=result.diagnostics.value(0).message;
        return false;
    }
    State next{result.program,action,bytes};
    if(bytes==result.program.emitCommandFile().source) next.text.clear();
    states.resize(cursor+1);
    states.append(next);
    ++cursor;
    if(states.size()>historyLimit) { states.removeFirst(); --cursor; }
    lastPatch.clear();
    return true;
}

bool ProgramEditor::openText(const QByteArray &bytes,QString *why,QList<SourceDiagnostic> *diagnostics)
{
    const auto result=importProgramText(bytes,{});
    if(diagnostics) *diagnostics=result.diagnostics;
    if(!result.valid) {
        if(why) *why=result.diagnostics.value(0).message;
        return false;
    }
    State baseline{result.program,"Open program text",bytes};
    if(bytes==result.program.emitCommandFile().source) baseline.text.clear();
    states={baseline};
    cursor=0;
    lastPatch.clear();
    markSaved();
    return true;
}

bool ProgramEditor::appendText(const QByteArray &bytes,const QString &action,QString *why,
                               QList<SourceDiagnostic> *diagnostics)
{
    // The program's own bytes stay as they are; the added commands follow on
    // new lines in the program's newline style, so re-reading the whole text
    // matches every existing block and keeps its AuthorId.
    QByteArray text=source();
    const QByteArray newline=text.contains("\r\n")?"\r\n":"\n";
    if(!text.isEmpty() && !text.endsWith('\n')) text.append(newline);
    QByteArray added=bytes;
    added.replace("\r\n","\n");
    if(newline!="\n") added.replace("\n",newline);
    if(!added.endsWith('\n')) added.append(newline);
    return importText(text+added,action,why,diagnostics);
}

bool ProgramEditor::formatText(QString *why)
{
    if(canonical()) { if(why) *why="The text is already the canonical form"; return false; }
    states.resize(cursor+1);
    states.append({program(),"Format program text",QByteArray()});
    ++cursor;
    if(states.size()>historyLimit) { states.removeFirst(); --cursor; }
    return true;
}

bool ProgramEditor::commit(ProgramDocument draft,const QString &action,QString *why)
{
    // A structural refusal (ids, names) is kept out of the history.  Value
    // problems such as an unfinished expression, and nesting problems such as
    // a break outside a loop, are allowed into the document and shown, as a
    // half-typed field would be; they block Check, Run and export.
    for(const auto &d: draft.validate(modelParameters,engineSymbols,modelRepresentation))
        if(d.severity==Diagnostic::Error &&
                (d.code=="invalid_id" || d.code=="variable_name" || d.code=="duplicate_variable" ||
                 d.code=="unknown_action" || d.code=="action_not_in_programs" || d.code=="unknown_variable" ||
                 d.code=="binding_name")) {
            if(why) *why=d.message;
            return false;
        }
    // V12: text of its own is patched in place; a canonical program stays
    // canonical.  A patch that would not read back as the edited program
    // falls back to the canonical emission, and says so.
    State next{draft,action,QByteArray()};
    lastPatch.clear();
    if(!canonical()) {
        QString reason;
        if(const auto patch=patchProgramText(states[cursor].text,program(),draft,&reason)) {
            next.text=patch->text;
            next.program=patch->program;
            lastPatch=patch->how;
            if(next.text==next.program.emitCommandFile().source) next.text.clear();
        } else {
            lastPatch="rewrote the whole text in canonical form: "+reason;
        }
    }
    states.resize(cursor+1);
    states.append(next);
    ++cursor;
    if(states.size()>historyLimit) { states.removeFirst(); --cursor; }
    return true;
}

AuthorId ProgramEditor::variableForName(ProgramDocument &draft,const QString &name) const
{
    if(const auto *v=draft.variableNamed(name)) return v->authorId;
    ProgramVariable v{newAuthorId(),name};
    draft.variables.append(v);
    return v.authorId;
}

void ProgramEditor::pruneVariables(ProgramDocument &draft) const
{
    // An entity stays while a block declares, assigns or calls it.
    QVector<ProgramVariable> kept;
    for(const auto &v: draft.variables) {
        bool used=false;
        walk(draft.statements,[&](const Statement &s) {
            if(v.role=="global")
                used|=(s.kind==Statement::Kind::Assignment || s.kind==Statement::Kind::DefineArray) &&
                      s.variable==v.authorId;
            // A local or parameter whose declaration was deleted stays while
            // a block is still bound to it; the validator explains that the
            // name is out of scope there.
            else if(v.role=="local")
                used|=((s.kind==Statement::Kind::Local && s.parameters.contains(v.authorId)) ||
                       ((s.kind==Statement::Kind::Local || s.kind==Statement::Kind::Assignment ||
                         s.kind==Statement::Kind::DefineArray) && s.variable==v.authorId));
            else if(v.role=="parameter")
                used|=(s.isDefinition() && s.authorId==v.owner && s.parameters.contains(v.authorId)) ||
                      ((s.kind==Statement::Kind::Assignment || s.kind==Statement::Kind::DefineArray) &&
                       s.variable==v.authorId);
            else used|=(definesCallable(s) || s.kind==Statement::Kind::Call) && s.variable==v.authorId;
        });
        if(used) kept.append(v);
    }
    draft.variables=kept;
}

bool ProgramEditor::bindVariables(ProgramDocument &draft,Statement &statement,const QString &variableName,
                                  QString *why,const AuthorId &parent,const QString &slot,int index) const
{
    auto refuse=[&](const QString &reason) { if(why) *why=reason; return false; };
    // A name is bound to the entity it denotes where the block will stand
    // (the innermost local or parameter, else a global), exactly as the
    // engine's parser reads it; a new name creates a global.
    auto bindExisting=[&](const QString &name,AuthorId *id)->bool {
        const auto *resolved=draft.resolve(name,parent,slot,index);
        if(resolved && callableRole(resolved->role))
            return refuse("'"+name+"' is a "+resolved->role+", not a variable");
        if(resolved) { *id=resolved->authorId; return true; }
        const auto problem=ProgramDocument::variableNameProblem(name);
        if(!problem.isEmpty()) return refuse(problem);
        ProgramVariable v; v.authorId=newAuthorId(); v.name=name;
        draft.variables.append(v);
        *id=v.authorId;
        return true;
    };
    if(!variableName.isEmpty()) {
        switch(statement.kind) {
        case Statement::Kind::Assignment:
        case Statement::Kind::DefineArray:
            if(!statement.internal.isEmpty() || statement.attributeTarget()) break;
            if(!bindExisting(variableName,&statement.variable)) return false;
            break;
        case Statement::Kind::Local: {
            const auto problem=ProgramDocument::declarationNameProblem(variableName,"local");
            if(!problem.isEmpty()) return refuse(problem);
            ProgramVariable v; v.authorId=newAuthorId(); v.name=variableName; v.role="local";
            v.owner=statement.authorId;
            draft.variables.append(v);
            statement.variable=v.authorId;
            for(const auto &extra: statement.values) {
                const auto problem=ProgramDocument::declarationNameProblem(extra,"local");
                if(!problem.isEmpty()) return refuse(problem);
                ProgramVariable next; next.authorId=newAuthorId(); next.name=extra; next.role="local";
                next.owner=statement.authorId;
                draft.variables.append(next);
                statement.parameters.append(next.authorId);
            }
            statement.values.clear();
            break;
        }
        case Statement::Kind::Procedure:
        case Statement::Kind::Function:
        case Statement::Kind::Command: {
            const QString role=statement.kind==Statement::Kind::Procedure?"procedure":
                               statement.kind==Statement::Kind::Function?"function":"command";
            const auto problem=ProgramDocument::declarationNameProblem(variableName,role);
            if(!problem.isEmpty()) return refuse(problem);
            if(const auto *other=draft.variableNamed(variableName)) {
                // V12: a definition of an existing callable of the same kind
                // is a redefinition of that entity (measured: the later body
                // replaces the earlier one).
                if(other->role==role) { statement.variable=other->authorId; break; }
                return refuse("'"+variableName+"' already names a "+(other->role=="global"?QString("variable or array"):
                              other->role)+" of this program (engine error "+
                              QString(role=="command"?"3899":role=="function"?"3704":"3706")+")");
            }
            if(Expressions::findFunction(variableName))
                return refuse("'"+variableName+"' is a math function (engine error 3704)");
            ProgramVariable v; v.authorId=newAuthorId(); v.name=variableName; v.role=role;
            v.type=statement.kind==Statement::Kind::Function?statement.dataType:QString();
            v.owner=statement.authorId;
            draft.variables.append(v);
            statement.variable=v.authorId;
            break;
        }
        default: break;
        }
    }
    // Inner assignments (a for loop's initializer or increment) may carry
    // their variable's name in `variable` until they are bound here, at the
    // position of the block that holds them.
    bool ok=true;
    QVector<Statement> one{statement};
    walkMutable(one,[&](Statement &s) {
        if(!ok || s.kind!=Statement::Kind::Assignment || !s.internal.isEmpty() || s.attributeTarget() || draft.variable(s.variable)) return;
        ok=bindExisting(s.variable,&s.variable);
    });
    statement=one.first();
    return ok;
}

bool ProgramEditor::setParameters(ProgramDocument &draft,const AuthorId &definition,
                                  const QVector<QPair<QString,QString>> &parameters,QString *why) const
{
    auto *def=draft.find(definition);
    if(!def || !def->isDefinition()) { if(why) *why="Select a procedure or function block"; return false; }
    QSet<QString> names;
    for(const auto &p: parameters) {
        const auto problem=ProgramDocument::declarationNameProblem(p.first,"parameter");
        if(!problem.isEmpty()) { if(why) *why=problem; return false; }
        if(!dataTypes.contains(p.second)) { if(why) *why="A parameter is real or integer"; return false; }
        if(names.contains(p.first.toLower())) {
            if(why) *why="Two parameters are named '"+p.first+"' (engine error 2613)";
            return false;
        }
        names.insert(p.first.toLower());
    }
    QVector<AuthorId> ids;
    const auto old=def->parameters;
    for(int i=0;i<parameters.size();++i) {
        AuthorId id;
        if(i<old.size() && draft.variable(old[i])) {
            id=old[i];
            if(draft.variable(id)->name!=parameters[i].first) {
                // Renaming a parameter renames its uses in the body.  A
                // temporary name avoids a clash while two are swapped.
                if(!ProgramEditor::renameEntity(draft,id,parameters[i].first,why)) return false;
            }
            for(auto &v: draft.variables) if(v.authorId==id) v.type=parameters[i].second;
        } else {
            ProgramVariable v; v.authorId=newAuthorId(); v.name=parameters[i].first; v.role="parameter";
            v.type=parameters[i].second; v.owner=definition;
            draft.variables.append(v);
            id=v.authorId;
        }
        ids.append(id);
    }
    draft.find(definition)->parameters=ids;
    return true;
}

bool ProgramEditor::insertStatement(Statement statement,int index,const QString &action,QString *why,
                                    const QString &variableName,const QVector<QPair<QString,QString>> &parameters)
{
    return insertInto({},"body",statement,index,action,why,variableName,parameters);
}

bool ProgramEditor::insertInto(const AuthorId &parent,const QString &slot,Statement statement,int index,
                               const QString &action,QString *why,const QString &variableName,
                               const QVector<QPair<QString,QString>> &parameters)
{
    auto draft=program();
    const auto *target=draft.container(parent,slot);
    if(!target) {
        if(why) *why=parent.isEmpty()?"There is no such slot":
                     "That block has no "+slot+" to hold blocks";
        return false;
    }
    const bool backquote=slot=="init" && draft.find(parent) && draft.find(parent)->kind==Statement::Kind::Assignment;
    if((slot=="init" || slot=="step") && !target->isEmpty() && !backquote) {
        if(why) *why="A for loop has one "+QString(slot=="init"?"initializer":"increment")+" command";
        return false;
    }
    // 21aa: backquoted commands share their assignment's line.
    if(backquote && (statement.isCompound() || statement.kind==Statement::Kind::GraphicsMenu ||
                     statement.kind==Statement::Kind::Opaque)) {
        if(why) *why="Backquoted commands are simple one-line commands";
        return false;
    }
    // 21ac3: a definition without braces holds one view command.
    if(slot=="body" && draft.find(parent) && draft.find(parent)->bareCommand()) {
        if(!target->isEmpty()) {
            if(why) *why="A command defined without braces holds one command; choose the braced form for more";
            return false;
        }
        if(const auto problem=ProgramDocument::bareCommandProblem(statement); !problem.isEmpty()) {
            if(why) *why=problem;
            return false;
        }
    }
    if(index<0 || index>target->size()) index=int(target->size());
    QSet<QString> used;
    walk(draft.statements,[&](const Statement &s) { used.insert(s.authorId); });
    QVector<Statement> one{statement};
    freshIds(one,used);
    statement=one.first();
    if(!bindVariables(draft,statement,variableName,why,parent,slot,index)) return false;
    auto *list=draft.container(parent,slot);
    if(slot=="else") draft.find(parent)->hasElse=true;
    list->insert(index,statement);
    if(statement.isDefinition() && !setParameters(draft,statement.authorId,parameters,why)) return false;
    return commit(draft,action,why);
}

bool ProgramEditor::replaceStatement(const AuthorId &id,Statement statement,const QString &action,QString *why,
                                     const QString &variableName,const QVector<QPair<QString,QString>> &parameters)
{
    auto draft=program();
    const auto *existing=draft.find(id);
    if(!existing) { if(why) *why="There is no such block"; return false; }
    const auto path=*draft.pathOf(id);
    // A declaration edited in place keeps its entity: a new name renames the
    // entity and every reference that resolves to it.
    QString name=variableName;
    const bool keepsEntity=existing->kind==statement.kind &&
        (definesCallable(statement) || statement.kind==Statement::Kind::Local);
    if(keepsEntity) {
        statement.variable=existing->variable;
        statement.parameters=existing->parameters;
        if(!name.isEmpty() && draft.variable(existing->variable) && draft.variable(existing->variable)->name!=name) {
            if(statement.isDefinition()) {
                const QString role=statement.kind==Statement::Kind::Procedure?"procedure":"function";
                const auto problem=ProgramDocument::declarationNameProblem(name,role);
                if(!problem.isEmpty()) { if(why) *why=problem; return false; }
                if(Expressions::findFunction(name)) { if(why) *why="'"+name+"' is a math function (engine error 3704)"; return false; }
            }
            if(!renameEntity(draft,existing->variable,name,why)) return false;
        }
        if(statement.kind==Statement::Kind::Function)
            for(auto &v: draft.variables) if(v.authorId==statement.variable) v.type=statement.dataType;
        name.clear();
    }
    if(keepsEntity && statement.kind==Statement::Kind::Local) {
        QVector<AuthorId> locals;
        for(int i=0;i<statement.values.size();++i) {
            const auto next=statement.values[i];
            const auto problem=ProgramDocument::declarationNameProblem(next,"local");
            if(!problem.isEmpty()) { if(why) *why=problem; return false; }
            if(i<statement.parameters.size()) {
                const auto oldId=statement.parameters[i];
                if(const auto *v=draft.variable(oldId); v && v->name!=next)
                    if(!renameEntity(draft,oldId,next,why)) return false;
                locals.append(oldId);
            } else {
                ProgramVariable v; v.authorId=newAuthorId(); v.name=next; v.role="local"; v.owner=id;
                draft.variables.append(v); locals.append(v.authorId);
            }
        }
        statement.parameters=locals;
        statement.values.clear();
    }
    const auto *old=draft.find(id);
    // A compound block keeps its inner blocks; a block that holds inner
    // blocks cannot become one that has nowhere to keep them.
    const bool keepsBody=statement.isCompound();
    if(!old->body.isEmpty() && !keepsBody) {
        if(why) *why="The block holds "+QString::number(old->body.size())+" inner block(s); move or delete them first";
        return false;
    }
    if(!old->elseBody.isEmpty() && (statement.kind!=Statement::Kind::If || !statement.hasElse)) {
        if(why) *why="The else branch holds "+QString::number(old->elseBody.size())+
                     " block(s); move or delete them first";
        return false;
    }
    if(keepsBody) statement.body=old->body;
    if(statement.kind==Statement::Kind::If) statement.elseBody=old->elseBody;
    // 21aa: an assignment keeps its backquoted commands.
    if(old->kind==Statement::Kind::Assignment && !old->init.isEmpty()) {
        if(statement.kind!=Statement::Kind::Assignment) {
            if(why) *why="The assignment holds "+QString::number(old->init.size())+" backquoted command(s); move or "
                         "delete them first";
            return false;
        }
        if(statement.init.isEmpty()) statement.init=old->init;
    }
    // A for loop's initializer and increment come from the edited block,
    // keeping their AuthorIds where they existed.
    if(statement.kind==Statement::Kind::For && old->kind==Statement::Kind::For) {
        if(!statement.init.isEmpty() && !old->init.isEmpty()) statement.init[0].authorId=old->init[0].authorId;
        if(!statement.step.isEmpty() && !old->step.isEmpty()) statement.step[0].authorId=old->step[0].authorId;
    }
    statement.authorId=id;
    QSet<QString> used;
    walk(draft.statements,[&](const Statement &s) {
        if(s.authorId!=id && !containsId(old->body,s.authorId) && !containsId(old->elseBody,s.authorId) &&
           !containsId(old->init,s.authorId) && !containsId(old->step,s.authorId))
            used.insert(s.authorId);
    });
    for(auto *slot: {&statement.init,&statement.step}) freshIds(*slot,used);
    if(!bindVariables(draft,statement,name,why,path.parent,path.slot,path.index)) return false;
    *draft.find(id)=statement;
    if(statement.isDefinition() && !setParameters(draft,id,parameters,why)) return false;
    pruneVariables(draft);
    return commit(draft,action,why);
}

bool ProgramEditor::removeStatement(const AuthorId &id,QString *why)
{
    auto draft=program();
    const auto path=draft.pathOf(id);
    if(!path) { if(why) *why="There is no such block"; return false; }
    const auto name=draft.label(id);
    draft.container(path->parent,path->slot)->removeAt(path->index);
    pruneVariables(draft);
    return commit(draft,"Delete block "+name,why);
}

bool ProgramEditor::moveStatement(const AuthorId &id,int delta,QString *why)
{
    auto draft=program();
    const auto path=draft.pathOf(id);
    if(!path) { if(why) *why="There is no such block"; return false; }
    auto *list=draft.container(path->parent,path->slot);
    const int target=path->index+delta;
    if(target<0 || target>=list->size()) {
        if(why) *why="The block cannot move further";
        return false;
    }
    const auto from=draft.label(id);
    list->move(path->index,target);
    return commit(draft,QString("Move block %1 to %2").arg(from,draft.label(id)),why);
}

bool ProgramEditor::indentStatement(const AuthorId &id,QString *why)
{
    auto draft=program();
    const auto path=draft.pathOf(id);
    if(!path) { if(why) *why="There is no such block"; return false; }
    if(path->slot=="init" || path->slot=="step") {
        if(why) *why="A for loop's own command, or a backquoted command, stays with its block";
        return false;
    }
    auto *list=draft.container(path->parent,path->slot);
    if(path->index==0 || !(*list)[path->index-1].isCompound()) {
        if(why) *why="The block above is not a compound block that can hold it";
        return false;
    }
    const auto moving=list->takeAt(path->index);
    auto &target=(*list)[path->index-1];
    auto &into=(target.kind==Statement::Kind::If && target.hasElse)?target.elseBody:target.body;
    into.append(moving);
    const auto to=draft.label(target.authorId);
    return commit(draft,"Move block into block "+to,why);
}

bool ProgramEditor::outdentStatement(const AuthorId &id,QString *why)
{
    auto draft=program();
    const auto path=draft.pathOf(id);
    if(!path || path->parent.isEmpty()) { if(why) *why="The block is already at the top level"; return false; }
    if(path->slot=="init" || path->slot=="step") {
        if(why) *why="A for loop's own command, or a backquoted command, stays with its block";
        return false;
    }
    const auto parentPath=draft.pathOf(path->parent);
    auto *list=draft.container(path->parent,path->slot);
    const auto moving=list->takeAt(path->index);
    auto *outer=draft.container(parentPath->parent,parentPath->slot);
    outer->insert(parentPath->index+1,moving);
    return commit(draft,"Move block out to "+draft.label(id),why);
}

bool ProgramEditor::renameEntity(ProgramDocument &draft,const AuthorId &id,const QString &name,QString *why)
{
    auto refuse=[&](const QString &reason) { if(why) *why=reason; return false; };
    const auto *target=draft.variable(id);
    if(!target) return refuse("There is no such variable");
    const auto problem=target->role=="global"?ProgramDocument::variableNameProblem(name):
                       ProgramDocument::declarationNameProblem(name,target->role);
    if(!problem.isEmpty()) return refuse(problem);
    if(target->name==name) return true;
    const QString role=target->role;
    if(globalRole(role)) {
        if(const auto *other=draft.variableNamed(name); other && other->authorId!=id)
            return refuse("Another variable, array or callable is already named '"+name+"'");
    } else if(role=="parameter") {
        if(const auto *def=draft.find(target->owner))
            for(const auto &p: def->parameters)
                if(const auto *other=draft.variable(p); other && p!=id && other->name.compare(name,Qt::CaseInsensitive)==0)
                    return refuse("Another parameter is already named '"+name+"' (engine error 2613)");
    } else if(role=="local") {
        // Another local of the same block.
        const auto path=draft.pathOf(target->owner);
        if(path)
            if(const auto *siblings=draft.container(path->parent,path->slot))
                for(const auto &s: *siblings)
                    if(s.kind==Statement::Kind::Local && s.variable!=id)
                        if(const auto *other=draft.variable(s.variable); other && other->name.compare(name,Qt::CaseInsensitive)==0)
                            return refuse("Another local of the same block is already named '"+name+
                                          "' (engine error 2613)");
    }
    const auto old=target->name;
    const bool scoped=role=="local" || role=="parameter";
    // References are rebound by rewriting the nodes of each exact expression
    // that resolve to this entity where they stand; nothing else in the text
    // changes.  Element scopes are given so name.attr parses as an attribute.
    Frames frames;
    auto denotes=[&]() {
        const auto *found=frames.find(old);
        return scoped?found && found->authorId==id:found==nullptr;
    };
    std::function<void(Expressions::Expr &)> rename=[&](Expressions::Expr &e) {
        using K=Expressions::Kind;
        if((e.kind==K::Symbol || e.kind==K::ArrayElement || e.kind==K::FunctionCall) &&
           e.text.compare(old,Qt::CaseInsensitive)==0 && denotes()) {
            e.text=name; e.spelling.clear();
        }
        for(auto &child: e.children) rename(child);
    };
    auto rewrite=[&](QString &text,const QVector<QPair<QString,QString>> &elements) {
        if(text.trimmed().isEmpty() || !text.contains(old,Qt::CaseInsensitive)) return;
        Expressions::Context context;
        context.where=Expressions::Context::Command;
        context.allowUnknownSymbols=true;
        context.elements=elements;
        auto parsed=Expressions::parse(text,context);
        if(!parsed.expr) return;
        const auto before=Expressions::emitSource(*parsed.expr);
        rename(*parsed.expr);
        const auto after=Expressions::emitSource(*parsed.expr);
        if(after!=before) text=after;
    };
    std::function<void(QVector<Statement> &,QVector<QPair<QString,QString>>)> visit=
        [&](QVector<Statement> &list,QVector<QPair<QString,QString>> elements) {
        for(auto &s: list) {
            auto inner=elements;
            const bool opens=s.kind==Statement::Kind::Foreach || s.kind==Statement::Kind::SetAttribute ||
                             s.kind==Statement::Kind::ElementVerb;
            if(opens) inner.append({s.selector.binding,s.selector.element});
            rewrite(s.expression,s.kind==Statement::Kind::SetAttribute || s.kind==Statement::Kind::ElementVerb?inner:elements);
            for(auto &value: s.values) rewrite(value,elements);
            for(auto &index: s.indices) rewrite(index,elements);
            for(auto &index: s.attributeIndices) rewrite(index,elements);
            rewrite(s.selector.index,elements);
            for(auto &step: s.selector.steps) rewrite(step.index,elements);
            rewrite(s.selector.where,opens?inner:elements);
            if(s.kind==Statement::Kind::DoWhile) {
                frames.stack.append(QVector<const ProgramVariable *>()); visit(s.body,elements); frames.stack.removeLast();
                rewrite(s.condition,elements);
            } else {
                rewrite(s.condition,elements);
                visit(s.init,elements); visit(s.step,elements);
                if(s.isCompound()) {
                    if(s.isDefinition()) {
                        QVector<const ProgramVariable *> parameters;
                        for(const auto &p: s.parameters) if(const auto *v=draft.variable(p)) parameters.append(v);
                        frames.stack.append(parameters);
                    }
                    frames.stack.append(QVector<const ProgramVariable *>());
                    visit(s.body,s.kind==Statement::Kind::Foreach?inner:elements);
                    frames.stack.removeLast();
                    frames.stack.append(QVector<const ProgramVariable *>());
                    visit(s.elseBody,elements);
                    frames.stack.removeLast();
                    if(s.isDefinition()) frames.stack.removeLast();
                }
            }
            if(s.kind==Statement::Kind::Local && !frames.stack.isEmpty()) {
                if(const auto *v=draft.variable(s.variable)) frames.stack.last().append(v);
                for(const auto &id: s.parameters)
                    if(const auto *v=draft.variable(id)) frames.stack.last().append(v);
            }
        }
    };
    visit(draft.statements,{});
    for(auto &v: draft.variables) if(v.authorId==id) v.name=name;
    return true;
}

bool ProgramEditor::renameVariable(const AuthorId &id,const QString &name,QString *why)
{
    auto draft=program();
    const auto *v=draft.variable(id);
    if(!v) { if(why) *why="There is no such variable"; return false; }
    const auto old=v->name;
    const auto role=v->role;
    if(!renameEntity(draft,id,name,why)) return false;
    // A function's type follows its definition block.
    return commit(draft,"Rename "+(role=="global"?QString("variable"):role)+" "+old+" to "+name,why);
}

bool ProgramEditor::renameBinding(const AuthorId &foreach,const QString &name,QString *why)
{
    auto draft=program();
    auto *owner=draft.find(foreach);
    if(!owner || owner->kind!=Statement::Kind::Foreach) { if(why) *why="Select a foreach block"; return false; }
    const auto problem=ProgramDocument::bindingNameProblem(name);
    if(!problem.isEmpty()) { if(why) *why=problem; return false; }
    if(draft.variableNamed(name)) { if(why) *why="'"+name+"' is already a program variable (engine error 1893)"; return false; }
    const auto old=owner->selector.binding;
    if(old.isEmpty()) {
        owner->selector.binding=name;
        return commit(draft,"Name the element of block "+draft.label(foreach)+" "+name,why);
    }
    // Rewrite old.attr inside the block: the foreach's own predicate and
    // every expression of its body, parsed with the enclosing scopes.
    QVector<QPair<QString,QString>> outer;
    for(const auto *a: draft.ancestors(foreach))
        if(a->kind==Statement::Kind::Foreach) outer.append({a->selector.binding,a->selector.element});
    auto rewrite=[&](QString &text,const QVector<QPair<QString,QString>> &elements) {
        if(text.trimmed().isEmpty()) return;
        Expressions::Context context;
        context.where=Expressions::Context::Command;
        context.allowUnknownSymbols=true;
        context.elements=elements;
        auto parsed=Expressions::parse(text,context);
        if(!parsed.expr) return;
        auto before=Expressions::emitSource(*parsed.expr);
        renameQualifier(*parsed.expr,old,name);
        const auto after=Expressions::emitSource(*parsed.expr);
        if(after!=before) text=after;
    };
    auto withOwn=outer; withOwn.append({old,owner->selector.element});
    rewrite(owner->selector.where,withOwn);
    std::function<void(QVector<Statement> &,QVector<QPair<QString,QString>>)> visit=
        [&](QVector<Statement> &list,QVector<QPair<QString,QString>> elements) {
        for(auto &s: list) {
            auto inner=elements;
            const bool opens=s.kind==Statement::Kind::Foreach || s.kind==Statement::Kind::SetAttribute ||
                             s.kind==Statement::Kind::ElementVerb;
            if(opens) inner.append({s.selector.binding,s.selector.element});
            rewrite(s.expression,s.kind==Statement::Kind::SetAttribute || s.kind==Statement::Kind::ElementVerb?inner:elements);
            for(auto &value: s.values) rewrite(value,elements);
            for(auto &index: s.attributeIndices) rewrite(index,elements);
            rewrite(s.condition,elements);
            rewrite(s.selector.index,elements);
            for(auto &step: s.selector.steps) rewrite(step.index,elements);
            rewrite(s.selector.where,opens?inner:elements);
            visit(s.init,elements); visit(s.step,elements);
            visit(s.body,s.kind==Statement::Kind::Foreach?inner:elements);
            visit(s.elseBody,elements);
        }
    };
    visit(owner->body,withOwn);
    owner->selector.binding=name;
    return commit(draft,"Rename element "+old+" to "+name,why);
}

bool ProgramEditor::undo()
{
    if(!canUndo()) return false;
    --cursor;
    return true;
}

bool ProgramEditor::redo()
{
    if(!canRedo()) return false;
    ++cursor;
    return true;
}

QStringList ProgramEditor::historyActions() const
{
    QStringList list;
    for(const auto &s: states) list<<s.action;
    return list;
}

} // namespace Authoring
