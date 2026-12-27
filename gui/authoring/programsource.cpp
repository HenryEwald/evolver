#include "programsource.h"

#include "expression.h"
#include "../actions.h"

#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cstring>
#include <functional>

namespace Authoring {

namespace {

struct KeywordRow { const char *name; const char *table; };
const KeywordRow keywordRows[]={
#include "keywordcatalog.inc"
};

bool isKeyword(const QString &word)
{
    static const QSet<QString> words=[] {
        QSet<QString> set;
        for(const auto &row: keywordRows) set.insert(QString::fromLatin1(row.name));
        for(const auto &variable: Expressions::internalVariables()) set.insert(variable.name);
        return set;
    }();
    return words.contains(word.toLower());
}

const QStringList elementWords={"vertex","vertices","edge","edges","facet","facets","body","bodies","facetedge",
                                 "facetedges"};

QString singularElement(const QString &word)
{
    const auto w=word.toLower();
    if(w=="vertices") return "vertex";
    if(w=="edges") return "edge";
    if(w=="facets") return "facet";
    if(w=="bodies") return "body";
    if(w=="facetedges") return "facetedge";
    return w;
}

// Tokens after which a newline does not end a top-level command
// (src/datafile.lex yywrap: an open operator, comma or control keyword).
bool continuationToken(const ProgramToken &t)
{
    static const QSet<QString> punct={"+","-","*","/","%","^",",","=","?",":","||","&&","!","==",">","<","<=",
                                      ">=","!=",":=","::=",":::="};
    static const QSet<QString> words={"do","for","while","if","else","then","set","define","where","function",
                                      "procedure","on_constraint","hit_constraint","on_boundary","and","or","not"};
    if(t.kind==ProgramToken::Punct) return punct.contains(t.text);
    if(t.kind==ProgramToken::Identifier) return words.contains(t.text.toLower());
    return false;
}

// ---- lexer --------------------------------------------------------------------------

struct LexError { qsizetype at; int line; QString message; QString code; };

QVector<ProgramToken> lex(const QByteArray &b,int firstLine)
{
    QVector<ProgramToken> out;
    int line=firstLine;
    qsizetype i=0;
    const qsizetype n=b.size();
    auto push=[&](ProgramToken::Kind kind,qsizetype begin,qsizetype end,int at) {
        ProgramToken t; t.kind=kind; t.begin=begin; t.end=end; t.line=at;
        t.text=QString::fromUtf8(b.mid(begin,end-begin));
        out.append(t);
    };
    auto isDigit=[](char c) { return c>='0' && c<='9'; };
    auto isIdentStart=[](char c) { return (c>='A' && c<='Z') || (c>='a' && c<='z') || c=='_'; };
    auto isIdent=[&](char c) { return isIdentStart(c) || isDigit(c); };
    static const char *multi[]={":::=","::=",">>>",":=","+=","-=","*=","/=","==","!=","<=",">=","&&","||",">>"};
    while(i<n) {
        const char c=b[i];
        const qsizetype start=i;
        if(c=='\n') { push(ProgramToken::Newline,i,i+1,line); ++line; ++i; continue; }
        if(c=='\r' && i+1<n && b[i+1]=='\n') { push(ProgramToken::Newline,i,i+2,line); ++line; i+=2; continue; }
        if(c==' ' || c=='\t' || c=='\r' || c=='\f' || c=='\v') {
            while(i<n && (b[i]==' ' || b[i]=='\t' || b[i]=='\f' || b[i]=='\v' || (b[i]=='\r' && !(i+1<n && b[i+1]=='\n'))))
                ++i;
            push(ProgramToken::Space,start,i,line);
            continue;
        }
        if(c=='\\') {
            // A backslash at the end of a line joins the next line (measured).
            qsizetype j=i+1;
            while(j<n && (b[j]==' ' || b[j]=='\t')) ++j;
            if(j<n && (b[j]=='\n' || (b[j]=='\r' && j+1<n && b[j+1]=='\n'))) {
                j+=b[j]=='\r'?2:1;
                push(ProgramToken::Splice,i,j,line);
                ++line; i=j;
                continue;
            }
            throw LexError{i,line,"A backslash outside a string is only a line splice at the end of a line",QString()};
        }
        if(c=='/' && i+1<n && b[i+1]=='/') {
            while(i<n && b[i]!='\n' && !(b[i]=='\r' && i+1<n && b[i+1]=='\n')) ++i;
            push(ProgramToken::Comment,start,i,line);
            continue;
        }
        if(c=='/' && i+1<n && b[i+1]=='*') {
            const int at=line;
            i+=2;
            while(i<n && !(b[i]=='*' && i+1<n && b[i+1]=='/')) { if(b[i]=='\n') ++line; ++i; }
            if(i>=n) throw LexError{start,at,"The comment is never closed (engine error 2325, end of file in comment)","2325"};
            i+=2;
            push(ProgramToken::Comment,start,i,at);
            continue;
        }
        if(c=='"') {
            // The engine keeps reading lines until the quote closes
            // (measured: at the end of a file it waits for more input).
            const int at=line;
            ++i;
            while(i<n && b[i]!='"') {
                if(b[i]=='\\' && i+1<n) { if(b[i+1]=='\n') ++line; i+=2; continue; }
                if(b[i]=='\n') ++line;
                ++i;
            }
            if(i>=n) throw LexError{start,at,"The string is never closed: the engine would read everything after it, "
                                             "and then wait for more input, as part of the string (measured)",QString()};
            ++i;
            push(ProgramToken::String,start,i,at);
            continue;
        }
        if(c=='\'') {
            if(i+2<n && b[i+2]=='\'' && b[i+1]!='\n') { push(ProgramToken::Character,i,i+3,line); i+=3; continue; }
            throw LexError{start,line,"A quoted single-letter command is one letter between single quotes",QString()};
        }
        if(isDigit(c) || (c=='.' && i+1<n && isDigit(b[i+1]))) {
            if(c=='0' && i+1<n && (b[i+1]=='x' || b[i+1]=='X')) {
                i+=2;
                while(i<n && (isDigit(b[i]) || (b[i]>='a' && b[i]<='f') || (b[i]>='A' && b[i]<='F'))) ++i;
            } else {
                while(i<n && isDigit(b[i])) ++i;
                if(i<n && b[i]=='.') { ++i; while(i<n && isDigit(b[i])) ++i; }
                if(i<n && (b[i]=='e' || b[i]=='E')) {
                    qsizetype j=i+1;
                    if(j<n && (b[j]=='+' || b[j]=='-')) ++j;
                    if(j<n && isDigit(b[j])) { i=j; while(i<n && isDigit(b[i])) ++i; }
                }
            }
            push(ProgramToken::Number,start,i,line);
            continue;
        }
        if(isIdentStart(c)) {
            while(i<n && isIdent(b[i])) ++i;
            push(ProgramToken::Identifier,start,i,line);
            continue;
        }
        bool matched=false;
        for(const auto *m: multi) {
            const qsizetype len=qsizetype(strlen(m));
            if(i+len<=n && b.mid(i,len)==QByteArray(m)) {
                push(ProgramToken::Punct,i,i+len,line); i+=len; matched=true; break;
            }
        }
        if(matched) continue;
        if(QByteArray("(){}[];,+-*/%^<>=!?:.@|&~#$`").contains(c)) {
            push(ProgramToken::Punct,i,i+1,line); ++i;
            continue;
        }
        throw LexError{i,line,uchar(c)>=0x80?QString("A non-ASCII character outside a string or comment (engine "
                                                     "error 3658, illegal character)"):
                                  QString("Illegal character '%1' (engine error 3658)").arg(QChar(c)),"3658"};
    }
    return out;
}

// ---- parser --------------------------------------------------------------------------

struct Lexeme { bool identifier; QString text; int begin,end; };

// Tokens of an expression text, for a minimal patch.
QVector<Lexeme> lexemes(const QString &text)
{
    QVector<Lexeme> out;
    static const QRegularExpression token("\"(?:[^\"\\\\]|\\\\.)*\"|[A-Za-z_][A-Za-z0-9_]*|\\d*\\.?\\d+(?:[eE][+-]?\\d+)?|"
                                          ":=|\\+=|-=|\\*=|/=|==|!=|<=|>=|&&|\\|\\||\\S");
    auto it=token.globalMatch(text);
    while(it.hasNext()) {
        const auto m=it.next();
        const auto t=m.captured(0);
        const bool id=!t.isEmpty() && (t[0].isLetter() || t[0]=='_');
        out.append({id,t,int(m.capturedStart()),int(m.capturedEnd())});
    }
    return out;
}

// The same text up to spacing: its lexemes in order.
QString lexemeKey(const QString &text)
{
    QStringList parts;
    for(const auto &l: lexemes(text)) parts<<l.text;
    return parts.join(QChar(0x1f));
}

struct Invalid { qsizetype at; QString message; QString code; };
struct Unsupported { QString coverage; QString reason; };

struct ElementName { QString name; QString element; AuthorId owner; };

// The expression parser's view of a text: parsed with the element names in
// scope and every unknown name allowed (the validator judges names).
std::optional<Expressions::Expr> parseExpression(const QString &text,const QVector<ElementName> &elements)
{
    Expressions::Context context;
    context.where=Expressions::Context::Command;
    context.allowUnknownSymbols=true;
    for(const auto &e: elements) context.elements.append({e.name,e.element});
    auto parsed=Expressions::parse(text,context);
    if(!parsed.expr) return std::nullopt;
    return *parsed.expr;
}

struct Parser {
    const QByteArray &src;
    QVector<ProgramToken> tokens;
    QVector<int> sig;              // significant token indices
    QVector<bool> nl;              // a newline precedes significant token i
    int p=0;

    ProgramDocument doc;
    QHash<AuthorId,ProgramStatementSyntax> syntax;
    QHash<QString,AuthorId> globals;           // lower name -> entity
    QVector<QVector<AuthorId>> frames;         // locals and parameters in scope
    QVector<ElementName> elements;             // enclosing foreach element names
    QHash<QString,QString> definedLater;       // lower name -> role of a top-level definition
    QList<SourceDiagnostic> warnings;
    // 21aa: inside backquotes a '`' ends a command; inside a subcommand a
    // line `q` ends its commands.
    int backquotes=0,subcommands=0;
    bool redirectAt(int i) const { return is(i,">>") || is(i,">>>") || is(i,"|"); }

    explicit Parser(const QByteArray &bytes,const QVector<ProgramToken> &t) : src(bytes), tokens(t) {
        bool newline=false;
        for(int i=0;i<tokens.size();++i) {
            const auto k=tokens[i].kind;
            if(k==ProgramToken::Newline) { newline=true; continue; }
            if(k==ProgramToken::Space || k==ProgramToken::Comment || k==ProgramToken::Splice) continue;
            sig.append(i); nl.append(newline); newline=false;
        }
    }

    // ---- token access -----------------------------------------------------------
    bool end(int i) const { return i>=sig.size(); }
    const ProgramToken &tok(int i) const { static const ProgramToken none; return end(i)?none:tokens[sig[i]]; }
    qsizetype B(int i) const { return end(i)?src.size():tok(i).begin; }
    qsizetype E(int i) const { return end(i)?src.size():tok(i).end; }
    bool is(int i,const QString &text) const {
        if(end(i)) return false;
        const auto &t=tok(i);
        if(t.kind==ProgramToken::Identifier) return t.text.compare(text,Qt::CaseInsensitive)==0;
        return t.kind==ProgramToken::Punct && t.text==text;
    }
    bool ident(int i) const { return !end(i) && tok(i).kind==ProgramToken::Identifier; }
    QString word(int i) const { return ident(i)?tok(i).text.toLower():QString(); }
    QString text(int from,int to) const {   // significant tokens [from, to)
        if(to<=from) return QString();
        return QString::fromUtf8(src.mid(B(from),E(to-1)-B(from)));
    }
    // A newline before token i ends a top-level command here.
    bool boundary(int i,bool top) const {
        if(end(i)) return true;
        return top && nl[i] && i>0 && !continuationToken(tok(i-1));
    }
    bool commentBetween(int from,int to) const {
        if(to<=from || end(from)) return false;
        for(int k=sig[from];k<(end(to-1)?tokens.size():sig[to-1]);++k)
            if(tokens[k].kind==ProgramToken::Comment) return true;
        return false;
    }
    [[noreturn]] void invalid(int i,const QString &message,const QString &code={}) const {
        throw Invalid{B(i),message,code};
    }

    // ---- expressions ------------------------------------------------------------
    // The significant tokens of one expression from `from`: it ends before a
    // ';', a closing bracket or brace of an enclosing construct, a control
    // keyword, one of `stops` at bracket depth 0, or a newline that ends a
    // top-level command.
    int scan(int from,bool top,const QStringList &stops={}) const {
        static const QStringList words={"then","do","else","while","where"};
        int depth=0,i=from;
        while(!end(i)) {
            if(depth==0) {
                if(i>from && boundary(i,top)) break;
                // A command word on a new line never continues an expression:
                // inside braces the engine reads it as a missing ';' (2333).
                if(i>from && nl[i] && !continuationToken(tok(i-1)) && statementStart(i)) break;
                if(is(i,";") || is(i,"}") || is(i,"{") || is(i,")") || is(i,"]")) break;
                if(ident(i) && words.contains(word(i))) break;
                // 21aa: a redirection never continues an expression, and a
                // backquote ends one inside backquoted commands.
                if(redirectAt(i) || (backquotes>0 && is(i,"`"))) break;
                bool stop=false;
                for(const auto &s: stops) stop|=is(i,s);
                if(stop) break;
            }
            if(is(i,"(") || is(i,"[")) ++depth;
            else if(is(i,")") || is(i,"]")) --depth;
            else if(depth>0 && (is(i,"{") || is(i,"}"))) invalid(i,"A brace inside brackets");
            ++i;
        }
        if(depth>0) invalid(from,"A parenthesis or bracket is never closed","2401");
        return i;
    }
    // One expression field: its exact text, checked by the V06 parser.
    QString expression(int from,int to,Statement &,ProgramStatementSyntax &syn,const QString &role,
                       const QVector<ElementName> &scope) {
        if(to<=from) throw Unsupported{"roundtrip.opaque","an expression is missing"};
        if(commentBetween(from,to)) throw Unsupported{"lex.comments","a comment inside an expression"};
        const auto value=text(from,to);
        if(!parseExpression(value,scope))
            throw Unsupported{"roundtrip.opaque","'"+value+"' is not understood by the expression parser"};
        syn.fields.insert(role,{B(from),E(to-1)});
        return value;
    }
    QString expr(int &i,bool top,Statement &s,ProgramStatementSyntax &syn,const QString &role,
                 const QStringList &stops={}) {
        const int to=scan(i,top,stops);
        const auto value=expression(i,to,s,syn,role,elements);
        i=to;
        return value;
    }

    // ---- scopes --------------------------------------------------------------------
    const ProgramVariable *entity(const AuthorId &id) const { return doc.variable(id); }
    AuthorId scoped(const QString &name) const {
        for(int f=frames.size()-1;f>=0;--f)
            for(int j=frames[f].size()-1;j>=0;--j)
                if(const auto *v=entity(frames[f][j]); v && v->name.compare(name,Qt::CaseInsensitive)==0)
                    return v->authorId;
        return AuthorId();
    }
    AuthorId newEntity(const QString &name,const QString &role,const QString &type={},const AuthorId &owner={}) {
        ProgramVariable v; v.authorId=newAuthorId(); v.name=name; v.role=role; v.type=type; v.owner=owner;
        doc.variables.append(v);
        if(role!="local" && role!="parameter") globals.insert(name.toLower(),v.authorId);
        return v.authorId;
    }
    // The entity an assigned name denotes here; a new name is a new global.
    AuthorId target(const QString &name) {
        if(const auto local=scoped(name); !local.isEmpty()) return local;
        if(globals.contains(name.toLower())) return globals.value(name.toLower());
        return newEntity(name,"global");
    }
    // A callable of this program by name: already defined, or defined later
    // at the top level (the validator reports a use before the definition).
    AuthorId callable(const QString &name,const QString &role) {
        const auto key=name.toLower();
        if(globals.contains(key)) {
            const auto *v=entity(globals.value(key));
            return v && v->role==role?v->authorId:AuthorId();
        }
        if(definedLater.value(key)==role) return newEntity(name,role);
        return AuthorId();
    }
    // A callable created by an earlier use gets its first definition as owner.
    void claim(const AuthorId &id,const AuthorId &definition,const QString &type) {
        for(auto &v: doc.variables)
            if(v.authorId==id && v.owner.isEmpty()) { v.owner=definition; if(!type.isEmpty()) v.type=type; }
    }
    const ElementName *element(const QString &name) const {
        for(int i=elements.size()-1;i>=0;--i)
            if(elements[i].name.compare(name,Qt::CaseInsensitive)==0) return &elements[i];
        return nullptr;
    }

