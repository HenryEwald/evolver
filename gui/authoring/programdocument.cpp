#include "programdocument.h"

#include "expression.h"
#include "../actions.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>

namespace Authoring {

namespace {

struct KeywordRow { const char *name; const char *table; };
const KeywordRow keywordRows[]={
#include "keywordcatalog.inc"
};

// Registry actions a program block may not hold.  `export.graphics_menu`
// makes the engine ask questions on the prompt, which a program read from a
// file would answer with its own following lines; `startup.load` replaces
// the model the rest of the program was written against (file/model blocks
// are V13, row program.files).
const QHash<QString,QString> &refusedActions()
{
    static const QHash<QString,QString> list={
        {"export.graphics_menu","it opens the engine's interactive graphics-file menu, which would read the "
                                "program's following lines as its answers"},
        {"startup.load","loading a datafile replaces the model the following blocks act on; file and model "
                        "blocks are V13 (program.files)"}};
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

// Conversions in a printf format, not counting %%.  Guidance only: the
// engine's printf reads one value per conversion.
int conversions(const QString &format,QString *problem)
{
    int count=0;
    for(int i=0;i<format.size();++i) {
        if(format.at(i)=='\\') { ++i; continue; }
        if(format.at(i)!='%') continue;
        if(i+1<format.size() && format.at(i+1)=='%') { ++i; continue; }
        int j=i+1;
        while(j<format.size() && QString("-+ #0123456789.lhL").contains(format.at(j))) ++j;
        if(j>=format.size() || !QString("diouxXeEfgGcs").contains(format.at(j))) {
            if(problem) *problem=QString("'%1' at position %2 is not a complete printf conversion")
                                  .arg(format.mid(i,j-i+1)).arg(i+1);
            return -1;
        }
        ++count; i=j;
    }
    return count;
}

QString kindName(Statement::Kind kind)
{
    switch(kind) {
    case Statement::Kind::Action: return "action";
    case Statement::Kind::Assignment: return "assignment";
    case Statement::Kind::Print: return "print";
    case Statement::Kind::Printf: return "printf";
    }
    return "action";
}

std::optional<Statement::Kind> kindFromName(const QString &name)
{
    if(name=="action") return Statement::Kind::Action;
    if(name=="assignment") return Statement::Kind::Assignment;
    if(name=="print") return Statement::Kind::Print;
    if(name=="printf") return Statement::Kind::Printf;
    return std::nullopt;
}

const QStringList assignOperators={":=","+=","-=","*=","/="};

} // namespace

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
    for(const auto &v: variables) if(v.name.compare(name,Qt::CaseInsensitive)==0) return &v;
    return nullptr;
}

int ProgramDocument::statementIndex(const AuthorId &id) const
{
    for(int i=0;i<statements.size();++i) if(statements[i].authorId==id) return i;
    return -1;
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

QString ProgramDocument::statementSource(const Statement &s,QString *error) const
{
    auto fail=[&](const QString &why) { if(error) *error=why; return QString(); };
    switch(s.kind) {
    case Statement::Kind::Action: {
        const auto *spec=Actions::find(s.actionId);
        if(!spec) return fail("'"+s.actionId+"' is not an action in the registry");
        QString problem;
        const auto text=Actions::preview(*spec,s.arguments,&problem);
        if(text.isEmpty()) return fail(problem.isEmpty()?"The action's parameters are not complete":problem);
        return text;
    }
    case Statement::Kind::Assignment: {
        const auto *v=variable(s.variable);
        if(!v) return fail("The assignment names no variable");
        if(s.expression.trimmed().isEmpty()) return fail("The assignment has no value");
        return v->name+" "+s.assignOperator+" "+s.expression.trimmed();
    }
    case Statement::Kind::Print:
        if(s.expression.trimmed().isEmpty()) return fail("The print block has no value");
        return "print "+s.expression.trimmed();
    case Statement::Kind::Printf: {
        QString text="printf \""+s.format+"\"";
        for(const auto &value: s.values) text+=", "+value.trimmed();
        return text;
    }
    }
    return fail("Unknown block kind");
}

QString ProgramDocument::describe(const Statement &s) const
{
    QString error;
    const auto text=statementSource(s,&error);
    switch(s.kind) {
    case Statement::Kind::Action: {
        const auto *spec=Actions::find(s.actionId);
        return (spec?spec->title:s.actionId)+": "+(text.isEmpty()?"("+error+")":text);
    }
    case Statement::Kind::Assignment: return "Assign: "+(text.isEmpty()?"("+error+")":text);
    case Statement::Kind::Print: return "Print: "+(text.isEmpty()?"("+error+")":text);
    case Statement::Kind::Printf: return "Print formatted: "+text;
    }
    return text;
}

QList<Diagnostic> ProgramDocument::validate(const QStringList &modelParameters) const
{
    QList<Diagnostic> result;
    if(!isAuthorId(authorId)) issue(result,"invalid_id","The program has no valid AuthorId");
    QSet<QString> ids,names;
    for(const auto &v: variables) {
        if(!isAuthorId(v.authorId) || ids.contains(v.authorId))
            issue(result,"invalid_id","Variable '"+v.name+"' has a missing or duplicate AuthorId",v.authorId);
        ids.insert(v.authorId);
        const auto problem=variableNameProblem(v.name);
        if(!problem.isEmpty()) issue(result,"variable_name",problem,v.authorId,"name");
        if(names.contains(v.name.toLower()))
            issue(result,"duplicate_variable","Two variables are named '"+v.name+"'",v.authorId,"name");
        names.insert(v.name.toLower());
        if(modelParameters.contains(v.name,Qt::CaseInsensitive))
            issue(result,"assigns_parameter","'"+v.name+"' is a model parameter; assigning it changes the "
                  "parameter's value in the simulation",v.authorId,"name",Diagnostic::Warning);
    }

    // Names visible to a block: model parameters, and program variables
    // already assigned by an earlier block.  Order is execution order.
    QStringList assigned;
    auto checkExpression=[&](const Statement &s,const QString &text,const QString &field,bool allowString) {
        Expressions::Context context;
        context.where=Expressions::Context::Command;
        context.parameters=modelParameters+assigned;
        context.allowUnknownSymbols=true;
        if(text.trimmed().isEmpty()) { issue(result,"empty_expression","The "+field+" is empty",s.authorId,field); return; }
        const auto parsed=Expressions::parse(text,context);
        if(!parsed.expr) {
            issue(result,"expression_syntax","The "+field+" is not an Evolver expression: "+
                  parsed.diagnostics.value(0).message,s.authorId,field);
            return;
        }
        for(auto d: Expressions::validate(*parsed.expr,context)) {
            d.authorId=s.authorId; d.field=field; result.append(d);
        }
        if(!allowString && Expressions::typeOf(*parsed.expr)==Expressions::ValueType::String)
            issue(result,"expression_type","The "+field+" must be numeric, not a string",s.authorId,field);
        QStringList symbols; collectSymbols(*parsed.expr,symbols);
        for(const auto &name: symbols) {
            const auto *v=variableNamed(name);
            if(v && !assigned.contains(v->name,Qt::CaseInsensitive))
                issue(result,"used_before_assignment","Variable '"+v->name+"' is read before any earlier block "
                      "assigns it; Evolver rejects an unknown identifier (engine error 2381)",s.authorId,field);
        }
    };

    QSet<QString> statementIds;
    for(const auto &s: statements) {
        if(!isAuthorId(s.authorId) || statementIds.contains(s.authorId))
            issue(result,"invalid_id","A block has a missing or duplicate AuthorId",s.authorId);
        statementIds.insert(s.authorId);
        switch(s.kind) {
        case Statement::Kind::Action: {
            const auto *spec=Actions::find(s.actionId);
            if(!spec) { issue(result,"unknown_action","'"+s.actionId+"' is not an action in the registry",s.authorId,"action"); break; }
            if(refusedActions().contains(s.actionId)) {
                issue(result,"action_not_in_programs","'"+spec->title+"' cannot be a program block: "+
                      refusedActions().value(s.actionId),s.authorId,"action");
                break;
            }
            for(const auto &p: spec->parameters) {
                if(!Actions::applies(p,s.arguments)) continue;
                const auto problem=Actions::validate(p,s.arguments.value(p.id));
                if(!problem.isEmpty())
                    issue(result,"action_argument",spec->title+" - "+p.label+": "+problem,s.authorId,"argument:"+p.id);
            }
            QString problem;
            if(Actions::preview(*spec,s.arguments,&problem).isEmpty() && !problem.isEmpty())
                issue(result,"action_incomplete",spec->title+": "+problem,s.authorId,"action");
            break;
        }
        case Statement::Kind::Assignment: {
            const auto *v=variable(s.variable);
            if(!v) { issue(result,"unknown_variable","The assignment names no program variable",s.authorId,"variable"); break; }
            if(!assignOperators.contains(s.assignOperator))
                issue(result,"assign_operator","'"+s.assignOperator+"' is not an assignment operator ("+
                      assignOperators.join(" ")+")",s.authorId,"operator");
            if(s.assignOperator!=":=" && !assigned.contains(v->name,Qt::CaseInsensitive))
                issue(result,"used_before_assignment",s.assignOperator+" reads '"+v->name+"' before any earlier "
                      "block assigns it",s.authorId,"operator");
            checkExpression(s,s.expression,"expression",false);
            if(!assigned.contains(v->name,Qt::CaseInsensitive)) assigned<<v->name;
            break;
        }
        case Statement::Kind::Print:
            checkExpression(s,s.expression,"expression",true);
            break;
        case Statement::Kind::Printf: {
            if(s.format.contains('\n') || s.format.contains('\r'))
                issue(result,"format_newline","A printf format is one line; write a newline as \\n",s.authorId,"format");
            for(int i=0;i<s.format.size();++i) {
                if(s.format.at(i)=='\\') { ++i; continue; }
                if(s.format.at(i)=='"') {
                    issue(result,"format_quote","A quote inside the format must be written \\\"",s.authorId,"format");
                    break;
                }
            }
            if(s.format.endsWith('\\') && !s.format.endsWith("\\\\"))
                issue(result,"format_escape","The format ends in an unfinished escape",s.authorId,"format");
            QString problem;
            const int wanted=conversions(s.format,&problem);
            if(wanted<0) issue(result,"format_conversion",problem,s.authorId,"format");
            else if(wanted!=s.values.size())
                issue(result,"format_arity",QString("The format has %1 conversion(s) but the block gives %2 value(s)")
                      .arg(wanted).arg(s.values.size()),s.authorId,"format");
            for(int i=0;i<s.values.size();++i)
                checkExpression(s,s.values[i],"value:"+QString::number(i),true);
            break;
        }
        }
    }
    for(const auto &v: variables) {
        bool used=false;
        for(const auto &s: statements) used|=s.kind==Statement::Kind::Assignment && s.variable==v.authorId;
        if(!used) issue(result,"unassigned_variable","Variable '"+v.name+"' is never assigned",v.authorId,"name",
                        Diagnostic::Warning);
    }
    return result;
}

ProgramEmission ProgramDocument::emitProgram(bool header,int firstLine) const
{
    ProgramEmission e;
    e.firstLine=firstLine;
    int line=firstLine;
    auto append=[&](const QString &text) { e.source.append(text.toUtf8()); };
    if(header) {
        const auto begin=e.source.size();
        append("// Generated by Surface Evolver GUI program document v1\n");
        e.spans.append({authorId,"header",begin,e.source.size(),line++});
        const auto idBegin=e.source.size();
        append("// @program "+authorId+"\n\n");
        e.spans.append({authorId,"header",idBegin,e.source.size(),line});
        line+=2;
    }
    for(const auto &s: statements) {
        const auto begin=e.source.size();
        QString error;
        const auto text=statementSource(s,&error);
        // Field spans are recorded against the exact bytes written.
        auto field=[&](const QString &role,const QString &value,int from) {
            const auto statementBytes=text.toUtf8();
            const auto valueBytes=value.trimmed().toUtf8();
            const auto at=valueBytes.isEmpty()?-1:statementBytes.indexOf(valueBytes,
                          text.left(from).toUtf8().size());
            if(at>=0) e.fields.append({s.authorId,role,begin+at,begin+at+valueBytes.size(),line});
            return at>=0?at+int(valueBytes.size()):from;
        };
        append(text.isEmpty()?"// incomplete block: "+error:text);
        if(!text.isEmpty()) {
            switch(s.kind) {
            case Statement::Kind::Action: {
                e.fields.append({s.authorId,"action",begin,begin+text.toUtf8().size(),line});
                if(const auto *spec=Actions::find(s.actionId))
                    for(const auto &p: spec->parameters)
                        if(Actions::applies(p,s.arguments) && !s.arguments.value(p.id).trimmed().isEmpty()) {
                            const auto piece=Actions::substitute(p,s.arguments.value(p.id));
                            field("argument:"+p.id,piece,0);
                        }
                break;
            }
            case Statement::Kind::Assignment: {
                int at=field("variable",variable(s.variable)->name,0);
                at=field("operator",s.assignOperator,at);
                field("expression",s.expression,at);
                break;
            }
            case Statement::Kind::Print:
                field("expression",s.expression,5);
                break;
            case Statement::Kind::Printf: {
                int at=field("format",s.format,7);
                for(int i=0;i<s.values.size();++i) at=field("value:"+QString::number(i),s.values[i],at);
                break;
            }
            }
        }
        append("  // @author "+s.authorId+"\n");
        e.spans.append({s.authorId,"statement",begin,e.source.size(),line});
        const auto separator=e.source.size();
        append("\n");
        e.spans.append({s.authorId,"separator",separator,e.source.size(),line+1});
        line+=2;
    }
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

ProgramLocation ProgramDocument::locate(const ProgramEmission &emission,int line) const
{
    ProgramLocation where;
    for(const auto &span: emission.spans)
        if(span.line==line && (span.role=="statement" || span.role=="separator")) {
            where.statement=span.authorId;
            where.index=statementIndex(span.authorId);
            where.exact=true;
            where.explanation=span.role=="statement"?
                QString("line %1 is block %2's statement").arg(line).arg(where.index+1):
                QString("line %1 follows block %2's statement; the engine reports an error there once it has "
                        "read the statement's newline").arg(line).arg(where.index+1);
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
        where.explanation=QString("line %1 is outside every block; nearest preceding block %2 (approximate)")
                          .arg(line).arg(where.index+1);
    } else where.explanation=QString("line %1 is outside every block").arg(line);
    return where;
}

QJsonObject ProgramDocument::toJson() const
{
    QJsonArray vars;
    for(const auto &v: variables) vars.append(QJsonObject{{"author_id",v.authorId},{"name",v.name}});
    QJsonArray blocks;
    for(const auto &s: statements) {
        QJsonObject o{{"author_id",s.authorId},{"kind",kindName(s.kind)}};
        switch(s.kind) {
        case Statement::Kind::Action: {
            o.insert("action_id",s.actionId);
            QJsonObject args;
            for(auto it=s.arguments.cbegin();it!=s.arguments.cend();++it) args.insert(it.key(),it.value());
            o.insert("arguments",args);
            break;
        }
        case Statement::Kind::Assignment:
            o.insert("variable",s.variable); o.insert("operator",s.assignOperator);
            o.insert("expression",s.expression);
            break;
        case Statement::Kind::Print:
            o.insert("expression",s.expression);
            break;
        case Statement::Kind::Printf: {
            o.insert("format",s.format);
            QJsonArray values; for(const auto &v: s.values) values.append(v);
            o.insert("values",values);
            break;
        }
        }
        blocks.append(o);
    }
    return QJsonObject{{"format_version",FormatVersion},{"kind","evolver-program"},{"author_id",authorId},
                       {"variables",vars},{"top_level",blocks}};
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
        program.variables.append({o.value("author_id").toString(),o.value("name").toString()});
    }
    for(const auto &value: root.value("top_level").toArray()) {
        const auto o=value.toObject();
        const auto kind=kindFromName(o.value("kind").toString());
        if(!kind) return fail("unknown_block","Unknown block kind '"+o.value("kind").toString()+"'");
        Statement s;
        s.authorId=o.value("author_id").toString();
        s.kind=*kind;
        s.actionId=o.value("action_id").toString();
        const auto args=o.value("arguments").toObject();
        for(auto it=args.begin();it!=args.end();++it) s.arguments.insert(it.key(),it.value().toString());
        s.variable=o.value("variable").toString();
        if(o.contains("operator")) s.assignOperator=o.value("operator").toString();
        s.expression=o.value("expression").toString();
        s.format=o.value("format").toString();
        for(const auto &v: o.value("values").toArray()) s.values.append(v.toString());
        program.statements.append(s);
    }
    QSet<QString> ids;
    for(const auto &v: program.variables) {
        if(!isAuthorId(v.authorId) || ids.contains(v.authorId))
            return fail("invalid_id","Variable '"+v.name+"' has a missing or duplicate AuthorId");
        ids.insert(v.authorId);
    }
    for(const auto &s: program.statements) {
        if(!isAuthorId(s.authorId) || ids.contains(s.authorId))
            return fail("invalid_id","A block has a missing or duplicate AuthorId");
        ids.insert(s.authorId);
        if(s.kind==Statement::Kind::Assignment && !program.variable(s.variable))
            return fail("unknown_variable","An assignment names a variable the document does not declare");
    }
    if(diagnostics) *diagnostics=local;
    return program;
}

// ---- ProgramEditor -----------------------------------------------------------

ProgramEditor::ProgramEditor()
{
    states.append({ProgramDocument::empty(),"New program"});
}

void ProgramEditor::newProgram()
{
    states={{ProgramDocument::empty(),"New program"}};
    cursor=0;
}

bool ProgramEditor::load(const QByteArray &json,QString *why)
{
    QList<Diagnostic> diagnostics;
    const auto program=ProgramDocument::deserialize(json,&diagnostics);
    if(!program) { if(why) *why=diagnostics.value(0).message; return false; }
    states={{*program,"Open program"}};
    cursor=0;
    return true;
}

bool ProgramEditor::commit(ProgramDocument draft,const QString &action,QString *why)
{
    // A structural refusal (ids, names) is kept out of the history.  Value
    // problems such as an unfinished expression are allowed into the
    // document and shown, as a half-typed field would be; they block Check,
    // Run and export.
    for(const auto &d: draft.validate(modelParameters))
        if(d.severity==Diagnostic::Error &&
                (d.code=="invalid_id" || d.code=="variable_name" || d.code=="duplicate_variable" ||
                 d.code=="unknown_action" || d.code=="action_not_in_programs" || d.code=="unknown_variable")) {
            if(why) *why=d.message;
            return false;
        }
    states.resize(cursor+1);
    states.append({draft,action});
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
    QVector<ProgramVariable> kept;
    for(const auto &v: draft.variables) {
        bool used=false;
        for(const auto &s: draft.statements) used|=s.kind==Statement::Kind::Assignment && s.variable==v.authorId;
        if(used) kept.append(v);
    }
    draft.variables=kept;
}

bool ProgramEditor::insertStatement(Statement statement,int index,const QString &action,QString *why,
                                    const QString &variableName)
{
    auto draft=program();
    if(!isAuthorId(statement.authorId) || draft.statementIndex(statement.authorId)>=0)
        statement.authorId=newAuthorId();
    if(statement.kind==Statement::Kind::Assignment && !variableName.isEmpty()) {
        const auto problem=ProgramDocument::variableNameProblem(variableName);
        if(!problem.isEmpty()) { if(why) *why=problem; return false; }
        statement.variable=variableForName(draft,variableName);
    }
    if(index<0 || index>draft.statements.size()) index=draft.statements.size();
    draft.statements.insert(index,statement);
    return commit(draft,action,why);
}

bool ProgramEditor::replaceStatement(const AuthorId &id,Statement statement,const QString &action,QString *why,
                                     const QString &variableName)
{
    auto draft=program();
    const int index=draft.statementIndex(id);
    if(index<0) { if(why) *why="There is no such block"; return false; }
    if(statement.kind==Statement::Kind::Assignment && !variableName.isEmpty()) {
        const auto problem=ProgramDocument::variableNameProblem(variableName);
        if(!problem.isEmpty()) { if(why) *why=problem; return false; }
        statement.variable=variableForName(draft,variableName);
    }
    statement.authorId=id;
    draft.statements[index]=statement;
    pruneVariables(draft);
    return commit(draft,action,why);
}

bool ProgramEditor::removeStatement(const AuthorId &id,QString *why)
{
    auto draft=program();
    const int index=draft.statementIndex(id);
    if(index<0) { if(why) *why="There is no such block"; return false; }
    draft.statements.removeAt(index);
    pruneVariables(draft);
    return commit(draft,QString("Delete block %1").arg(index+1),why);
}

bool ProgramEditor::moveStatement(const AuthorId &id,int delta,QString *why)
{
    auto draft=program();
    const int index=draft.statementIndex(id);
    const int target=index+delta;
    if(index<0 || target<0 || target>=draft.statements.size()) {
        if(why) *why="The block cannot move further";
        return false;
    }
    draft.statements.move(index,target);
    return commit(draft,QString("Move block %1 to %2").arg(index+1).arg(target+1),why);
}

bool ProgramEditor::renameVariable(const AuthorId &id,const QString &name,QString *why)
{
    auto draft=program();
    ProgramVariable *v=nullptr;
    for(auto &candidate: draft.variables) if(candidate.authorId==id) v=&candidate;
    if(!v) { if(why) *why="There is no such variable"; return false; }
    const auto problem=ProgramDocument::variableNameProblem(name);
    if(!problem.isEmpty()) { if(why) *why=problem; return false; }
    if(const auto *other=draft.variableNamed(name); other && other->authorId!=id) {
        if(why) *why="Another variable is already named '"+name+"'";
        return false;
    }
    const auto old=v->name;
    v->name=name;
    // References are rebound by rewriting the symbol nodes of each exact
    // expression; nothing else in the text changes.
    Expressions::Context context;
    context.where=Expressions::Context::Command;
    context.allowUnknownSymbols=true;
    auto rewrite=[&](QString &text) {
        auto parsed=Expressions::parse(text,context);
        if(!parsed.expr) return;
        QStringList symbols; collectSymbols(*parsed.expr,symbols);
        if(!symbols.contains(old,Qt::CaseInsensitive)) return;
        renameSymbols(*parsed.expr,old,name);
        text=Expressions::emitSource(*parsed.expr);
    };
    for(auto &s: draft.statements) {
        rewrite(s.expression);
        for(auto &value: s.values) rewrite(value);
    }
    return commit(draft,"Rename variable "+old+" to "+name,why);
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
