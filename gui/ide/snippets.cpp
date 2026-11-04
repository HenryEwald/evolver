// Editor workspace (D-238): see snippets.h.
#include "ide/snippets.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

namespace Ide {
namespace {

struct Expander {
    const SnippetEnv &env;
    QString out;
    QVector<TabStop> stops;
    QString error;
    QHash<QString,int> vars;
    int repetition=0;

    bool fail(const QString &why) { if(error.isEmpty()) error=why; return false; }
    void put(QChar c)
    {
        out+=c;
        if(c==u'\n') out+=env.indent;
    }
    // Index of the '}' closing the ${ that starts at `open` ("${" at open).
    static int closing(const QString &s,int open)
    {
        int depth=0;
        for(int i=open;i<s.size();++i) {
            if(s[i]==u'\\') { ++i; continue; }
            if(s[i]==u'$' && i+1<s.size() && s[i+1]==u'{') { ++depth; ++i; continue; }
            if(s[i]==u'}' && --depth==0) return i;
        }
        return -1;
    }
    // The ${end} matching a ${repeat:...} whose body starts at `from`.
    static int repeatEnd(const QString &s,int from,int *endLength)
    {
        int depth=1;
        for(int i=from;i<s.size();++i) {
            if(s[i]==u'\\') { ++i; continue; }
            if(s.mid(i,9)==u"${repeat:") { ++depth; i=closing(s,i); if(i<0) return -1; continue; }
            if(s.mid(i,6)==u"${end}" && --depth==0) { *endLength=6; return i; }
        }
        return -1;
    }
    bool value(const QString &name,int *v) const
    {
        if(name==u"dim") { *v=env.dim; return true; }
        bool ok=false; const int n=name.toInt(&ok);
        if(ok) { *v=n; return true; }
        if(vars.contains(name)) { *v=vars.value(name); return true; }
        return false;
    }
    void addStop(int number,int begin,bool plain)
    {
        bool exists=false;
        for(const auto &s:stops) if(s.number==number && s.repetition==repetition && !s.mirror) exists=true;
        TabStop stop{number,repetition,begin,int(out.size()),exists};
        Q_UNUSED(plain);
        stops.append(stop);
    }
    QString originalText(int number) const
    {
        for(const auto &s:stops) if(s.number==number && s.repetition==repetition && !s.mirror) return out.mid(s.begin,s.end-s.begin);
        return {};
    }
    bool run(const QString &s)
    {
        for(int i=0;i<s.size();++i) {
            const QChar c=s[i];
            if(c==u'\\' && i+1<s.size()) { put(s[++i]); continue; }
            if(c!=u'$') { put(c); continue; }
            if(i+1<s.size() && s[i+1].isDigit()) {
                int j=i+1; while(j<s.size() && s[j].isDigit()) ++j;
                const int number=s.mid(i+1,j-i-1).toInt();
                const int begin=int(out.size());
                if(number!=0) out+=originalText(number);
                addStop(number,begin,true);
                i=j-1; continue;
            }
            if(i+1>=s.size() || s[i+1]!=u'{') { put(c); continue; }
            const int close=closing(s,i);
            if(close<0) return fail(QString("unclosed ${ at column %1").arg(i+1));
            const QString inner=s.mid(i+2,close-i-2);
            const int colon=int(inner.indexOf(u':'));
            const QString head=colon<0?inner:inner.left(colon);
            const QString rest=colon<0?QString():inner.mid(colon+1);
            bool isNumber=false; const int number=head.toInt(&isNumber);
            if(isNumber) {
                const int begin=int(out.size());
                if(colon<0) { if(number!=0) out+=originalText(number); }     // ${1} is a mirror like $1
                else if(!run(rest)) return false;
                addStop(number,begin,false);
                i=close; continue;
            }
            if(head==u"dim" && colon<0) { out+=QString::number(env.dim); i=close; continue; }
            if(head==u"next") {
                if(rest.isEmpty()) return fail("${next:} needs a label kind");
                out+=QString::number(env.nextLabel.value(rest,1)); i=close; continue;
            }
            if(head==u"repeat") {
                if(rest.isEmpty() || vars.contains(rest)) return fail("${repeat:} needs a new counter name");
                int endLength=0; const int end=repeatEnd(s,close+1,&endLength);
                if(end<0) return fail("${repeat:"+rest+"} has no ${end}");
                const QString body=s.mid(close+1,end-close-1);
                const int outer=repetition;
                for(int v=1;v<=env.dim;++v) {
                    vars.insert(rest,v); repetition=outer*100+v;
                    if(!run(body)) return false;
                }
                vars.remove(rest); repetition=outer;
                i=end+endLength-1; continue;
            }
            if(head==u"end") return fail("${end} without ${repeat:}");
            const int q=int(head.indexOf(u'?')), n=int(head.indexOf(u'!'));
            if(q>0 || n>0) {
                const bool equal=q>0;
                const QString var=head.left(equal?q:n), against=head.mid((equal?q:n)+1);
                int a=0,b=0;
                if(!value(var,&a) || !value(against,&b)) return fail("${"+head+"} names an unknown counter");
                if((a==b)==equal && !run(rest)) return false;
                i=close; continue;
            }
            if(colon<0 && vars.contains(head)) { out+=QString::number(vars.value(head)); i=close; continue; }
            return fail("unknown ${"+inner+"}");
        }
        return true;
    }
};

std::optional<SnippetDef> fromObject(const QJsonObject &o,QString *why)
{
    auto refuse=[&](const QString &w) { if(why) *why=w; return std::optional<SnippetDef>(); };
    SnippetDef d;
    d.id=o.value("id").toString(); d.prefix=o.value("prefix").toString();
    d.title=o.value("title").toString(d.id); d.context=o.value("context").toString("header");
    d.description=o.value("description").toString();
    if(d.id.isEmpty()) return refuse("a snippet has no id");
    if(d.prefix.isEmpty()) return refuse("snippet "+d.id+" has no prefix");
    const auto body=o.value("body");
    if(!body.isArray() || body.toArray().isEmpty()) return refuse("snippet "+d.id+" has no body lines");
    for(const auto &line:body.toArray()) {
        if(!line.isString()) return refuse("snippet "+d.id+": every body line must be a string");
        d.body<<line.toString();
    }
    SnippetEnv probe;
    const auto e=expandSnippet(d,probe);
    if(!e.ok) return refuse("snippet "+d.id+": "+e.error);
    return d;
}

}

std::optional<SnippetDef> parseSnippet(const QByteArray &json,QString *why)
{
    QJsonParseError err;
    const auto doc=QJsonDocument::fromJson(json,&err);
    if(!doc.isObject()) { if(why) *why="not a JSON object: "+err.errorString(); return std::nullopt; }
    return fromObject(doc.object(),why);
}

QVector<SnippetDef> parseSnippetFile(const QByteArray &json,QString *why)
{
    QJsonParseError err;
    const auto doc=QJsonDocument::fromJson(json,&err);
    if(!doc.isArray()) { if(why) *why="not a JSON array of snippets: "+err.errorString(); return {}; }
    QVector<SnippetDef> out;
    for(const auto &v:doc.array()) {
        if(!v.isObject()) { if(why) *why="a snippet entry is not an object"; return {}; }
        auto d=fromObject(v.toObject(),why);
        if(!d) return {};
        out.append(*d);
    }
    return out;
}

Expansion expandSnippet(const SnippetDef &def,const SnippetEnv &env)
{
    Expander x{env,{},{},{},{},0};
    Expansion e;
    e.ok=x.run(def.body.join(u'\n'));
    e.error=x.error;
    if(!e.ok) return e;
    e.text=x.out; e.stops=x.stops;
    if(std::none_of(e.stops.begin(),e.stops.end(),[](const TabStop &s) { return s.number==0; }))
        e.stops.append({0,0,int(e.text.size()),int(e.text.size()),false});
    return e;
}

QVector<int> walkOrder(const Expansion &e)
{
    QVector<int> order;
    for(int i=0;i<e.stops.size();++i) if(!e.stops[i].mirror) order.append(i);
    std::stable_sort(order.begin(),order.end(),[&](int a,int b) {
        const auto &x=e.stops[a], &y=e.stops[b];
        const int nx=x.number==0?1<<30:x.number, ny=y.number==0?1<<30:y.number;
        if(nx!=ny) return nx<ny;
        return x.repetition<y.repetition;
    });
    return order;
}

SnippetEnv snippetEnv(const FeIndex &ix,const QString &indent)
{
    SnippetEnv env; env.dim=ix.shape.spaceDimension; env.indent=indent;
    auto bump=[&](const QString &kind,int n) { env.nextLabel[kind]=qMax(env.nextLabel.value(kind,1),n+1); };
    for(const auto &s:ix.symbols) {
        if(s.kind==SymbolKind::Constraint) bump("constraint",s.name.toInt());
        else if(s.kind==SymbolKind::Boundary) bump("boundary",s.name.toInt());
    }
    for(const auto &r:ix.rows) {
        const QString kind=r.type==SymbolKind::Vertex?"vertex":r.type==SymbolKind::Edge?"edge":
                           r.type==SymbolKind::Face?"face":"body";
        bump(kind,r.label);
    }
    return env;
}

QVector<SnippetDef> loadSnippets(const QString &userDir,QStringList *problems)
{
    QVector<SnippetDef> out;
    auto loadDir=[&](const QString &dir) {
        const auto files=QDir(dir).entryInfoList({"*.json"},QDir::Files,QDir::Name);
        for(const auto &fi:files) {
            QFile f(fi.absoluteFilePath());
            if(!f.open(QIODevice::ReadOnly)) { if(problems) *problems<<fi.fileName()+": "+f.errorString(); continue; }
            QString why; const auto defs=parseSnippetFile(f.readAll(),&why);
            if(defs.isEmpty() && !why.isEmpty()) { if(problems) *problems<<fi.fileName()+": "+why; continue; }
            out+=defs;
        }
    };
    loadDir(QStringLiteral(":/ide/snippets"));
    if(!userDir.isEmpty()) loadDir(userDir);
    return out;
}

}