    // ---- statements -------------------------------------------------------------------
    struct Saved {
        int p; QVector<ProgramVariable> variables; QHash<QString,AuthorId> globals;
        QVector<QVector<AuthorId>> frames; QVector<ElementName> elements;
        QHash<AuthorId,ProgramStatementSyntax> syntax; int warnings;
    };
    Saved save() const { return {p,doc.variables,globals,frames,elements,syntax,int(warnings.size())}; }
    void restore(const Saved &s) {
        p=s.p; doc.variables=s.variables; globals=s.globals; frames=s.frames; elements=s.elements;
        syntax=s.syntax; while(warnings.size()>s.warnings) warnings.removeLast();
    }

    // The extent of a command the parser does not model, by the engine's own
    // boundary rules: to a ';' or a closing brace at depth 0, or (top level)
    // to a newline that ends the command.
    int skip(int from,bool top) const {
        int depth=0,i=from,ifs=0;
        bool header=is(from,"procedure") || is(from,"function");
        while(!end(i)) {
            if(depth==0 && ident(i) && word(i)=="if") ++ifs;
            if(depth==0 && i>from) {
                if(is(i,";") || is(i,"}") || is(i,")") || is(i,"]")) break;
                if(backquotes>0 && is(i,"`")) break;   // 21aa
                // 21v: an `else` the kept text did not open belongs to the
                // enclosing if (`if a then kept(1) else b`).
                if(ident(i) && word(i)=="else" && ifs==0) break;
                if(ident(i) && word(i)=="else") --ifs;
                if(!header && boundary(i,top)) break;
            }
            if(is(i,"(") || is(i,"[") || is(i,"{")) ++depth;
            else if(is(i,")") || is(i,"]") || is(i,"}")) {
                --depth;
                if(depth<0) invalid(i,"An unmatched closing bracket");
                if(depth==0 && is(i,"}")) header=false;
            }
            ++i;
        }
        if(depth>0) invalid(from,"A brace, parenthesis or bracket opened here is never closed","2401");
        return i;
    }

    // Whether token i starts a statement the parser recognizes by its first
    // word, for the missing-';' diagnosis inside braces.
    bool statementStart(int i) const {
        static const QStringList words={"print","printf","if","while","for","foreach","do","procedure","function",
                                        "local","define","return","break","continue","set","unset",
                                        "errprintf","binary_printf","abort","quit","exit","bye",   // 21z
                                        "exec","subcommand","read","load","permload","addload","dump","logfile",
                                        "keylogfile","system","chdir","parallel_exec","task_exec"};
        if(!ident(i)) return false;
        if(words.contains(word(i))) return true;
        if(attributeTargetAt(i)) return true;
        return is(i+1,":=") || is(i+1,"::=") || is(i+1,"+=") || is(i+1,"-=") || is(i+1,"*=") || is(i+1,"/=");
    }

    // 21x-targets: `name.attribute op` for a quantity, method instance or
    // variable attribute (an element name is read as an element before).
    bool attributeTargetAt(int i) const {
        if(!ident(i) || tok(i).text.size()<2 || !is(i+1,".") || !ident(i+2)) return false;
        static const QStringList operators={":=","::=","+=","-=","*=","/="};
        return !end(i+3) && operators.contains(tok(i+3).text);
    }

    Statement opaque(int from,int to,const QString &coverage,const QString &reason,ProgramStatementSyntax &syn) {
        Statement s;
        s.authorId=newAuthorId();
        s.kind=Statement::Kind::Opaque;
        s.text=text(from,to);
        s.coverage=coverage.isEmpty() || coverage=="roundtrip.opaque"?opaqueCoverage(s.text):coverage;
        syn.begin=B(from); syn.end=E(to-1);
        Q_UNUSED(reason);
        return s;
    }

    // One statement at p, with its syntax; an Opaque block when the grammar
    // below does not model it.  `braced`: inside braces (the statement must
    // be followed by ';' or '}').
    Statement statement(bool top,bool braced,ProgramStatementSyntax &syn) {
        const int start=p;
        const auto saved=save();
        try {
            Statement s=modeled(top,syn);
            // 21aa: a redirection after any simple command or braced block
            // (src/command.yac `command REDIRECT_ stringexpr`, REDIRECTOVER_,
            // PIPE_).  A second one stays kept text.
            if(Statement::redirectable(s.kind) && s.redirect.isEmpty() && redirectAt(p) && !boundary(p,top)) {
                s.redirect=tok(p).text;
                syn.fields.insert("redirect",{B(p),E(p)});
                ++p;
                if(end(p) || boundary(p,top))
                    throw Unsupported{"program.files","a redirection without a file or command"};
                s.target=expr(p,top,s,syn,"target",{">>",">>>","|"});
                syn.end=E(p-1);
            }
            if(redirectAt(p) && !boundary(p,top))
                throw Unsupported{"program.files","a second redirection of a redirected command"};
            // The command must end here.
            if(is(p,"else") || is(p,"while")) {
                // The enclosing if or do loop reads it.
            } else if(backquotes>0 && is(p,"`")) {
                // 21aa: the backquoted commands end here.
            } else if(braced) {
                if(!end(p) && !is(p,";") && !is(p,"}")) {
                    if(nl[p] && statementStart(p))
                        invalid(p,"A ';' is missing between two commands inside braces (engine error 2333, missing "
                                  "semicolon)","2333");
                    throw Unsupported{"roundtrip.opaque","text after the command"};
                }
            } else if(!end(p) && !is(p,";") && !boundary(p,top) && !is(p,"}") && !is(p,")")) {
                throw Unsupported{"roundtrip.opaque","text after the command on the same line"};
            }
            return s;
        } catch(const Unsupported &u) {
            restore(saved);
            if(is(start,"else"))
                invalid(start,"'else' begins a new command here: at the top level the else must follow its if "
                              "on the same line (engine error 2335, measured)","2335");
            // A command form of the action registry, before keeping the text.
            try {
                Statement s;
                s.authorId=newAuthorId();
                ProgramStatementSyntax registry;
                registry.begin=B(p);
                s=action(s,registry,top);
                syn=registry;
                return s;
            } catch(const Unsupported &) {
                restore(saved);
            }
            const int to=skip(start,top);
            if(to==start) invalid(start,"A command is missing");
            p=to;
            ProgramStatementSyntax fresh;
            auto s=opaque(start,to,u.coverage,u.reason,fresh);
            syn=fresh;
            return s;
        }
    }

    // A body: a braced block, or a single statement.
    void body(QVector<Statement> &into,bool top,ProgramStatementSyntax &owner,const QString &slot,
              const QString &what) {
        ProgramContainerSyntax c;
        if(is(p,"{")) {
            const int open=p;
            ++p;
            c.braced=true;
            c.begin=afterLineComment(E(open));
            list(into,false,true);
            if(!is(p,"}")) invalid(open,"The brace of this "+what+" is never closed","2401");
            c.end=B(p);
            ++p;
        } else {
            if(end(p) || boundary(p,top) || is(p,";") || is(p,"}"))
                invalid(p>0?p-1:p,"The "+what+" has no body here");
            ProgramStatementSyntax childSyntax;
            auto child=statement(top,false,childSyntax);
            childSyntax.leadBegin=childSyntax.begin;
            childSyntax.terminatorEnd=childSyntax.trailingEnd=childSyntax.end;
            syntax.insert(child.authorId,childSyntax);
            c.braced=false; c.begin=childSyntax.begin; c.end=childSyntax.end;
            into.append(child);
        }
        owner.containers.insert(slot,c);
    }

    // The end of a comment that is the rest of the line starting at `at`.
    qsizetype afterLineComment(qsizetype at) const {
        qsizetype result=at;
        for(const auto &t: tokens) {
            if(t.end<=at) continue;
            if(t.kind==ProgramToken::Space) continue;
            if(t.kind==ProgramToken::Comment && !QString::fromUtf8(src.mid(t.begin,t.end-t.begin)).contains('\n')) {
                result=t.end; continue;
            }
            break;
        }
        return result;
    }

    // Statements of a container until '}' (braced) or the end of the text.
    void list(QVector<Statement> &into,bool top,bool braced) {
        qsizetype lead=end(p)?src.size():B(p);
        // Leading trivia belongs to the first statement from the container's
        // region start; the caller sets it for the top level.
        if(p>0 && !end(p-1)) lead=afterLineComment(E(p-1));
        while(true) {
            while(is(p,";")) ++p;           // empty commands stay in the next block's leading trivia
            if(end(p)) { if(braced) return; break; }
            if(is(p,"}")) { if(braced) return; invalid(p,"A closing brace without an opening brace"); }
            // 21aa: a line `q` returns from a subcommand.
            if(subcommands>0 && !braced && ident(p) && tok(p).text=="q" && (p==0 || nl[p]) && (end(p+1) || nl[p+1]))
                return;
            ProgramStatementSyntax syn;
            auto s=statement(top,braced,syn);
            syn.leadBegin=lead;
            syn.terminatorEnd=syn.end;
            if(is(p,";")) { syn.terminated=true; syn.terminatorEnd=E(p); ++p; }
            syn.trailingEnd=syn.terminatorEnd;
            // A comment after the command owns the rest of its line when
            // nothing else follows on that line.
            if(end(p) || nl[p] || is(p,"}")) {
                const auto after=afterLineComment(syn.terminatorEnd);
                if(end(p) || after<=B(p)) syn.trailingEnd=after;
            }
            lead=syn.trailingEnd;
            syntax.insert(s.authorId,syn);
            into.append(s);
        }
    }

