// Editor workspace (D-238): see fehover.h.
#include "ide/fehover.h"
#include "authoring/methodcatalog.h"

#include <QRegularExpression>

namespace Ide {
namespace {

QString stripLine(QString t)
{
    if(t.endsWith(u'\r')) t.chop(1);
    const int comment=int(t.indexOf(u"//")); if(comment>=0) t.truncate(comment);
    return t;
}

QString firstWord(const QString &t)
{
    static const QRegularExpression word(QStringLiteral("^\\s*([A-Za-z_]\\w*)"));
    const auto m=word.match(t);
    return m.hasMatch()?m.captured(1).toLower():QString();
}

bool isHeaderWord(const QString &w)
{
    return w==u"constraint" || w==u"boundary" || w==u"quantity" || w==u"method_instance";
}

// `name:` part words on a line (not `:=`).
QStringList partsOn(const QString &t)
{
    static const QRegularExpression part(QStringLiteral("\\b([A-Za-z_]\\w*)\\s*:(?!=)"));
    QStringList out;
    for(auto it=part.globalMatch(t);it.hasNext();) out<<it.next().captured(1).toLower();
    return out;
}

bool belongs(const QString &t)
{
    if(t.trimmed().isEmpty()) return false;
    return !partsOn(t).isEmpty() || t[0].isSpace();
}

}

BlockShape blockShape(const FeIndex &ix,const QString &text,int line)
{
    BlockShape shape;
    const QStringList lines=text.split(u'\n');
    if(line<0 || line>=lines.size()) return shape;
    int firstSection=int(lines.size());
    for(const auto &s:ix.symbols) if(s.kind==SymbolKind::Section) { firstSection=s.definition.line; break; }
    if(line>=firstSection) return shape;
    // Up to the header line; the caret's own line may still be empty.
    int head=-1;
    for(int i=line;i>=0;--i) {
        const QString t=stripLine(lines[i]);
        if(isHeaderWord(firstWord(t))) { head=i; break; }
        if(i==line && t.trimmed().isEmpty()) continue;
        if(!belongs(t)) break;
    }
    if(head<0) return shape;
    int end=head;
    QStringList present;
    present<<partsOn(stripLine(lines[head]));
    for(int i=head+1;i<firstSection && i<lines.size();++i) {
        const QString t=stripLine(lines[i]);
        if(!(belongs(t) || (i==line && t.trimmed().isEmpty()))) break;
        if(isHeaderWord(firstWord(t))) break;
        present<<partsOn(t); end=i;
    }
    shape.valid=true; shape.headerLine=head; shape.endLine=end;
    const int dim=ix.shape.spaceDimension;
    const QString header=stripLine(lines[head]).simplified();
    const QStringList words=header.split(u' ',Qt::SkipEmptyParts);
    const QString kind=words.value(0).toLower();
    auto add=[&](const QString &name) { shape.parts.append({name,present.contains(name)}); };
    if(kind==u"constraint") {
        shape.title=header.section(u' ',0,1);
        const bool function=present.contains(QStringLiteral("function"));
        shape.parts.append({function?QStringLiteral("function"):QStringLiteral("formula"),
                            present.contains(QStringLiteral("formula")) || function});
        if(present.contains(QStringLiteral("energy"))) for(int i=1;i<=dim;++i) add(QString("e%1").arg(i));
        if(present.contains(QStringLiteral("content"))) for(int i=1;i<=dim;++i) add(QString("c%1").arg(i));
        shape.help=QString("Needs formula: (the level set). Optional energy: and content: need one component per "
                           "dimension (%1 here), e1..e%1 and c1..c%1.").arg(dim);
    } else if(kind==u"boundary") {
        int k=1;
        for(int i=0;i+1<words.size();++i) if(words[i].toLower()==u"parameters") k=words[i+1].toInt();
        shape.title=QString("boundary %1 parameters %2").arg(words.value(1)).arg(k);
        for(int i=1;i<=dim;++i) add(QString("x%1").arg(i));
        shape.help=QString("Needs one xi line per space dimension (%1 here). Parameters are p1%2p%3 (k = %3). "
                           "Optional energy: and content: need one component per dimension.")
                       .arg(dim).arg(QChar(0x2026)).arg(k);
    } else {
        shape.title=words.mid(0,2).join(u' ');
        QString method;
        for(int i=0;i+1<words.size();++i) if(words[i].toLower()==u"method") method=words[i+1];
        const auto *m=method.isEmpty()?nullptr:Authoring::findMethod(method);
        shape.parts.append({QStringLiteral("method"),m!=nullptr});
        if(m) {
            if(m->scalarIntegrand()) add(QStringLiteral("scalar_integrand"));
            if(m->vectorIntegrand()) { add(QStringLiteral("vector_integrand")); for(int i=1;i<=Authoring::vectorComponents(dim);++i) add(QString("q%1").arg(i)); }
            if(m->formIntegrand()) { add(QStringLiteral("form_integrand")); for(int i=1;i<=Authoring::formComponents(dim);++i) add(QString("q%1").arg(i)); }
            shape.help=m->integrandSummary(dim);
        } else shape.help=method.isEmpty()?QStringLiteral("Name a method from the catalog after method."):
                                             "No method named "+method+" in the engine's table.";
    }
    return shape;
}

}