    // ---- the modeled grammar ------------------------------------------------------------
    Statement modeled(bool top,ProgramStatementSyntax &syn) {
        Statement s;
        s.authorId=newAuthorId();
        syn.begin=B(p);
        const auto w=word(p);
        auto finish=[&]() { syn.end=E(p-1); return s; };
        auto field=[&](const QString &role,int i) { syn.fields.insert(role,{B(i),E(i)}); };

        if(is(p,"{")) {
            s.kind=Statement::Kind::Block;
            body(s.body,top,syn,"body","block");
            syn.headerEnd=syn.begin+1;
            // `{ ... } N` repeats the block N times.
            if(!end(p) && !is(p,";") && !is(p,"}") && !is(p,")") && !is(p,"else") && !is(p,"while") &&
               !boundary(p,top) && !redirectAt(p) && !(backquotes>0 && is(p,"`")))
                s.condition=expr(p,top,s,syn,"condition");
            return finish();
        }
        if(w=="if") {
            s.kind=Statement::Kind::If;
            ++p;
            if(const int to=scan(p,top); !is(to,"then") || boundary(to,top))
                invalid(to>0?to-1:to,"An if needs 'then' after its test (engine error 2334)","2334");
            s.condition=expr(p,top,s,syn,"condition");
            ++p;
            syn.headerEnd=E(p-1);
            body(s.body,top,syn,"body","if");
            if(is(p,"else")) {
                if(boundary(p,top))
                    invalid(p,"'else' on a new line ends the if at the top level (engine error 2335, measured); "
                              "put the else on the if's last line","2335");
                field("else",p);
                ++p;
                s.hasElse=true;
                body(s.elseBody,top,syn,"else","else branch");
            }
            return finish();
        }
        if(w=="while") {
            s.kind=Statement::Kind::While;
            ++p;
            if(const int to=scan(p,top); !is(to,"do") || boundary(to,top))
                invalid(to>0?to-1:to,"A while loop needs 'do' after its test");
            s.condition=expr(p,top,s,syn,"condition");
            ++p;
            syn.headerEnd=E(p-1);
            body(s.body,top,syn,"body","while loop");
            return finish();
        }
        if(w=="do") {
            s.kind=Statement::Kind::DoWhile;
            ++p;
            syn.headerEnd=E(p-1);
            body(s.body,top,syn,"body","do loop");
            if(!is(p,"while") || boundary(p,top)) invalid(p>0?p-1:p,"A do loop needs 'while' and its test after the body");
            ++p;
            s.condition=expr(p,top,s,syn,"condition");
            return finish();
        }
        if(w=="for") {
            s.kind=Statement::Kind::For;
            ++p;
            if(!is(p,"(")) invalid(p,"A for loop needs '(' after 'for'");
            ++p;
            for(const QString slot: {"init","condition","step"}) {
                const QString closer=slot=="step"?")":";";
                if(slot=="condition") {
                    if(!is(p,";")) s.condition=expr(p,false,s,syn,"condition");
                } else if(!is(p,closer)) {
                    ProgramStatementSyntax part;
                    const int partStart=p;
                    auto inner=modeled(false,part);
                    if(inner.kind!=Statement::Kind::Assignment && inner.kind!=Statement::Kind::Action &&
                       inner.kind!=Statement::Kind::Print && inner.kind!=Statement::Kind::Printf &&
                       inner.kind!=Statement::Kind::ElementAssign)
                        throw Unsupported{"program.loops","a for loop part that is not one simple command"};
                    Q_UNUSED(partStart);
                    part.leadBegin=part.begin; part.terminatorEnd=part.trailingEnd=part.end;
                    syntax.insert(inner.authorId,part);
                    syn.containers.insert(slot,{false,part.begin,part.end});
                    (slot=="init"?s.init:s.step).append(inner);
                }
                if(!is(p,closer)) invalid(p,QString("A for loop header needs '%1' here").arg(closer));
                ++p;
            }
            syn.headerEnd=E(p-1);
            if(top && !end(p) && nl[p])
                invalid(p,"A for loop's command must start on the line of its header at the top level (engine "
                          "error 3988, measured)","3988");
            body(s.body,top,syn,"body","for loop");
            return finish();
        }
        if(w=="foreach") {
            s.kind=Statement::Kind::Foreach;
            ++p;
            selector(s,syn,top,true);
            if(is(p,"where")) { ++p; s.selector.where=expr(p,top,s,syn,"where",{}); }
            if(!is(p,"do") || boundary(p,top)) invalid(p>0?p-1:p,"A foreach loop needs 'do' before its body");
            ++p;
            syn.headerEnd=E(p-1);
            elements.append({s.selector.binding,s.selector.element,s.authorId});
            body(s.body,top,syn,"body","foreach loop");
            elements.removeLast();
            return finish();
        }
        // Task 52a: a named quantity's role (src/command.yac SET_
        // QUANTITY_NAME_ ENERGY_ | FIXED_ | CONSERVED_ | INFO_ONLY_).  Not an
        // element type, generator or bound element name, and nothing follows.
        if(w=="set" && ident(p+1) && !boundary(p+1,top) && !elementWords.contains(word(p+1)) &&
           !element(tok(p+1).text) &&
           std::none_of(elements.cbegin(),elements.cend(),[&](const ElementName &e) {
               return !e.name.isEmpty() && e.name.compare(tok(p+1).text,Qt::CaseInsensitive)==0; }) &&
           QStringList{"energy","fixed","conserved","info_only"}.contains(word(p+2)) && !boundary(p+2,top) &&
           (end(p+3) || boundary(p+3,top) || is(p+3,";") || is(p+3,"}") || is(p+3,"else"))) {
            s.kind=Statement::Kind::FixNamed;
            s.verb=w;
            field("verb",p);
            ++p;
            s.callee=tok(p).text;
            field("name",p);
            ++p;
            s.spelling=word(p);
            field("role",p);
            ++p;
            return finish();
        }
        if(w=="set" || w=="unset") {
            s.kind=Statement::Kind::SetAttribute;
            s.verb=w;
            field("verb",p);
            ++p;
            // 21w: the generator, or the enclosing element itself by name
            // (`set ff color red` inside `foreach facet ff`).
            if(selectorStart(p)) selector(s,syn,top,false);
            else if(!bound(s,syn)) throw Unsupported{"program.element_ops","set of something other than elements"};
            const bool isBound=s.selector.source==ElementSelector::Source::Bound;
            // `set ff.attr value` (setattribb: an optional dot before the
            // attribute).
            bool dotted=false;
            if(is(p,".") && ident(p+1)) { dotted=true; ++p; }
            auto known=[&](int i) {
                return findElementAttribute(word(i)) || word(i)=="quantity" || word(i)=="method_instance";
            };
            // An element name, then the attribute (`set edge ee attr value`).
            if(!isBound && !dotted && ident(p) && !known(p) && ident(p+1) && !boundary(p+1,top) &&
               !is(p+1,"where")) {
                // A valued keyword with nothing after it is the value
                // (`set body old_volume volume`), not the attribute.
                auto ends=[&](int i) { return end(i) || boundary(i,top) || is(i,"where") || is(i,";") || is(i,"}"); };
                const auto *second=findElementAttribute(word(p+1));
                bool name=known(p+1) && !(second && second->takesValue && ends(p+2));

                if(!name && extraAttributeName(tok(p+1).text)) {
                    // Both are names: the first is the attribute when the rest
                    // reads as its value, else it names the element.
                    const int to=scan(p+1,top);
                    auto scope=elements;
                    scope.append({QString(),s.selector.element,s.authorId});
                    name=!parseExpression(text(p+1,to),scope);
                }
                if(name) { s.selector.binding=tok(p).text; field("binding",p); ++p; }
            }
            if(!ident(p) || boundary(p,top)) throw Unsupported{"program.element_ops","a set without an attribute"};
            ElementName scopeName{s.selector.binding,s.selector.element,s.authorId};
            if(word(p)=="quantity" || word(p)=="method_instance") {
                // set/unset element_gen QUANTITY_ name | METHOD_INSTANCE_ name
                s.attribute=word(p);
                field("attribute",p);
                ++p;
                if(!ident(p) || boundary(p,top) || is(p,"where"))
                    throw Unsupported{"program.element_ops","a quantity or method instance without a name"};
                s.callee=tok(p).text;
                field("name",p);
                ++p;
            } else {
                const auto *info=findElementAttribute(word(p));
                if(!info && !extraAttributeName(tok(p).text))
                    throw Unsupported{"program.element_ops","an attribute the set grammar does not take"};
                // `set facet q` / `unset edge m`: a quantity or method
                // instance by its bare name (QUANTITY_NAME_, METHOD_NAME_);
                // an extra attribute always has a value.
                if(!info && (end(p+1) || boundary(p+1,top) || is(p+1,"where") || is(p+1,";") || is(p+1,"}") ||
                             is(p+1,"else"))) {
                    s.attribute="quantity";
                    s.spelling="bare";
                    s.callee=tok(p).text;
                    field("name",p);
                    ++p;
                    if(is(p,"where")) {
                        ++p;
                        elements.append(scopeName);
                        s.selector.where=expr(p,top,s,syn,"where");
                        elements.removeLast();
                    }
                    return finish();
                }
                s.attribute=info?info->name:tok(p).text;
                field("attribute",p);
                ++p;
                int n=0;
                while(is(p,"[")) {
                    ++p;
                    const int to=scan(p,false);
                    s.attributeIndices.append(expression(p,to,s,syn,"attribute_index:"+QString::number(n++),elements));
                    p=to;
                    if(!is(p,"]")) invalid(p,"An attribute index needs ']'");
                    ++p;
                }
                const bool value=info?(w=="unset"?info->unsetValue:info->takesValue):w=="set";
                if(!info && w=="unset") throw Unsupported{"program.element_ops","unset of an extra attribute"};
                if(value) {
                    if(end(p) || boundary(p,top) || is(p,"where") || is(p,";") || is(p,"}"))
                        throw Unsupported{"program.element_ops","a set without its value"};
                    elements.append(scopeName);
                    s.expression=expr(p,top,s,syn,"expression");
                    elements.removeLast();
                }
            }
            if(is(p,"where")) {
                ++p;
                elements.append(scopeName);
                s.selector.where=expr(p,top,s,syn,"where");
                elements.removeLast();
            }
            return finish();
        }
        // ---- 21aa --------------------------------------------------------------------
        auto ends=[&](int i) {
            return end(i) || boundary(i,top) || is(i,";") || is(i,"}") || is(i,"else") || redirectAt(i) ||
                   (backquotes>0 && is(i,"`"));
        };
        // ---- 21ac1: built-in runtime command forms with no registry
        // operation (src/command.yac SINGLE_LETTER_ [rexpr], RECALC_,
        // TOGGLENAME_ [toggle], HESSIAN_SEEK_ (also solve), REORDER_STORAGE_).  A form the
        // registry types (g 5, r, conj_grad on, hessian_seek 2) is refused
        // here so the action reads it; a letter, or the word solve, that the
        // program defines is its command.
        if(ident(p) && !is(p+1,":=") && !is(p+1,"::=") && !is(p+1,":::=") && !is(p+1,"(") && !is(p+1,"[") &&
           !is(p+1,".")) {
            const auto spelled=tok(p).text;
            const auto *command=ProgramDocument::runtimeCommand(spelled.size()==1?spelled:w);
            const bool letterTaken=(spelled.size()==1 || is(p,"solve")) &&
                                   (!callable(spelled,"command").isEmpty() || globals.contains(spelled.toLower()));
            if(command && !letterTaken) {
                const int at=p;
                const auto &argument=command->argument;
                if(argument=="count" && ends(p+1)) throw Unsupported{"roundtrip.opaque",spelled+" without a count"};
                if(command->verb=="g" && !ends(p+1) && tok(p+1).kind==ProgramToken::Number && ends(p+2))
                    throw Unsupported{"roundtrip.opaque","g with a literal count"};
                if((argument=="none" || argument=="state") && !ends(p+1) &&
                   !(argument=="state" && (is(p+1,"on") || is(p+1,"off")) && ends(p+2)))
                    throw Unsupported{"roundtrip.opaque",spelled+" with an argument"};
                s.kind=Statement::Kind::Runtime;
                s.verb=command->verb;
                field("verb",at);
                ++p;
                if(argument=="state" && !ends(p)) {
                    s.spelling=word(p);
                    field("toggle",p);
                    ++p;
                } else if((argument=="count" || argument=="repeat") && !ends(p))
                    s.condition=expr(p,top,s,syn,"condition",{">>",">>>","|"});
                return finish();
            }
        }
        // File and system commands (src/command.yac READ_, LOAD_, PERMLOAD_,
        // ADDLOAD_, DUMP_, LOGFILE_, KEYLOGFILE_, SYSTEM_, CHDIR_,
        // POSTSCRIPT_, OOGLFILE_, BINARY_OFF_FILE_, SHELL_).
        if(ident(p) && ProgramDocument::fileVerbs().contains(w) && !is(p+1,":=") && !is(p+1,"(")) {
            s.kind=Statement::Kind::File;
            s.verb=w;
            field("verb",p);
            ++p;
            if(w=="shell") return finish();
            if((w=="logfile" || w=="keylogfile") && (is(p,"off") || is(p,"on")) && !ends(p)) {
                s.spelling=word(p);
                field("toggle",p);
                ++p;
                return finish();
            }
            if(ends(p)) return finish();
            s.expression=expr(p,top,s,syn,"expression",{">>",">>>","|"});
            return finish();
        }
        // exec and its parallel forms (PARALLEL_EXEC_ stringexpr,
        // TASK_EXEC_ rexpr ',' stringexpr).
        if((w=="exec" || w=="parallel_exec" || w=="task_exec") && ident(p) &&
           !is(p+1,":=") && !is(p+1,"(")) {
            s.kind=Statement::Kind::Exec;
            s.verb=w;
            field("verb",p);
            ++p;
            if(w=="task_exec") {
                const int comma=scan(p,top,{","});
                if(!is(comma,",")) throw Unsupported{"program.parallel","task_exec needs a task number and comma"};
                s.condition=expression(p,comma,s,syn,"task",elements);
                p=comma+1;
            }
            if(ends(p)) throw Unsupported{w=="exec"?"program.exec":"program.parallel",
                                            w+" without its command text"};
            s.expression=expr(p,top,s,syn,"expression",{">>",">>>","|"});
            return finish();
        }
        // Whole-model list reports (LIST_ TOPINFO_, BOTTOMINFO_, ATTRIBUTE_,
        // PROCEDURES_, CONSTRAINT_ rexpr, BOUNDARY_ rexpr, QUANTITY_ name,
        // METHOD_INSTANCE_ name).
        if(w=="list" && ident(p+1) && !ends(p+1)) {
            auto second=word(p+1);
            if(second=="attribute") { second="attributes"; s.spelling="attribute"; }
            if(ProgramDocument::reportVerbs().contains(second)) {
                s.kind=Statement::Kind::Report;
                s.verb=second;
                p+=1;
                field("verb",p);
                ++p;
                if(second=="constraint" || second=="boundary") {
                    if(ends(p)) throw Unsupported{"program.action_blocks","list "+second+" without its number"};
                    s.expression=expr(p,top,s,syn,"expression",{">>",">>>","|"});
                } else if(second=="quantity" || second=="method_instance") {
                    if(!ident(p) || ends(p)) throw Unsupported{"program.action_blocks","list "+second+" without a name"};
                    s.callee=tok(p).text;
                    field("name",p);
                    ++p;
                }
                return finish();
            }
        }
        // The graphics output menu: P (or 'P', or P with its choice) and the
        // answer lines its prompts read from the program (src/display.c
        // display_file, do_gfile).  A P the program redefined is its command.
        // Single letters are case sensitive: only an earlier `P :::= { }`
        // makes P the program's command here.
        auto redefinedP=[&] {
            for(const auto &v: doc.variables) if(v.role=="command" && v.name=="P") return true;
            return false;
        };
        if((tok(p).kind==ProgramToken::Character && tok(p).text=="'P'") ||
           (ident(p) && tok(p).text=="P" && !redefinedP() && !is(p+1,":::="))) {
            if(!top)
                throw Unsupported{"program.action_blocks","the graphics menu inside a compound command reads its "
                                                          "answers after the whole command"};
            s.kind=Statement::Kind::GraphicsMenu;
            if(tok(p).kind==ProgramToken::Character) s.spelling="quoted";
            ++p;
            if(!end(p) && tok(p).kind==ProgramToken::Number && !nl[p]) {
                s.spelling="numbered";
                s.verb=tok(p).text;
                field("verb",p);
                ++p;
            }
            if(redirectAt(p) && !nl[p]) {
                s.redirect=tok(p).text;
                field("redirect",p);
                ++p;
                if(ends(p)) throw Unsupported{"program.files","a redirection without a file"};
                s.target=expr(p,top,s,syn,"target",{">>",">>>","|"});
            }
            if(!end(p) && !nl[p]) throw Unsupported{"program.action_blocks","text after the graphics menu command"};
            // The raw lines after the P line.
            qsizetype at=E(p-1);
            while(at<src.size() && src[at]!='\n') ++at;
            if(at>=src.size()) throw Unsupported{"program.action_blocks","a graphics menu without its answers"};
            ++at;
            auto rawLine=[&](qsizetype &from,qsizetype *b,qsizetype *e2)->std::optional<QString> {
                if(from>=src.size()) return std::nullopt;
                qsizetype to=from;
                while(to<src.size() && src[to]!='\n') ++to;
                qsizetype stop=to;
                if(stop>from && src[stop-1]=='\r') --stop;
                *b=from; *e2=stop;
                const auto line=QString::fromUtf8(src.mid(from,stop-from));
                from=to<src.size()?to+1:to;
                return line;
            };
            qsizetype b=0,e2=0,last=E(p-1);
            if(s.spelling!="numbered") {
                const auto choice=rawLine(at,&b,&e2);
                if(!choice) throw Unsupported{"program.action_blocks","a graphics menu without its choice"};
                s.verb=choice->trimmed();
                syn.fields.insert("verb",{b,e2});
                last=e2;
            }
            static const QStringList choices={"0","1","2","3","4","5","6","7"};
            if(!choices.contains(s.verb))
                throw Unsupported{"program.action_blocks","a graphics menu choice without a typed plan"};
            const auto prompts=ProgramDocument::menuPrompts(s.verb);
            for(int i=0;i<prompts.size();++i) {
                const auto answer=rawLine(at,&b,&e2);
                if(!answer) throw Unsupported{"program.action_blocks","a graphics menu missing an answer"};
                s.values.append(*answer);
                syn.fields.insert("value:"+QString::number(i),{b,e2});
                last=e2;
            }
            while(!end(p) && B(p)<last) ++p;
            syn.end=last;
            return s;
        }
        // The subcommand prompt (SUBCOMMAND_): its commands, one per line,
        // until a line `q`.
        if(w=="subcommand" && ident(p)) {
            if(!top) throw Unsupported{"program.exec","a subcommand inside a compound command reads its commands "
                                                      "after the whole command"};
            s.kind=Statement::Kind::Subcommand;
            ++p;
            if(redirectAt(p) && !nl[p]) {
                s.redirect=tok(p).text;
                field("redirect",p);
                ++p;
                if(ends(p)) throw Unsupported{"program.files","a redirection without a file"};
                s.target=expr(p,top,s,syn,"target",{">>",">>>","|"});
            }
            if(!end(p) && !nl[p]) throw Unsupported{"program.exec","text after subcommand"};
            syn.headerEnd=E(p-1);
            ProgramContainerSyntax c;
            c.braced=true;
            c.begin=afterLineComment(E(p-1));
            ++subcommands;
            list(s.body,true,false);
            --subcommands;
            if(!(ident(p) && tok(p).text=="q" && (end(p+1) || nl[p+1])))
                throw Unsupported{"program.exec","a subcommand without its closing q"};
            c.end=B(p);
            syn.containers.insert("body",c);
            ++p;
            return finish();
        }
        // 21v: histogram(generator, value) and loghistogram(...), an element
        // operation whose value is read with the generated element in scope.
        if((w=="histogram" || w=="loghistogram") && is(p+1,"(") && selectorStart(p+2)) {
            // A histogram the analysis.histogram registry form reads stays
            // that operation block (V13a); the element operation takes the
            // rest (element names, subelement paths, facetedges).
            {
                const auto saved=save();
                try {
                    Statement registry;
                    registry.authorId=s.authorId;
                    ProgramStatementSyntax registrySyntax;
                    registrySyntax.begin=B(p);
                    auto made=action(registry,registrySyntax,top);
                    if(made.kind==Statement::Kind::Action && made.actionId=="analysis.histogram") {
                        syn=registrySyntax;
                        return made;
                    }
                } catch(const Unsupported &) {}
                restore(saved);
            }
            s.kind=Statement::Kind::ElementVerb;
            s.verb=w;
            field("verb",p);
            p+=2;
            selector(s,syn,top,true);
            elements.append({s.selector.binding,s.selector.element,s.authorId});
            if(is(p,"where")) { ++p; s.selector.where=expr(p,false,s,syn,"where",{","}); }
            if(!is(p,",")) { elements.removeLast(); invalid(p,"Syntax: "+w+"(element_gen, expression) (engine error "+
                                                                   QString(w=="histogram"?"2402":"2403")+")",
                                                              w=="histogram"?"2402":"2403"); }
            ++p;
            s.expression=expr(p,false,s,syn,"expression",{")"});
            elements.removeLast();
            if(!is(p,")")) invalid(p,"The "+w+" needs ')' after its value");
            ++p;
            return finish();
        }
        // 21w: an element operation also takes the enclosing element itself
        // by name (`fix ff`, `refine ee`, measured).
        // 21aa: `show element_gen` is typed too; the validator refuses it with
        // its measured effect (refusedElementVerb: the graphics prompt).
        if((findElementVerb(w) || w=="show") && w!="histogram" && w!="loghistogram" && !end(p+1) &&
           (selectorStart(p+1) || (ident(p+1) && element(tok(p+1).text))) && !boundary(p+1,top)) {
            s.kind=Statement::Kind::ElementVerb;
            s.verb=findElementVerb(w)?findElementVerb(w)->verb:w;
            field("verb",p);
            ++p;
            if(selectorStart(p)) selector(s,syn,top,true);
            else bound(s,syn);
            if(is(p,"where")) {
                ++p;
                elements.append({s.selector.binding,s.selector.element,s.authorId});
                s.selector.where=expr(p,top,s,syn,"where");
                elements.removeLast();
            }
            return finish();
        }
        // 21w: fix/unfix a named quantity or optimizing parameter
        // (FIX_ QUANTITY_NAME_, FIX_ IDENT_).
        if((w=="fix" || w=="unfix") && ident(p+1) && !boundary(p+1,top) && !elementWords.contains(word(p+1)) &&
           !element(tok(p+1).text) && !is(p+2,".") && !is(p+2,"[")) {
            s.kind=Statement::Kind::FixNamed;
            s.verb=w;
            field("verb",p);
            ++p;
            s.callee=tok(p).text;
            field("name",p);
            ++p;
            return finish();
        }
        if(w=="break" || w=="continue") {
            s.kind=w=="break"?Statement::Kind::Break:Statement::Kind::Continue;
            ++p;
            if(!end(p) && tok(p).kind==ProgramToken::Number && !boundary(p,top)) {
                bool ok=false;
                s.levels=tok(p).text.toInt(&ok);
                if(!ok) throw Unsupported{"program.flow","a loop count that is not a whole number"};
                field("levels",p);
                ++p;
            }
            return finish();
        }
        if(w=="procedure" || w=="function") return definition(s,syn,top);
        if(w=="local") {
            s.kind=Statement::Kind::Local;
            ++p;
            if(!ident(p) || boundary(p,top)) throw Unsupported{"program.variables","a local declaration form"};
            const auto name=tok(p).text;
            field("variable",p);
            ++p;
            s.variable=newEntity(name,"local",QString(),s.authorId);
            if(!frames.isEmpty()) frames.last().append(s.variable);
            while(is(p,",")) {
                ++p;
                if(!ident(p) || boundary(p,top)) throw Unsupported{"program.variables","a local name after comma"};
                const auto id=newEntity(tok(p).text,"local",QString(),s.authorId);
                field("local:"+QString::number(s.parameters.size()),p);
                s.parameters.append(id);
                if(!frames.isEmpty()) frames.last().append(id);
                ++p;
            }
            return finish();
        }
        if(w=="define") {
            ++p;
            if(word(p)=="constraint") {
                s.kind=Statement::Kind::DefineConstraint;
                field("element",p); ++p;
                if(!ident(p) || boundary(p,top)) throw Unsupported{"data.constraints","a constraint name"};
                s.attribute=tok(p).text; field("attribute",p); ++p;
                if(word(p)!="formula" || !is(p+1,":"))
                    throw Unsupported{"data.constraints","a constraint formula"};
                p+=2;
                const int to=scan(p,top);
                if(to<=p) throw Unsupported{"data.constraints","an empty constraint formula"};
                s.expression=text(p,to); syn.fields.insert("expression",{B(p),E(to-1)});
                p=to;
                return finish();
            }
            if(QStringList{"vertex","edge","facet","body","facetedge"}.contains(word(p)) && word(p+1)=="attribute") {
                s.kind=Statement::Kind::DefineAttribute;
                s.verb=word(p); field("element",p); p+=2;
                if(!ident(p) || boundary(p,top)) throw Unsupported{"program.arrays","an attribute name"};
                s.attribute=tok(p).text; field("attribute",p); ++p;
                s.dataType=word(p); field("type",p); ++p;
                if(!QStringList{"real","integer","string"}.contains(s.dataType))
                    throw Unsupported{"program.arrays","an element attribute datatype"};
                int index=0;
                while(is(p,"[")) {
                    ++p;
                    const int to=scan(p,false);
                    s.values.append(expression(p,to,s,syn,"value:"+QString::number(index++),elements));
                    p=to;
                    if(!is(p,"]")) invalid(p,"An attribute dimension needs ']'");
                    ++p;
                }
                return finish();
            }
            s.kind=Statement::Kind::DefineArray;
            if(!ident(p) || boundary(p,top)) throw Unsupported{"program.variables","a define form"};
            const auto name=tok(p).text;
            const int nameAt=p;
            ++p;
            const auto type=word(p);
            if(type!="real" && type!="integer" && type!="string") throw Unsupported{"program.arrays","a define of another data type"};
            s.dataType=type;
            field("type",p);
            ++p;
            int index=0;
            while(is(p,"[")) {
                ++p;
                const int to=scan(p,false);
                s.values.append(expression(p,to,s,syn,"value:"+QString::number(index++),elements));
                p=to;
                if(!is(p,"]")) invalid(p,"An array dimension needs ']'");
                ++p;
            }
            if(is(p,"=")) throw Unsupported{"program.arrays","an array initializer"};
            field("variable",nameAt);
            if(const auto local=scoped(name); !local.isEmpty()) s.variable=local;
            else s.variable=globals.contains(name.toLower())?globals.value(name.toLower()):newEntity(name,"global");
            return finish();
        }
        if(w=="return") {
            s.kind=Statement::Kind::Return;
            ++p;
            if(!end(p) && !is(p,";") && !is(p,"}") && !boundary(p,top) && !is(p,"else"))
                s.expression=expr(p,top,s,syn,"expression");
            return finish();
        }
        // 21z: an output redirection after a print or printf block
        // (src/command.yac `command REDIRECT_ stringexpr`, REDIRECTOVER_,
        // PIPE_).  Another redirection after it stays kept text.
        auto redirection=[&] {
            if(!is(p,">>") && !is(p,">>>") && !is(p,"|")) return;
            s.redirect=tok(p).text;
            field("redirect",p);
            ++p;
            if(end(p) || boundary(p,top)) throw Unsupported{"program.io","a redirection without a file or command"};
            s.target=expr(p,top,s,syn,"target",{">>",">>>","|"});
            if(is(p,">>") || is(p,">>>") || is(p,"|"))
                throw Unsupported{"program.files","a second redirection of a redirected command"};
        };
        if(w=="print") {
            s.kind=Statement::Kind::Print;
            ++p;
            if(end(p) || boundary(p,top)) throw Unsupported{"program.io","print without a value"};
            s.expression=expr(p,top,s,syn,"expression",{">>",">>>","|"});
            redirection();
            return finish();
        }
        if(w=="printf" || w=="errprintf" || w=="binary_printf") {
            s.kind=Statement::Kind::Printf;
            if(w!="printf") s.verb=w;
            field("verb",p);
            ++p;
            if(end(p) || tok(p).kind!=ProgramToken::String || boundary(p,top))
                throw Unsupported{"program.io",w+" with a format that is not a string literal"};
            const auto &format=tok(p);
            s.format=QString::fromUtf8(src.mid(format.begin+1,format.end-format.begin-2));
            syn.fields.insert("format",{format.begin+1,format.end-1});
            ++p;
            int index=0;
            while(is(p,",")) {
                ++p;
                // 21h: an sprintf value takes every value after it (the
                // grammar's exprlist is right-recursive), so the engine reads
                // fewer values than the commas show.  21z: it is one value
                // here, as the engine reads it, and the check reports it.
                const bool rest=word(p)=="sprintf";
                s.values.append(expr(p,top,s,syn,"value:"+QString::number(index++),
                                     rest?QStringList{">>",">>>","|"}:QStringList{",",">>",">>>","|"}));
            }
            redirection();
            return finish();
        }
        // 21z: abort, and quit with its spellings exit and bye (QUIT_).
        if(w=="abort") {
            s.kind=Statement::Kind::Abort;
            ++p;
            return finish();
        }
        if(w=="quit" || w=="exit" || w=="bye") {
            s.kind=Statement::Kind::Quit;
            s.verb=w;
            field("verb",p);
            ++p;
            return finish();
        }
        // 21g: matrix_multiply(A, B, C), a built-in command with three
        // whole arrays (src/command.yac vcommand MATRIX_MULTIPLY_).
        if(w=="matrix_multiply" && is(p+1,"(")) {
            auto made=call(s,syn,top);
            made.verb="builtin";
            return made;
        }
        // 21ac2: wrap_vertex(v, w), vertex_merge, edge_merge and facet_merge,
        // built-in commands of two numbers (src/command.yac vcommand).  Any
        // other argument count is the rule's syntax error.
        if(const auto *geometry=ProgramDocument::geometryCommand(w); geometry && is(p+1,"(")) {
            const int at=p;
            auto made=call(s,syn,top);
            made.verb="builtin";
            if(made.values.size()!=2)
                invalid(at,geometry->verb+" takes two numbers: "+geometry->first.toLower()+" and "+
                           geometry->second.toLower()+" (engine error "+geometry->syntaxError+")",geometry->syntaxError);
            return made;
        }
        if(elementWords.contains(w) && is(p+1,"[")) return elementAssign(s,syn,top);
        if(ident(p) && element(tok(p).text) && is(p+1,".")) return elementAssign(s,syn,top);
        if(!elementWords.contains(w) && !isKeyword(w) && attributeTargetAt(p)) return attributeAssign(s,syn,top);
        if(ident(p) && !isKeyword(w) && tok(p).text.size()>1) {
            const auto name=tok(p).text;
            if((is(p+1,":=") || is(p+1,"::=")) && is(p+2,"{")) return command(s,syn,top);
            // 21ac3: `name := command` without braces (src/command.yac
            // `newlvalue vcommand`) for the view commands the editor types
            // there.  Measured: `::=` without braces is ERROR 3988.
            if(bareCommandAt(p+2)) {
                if(is(p+1,":=")) return command(s,syn,top);
                if(is(p+1,"::="))
                    invalid(p+1,"A permanent command needs braces: name ::= { ... } (engine error 3988)","3988");
            }
            if(is(p+1,":=") || is(p+1,"::=") || is(p+1,"+=") || is(p+1,"-=") || is(p+1,"*=") || is(p+1,"/=") || is(p+1,"["))
                return assignment(s,syn,top);
            if(is(p+1,"(")) return call(s,syn,top);
            // A command: this program's, or the engine's (a datafile's read
            // section defines commands such as fe/cube.fe's gogo).
            const auto program=callable(name,"command");
            if(!program.isEmpty()) s.variable=program;
            else if(globals.contains(name.toLower()) || !scoped(name).isEmpty())
                throw Unsupported{"roundtrip.opaque","a bare variable name is not a command (engine error 2377)"};
            else { s.callee=name; s.verb="command"; }
            s.kind=Statement::Kind::Call;
            field("callee",p);
            ++p;
            if(!end(p) && !is(p,";") && !is(p,"}") && !boundary(p,top) && !is(p,"else") && !is(p,"while") &&
               !redirectAt(p) && !(backquotes>0 && is(p,"`")))
                s.condition=expr(p,top,s,syn,"condition");
            return finish();
        }
        // 21f: `name op value` for an internal variable (src/command.yac
        // SET_INTERNAL_, and GAP_CONSTANT for gap_constant/spring_constant).
        // An assignment the action registry names stays that action.
        if(ident(p) && Expressions::findInternalVariable(w) &&
           (is(p+1,":=") || is(p+1,"+=") || is(p+1,"-=") || is(p+1,"*=") || is(p+1,"/="))) {
            const auto saved=save();
            try { return action(s,syn,top); }
            catch(const Unsupported &) { restore(saved); }
            s.kind=Statement::Kind::Assignment;
            s.internal=tok(p).text;
            field("variable",p);
            ++p;
            s.assignOperator=tok(p).text;
            field("operator",p);
            ++p;
            s.expression=expr(p,top,s,syn,"expression");
            return finish();
        }
        if(ident(p) && tok(p).text.size()==1) {
            const auto name=tok(p).text;
            if(is(p+1,":::=") && is(p+2,"{")) return command(s,syn,top);
            const auto program=callable(name,"command");
            if(!program.isEmpty()) {
                s.kind=Statement::Kind::Call;
                s.variable=program;
                field("callee",p);
                ++p;
                if(!end(p) && !is(p,";") && !is(p,"}") && !boundary(p,top) && !is(p,"else") && !is(p,"while") &&
                   !redirectAt(p) && !(backquotes>0 && is(p,"`")))
                    s.condition=expr(p,top,s,syn,"condition");
                return finish();
            }
        }
        return action(s,syn,top);
    }

    // 21w: the enclosing element itself, by its name (a Bound selector).
    bool bound(Statement &s,ProgramStatementSyntax &syn) {
        if(!ident(p)) return false;
        const auto *parent=element(tok(p).text);
        if(!parent) return false;
        s.selector.source=ElementSelector::Source::Bound;
        s.selector.parent=parent->owner;
        s.selector.element=parent->element;
        syn.fields.insert("parent",{B(p),E(p)});
        syn.fields.insert("selector",{B(p),E(p)});
        ++p;
        return true;
    }

    bool selectorStart(int i) const {
        if(elementWords.contains(word(i))) return true;
        return ident(i) && is(i+1,".") && element(tok(i).text) && elementWords.contains(word(i+2));
    }

    // An element generator: type, type[index], name.type (V10), or a 21v
    // subelement path, then an optional element name.
    void selector(Statement &s,ProgramStatementSyntax &syn,bool top,bool allowBinding) {
        auto &sel=s.selector;
        const int start=p;
        // One `.type[index]` or `.type` step after the element so far
        // (singlep eltype; the dot is required here, measured spelling).
        auto step=[&](int at) { return is(at,".") && elementWords.contains(word(at+1)); };
        auto readSteps=[&] {
            while(step(p)) {
                if(!sel.steps.isEmpty() && sel.steps.last().index.isEmpty())
                    invalid(p,"'"+sel.steps.last().element+"' lists elements, so nothing can follow it; give it an "
                              "index to go on through one of them (engine error 3988, illegal command syntax)","3988");
                ++p;
                SelectorStep next;
                next.element=singularElement(word(p));
                const int n=sel.steps.size();
                syn.fields.insert("step:"+QString::number(n),{B(p),E(p)});
                ++p;
                if(is(p,"[")) {
                    ++p;
                    const int to=scan(p,false);
                    next.index=expression(p,to,s,syn,"step_index:"+QString::number(n),elements);
                    p=to;
                    if(!is(p,"]")) invalid(p,"An element index needs ']'");
                    ++p;
                }
                sel.steps.append(next);
            }
        };
        if(elementWords.contains(word(p))) {
            sel.element=singularElement(word(p));
            syn.fields.insert("element",{B(p),E(p)});
            ++p;
            if(is(p,"[")) {
                ++p;
                const int to=scan(p,false);
                sel.index=expression(p,to,s,syn,"index",elements);
                p=to;
                if(!is(p,"]")) invalid(p,"An element index needs ']'");
                ++p;
                sel.source=ElementSelector::Source::Index;
                if(step(p)) {
                    // 21v: edge[i].vertex..., a path from one element by number.
                    sel.steps.append({sel.element,sel.index});
                    syn.fields.insert("step:0",syn.fields.value("element"));
                    syn.fields.insert("step_index:0",syn.fields.value("index"));
                    syn.fields.remove("element"); syn.fields.remove("index");
                    sel.index.clear();
                    sel.source=ElementSelector::Source::Path;
                    readSteps();
                    sel.element=sel.steps.last().element;
                }
            } else if(step(p)) {
                invalid(p,"A path starts at an enclosing element or at one element by number, such as "+
                          sel.element+"[1] (engine error 3988, illegal command syntax)","3988");
            }
        } else if(ident(p) && is(p+1,".") && element(tok(p).text)) {
            const auto *parent=element(tok(p).text);
            if(!elementWords.contains(word(p+2))) throw Unsupported{"program.selectors","a subelement generator"};
            sel.parent=parent->owner;
            syn.fields.insert("parent",{B(p),E(p)});
            ++p;
            readSteps();
            const auto plain=sel.steps.size()==1 && sel.steps.first().index.isEmpty();
            sel.element=sel.steps.last().element;
            if(plain) {
                // V10 name.type: keep its field names.
                sel.source=ElementSelector::Source::Relative;
                syn.fields.insert("element",syn.fields.value("step:0"));
                syn.fields.remove("step:0");
                sel.steps.clear();
            } else sel.source=ElementSelector::Source::Path;
        } else throw Unsupported{"program.selectors","a generator the selectors do not model"};
        syn.fields.insert("selector",{B(start),E(p-1)});
        if(allowBinding && ident(p) && !boundary(p,top) && !is(p,"where") && !is(p,"do") &&
           !isKeyword(word(p))) {
            sel.binding=tok(p).text;
            syn.fields.insert("binding",{B(p),E(p)});
            ++p;
        }
    }

    Statement elementAssign(Statement &s,ProgramStatementSyntax &syn,bool top) {
        s.kind=Statement::Kind::ElementAssign;
        const int start=p;
        auto &sel=s.selector;
        if(elementWords.contains(word(p))) {
            sel.element=singularElement(word(p));
            syn.fields.insert("element",{B(p),E(p)});
            ++p; ++p;   // '['
            const int to=scan(p,false);
            sel.index=expression(p,to,s,syn,"index",elements);
            p=to;
            if(!is(p,"]")) invalid(p,"An element index needs ']'");
            ++p;
            sel.source=ElementSelector::Source::Index;
        } else {
            const auto *parent=element(tok(p).text);
            sel.source=ElementSelector::Source::Bound;
            sel.parent=parent->owner;
            sel.element=parent->element;
            syn.fields.insert("parent",{B(p),E(p)});
            ++p;
        }
        // 21v: indexed subelements before the attribute, as in
        // edge[e].vertex[1].x or ee.vertex[2].x (INDEXED_SUBTYPE_).
        while(is(p,".") && elementWords.contains(word(p+1)) && is(p+2,"[")) {
            if(sel.source!=ElementSelector::Source::Path) {
                if(sel.source==ElementSelector::Source::Index) {
                    sel.steps.append({sel.element,sel.index});
                    syn.fields.insert("step:0",syn.fields.value("element"));
                    syn.fields.insert("step_index:0",syn.fields.value("index"));
                    syn.fields.remove("element"); syn.fields.remove("index");
                    sel.index.clear();
                }
                sel.source=ElementSelector::Source::Path;
            }
            ++p;
            const int n=sel.steps.size();
            SelectorStep next;
            next.element=singularElement(word(p));
            syn.fields.insert("step:"+QString::number(n),{B(p),E(p)});
            p+=2;
            const int to=scan(p,false);
            next.index=expression(p,to,s,syn,"step_index:"+QString::number(n),elements);
            p=to;
            if(!is(p,"]")) invalid(p,"An element index needs ']'");
            ++p;
            sel.steps.append(next);
            sel.element=next.element;
        }
        syn.fields.insert("selector",{B(start),E(p-1)});
        if(!is(p,".")) throw Unsupported{"program.element_ops","an element reference that is not an attribute"};
        ++p;
        // 21w: any settable attribute or a user extra attribute, with its
        // indexes (vv.newx[2], ff.split_bonnet[1][k][2], x[3]).
        const auto *info=findElementAttribute(word(p));
        if(!ident(p)) throw Unsupported{"program.element_ops","an element reference that is not an attribute"};
        // A read-only built-in (id, length, ...) is a block too: the
        // validator explains the engine's ERROR 3574.
        if(!info && !extraAttributeName(tok(p).text) && !Expressions::findAttribute(tok(p).text))
            throw Unsupported{"program.element_ops","an attribute the engine does not assign (ERROR 3574)"};

        s.attribute=info?info->name:tok(p).text;
        syn.fields.insert("attribute",{B(p),E(p)});
        ++p;
        int n=0;
        while(is(p,"[")) {
            ++p;
            const int to=scan(p,false);
            s.attributeIndices.append(expression(p,to,s,syn,"attribute_index:"+QString::number(n++),elements));
            p=to;
            if(!is(p,"]")) invalid(p,"An attribute index needs ']'");
            ++p;
        }
        static const QStringList operators={":=","+=","-=","*=","/="};
        if(end(p) || !operators.contains(tok(p).text)) throw Unsupported{"program.element_ops","an attribute read"};
        s.assignOperator=tok(p).text;
        syn.fields.insert("operator",{B(p),E(p)});
        ++p;
        s.expression=expr(p,top,s,syn,"expression");
        syn.end=E(p-1);
        return s;
    }

    Statement assignment(Statement &s,ProgramStatementSyntax &syn,bool top) {
        s.kind=Statement::Kind::Assignment;
        const auto name=tok(p).text;
        syn.fields.insert("variable",{B(p),E(p)});
        ++p;
        int index=0;
        while(is(p,"[")) {
            ++p;
            const int to=scan(p,false);
            s.indices.append(expression(p,to,s,syn,"index:"+QString::number(index++),elements));
            p=to;
            if(!is(p,"]")) invalid(p,"An array index needs ']'");
            ++p;
        }
        static const QStringList operators={":=","::=","+=","-=","*=","/="};
        if(end(p) || !operators.contains(tok(p).text)) throw Unsupported{"roundtrip.opaque","an indexed expression"};
        s.assignOperator=tok(p).text;
        syn.fields.insert("operator",{B(p),E(p)});
        ++p;
        if(is(p,"{")) throw Unsupported{"program.macros","a command definition of an indexed name"};
        // 21aa: backquoted commands before the value (src/command.yac
        // `rexpr : backquote commands BACKQUOTE_COMMA_ rexpr`), in a local
        // scope of their own and on one line (measured: 3805 otherwise).
        if(is(p,"`")) {
            const int open=p;
            ++p;
            frames.append(QVector<AuthorId>());
            ++backquotes;
            while(true) {
                while(is(p,";")) ++p;
                if(is(p,"`")) break;
                if(end(p) || nl[p])
                    invalid(open,"Backquoted commands and the closing backquote and comma must be on the line of the "
                                 "opening backquote (engine error 3805)","3805");
                ProgramStatementSyntax part;
                auto inner=statement(false,true,part);
                part.leadBegin=part.begin; part.terminatorEnd=part.trailingEnd=part.end;
                syntax.insert(inner.authorId,part);
                s.init.append(inner);
                if(!is(p,";") && !is(p,"`")) invalid(p,"Backquoted commands are separated by ';'","3805");
            }
            --backquotes;
            frames.removeLast();
            if(nl[p]) invalid(open,"The closing backquote must be on the line of the opening one (engine error 3805)",
                              "3805");
            ++p;
            if(!is(p,",") || nl[p]) invalid(p>0?p-1:p,"Backquoted commands end with a backquote and a comma (engine "
                                                      "error 3805)","3805");
            syn.containers.insert("init",{false,B(open),E(p)});
            ++p;
        }
        s.expression=expr(p,top,s,syn,"expression");
        s.variable=target(name);
        syn.end=E(p-1);
        return s;
    }

    // 21x-targets: `owner.attribute op value`.  The owner and attribute are
    // kept as written; the validator refuses a wrong pair with the engine's
    // error (3372, 3379, 3384).
    Statement attributeAssign(Statement &s,ProgramStatementSyntax &syn,bool top) {
        s.kind=Statement::Kind::Assignment;
        s.callee=tok(p).text;
        syn.fields.insert("variable",{B(p),E(p)});
        p+=2;
        s.attribute=tok(p).text;
        syn.fields.insert("attribute",{B(p),E(p)});
        ++p;
        s.assignOperator=tok(p).text;
        syn.fields.insert("operator",{B(p),E(p)});
        ++p;
        if(is(p,"{")) throw Unsupported{"program.macros","a command definition of an attribute"};
        s.expression=expr(p,top,s,syn,"expression");
        syn.end=E(p-1);
        return s;
    }

    Statement call(Statement &s,ProgramStatementSyntax &syn,bool top) {
        Q_UNUSED(top);
        s.kind=Statement::Kind::Call;
        const auto name=tok(p).text;
        syn.fields.insert("callee",{B(p),E(p)});
        p+=2;   // name (
        int index=0;
        if(!is(p,")")) {
            while(true) {
                const int to=scan(p,false,{","});
                s.values.append(expression(p,to,s,syn,"value:"+QString::number(index++),elements));
                p=to;
                if(is(p,",")) { ++p; continue; }
                break;
            }
        }
        if(!is(p,")")) invalid(p,"A call's argument list needs ')'");
        ++p;
        const auto procedure=callable(name,"procedure");
        if(!procedure.isEmpty()) s.variable=procedure;
        else if(const auto function=callable(name,"function"); !function.isEmpty()) s.variable=function;
        else s.callee=name;
        syn.end=E(p-1);
        return s;
    }

    Statement definition(Statement &s,ProgramStatementSyntax &syn,bool top) {
        Q_UNUSED(top);
        const bool function=is(p,"function");
        s.kind=function?Statement::Kind::Function:Statement::Kind::Procedure;
        ++p;
        if(function) {
            const auto type=word(p);
            if(type!="real" && type!="integer") throw Unsupported{"program.functions","a function of another type"};
            s.dataType=type;
            syn.fields.insert("return_type",{B(p),E(p)});
            ++p;
        }
        if(!ident(p)) invalid(p,"A definition needs a name");
        const auto name=tok(p).text;
        syn.fields.insert("name",{B(p),E(p)});
        ++p;
        if(!is(p,"(")) invalid(p,"A definition needs its parameter list '( ... )' (engine error 2871)","2871");
        ++p;
        QVector<QPair<QString,QString>> parameters;
        QVector<QPair<int,int>> parameterTokens;
        if(!is(p,")")) {
            while(true) {
                const auto type=word(p);
                if(type!="real" && type!="integer")
                    throw Unsupported{function?"program.functions":"program.procedures","a parameter of another type"};
                if(!ident(p+1)) invalid(p+1,"Expecting a parameter name after its type (engine error 3625)","3625");
                parameters.append({tok(p+1).text,type});
                parameterTokens.append({p,p+1});
                p+=2;
                if(is(p,",")) { ++p; continue; }
                break;
            }
        }
        if(!is(p,")")) invalid(p,"The parameter list needs ')'");
        ++p;
        s.prototype=is(p,";");
        if(!s.prototype && !is(p,"{")) invalid(p,"A definition's body is a brace block or prototype ';' (engine error 2624)","2624");
        syn.headerEnd=E(p);
        // The callable: a redefinition binds the same entity.
        const QString role=function?"function":"procedure";
        AuthorId id;
        if(globals.contains(name.toLower())) {
            const auto *v=entity(globals.value(name.toLower()));
            if(v && (v->role=="procedure" || v->role=="function" || v->role=="command")) id=v->authorId;
        }
        if(id.isEmpty()) id=newEntity(name,role,function?s.dataType:QString(),s.authorId);
        claim(id,s.authorId,function?s.dataType:QString());
        s.variable=id;
        QVector<AuthorId> frame;
        for(int i=0;i<parameters.size();++i) {
            const auto pid=newEntity(parameters[i].first,"parameter",parameters[i].second,s.authorId);
            s.parameters.append(pid);
            frame.append(pid);
            syn.fields.insert("ptype:"+QString::number(i),{B(parameterTokens[i].first),E(parameterTokens[i].first)});
            syn.fields.insert("parameter:"+QString::number(i),{B(parameterTokens[i].second),E(parameterTokens[i].second)});
        }
        if(s.prototype) { syn.end=E(p); ++p; }
        else {
            frames.append(frame);
            frames.append(QVector<AuthorId>());
            body(s.body,false,syn,"body","definition");
            frames.removeLast();
            frames.removeLast();
            syn.end=E(p-1);
        }
        return s;
    }

    // 21ac3: a view command the editor types as a definition's body without
    // braces (ProgramDocument::bareCommandProblem()).
    bool bareCommandAt(int i) const {
        static const QStringList words={"show","show_expr","transform_expr","transforms"};
        return ident(i) && words.contains(word(i));
    }

    Statement command(Statement &s,ProgramStatementSyntax &syn,bool top) {
        s.kind=Statement::Kind::Command;
        if(is(p+1,"::=")) s.spelling="permanent";
        const bool bare=!is(p+2,"{");
        if(bare) s.spelling="bare";
        const auto name=tok(p).text;
        const int at=p;
        syn.fields.insert("name",{B(p),E(p)});
        p+=2;   // name := or x :::=
        syn.headerEnd=E(p-1);
        AuthorId id;
        if(globals.contains(name.toLower())) {
            const auto *v=entity(globals.value(name.toLower()));
            if(v && v->role=="command") id=v->authorId;
            else if(v && bare)   // measured: IDENT_ ASSIGN_ error
                invalid(at,"'"+name+"' is a variable; `name := command` defines only a new name (engine error 2376)",
                        "2376");
            else if(v) throw Unsupported{"program.macros","a command definition of a name already in use"};
        }
        if(id.isEmpty()) id=newEntity(name,"command",QString(),s.authorId);
        claim(id,s.authorId,QString());
        s.variable=id;
        frames.append(QVector<AuthorId>());
        // Without braces the body is the one command on the line (the
        // shortest complete command, measured: `;` ends it).
        body(s.body,bare?top:false,syn,"body","command definition");
        frames.removeLast();
        syn.end=E(p-1);
        return s;
    }

    // Anything else: a registry action when one of its command forms reads
    // back exactly (V09 operation blocks), else opaque.
    Statement action(Statement &s,ProgramStatementSyntax &syn,bool top) {
        const int start=p;
        int to=skip(start,top);
        if(to==start) invalid(start,"A command is missing");
        if(commentBetween(start,to)) throw Unsupported{"lex.comments","a comment inside a command"};
        // 21aa: a redirection after the command is read by statement().
        {
            int depth=0;
            for(int i=start;i<to;++i) {
                if(is(i,"(") || is(i,"[") || is(i,"{")) ++depth;
                else if(is(i,")") || is(i,"]") || is(i,"}")) --depth;
                else if(depth==0 && i>start && redirectAt(i)) { to=i; break; }
            }
        }
        const auto raw=text(start,to);
        const auto squeezed=raw.simplified();
        static const QSet<QString> excluded={"model.parameter","model.parameter_text","evolve.converge",
                                             "export.graphics_menu","startup.load"};
        // D-152: registry templates are immutable. Compile their syntax once;
        // globals, argument validation and exact read-back remain per command.
        struct Pattern { QRegularExpression regex; QStringList ids; };
        static const auto patterns=[] {
            QHash<QString,Pattern> result;
            static const QRegularExpression placeholder("\\{([A-Za-z0-9_]+)\\}");
            for(const auto &spec:Actions::all()) for(const auto &pattern:{spec.commandTemplate,spec.letterTemplate}) {
                if(pattern.isEmpty() || result.contains(pattern)) continue;
                QString regex="^"; QStringList ids;
                auto wordish=[](QChar c){return c.isLetterOrNumber() || c=='_' || c=='{' || c=='}';};
                auto literal=[&](const QString &chunk,qsizetype at) {
                    QString out;
                    for(int k=0;k<chunk.size();++k) {
                        if(chunk[k]==' ') {
                            const QChar before=at+k>0?pattern[at+k-1]:QChar(' ');
                            const QChar after=at+k+1<pattern.size()?pattern[at+k+1]:QChar(' ');
                            out+=wordish(before)&&wordish(after)?"\\s+":"\\s*";
                        } else out+=QRegularExpression::escape(QString(chunk[k]));
                    }
                    return out;
                };
                qsizetype last=0; auto it=placeholder.globalMatch(pattern);
                while(it.hasNext()) {
                    const auto m=it.next();
                    regex+=literal(pattern.mid(last,m.capturedStart()-last),last)+"(.*?)";
                    ids<<m.captured(1); last=m.capturedEnd();
                }
                regex+=literal(pattern.mid(last),last)+"$";
                QRegularExpression re(regex); re.optimize();
                result.insert(pattern,{re,ids});
            }
            return result;
        }();
        for(const auto &spec: Actions::all()) {
            if(excluded.contains(spec.id)) continue;
            bool paths=false;
            for(const auto &parameter: spec.parameters) paths|=parameter.kind==ParamSpec::FilePath || !parameter.prompt.isEmpty();
            if(paths) continue;
            for(int form=0;form<2;++form) {
                const auto pattern=form==0?spec.commandTemplate:spec.letterTemplate;
                if(pattern.isEmpty()) continue;
                // A single letter the program redefined is its own command.
                if(form==1 && !spec.letter.isEmpty() && globals.contains(spec.letter.toLower())) continue;
                // Placeholders become lazy groups; a space between two words or
                // placeholders needs at least one blank, any other space none.
                const auto compiled=patterns.constFind(pattern);
                const auto &ids=compiled->ids;
                const auto m=compiled->regex.match(squeezed);
                if(!m.hasMatch()) continue;
                QMap<QString,QString> arguments=Actions::defaults(spec);
                for(int i=0;i<ids.size();++i) {
                    auto value=m.captured(i+1).trimmed();
                    for(const auto &parameter: spec.parameters)
                        if(parameter.id==ids[i] && parameter.kind==ParamSpec::Quoted) {
                            if(value.size()<2 || !value.startsWith('"') || !value.endsWith('"')) value=QString("\x01");
                            else {
                                value=value.mid(1,value.size()-2);
                                value.replace("\\\"","\"").replace("\\\\","\\");
                            }
                        }
                    arguments.insert(ids[i],value);
                }
                ActionSpec effective=spec;
                if(form==1) effective.commandTemplate=spec.letterTemplate;
                QString problem;
                const auto preview=Actions::preview(effective,arguments,&problem);
                if(preview.isEmpty() || lexemeKey(preview)!=lexemeKey(raw)) continue;
                s.kind=Statement::Kind::Action;
                s.actionId=spec.id;
                s.arguments=arguments;
                if(form==1) s.spelling="letter";
                p=to;
                syn.fields.insert("action",{B(start),E(to-1)});
                syn.end=E(to-1);
                return s;
            }
        }
        throw Unsupported{QString(),"no visual form"};
    }
};

// Top-level definition names, so a use before the definition binds to it
// (the validator reports the order, as the engine would).
void prepass(Parser &parser)
{
    int depth=0;
    for(int i=0;!parser.end(i);++i) {
        if(parser.is(i,"{")) { ++depth; continue; }
        if(parser.is(i,"}")) { --depth; continue; }
        if(depth!=0) continue;
        if(parser.is(i,"procedure") && parser.ident(i+1))
            parser.definedLater.insert(parser.word(i+1),"procedure");
        else if(parser.is(i,"function") && parser.ident(i+2))
            parser.definedLater.insert(parser.word(i+2),"function");
        else if(parser.ident(i) && (parser.is(i+1,":=") || parser.is(i+1,"::=") || parser.is(i+1,":::=")) && parser.is(i+2,"{"))
            parser.definedLater.insert(parser.word(i),"command");
    }
}

// ---- identity -------------------------------------------------------------------------

void walkAll(const QVector<Statement> &list,const std::function<void(const Statement &)> &visit)
{
    for(const auto &s: list) {
        visit(s);
        walkAll(s.init,visit); walkAll(s.step,visit); walkAll(s.body,visit); walkAll(s.elseBody,visit);
    }
}

void walkEdit(QVector<Statement> &list,const std::function<void(Statement &)> &visit)
{
    for(auto &s: list) {
        visit(s);
        walkEdit(s.init,visit); walkEdit(s.step,visit); walkEdit(s.body,visit); walkEdit(s.elseBody,visit);
    }
}

// Replace AuthorIds throughout a document and its syntax map.
void remap(ProgramDocument &doc,QHash<AuthorId,ProgramStatementSyntax> *syntax,
           const QHash<AuthorId,AuthorId> &statements,const QHash<AuthorId,AuthorId> &entities)
{
    auto S=[&](const AuthorId &id) { return statements.value(id,id); };
    auto V=[&](const AuthorId &id) { return entities.value(id,id); };
    walkEdit(doc.statements,[&](Statement &s) {
        s.authorId=S(s.authorId);
        if(!s.variable.isEmpty()) s.variable=V(s.variable);
        for(auto &p: s.parameters) p=V(p);
        if(!s.selector.parent.isEmpty()) s.selector.parent=S(s.selector.parent);
    });
    for(auto &v: doc.variables) {
        v.authorId=V(v.authorId);
        if(!v.owner.isEmpty()) v.owner=S(v.owner);
    }
    if(syntax) {
        QHash<AuthorId,ProgramStatementSyntax> moved;
        for(auto it=syntax->cbegin();it!=syntax->cend();++it) moved.insert(S(it.key()),it.value());
        *syntax=moved;
    }
}

QString normalizedExpression(const QString &text)
{
    if(text.trimmed().isEmpty()) return QString();
    if(auto parsed=parseExpression(text,{})) return Expressions::emitSource(*parsed);
    return text.simplified();
}

// The comparable content of one block, without inner blocks or AuthorIds.
QStringList signature(const ProgramDocument &doc,const Statement &s)
{
    QStringList parts;
    parts<<QString::number(int(s.kind));
    auto E=[&](const QString &t) { parts<<normalizedExpression(t); };
    switch(s.kind) {
    case Statement::Kind::Action: {
        parts<<s.actionId<<s.spelling;
        for(auto it=s.arguments.cbegin();it!=s.arguments.cend();++it) parts<<it.key()+"="+it.value().trimmed();
        break;
    }
    case Statement::Kind::Assignment:
        parts<<s.internal.toLower()<<s.callee.toLower()<<s.attribute.toLower()<<s.assignOperator; for(const auto &i: s.indices) E(i); E(s.expression); break;
    case Statement::Kind::Print: E(s.expression); parts<<s.redirect; E(s.target); break;
    case Statement::Kind::Printf:
        parts<<s.verb<<s.format; for(const auto &v: s.values) E(v); parts<<s.redirect; E(s.target); break;
    case Statement::Kind::Abort: break;                           // 21z
    case Statement::Kind::Quit: parts<<s.verb; break;
    case Statement::Kind::Block: case Statement::Kind::If: case Statement::Kind::While:
    case Statement::Kind::DoWhile: case Statement::Kind::For:
        E(s.condition); parts<<(s.hasElse?"else":""); break;
    case Statement::Kind::Foreach: case Statement::Kind::SetAttribute:
    case Statement::Kind::ElementAssign: case Statement::Kind::ElementVerb: {
        parts<<s.selector.element<<QString::number(int(s.selector.source))<<s.selector.binding.toLower();
        E(s.selector.index); E(s.selector.where);
        for(const auto &step: s.selector.steps) { parts<<step.element; E(step.index); }
        const auto *parent=doc.find(s.selector.parent);
        parts<<(parent?parent->selector.binding.toLower():QString());
        parts<<s.verb<<s.attribute.toLower()<<s.assignOperator<<s.callee.toLower()<<s.spelling;
        for(const auto &i: s.attributeIndices) E(i);   // 21w
        E(s.expression);
        break;
    }
    case Statement::Kind::Break: case Statement::Kind::Continue: parts<<QString::number(s.levels); break;
    case Statement::Kind::FixNamed: parts<<s.verb<<s.callee.toLower()<<s.spelling; break;   // 21w, 52a
    case Statement::Kind::Procedure: case Statement::Kind::Function:
        parts<<s.dataType;
        for(const auto &id: s.parameters)
            if(const auto *v=doc.variable(id)) parts<<v->type+" "+v->name.toLower();
        break;
    case Statement::Kind::Local:
        for(const auto &id: s.parameters) if(const auto *v=doc.variable(id)) parts<<v->name.toLower();
        break;
    case Statement::Kind::DefineArray: parts<<s.dataType; for(const auto &v: s.values) E(v); break;
    case Statement::Kind::DefineAttribute:
        parts<<s.verb<<s.attribute.toLower()<<s.dataType; for(const auto &v: s.values) E(v); break;
    case Statement::Kind::DefineConstraint: parts<<s.attribute.toLower()<<s.expression.simplified(); break;
    case Statement::Kind::Return: E(s.expression); break;
    case Statement::Kind::Call:
        parts<<s.callee.toLower()<<s.verb; for(const auto &v: s.values) E(v); E(s.condition); break;
    case Statement::Kind::Command: parts<<s.spelling; break;
    case Statement::Kind::Opaque: parts<<s.text; break;
    // 21aa
    case Statement::Kind::File: parts<<s.verb<<s.spelling; E(s.expression); break;
    case Statement::Kind::Exec: parts<<(s.verb.isEmpty()?QString("exec"):s.verb); E(s.condition); E(s.expression); break;
    case Statement::Kind::Report: parts<<s.verb<<s.spelling<<s.callee.toLower(); E(s.expression); break;
    case Statement::Kind::GraphicsMenu: parts<<s.verb<<s.spelling<<s.values.toList(); break;
    case Statement::Kind::Subcommand: break;
    case Statement::Kind::Runtime: parts<<s.verb<<s.spelling; E(s.condition); break;   // 21ac1
    }
    if(s.kind==Statement::Kind::Assignment) parts<<QString::number(s.init.size());   // 21aa: backquoted commands
    if(s.kind!=Statement::Kind::Print && s.kind!=Statement::Kind::Printf) { parts<<s.redirect; E(s.target); }
    if(const auto *v=doc.variable(s.variable)) parts<<v->role<<v->name.toLower()<<v->type;
    return parts;
}

struct Comparison {
    Comparison(const ProgramDocument &x,const ProgramDocument &y) : a(x), b(y) {}
    const ProgramDocument &a,&b;
    QHash<AuthorId,AuthorId> statements,entities,reverse;
    QString difference;
    bool entity(const AuthorId &x,const AuthorId &y) {
        if(x.isEmpty() || y.isEmpty()) return x.isEmpty()==y.isEmpty();
        if(entities.contains(x)) return entities.value(x)==y;
        if(reverse.contains(y)) return false;
        const auto *vx=a.variable(x),*vy=b.variable(y);
        if(!vx || !vy || vx->role!=vy->role || vx->name.compare(vy->name,Qt::CaseInsensitive)!=0 || vx->type!=vy->type)
            return false;
        entities.insert(x,y); reverse.insert(y,x);
        return true;
    }
    bool list(const QVector<Statement> &x,const QVector<Statement> &y,const QString &where) {
        return list(x,y,[&] { return where; });
    }
    bool list(const QVector<Statement> &x,const QVector<Statement> &y,const std::function<QString()> &where) {
        if(x.size()!=y.size()) {
            difference=QString("%1 holds %2 block(s) against %3").arg(where()).arg(x.size()).arg(y.size());
            return false;
        }
        for(int i=0;i<x.size();++i) if(!statement(x[i],y[i])) return false;
        return true;
    }
    bool statement(const Statement &x,const Statement &y) {
        // 21ab: a block's label walks the whole program, so it is found only
        // for the difference message; finding it for every block made each
        // comparison quadratic.
        auto label=[&] { return a.label(x.authorId); };
        if(signature(a,x)!=signature(b,y)) {
            QString e1,e2;
            difference="block "+label()+" differs: "+a.statementSource(x,&e1)+" | "+b.statementSource(y,&e2);
            return false;
        }
        if(!entity(x.variable,y.variable) || x.parameters.size()!=y.parameters.size()) {
            difference="block "+label()+" is bound to a different entity";
            return false;
        }
        for(int i=0;i<x.parameters.size();++i)
            if(!entity(x.parameters[i],y.parameters[i])) { difference="block "+label()+" parameters differ"; return false; }
        statements.insert(x.authorId,y.authorId);
        return list(x.init,y.init,[&] { return "block "+label()+" init"; }) &&
               list(x.step,y.step,[&] { return "block "+label()+" step"; }) &&
               list(x.body,y.body,[&] { return "block "+label(); }) &&
               list(x.elseBody,y.elseBody,[&] { return "block "+label()+" else"; });
    }
};

// Block AuthorIds from `// @author <uuid>` comments on the first line of each
// block (the canonical emission writes one per line).  21b: a for header's
// comment also names its initializer and increment, which share that line:
// `// @author <for> init <uuid> step <uuid>`.  A comment id that another
// block already took is ambiguous; it is reported, not reused.
QHash<AuthorId,AuthorId> authorComments(const QVector<ProgramToken> &tokens,const ProgramDocument &doc,
                                        const QHash<AuthorId,ProgramStatementSyntax> &syntax,AuthorId *program,
                                        QStringList *duplicates=nullptr)
{
    static const QRegularExpression author("^//\\s*@author\\s+([0-9a-fA-F-]{36})"
                                           "((?:\\s+init\\s+[0-9a-fA-F-]{36})*)(?:\\s+step\\s+([0-9a-fA-F-]{36}))?"
                                           "(?:\\s+body\\s+([0-9a-fA-F-]{36}))?\\s*$");
    // 21aa: an assignment's backquoted commands add one `init <uuid>` each.
    static const QRegularExpression initId("init\\s+([0-9a-fA-F-]{36})");
    static const QRegularExpression programId("^//\\s*@program\\s+([0-9a-fA-F-]{36})\\s*$");
    struct Ids { QString block; QStringList init; QString step,body; };
    QHash<int,Ids> byLine;
    for(const auto &t: tokens) {
        if(t.kind!=ProgramToken::Comment) continue;
        if(const auto m=author.match(t.text); m.hasMatch() && !byLine.contains(t.line)) {
            QStringList inits;
            for(auto it=initId.globalMatch(m.captured(2));it.hasNext();) inits<<it.next().captured(1).toLower();
            byLine.insert(t.line,{m.captured(1).toLower(),inits,m.captured(3).toLower(),m.captured(4).toLower()});
        }
        if(const auto m=programId.match(t.text); m.hasMatch() && program && isAuthorId(m.captured(1).toLower()))
            *program=m.captured(1).toLower();
    }
    QHash<AuthorId,AuthorId> map;
    QSet<int> used;
    QSet<QString> ids;
    auto take=[&](const Statement &s,const QString &id) {
        if(!isAuthorId(id)) return;
        if(ids.contains(id)) {
            if(duplicates) *duplicates<<doc.label(s.authorId)+" (its comment repeats "+id+")";
            return;
        }
        ids.insert(id);
        map.insert(s.authorId,id);
    };
    walkAll(doc.statements,[&](const Statement &s) {
        const auto syn=syntax.value(s.authorId);
        if(used.contains(syn.line) || !byLine.contains(syn.line)) return;
        const auto found=byLine.value(syn.line);
        used.insert(syn.line);
        take(s,found.block);
        if(s.kind==Statement::Kind::For) {
            if(!s.init.isEmpty() && !found.init.isEmpty()) take(s.init.first(),found.init.first());
            if(!s.step.isEmpty() && !found.step.isEmpty()) take(s.step.first(),found.step);
        }
        if(s.kind==Statement::Kind::Assignment)
            for(int i=0;i<qMin(s.init.size(),found.init.size());++i) take(s.init[i],found.init[i]);
        // 21ac3: the one command of a definition without braces.
        if(s.bareCommand() && s.body.size()==1 && !found.body.isEmpty()) take(s.body.first(),found.body);
    });
    return map;
}

// Match blocks of a re-read text with the previous document so edits keep
// identity: equal content in order (longest common subsequence), then
// blocks of the same kind between matched ones.  21b: between two matches a
// kind pairs in order only when both sides hold the same number of blocks of
// it; otherwise which edited block is which is ambiguous, so they get new
// AuthorIds and `ambiguous` names the previous blocks that lost theirs.
void hintIds(const ProgramDocument &doc,const ProgramDocument &hint,QHash<AuthorId,AuthorId> &statements,
             QHash<AuthorId,AuthorId> &entities,const QSet<AuthorId> &fixed,const QSet<AuthorId> &preassigned,
             QStringList *ambiguous)
{
    struct Row { const Statement *s; QString key; };
    auto flatten=[](const ProgramDocument &d) {
        QVector<Row> rows;
        walkAll(d.statements,[&](const Statement &s) { rows.append({&s,signature(d,s).join('\x1f')}); });
        return rows;
    };
    const auto x=flatten(doc),y=flatten(hint);
    QSet<AuthorId> taken;
    for(const auto &id: fixed) taken.insert(id);
    const int n=int(x.size()),m=int(y.size());
    QVector<QVector<int>> lcs(n+1,QVector<int>(m+1,0));
    for(int i=n-1;i>=0;--i)
        for(int j=m-1;j>=0;--j)
            lcs[i][j]=x[i].key==y[j].key?lcs[i+1][j+1]+1:qMax(lcs[i+1][j],lcs[i][j+1]);
    QVector<QPair<int,int>> pairs;
    for(int i=0,j=0;i<n && j<m;) {
        if(x[i].key==y[j].key) { pairs.append({i,j}); ++i; ++j; }
        else if(lcs[i+1][j]>=lcs[i][j+1]) ++i; else ++j;
    }
    // Same-kind blocks between consecutive matches.
    QVector<QPair<int,int>> all=pairs;
    int pi=0,pj=0;
    pairs.append({n,m});
    for(const auto &anchor: pairs) {
        QMap<int,QVector<int>> xs,ys;
        for(int i=pi;i<anchor.first;++i)
            if(!preassigned.contains(x[i].s->authorId)) xs[int(x[i].s->kind)].append(i);
        for(int k=pj;k<anchor.second;++k)
            if(!taken.contains(y[k].s->authorId)) ys[int(y[k].s->kind)].append(k);
        for(auto it=xs.cbegin();it!=xs.cend();++it) {
            const auto other=ys.value(it.key());
            if(other.isEmpty()) continue;
            if(other.size()==it.value().size()) {
                for(int n=0;n<other.size();++n) all.append({it.value()[n],other[n]});
            } else if(ambiguous) {
                QStringList was,now;
                for(int k: other) was<<hint.label(y[k].s->authorId);
                for(int i: it.value()) now<<doc.label(x[i].s->authorId);
                *ambiguous<<QString("block(s) %1 against %2 of the same kind in the text; blocks %3 get new "
                                    "AuthorIds").arg(was.join(", ")).arg(it.value().size()).arg(now.join(", "));
            }
        }
        pi=anchor.first+1; pj=anchor.second+1;
    }
    for(const auto &pair: all) {
        const auto *a=x[pair.first].s,*b=y[pair.second].s;
        if(statements.contains(a->authorId) || taken.contains(b->authorId)) continue;
        statements.insert(a->authorId,b->authorId);
        taken.insert(b->authorId);
    }
    // Entities: the ones matched blocks bind, then by role and name.
    QSet<AuthorId> usedEntities;
    auto bind=[&](const AuthorId &a,const AuthorId &b) {
        if(a.isEmpty() || b.isEmpty() || entities.contains(a) || usedEntities.contains(b)) return;
        const auto *va=doc.variable(a),*vb=hint.variable(b);
        if(!va || !vb || va->role!=vb->role || va->name.compare(vb->name,Qt::CaseInsensitive)!=0) return;
        entities.insert(a,b); usedEntities.insert(b);
    };
    for(const auto &pair: all) {
        const auto *a=x[pair.first].s,*b=y[pair.second].s;
        if(statements.value(a->authorId)!=b->authorId) continue;
        bind(a->variable,b->variable);
        for(int i=0;i<qMin(a->parameters.size(),b->parameters.size());++i) bind(a->parameters[i],b->parameters[i]);
    }
    for(const auto &va: doc.variables) {
        if(entities.contains(va.authorId)) continue;
        for(const auto &vb: hint.variables)
            if(!usedEntities.contains(vb.authorId) && vb.role==va.role && vb.name.compare(va.name,Qt::CaseInsensitive)==0 &&
               (va.role!="local" && va.role!="parameter")) {
                bind(va.authorId,vb.authorId);
                break;
            }
    }
}

// One span per line: the innermost block whose text covers it, a compound
// block's else and closing lines, and the lines after a top-level block up to
// the next one (the engine reports an error there once it has read the
// statement's newline).
void lineSpans(ProgramImport &result,const QByteArray &bytes,int firstLine)
{
    QVector<qsizetype> starts{0};
    for(qsizetype i=0;i<bytes.size();++i) if(bytes[i]=='\n') starts.append(i+1);
    auto lineOf=[&](qsizetype at) {
        const auto it=std::upper_bound(starts.begin(),starts.end(),at);
        return int(it-starts.begin())-1;   // zero-based
    };
    const int lines=int(starts.size());
    QVector<QPair<AuthorId,QString>> owner(lines);
    std::function<void(const QVector<Statement> &,bool)> visit=[&](const QVector<Statement> &list,bool top) {
        for(int k=0;k<list.size();++k) {
            const auto &s=list[k];
            const auto syn=result.syntax.value(s.authorId);
            if(syn.end<=syn.begin) continue;
            const int first=lineOf(syn.begin),last=lineOf(qMax(syn.begin,syn.end-1));
            for(int l=first;l<=last;++l) owner[l]={s.authorId,"statement"};
            // 21aa: a graphics menu's answer lines.
            if(s.kind==Statement::Kind::GraphicsMenu)
                for(int l=first+1;l<=last;++l) owner[l]={s.authorId,"answer"};
            if(s.isCompound()) {
                // The then-body's closing line is the else line (`} else {`)
                // when an else follows; the last body's closing line closes it.
                const auto body=syn.containers.value("body"),otherwise=syn.containers.value("else");
                if(syn.containers.contains("body") && body.braced) {
                    const int close=lineOf(body.end);
                    if(close>first) owner[close]={s.authorId,s.hasElse?"else":"close"};
                }
                if(syn.fields.contains("else")) {
                    const int at=lineOf(syn.fields.value("else").first);
                    if(at>first) owner[at]={s.authorId,"else"};
                }
                if(syn.containers.contains("else") && otherwise.braced) {
                    const int close=lineOf(otherwise.end);
                    if(close>first) owner[close]={s.authorId,"close"};
                }
                visit(s.init,false); visit(s.step,false); visit(s.body,false); visit(s.elseBody,false);
            }
            if(top) {
                const qsizetype next=k+1<list.size()?result.syntax.value(list[k+1].authorId).begin:bytes.size();
                const int nextLine=next>=bytes.size()?lines:lineOf(next);
                for(int l=last+1;l<nextLine && l<lines;++l)
                    if(owner[l].first.isEmpty()) owner[l]={s.authorId,"separator"};
            }
        }
    };
    visit(result.program.statements,true);
    for(int l=0;l<lines;++l) {
        if(owner[l].first.isEmpty()) continue;
        const qsizetype begin=starts[l],end=l+1<lines?starts[l+1]:bytes.size();
        if(begin>=bytes.size()) continue;
        result.emission.spans.append({owner[l].first,owner[l].second,begin,end,firstLine+l});
    }
    for(auto it=result.syntax.cbegin();it!=result.syntax.cend();++it)
        for(auto f=it.value().fields.cbegin();f!=it.value().fields.cend();++f)
            result.emission.fields.append({it.key(),f.key(),f.value().first,f.value().second,
                                           firstLine+lineOf(f.value().first)});
    std::sort(result.emission.fields.begin(),result.emission.fields.end(),[](const GeneratedSpan &x,const GeneratedSpan &y) {
        return x.byteBegin<y.byteBegin || (x.byteBegin==y.byteBegin && x.role<y.role);
    });
}

} // namespace

// ---- import ----------------------------------------------------------------------------

ProgramImport importProgramText(const QByteArray &bytes,const ProgramImportOptions &options)
{
    ProgramImport result;
    result.emission.source=bytes;
    result.emission.firstLine=options.firstLine;
    const AuthorId fileId=newAuthorId();
    auto diagnose=[&](qsizetype at,const QString &message,const QString &code,Diagnostic::Severity severity) {
        SourceDiagnostic d;
        d.severity=severity; d.code=code; d.message=message; d.fileId=fileId; d.byteOffset=at;
        d.line=options.firstLine+int(bytes.left(at).count('\n'));
        d.column=int(at-(bytes.lastIndexOf('\n',at>0?at-1:0)+1))+1;
        if(at==0) d.column=1;
        result.diagnostics.append(d);
    };
    QVector<ProgramToken> tokens;
    try {
        tokens=lex(bytes,options.firstLine);
    } catch(const LexError &e) {
        diagnose(e.at,e.message,e.code,Diagnostic::Error);
        return result;
    }
    Parser parser(bytes,tokens);
    prepass(parser);
    parser.doc.authorId=options.hint && isAuthorId(options.hint->authorId)?options.hint->authorId:newAuthorId();
    try {
        parser.list(parser.doc.statements,true,false);
    } catch(const Invalid &e) {
        diagnose(e.at,e.message,e.code,Diagnostic::Error);
        return result;
    }
    // The file header: comments up to the last blank line before the first block.
    if(!parser.doc.statements.isEmpty()) {
        auto &first=parser.syntax[parser.doc.statements.first().authorId];
        const auto head=bytes.left(first.begin);
        const auto blank=head.lastIndexOf("\n\n");
        const auto blankCrlf=head.lastIndexOf("\n\r\n");
        const auto at=qMax(blank>=0?blank+2:-1,blankCrlf>=0?blankCrlf+3:-1);
        result.prefixEnd=at>0?at:0;
        first.leadBegin=result.prefixEnd;
    } else result.prefixEnd=bytes.size();
    // Lines.
    for(auto it=parser.syntax.begin();it!=parser.syntax.end();++it) {
        it->line=options.firstLine+int(bytes.left(it->begin).count('\n'));
        it->lastLine=options.firstLine+int(bytes.left(qMax(it->begin,it->end-1)).count('\n'));
    }
    result.program=parser.doc;
    result.syntax=parser.syntax;
    // Identity: `// @author` comments, then the hint document.
    AuthorId programId;
    QStringList duplicated,ambiguous;
    auto authored=authorComments(tokens,result.program,result.syntax,&programId,&duplicated);
    if(!programId.isEmpty() && !options.hint) result.program.authorId=programId;
    QHash<AuthorId,AuthorId> statements=authored,entities;
    result.restoredIds=int(authored.size());
    if(options.hint) {
        // Exact structure: every block and entity keeps the hint's identity.
        auto probe=result.program;
        remap(probe,nullptr,authored,{});
        Comparison same(probe,*options.hint);
        if(same.list(probe.statements,options.hint->statements,"the program")) {
            QHash<AuthorId,AuthorId> fromOriginal;
            // probe ids are `authored` images of the original ids.
            QHash<AuthorId,AuthorId> inverse;
            for(auto it=authored.cbegin();it!=authored.cend();++it) inverse.insert(it.value(),it.key());
            for(auto it=same.statements.cbegin();it!=same.statements.cend();++it)
                statements.insert(inverse.value(it.key(),it.key()),it.value());
            entities=same.entities;
            result.hintedIds=int(same.statements.size());
        } else {
            QSet<AuthorId> fixed;
            for(const auto &id: authored) fixed.insert(id);
            QHash<AuthorId,AuthorId> hinted;
            QSet<AuthorId> preassigned;
            for(auto it=authored.cbegin();it!=authored.cend();++it) preassigned.insert(it.key());
            hintIds(result.program,*options.hint,hinted,entities,fixed,preassigned,&ambiguous);
            for(auto it=hinted.cbegin();it!=hinted.cend();++it)
                if(!statements.contains(it.key())) { statements.insert(it.key(),it.value()); ++result.hintedIds; }
        }
    }
    // Never two blocks with one id.
    QSet<AuthorId> seen;
    QHash<AuthorId,AuthorId> finalMap;
    walkAll(result.program.statements,[&](const Statement &s) {
        auto id=statements.value(s.authorId,s.authorId);
        if(seen.contains(id)) id=newAuthorId();
        seen.insert(id);
        finalMap.insert(s.authorId,id);
    });
    QSet<AuthorId> seenEntities;
    for(const auto &v: result.program.variables) {
        auto id=entities.value(v.authorId,v.authorId);
        if(seenEntities.contains(id)) { id=newAuthorId(); entities.insert(v.authorId,id); }
        seenEntities.insert(id);
    }
    remap(result.program,&result.syntax,finalMap,entities);
    // Warnings and opaque records.
    for(const auto &w: parser.warnings) result.diagnostics.append(w);
    // 21b: an ambiguous re-import is said, never silently retargeted.
    if(!duplicated.isEmpty() || !ambiguous.isEmpty()) {
        QStringList parts;
        if(!duplicated.isEmpty()) parts<<"a repeated // @author comment gives a new AuthorId to "+duplicated.join("; ");
        if(!ambiguous.isEmpty()) parts<<"the previous program has "+ambiguous.join("; ");
        result.identityChanges=parts;
        SourceDiagnostic d;
        d.severity=Diagnostic::Warning; d.code="identity_changed"; d.fileId=fileId;
        d.message="Identity changed: "+parts.join(". ")+". Selections and bindings to those blocks no longer apply.";
        d.line=options.firstLine; d.column=1;
        result.diagnostics.append(d);
    }
    walkAll(result.program.statements,[&](const Statement &s) {
        if(s.kind!=Statement::Kind::Opaque) return;
        const auto syn=result.syntax.value(s.authorId);
        OpaqueRegion region;
        region.authorId=s.authorId;
        region.label="Kept as written, not visually editable ("+s.coverage+", card "+continuationCard(s.coverage)+")";
        region.coverageId=s.coverage;
        region.source.fileId=fileId;
        region.source.byteBegin=syn.begin; region.source.byteEnd=syn.end;
        region.source.role="primary";
        result.opaque.append(region);
    });
    lineSpans(result,bytes,options.firstLine);
    result.valid=true;
    return result;
}

qsizetype readSectionStart(const QByteArray &datafile,int *firstLine)
{
    static const QRegularExpression readLine("(^|\\n)[ \\t]*read[ \\t]*(//[^\\n]*)?\\r?\\n",
                                             QRegularExpression::CaseInsensitiveOption);
    const auto text=QString::fromUtf8(datafile);
    const auto m=readLine.match(text);
    if(!m.hasMatch()) return -1;
    const auto offset=text.left(m.capturedEnd()).toUtf8().size();
    if(firstLine) *firstLine=int(datafile.left(offset).count('\n'))+1;
    return offset;
}

bool sameProgram(const ProgramDocument &a,const ProgramDocument &b,QString *difference)
{
    Comparison c(a,b);
    const bool same=c.list(a.statements,b.statements,"the program");
    if(difference) *difference=same?QString():c.difference;
    return same;
}

// ---- canonical text of new blocks ------------------------------------------------------

namespace {

QString indentOf(const QByteArray &src,qsizetype at)
{
    const auto lineStart=src.lastIndexOf('\n',at>0?at-1:0);
    qsizetype i=lineStart<0 || (at==0)?0:lineStart+1;
    if(at==0) i=0;
    QString indent;
    while(i<src.size() && (src[i]==' ' || src[i]=='\t')) indent+=QChar(src[i++]);
    return indent;
}

QString closeText(const Statement &s)
{
    QString close="}";
    if(s.kind==Statement::Kind::Block && !s.condition.trimmed().isEmpty()) close+=" "+s.condition.trimmed();
    if(s.kind==Statement::Kind::DoWhile) close+=" while "+s.condition.trimmed();
    // 21aa: a braced block's redirection; a subcommand's q.
    if(s.kind==Statement::Kind::Block && !s.redirect.isEmpty()) close+=" "+s.redirect+" "+s.target.trimmed();
    if(s.kind==Statement::Kind::Subcommand) close="q";
    return close;
}

// A block in canonical form at `indent`, with each inner block's text from
// `inner` (existing blocks keep their own text).
QString canonical(const ProgramDocument &doc,const Statement &s,const QString &indent,
                  const std::function<QString(const Statement &,const QString &)> &inner)
{
    QString error;
    const auto head=doc.statementSource(s,&error);
    // 21aa: a graphics menu's answer lines follow its P line unindented.
    if(s.kind==Statement::Kind::GraphicsMenu) {
        QString text=head;
        if(s.spelling!="numbered") text+="\n"+s.verb;
        for(const auto &answer: s.values) text+="\n"+answer;
        return text;
    }
    if(!s.isCompound() || s.bareCommand()) return head;   // 21ac3: `name := command` is one line
    const QString deeper=indent+"  ";
    QString text=head;
    const QString terminator=s.kind==Statement::Kind::Subcommand?QString():QString(";");
    for(const auto &child: s.body) text+="\n"+deeper+inner(child,deeper)+terminator;
    if(s.kind==Statement::Kind::If && (s.hasElse || !s.elseBody.isEmpty())) {
        text+="\n"+indent+"} else {";
        for(const auto &child: s.elseBody) text+="\n"+deeper+inner(child,deeper)+";";
    }
    text+="\n"+indent+closeText(s);
    return text;
}

}

QString canonicalStatementText(const ProgramDocument &program,const Statement &statement,int depth)
{
    std::function<QString(const Statement &,const QString &)> inner=[&](const Statement &s,const QString &indent) {
        return canonical(program,s,indent,inner);
    };
    return canonical(program,statement,QString(depth*2,' '),inner);
}

// ---- preserving patches ------------------------------------------------------------------

namespace {

// The new text of a field whose value changed from `from` to `to`, applied
// to its exact source `source`: when only identifiers differ (a rename),
// just those identifiers change and the spacing stays.
QString minimalPatch(const QString &source,const QString &from,const QString &to)
{
    if(source!=from) return to;
    const auto a=lexemes(from),b=lexemes(to);
    if(a.size()!=b.size()) return to;
    QString out=source;
    for(int i=a.size()-1;i>=0;--i) {
        if(a[i].text==b[i].text) continue;
        if(!a[i].identifier || !b[i].identifier) return to;
        out.replace(a[i].begin,a[i].end-a[i].begin,b[i].text);
    }
    return out;
}

QString shapeKey(const ProgramDocument &doc,const Statement &s)
{
    QStringList k;
    k<<QString::number(int(s.kind));
    switch(s.kind) {
    case Statement::Kind::Action: k<<s.actionId<<s.spelling; break;
    case Statement::Kind::Assignment: k<<QString::number(s.indices.size())<<(s.internal.isEmpty()?"":"internal")<<(s.attributeTarget()?"target":""); break;
    case Statement::Kind::Print: k<<(s.redirect.isEmpty()?"":"redirect"); break;   // 21z
    case Statement::Kind::Printf: k<<QString::number(s.values.size())<<(s.redirect.isEmpty()?"":"redirect"); break;
    case Statement::Kind::Call:
        k<<QString::number(s.values.size())<<(s.callee.isEmpty()?"bound":"engine")<<s.verb
         <<(s.condition.trimmed().isEmpty()?"":"repeat");
        if(const auto *v=doc.variable(s.variable)) k<<v->role;
        break;
    case Statement::Kind::Block: k<<(s.condition.trimmed().isEmpty()?"":"repeat"); break;
    case Statement::Kind::If: k<<(s.hasElse?"else":""); break;
    case Statement::Kind::For:
        k<<QString::number(s.init.size())<<QString::number(s.step.size())<<(s.condition.trimmed().isEmpty()?"":"test");
        break;
    case Statement::Kind::Foreach: case Statement::Kind::SetAttribute:
    case Statement::Kind::ElementAssign: case Statement::Kind::ElementVerb:
        k<<QString::number(int(s.selector.source))<<(s.selector.binding.isEmpty()?"":"named")
         <<(s.selector.where.trimmed().isEmpty()?"":"where")<<(s.expression.trimmed().isEmpty()?"":"value");
        // 21v: a path's shape is its steps and which of them are indexed.
        for(const auto &step: s.selector.steps) k<<(step.index.trimmed().isEmpty()?"step":"indexed step");
        if(s.kind==Statement::Kind::ElementVerb) k<<(s.verb.endsWith("histogram")?"histogram":"");
        if(s.kind==Statement::Kind::SetAttribute) k<<s.verb;
        // 21w: the attribute's index count and a quantity/method name.
        k<<QString::number(s.attributeIndices.size())<<(s.callee.isEmpty()?"":"name")<<s.spelling;

        break;
    case Statement::Kind::Break: case Statement::Kind::Continue: k<<(s.levels==1?"":"levels"); break;
    case Statement::Kind::FixNamed: k<<s.verb; break;
    case Statement::Kind::Procedure: case Statement::Kind::Function:
        k<<QString::number(s.parameters.size())<<QString::number(s.prototype); break;
    case Statement::Kind::DefineArray: k<<QString::number(s.values.size()); break;
    case Statement::Kind::DefineAttribute: k<<QString::number(s.values.size()); break;
    case Statement::Kind::DefineConstraint: break;
    case Statement::Kind::Return: k<<(s.expression.trimmed().isEmpty()?"":"value"); break;
    case Statement::Kind::Opaque: k<<s.text; break;
    // 21aa
    case Statement::Kind::File: k<<s.spelling<<(s.expression.trimmed().isEmpty()?"":"argument"); break;
    case Statement::Kind::Report:
        k<<s.verb<<s.spelling<<(s.expression.trimmed().isEmpty()?"":"expression")<<(s.callee.isEmpty()?"":"name");
        break;
    case Statement::Kind::GraphicsMenu: k<<s.spelling<<QString::number(s.values.size()); break;
    case Statement::Kind::Runtime: k<<s.verb<<s.spelling<<(s.condition.trimmed().isEmpty()?"":"repeat"); break;
    case Statement::Kind::Command: k<<(s.bareCommand()?"bare":""); break;   // 21ac3: braces or none
    default: break;
    }
    if(s.kind==Statement::Kind::Assignment) k<<QString::number(s.init.size());   // 21aa
    if(s.kind!=Statement::Kind::Print && s.kind!=Statement::Kind::Printf) k<<(s.redirect.isEmpty()?"":"redirect");
    return k.join('|');
}

// Field roles and their values in a document.
QMap<QString,QString> fieldValues(const ProgramDocument &doc,const Statement &s)
{
    QMap<QString,QString> f;
    auto name=[&](const AuthorId &id) { const auto *v=doc.variable(id); return v?v->name:QString(); };
    switch(s.kind) {
    case Statement::Kind::Assignment:
        f["variable"]=s.attributeTarget()?s.callee:s.internal.isEmpty()?name(s.variable):s.internal;
        if(s.attributeTarget()) f["attribute"]=s.attribute;
        f["operator"]=s.assignOperator; f["expression"]=s.expression;
        for(int i=0;i<s.indices.size();++i) f["index:"+QString::number(i)]=s.indices[i];
        break;
    case Statement::Kind::Print: f["expression"]=s.expression; break;
    case Statement::Kind::Printf:
        f["verb"]=s.verb.isEmpty()?QString("printf"):s.verb;   // 21z
        f["format"]=s.format;
        for(int i=0;i<s.values.size();++i) f["value:"+QString::number(i)]=s.values[i];
        break;
    case Statement::Kind::Abort: break;
    case Statement::Kind::Quit: f["verb"]=s.verb; break;
    case Statement::Kind::Block: case Statement::Kind::If: case Statement::Kind::While:
    case Statement::Kind::DoWhile: case Statement::Kind::For:
        if(!s.condition.trimmed().isEmpty()) f["condition"]=s.condition;
        break;
    case Statement::Kind::Foreach: case Statement::Kind::SetAttribute:
    case Statement::Kind::ElementAssign: case Statement::Kind::ElementVerb: {
        f["element"]=s.selector.element;
        if(!s.selector.index.isEmpty()) f["index"]=s.selector.index;
        for(int i=0;i<s.selector.steps.size();++i) {
            f["step:"+QString::number(i)]=s.selector.steps[i].element;
            if(!s.selector.steps[i].index.isEmpty()) f["step_index:"+QString::number(i)]=s.selector.steps[i].index;
        }
        if(!s.selector.binding.isEmpty()) f["binding"]=s.selector.binding;
        if(!s.selector.where.trimmed().isEmpty()) f["where"]=s.selector.where;
        if(const auto *parent=doc.find(s.selector.parent)) f["parent"]=parent->selector.binding;
        if(s.kind==Statement::Kind::ElementVerb || s.kind==Statement::Kind::SetAttribute) f["verb"]=s.verb;
        if(!s.attribute.isEmpty()) f["attribute"]=s.attribute;
        for(int i=0;i<s.attributeIndices.size();++i) f["attribute_index:"+QString::number(i)]=s.attributeIndices[i];
        if(!s.callee.isEmpty()) f["name"]=s.callee;   // 21w: set ... quantity <name>
        if(s.kind==Statement::Kind::ElementAssign) f["operator"]=s.assignOperator;
        if(!s.expression.trimmed().isEmpty()) f["expression"]=s.expression;
        break;
    }
    case Statement::Kind::Break: case Statement::Kind::Continue:
        if(s.levels!=1) f["levels"]=QString::number(s.levels);
        break;
    case Statement::Kind::Procedure: case Statement::Kind::Function:
        f["name"]=name(s.variable);
        if(s.kind==Statement::Kind::Function) f["return_type"]=s.dataType;
        for(int i=0;i<s.parameters.size();++i) {
            const auto *p=doc.variable(s.parameters[i]);
            f["parameter:"+QString::number(i)]=p?p->name:QString();
            f["ptype:"+QString::number(i)]=p?p->type:QString();
        }
        break;
    case Statement::Kind::Local:
        f["variable"]=name(s.variable);
        for(int i=0;i<s.parameters.size();++i) f["local:"+QString::number(i)]=name(s.parameters[i]);
        break;
    case Statement::Kind::DefineArray:
        f["variable"]=name(s.variable); f["type"]=s.dataType;
        for(int i=0;i<s.values.size();++i) f["value:"+QString::number(i)]=s.values[i];
        break;
    case Statement::Kind::DefineAttribute:
        f["element"]=s.verb; f["attribute"]=s.attribute; f["type"]=s.dataType;
        for(int i=0;i<s.values.size();++i) f["value:"+QString::number(i)]=s.values[i];
        break;
    case Statement::Kind::DefineConstraint:
        f["attribute"]=s.attribute; f["expression"]=s.expression; break;
    case Statement::Kind::Return: if(!s.expression.trimmed().isEmpty()) f["expression"]=s.expression; break;
    case Statement::Kind::Call:
        f["callee"]=s.callee.isEmpty()?name(s.variable):s.callee;
        for(int i=0;i<s.values.size();++i) f["value:"+QString::number(i)]=s.values[i];
        if(!s.condition.trimmed().isEmpty()) f["condition"]=s.condition;
        break;
    case Statement::Kind::Command: f["name"]=name(s.variable); break;
    case Statement::Kind::FixNamed: f["verb"]=s.verb; f["name"]=s.callee; if(!s.spelling.isEmpty()) f["role"]=s.spelling; break;

    case Statement::Kind::Action: {
        QString error;
        f["action"]=doc.statementSource(s,&error);
        break;
    }
    case Statement::Kind::Opaque: break;
    // 21aa
    case Statement::Kind::File:
        f["verb"]=s.verb;
        if(!s.spelling.isEmpty()) f["toggle"]=s.spelling;
        if(!s.expression.trimmed().isEmpty()) f["expression"]=s.expression;
        break;
    case Statement::Kind::Exec:
        f["expression"]=s.expression;
        if(!s.condition.isEmpty()) f["task"]=s.condition;
        break;
    case Statement::Kind::Report:
        f["verb"]=s.verb;
        if(!s.expression.trimmed().isEmpty()) f["expression"]=s.expression;
        if(!s.callee.isEmpty()) f["name"]=s.callee;
        break;
    case Statement::Kind::GraphicsMenu:
        f["verb"]=s.verb;
        for(int i=0;i<s.values.size();++i) f["value:"+QString::number(i)]=s.values[i];
        break;
    case Statement::Kind::Subcommand: break;
    case Statement::Kind::Runtime:   // 21ac1
        f["verb"]=s.verb;
        if(!s.condition.trimmed().isEmpty()) f["condition"]=s.condition;
        if(!s.spelling.isEmpty()) f["toggle"]=s.spelling;
        break;
    }
    if(!s.redirect.isEmpty()) { f["redirect"]=s.redirect; f["target"]=s.target; }   // 21z
    return f;
}

struct Patcher {
    const QByteArray &src;
    const ProgramImport &old;
    const ProgramDocument &before,&after;
    QStringList changed;
    QString failure;

    QString bytes(qsizetype from,qsizetype to) const { return QString::fromUtf8(src.mid(from,to-from)); }

    // The text of one block of `after` placed where its old text was (or,
    // for a new block, at `indent`).
    QString render(const Statement &a,const QString &indent) {
        const auto *b=before.find(a.authorId);
        std::function<QString(const Statement &,const QString &)> inner=[&](const Statement &s,const QString &i) {
            return render(s,i);
        };
        if(!b || !old.syntax.contains(a.authorId)) {
            changed<<after.label(a.authorId);
            return canonical(after,a,indent,inner);
        }
        const auto &syn=old.syntax[a.authorId];
        const auto ownIndent=indentOf(src,syn.begin);
        if(shapeKey(after,a)!=shapeKey(before,*b)) {
            changed<<after.label(a.authorId);
            return canonical(after,a,ownIndent,inner);
        }
        struct Replacement { qsizetype begin,end; QString text; };
        QVector<Replacement> replacements;
        const auto newFields=fieldValues(after,a),oldFields=fieldValues(before,*b);
        bool own=false;
        for(auto it=newFields.cbegin();it!=newFields.cend();++it) {
            const auto previous=oldFields.value(it.key());
            if(previous==it.value()) continue;
            if(!syn.fields.contains(it.key())) {
                changed<<after.label(a.authorId);
                return canonical(after,a,ownIndent,inner);
            }
            const auto span=syn.fields.value(it.key());
            const auto source=bytes(span.first,span.second);
            replacements.append({span.first,span.second,minimalPatch(source,previous,it.value())});
            own=true;
        }
        if(own) changed<<after.label(a.authorId);
        // Inner blocks.
        const QList<QPair<QString,QPair<const QVector<Statement> *,const QVector<Statement> *>>> parts={
            {"init",{&a.init,&b->init}},{"step",{&a.step,&b->step}},
            {"body",{&a.body,&b->body}},{"else",{&a.elseBody,&b->elseBody}}};
        for(const auto &part: parts) {
            const auto &na=*part.second.first;
            const auto &nb=*part.second.second;
            QStringList ia,ib;
            for(const auto &s: na) ia<<s.authorId;
            for(const auto &s: nb) ib<<s.authorId;
            if(ia==ib) {
                for(const auto &child: na) {
                    const auto &cs=old.syntax[child.authorId];
                    const auto text=render(child,indentOf(src,cs.begin));
                    if(text!=bytes(cs.begin,cs.end)) replacements.append({cs.begin,cs.end,text});
                }
                continue;
            }
            // 21ac3: a definition without braces is rewritten whole (its one
            // command would otherwise gain braces).
            if(!syn.containers.contains(part.first) || part.first=="init" || part.first=="step" || a.bareCommand()) {
                changed<<after.label(a.authorId);
                return canonical(after,a,ownIndent,inner);
            }
            const auto c=syn.containers.value(part.first);
            changed<<after.label(a.authorId);
            replacements.append({c.begin,c.end,container(c,na,nb,false,ownIndent)});
        }
        std::sort(replacements.begin(),replacements.end(),[](const Replacement &x,const Replacement &y) {
            return x.begin>y.begin;
        });
        QByteArray text=src.mid(syn.begin,syn.end-syn.begin);
        for(const auto &r: replacements)
            text.replace(r.begin-syn.begin,r.end-r.begin,r.text.toUtf8());
        return QString::fromUtf8(text);
    }

    // A container whose blocks were inserted, removed or reordered.  Kept
    // blocks keep their leading comments, text, terminator and trailing
    // comment; new blocks are written canonically on their own line.
    QString container(const ProgramContainerSyntax &c,const QVector<Statement> &na,const QVector<Statement> &nb,
                      bool top,const QString &parentIndent) {
        const QString lineEnd=src.contains("\r\n")?"\r\n":"\n";
        QString childIndent=parentIndent+"  ";
        if(!nb.isEmpty()) childIndent=indentOf(src,old.syntax[nb.first().authorId].begin);
        else if(top) childIndent=QString();
        if(!c.braced && !top) {
            // A single-statement body becomes a braced block.
            QString text="{";
            for(const auto &child: na) text+="\n"+childIndent+render(child,childIndent)+";";
            text+=(na.isEmpty()?QString(" }"):"\n"+parentIndent+"}");
            return text;
        }
        struct Piece { QString lead,text,terminator,trailing; bool terminated; };
        QVector<Piece> pieces;
        for(const auto &child: na) {
            Piece piece;
            if(before.find(child.authorId) && old.syntax.contains(child.authorId)) {
                const auto &cs=old.syntax[child.authorId];
                piece.lead=bytes(cs.leadBegin,cs.begin);
                piece.text=render(child,indentOf(src,cs.begin));
                piece.terminator=bytes(cs.end,cs.terminatorEnd);
                piece.trailing=bytes(cs.terminatorEnd,cs.trailingEnd);
                piece.terminated=cs.terminated;
            } else {
                piece.lead=lineEnd+childIndent;
                piece.text=render(child,childIndent);
                piece.terminator=top?QString():QString(";");
                piece.terminated=!top;
            }
            pieces.append(piece);
        }
        // Whatever followed the last old block, up to the region's end.
        qsizetype tailBegin=c.begin;
        if(!nb.isEmpty()) tailBegin=old.syntax[nb.last().authorId].trailingEnd;
        QString tail=bytes(tailBegin,c.end);
        auto lineComment=[](const QString &trailing) { return trailing.contains("//"); };
        QString out;
        for(int i=0;i<pieces.size();++i) {
            auto &piece=pieces[i];
            if(i>0) {
                auto &previous=pieces[i-1];
                if(!top && !previous.terminated) { previous.terminator=";"; previous.terminated=true; }
                const bool newline=piece.lead.contains('\n');
                if((lineComment(previous.trailing) && !newline) || (top && !previous.terminated && !newline))
                    piece.lead=lineEnd+childIndent+piece.lead.trimmed();
            }
        }
        if(!pieces.isEmpty() && lineComment(pieces.last().trailing) && !tail.startsWith('\n') && !tail.startsWith("\r\n"))
            tail=lineEnd+tail;
        for(const auto &piece: pieces) out+=piece.lead+piece.text+piece.terminator+piece.trailing;
        return out+tail;
    }
};

}

std::optional<ProgramPatch> patchProgramText(const QByteArray &text,const ProgramDocument &before,
                                             const ProgramDocument &after,QString *why)
{
    auto fail=[&](const QString &reason) { if(why) *why=reason; return std::nullopt; };
    ProgramImportOptions options;
    options.hint=&before;
    const auto old=importProgramText(text,options);
    if(!old.valid) return fail("the current text is not valid");
    QString difference;
    if(!sameProgram(old.program,before,&difference))
        return fail("the current text does not read as the current program ("+difference+")");
    // `old` now carries before's AuthorIds.
    Patcher patcher{text,old,before,after,{},{}};
    QStringList ia,ib;
    for(const auto &s: after.statements) ia<<s.authorId;
    for(const auto &s: before.statements) ib<<s.authorId;
    QByteArray out;
    if(ia==ib) {
        struct Replacement { qsizetype begin,end; QByteArray text; };
        QVector<Replacement> replacements;
        for(const auto &s: after.statements) {
            const auto &syn=old.syntax[s.authorId];
            const auto rendered=patcher.render(s,indentOf(text,syn.begin)).toUtf8();
            if(rendered!=text.mid(syn.begin,syn.end-syn.begin)) replacements.append({syn.begin,syn.end,rendered});
        }
        out=text;
        std::sort(replacements.begin(),replacements.end(),[](const Replacement &x,const Replacement &y) {
            return x.begin>y.begin;
        });
        for(const auto &r: replacements) out.replace(r.begin,r.end-r.begin,r.text);
    } else {
        ProgramContainerSyntax top;
        top.braced=false;
        top.begin=old.prefixEnd;
        top.end=text.size();
        out=text.left(old.prefixEnd)+patcher.container(top,after.statements,before.statements,true,QString()).toUtf8();
        patcher.changed<<"the top level";
    }
    // The patch must read back as the edited program.
    ProgramImportOptions check;
    check.hint=&after;
    const auto reread=importProgramText(out,check);
    if(!reread.valid)
        return fail("the patched text would not be valid: "+reread.diagnostics.value(0).message);
    if(!sameProgram(reread.program,after,&difference))
        return fail("the patched text would read differently: "+difference);
    ProgramPatch patch;
    patch.text=out;
    patch.program=reread.program;
    patch.changed=patcher.changed;
    patch.changed.removeDuplicates();
    patch.how=patch.changed.isEmpty()?QString("the text is unchanged"):
              "rewrote only "+patch.changed.join(", ")+"; every other byte is kept";
    return patch;
}

// ---- opaque coverage ----------------------------------------------------------------------

QString opaqueCoverage(const QString &text)
{
    static const QRegularExpression first("^\\s*([A-Za-z_][A-Za-z0-9_]*|\\S)");
    const auto word=first.match(text).captured(1).toLower();
    static const QHash<QString,QString> table={
        {"exec","program.exec"},{"`","program.exec"},
        {"parallel_exec","program.parallel"},{"task_exec","program.parallel"},
        {"read","program.files"},{"load","program.files"},{"permload","program.files"},
        {"addload","program.files"},{"replace_load","program.files"},{"dump","program.files"},
        {"logfile","program.files"},{"keylogfile","program.files"},{"system","program.files"},
        {"chdir","program.files"},{"shell","program.files"},{"postscript","program.files"},
        {"ooglfile","program.files"},{"binary_off_file","program.files"},
        {"eprint","program.io"},{"errprintf","program.io"},{"sprintf","program.io"},
        {"binary_printf","program.io"},{"print","program.io"},{"printf","program.io"},
        {"abort","program.flow"},{"quit","program.flow"},{"exit","program.flow"},{"bye","program.flow"},
        {"local","program.variables"},{"define","program.variables"},
        {"procedure","program.procedures"},{"function","program.functions"},
        // 21w: `show element_gen` opens the graphics command prompt (a
        // prompting graphics menu, card 21aa), so it is not an element block.
        {"histogram","program.element_ops"},{"loghistogram","program.element_ops"},{"show","program.action_blocks"},

        {"show_expr","program.element_ops"},{"set","program.element_ops"},{"unset","program.element_ops"},
        {"fix","program.element_ops"},{"unfix","program.element_ops"},{"list","program.element_ops"},
        {"foreach","program.selectors"}};
    if(word.startsWith("mpi_")) return "program.parallel";
    // 21w: `list topinfo`, `list procedures`, `list quantity q`, ... are
    // whole-model reports of the action registry (analysis.element_lists and
    // analysis.info_queries, cards 21ap and 21aq), not element operations; as
    // program blocks they are registry operation blocks (card 21aa).
    if(word=="list") {
        static const QRegularExpression second("^\\s*list\\s+([A-Za-z_][A-Za-z0-9_]*)",
                                               QRegularExpression::CaseInsensitiveOption);
        static const QStringList reports={"topinfo","bottominfo","attributes","procedures","constraint",
                                          "boundary","quantity","method_instance"};
        if(reports.contains(second.match(text).captured(1).toLower())) return "program.action_blocks";
    }

    // 21aa: backquoted commands outside an assignment's value, and the
    // subcommand prompt, stay kept text on program.exec.
    if(text.contains('`') || word=="subcommand") return "program.exec";
    if(text.contains("::=") && !text.contains(":::=")) return "program.variables";
    if(text.contains(">>") || QRegularExpression("\\|\\s*\"").match(text).hasMatch()) return "program.files";
    return table.value(word,"roundtrip.opaque");
}

QString continuationCard(const QString &coverage)
{
    // V14 (D-077): the numbered phase-21 cards that close each row; the column
    // continuation_card of gui/authoring/coverage.csv holds the same mapping.
    static const QHash<QString,QString> cards={
        {"program.selectors","21v"},{"expr.aggregate","21v"},{"program.element_ops","21w"},
        {"program.variables","21x"},{"program.arrays","21x-arrays"},{"program.procedures","21y"},
        {"program.functions","21y"},{"program.macros","21y"},{"program.io","21z"},{"program.flow","21z"},
        {"program.files","21aa"},{"program.exec","21aa"},{"program.action_blocks","21aa"},
        {"program.parallel","21ac"},{"roundtrip.opaque","21ac"},{"expr.matrix","21g"},{"expr.misc","21g"},
        {"expr.quantity_values","21i"},{"expr.attributes","21i"},{"lex.strings","21h"}};
    return cards.value(coverage,"21ac");
}

} // namespace Authoring
