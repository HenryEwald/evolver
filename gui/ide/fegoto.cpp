// Editor workspace Task 19 (D-238): see fegoto.h.
#include "ide/fegoto.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <algorithm>

namespace Ide {

int fuzzyScore(QStringView query,QStringView text,QVector<int> *positions)
{
    if(positions) positions->clear();
    if(query.isEmpty()) return 0;
    int score=0, at=0, last=-2;
    for(const QChar q:query) {
        if(q.isSpace()) continue;
        const QChar want=q.toLower();
        int found=-1;
        for(int i=at;i<text.size();++i) if(text[i].toLower()==want) { found=i; break; }
        if(found<0) return -1;
        const bool start=found==0 || !text[found-1].isLetterOrNumber() ||
                         (text[found-1].isLetter()!=text[found].isLetter());
        score+=10;
        if(start) score+=15;
        if(found==last+1) score+=5;
        score-=found-at;                        // the gap penalty
        if(positions) positions->append(found);
        last=found; at=found+1;
    }
    if(text.startsWith(query,Qt::CaseInsensitive)) score+=20;
    if(text.compare(query,Qt::CaseInsensitive)==0) score+=100;
    return score;
}

QVector<RankedMatch> rankMatches(const QString &query,const QVector<GoToCandidate> &candidates)
{
    QVector<RankedMatch> out;
    for(int i=0;i<candidates.size();++i) {
        RankedMatch m; m.candidate=i;
        m.score=fuzzyScore(query,candidates[i].label,&m.positions);
        if(m.score>=0) out.append(m);
    }
    std::stable_sort(out.begin(),out.end(),[](const RankedMatch &a,const RankedMatch &b) { return a.score>b.score; });
    return out;
}

namespace {
QString elementWord(int type)
{
    switch(SymbolKind(type)) {
    case SymbolKind::Vertex: return QStringLiteral("vertex");
    case SymbolKind::Edge: return QStringLiteral("edge");
    case SymbolKind::Face: return QStringLiteral("face");
    case SymbolKind::Body: return QStringLiteral("body");
    default: return {};
    }
}
int dimensionOf(int type)
{
    switch(SymbolKind(type)) {
    case SymbolKind::Vertex: return 0;
    case SymbolKind::Edge: return 1;
    case SymbolKind::Face: return 2;
    case SymbolKind::Body: return 3;
    default: return -1;
    }
}
QString kindWord(SymbolKind k)
{
    switch(k) {
    case SymbolKind::Parameter: return QStringLiteral("parameter");
    case SymbolKind::Macro: return QStringLiteral("macro");
    case SymbolKind::Constraint: return QStringLiteral("constraint");
    case SymbolKind::Boundary: return QStringLiteral("boundary");
    case SymbolKind::Quantity: return QStringLiteral("quantity");
    case SymbolKind::MethodInstance: return QStringLiteral("method");
    case SymbolKind::ExtraAttribute: return QStringLiteral("attribute");
    case SymbolKind::Procedure: return QStringLiteral("procedure");
    case SymbolKind::Function: return QStringLiteral("function");
    case SymbolKind::Variable: return QStringLiteral("variable");
    default: return {};
    }
}
QVector<GoToCandidate> fuzzy(const QString &query,const QVector<GoToCandidate> &from,int limit)
{
    QVector<GoToCandidate> out;
    for(const auto &m:rankMatches(query,from)) { out.append(from[m.candidate]); if(out.size()>=limit) break; }
    return out;
}
}

GoToQuery parseGoToQuery(const QString &raw)
{
    GoToQuery q;
    const QString text=raw.trimmed();
    if(text.startsWith(u'@')) { q.mode=GoToMode::Symbols; q.text=text.mid(1).trimmed(); return q; }
    if(text.startsWith(u'>')) { q.mode=GoToMode::Commands; q.text=text.mid(1).trimmed(); return q; }
    if(text.startsWith(u'?')) { q.mode=GoToMode::Topics; q.text=text.mid(1).trimmed(); return q; }
    if(text.startsWith(u':')) {
        q.mode=GoToMode::Line; q.text=text.mid(1).trimmed();
        bool ok=false; const int n=q.text.toInt(&ok); q.line=ok?n-1:-1;
        return q;
    }
    static const QRegularExpression element(QStringLiteral("^(v|e|f|b|vertex|vertices|edge|edges|face|faces|facet|facets|body|bodies)\\s*(\\d+)$"),
                                            QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression number(QStringLiteral("^(\\d+)$"));
    if(const auto m=element.match(text); m.hasMatch()) {
        const QChar c=m.captured(1).at(0).toLower();
        q.mode=GoToMode::Elements; q.text=text; q.label=m.captured(2).toInt();
        q.elementType=int(c==u'v'?SymbolKind::Vertex:c==u'e'?SymbolKind::Edge:c==u'f'?SymbolKind::Face:SymbolKind::Body);
        return q;
    }
    if(const auto m=number.match(text); m.hasMatch()) { q.mode=GoToMode::Elements; q.text=text; q.label=m.captured(1).toInt(); return q; }
    q.mode=GoToMode::Files; q.text=text;
    return q;
}

QVector<GoToCandidate> goToResults(const QString &query,const GoToSources &src,int limit)
{
    const GoToQuery q=parseGoToQuery(query);
    switch(q.mode) {
    case GoToMode::Symbols: return fuzzy(q.text,src.symbols,limit);
    case GoToMode::Commands: return fuzzy(q.text,src.commands,limit);
    case GoToMode::Topics: return fuzzy(q.text,src.topics,limit);
    case GoToMode::Files: return fuzzy(q.text,src.files,limit);
    case GoToMode::Line: {
        if(q.line<0) return {};
        GoToCandidate c; c.kind=QStringLiteral("line"); c.path=src.currentPath;
        c.line=qBound(0,q.line,qMax(0,src.lineCount-1));
        c.label=QString("Go to line %1").arg(c.line+1);
        c.detail=QFileInfo(src.currentPath).fileName();
        return {c};
    }
    case GoToMode::Elements: {
        // The named type first, then the others nearest in dimension (card H:
        // face 7, then edge 7, then vertex 7), lower dimension on a tie.
        const int want=q.elementType<0?int(SymbolKind::Vertex):q.elementType;
        QVector<GoToCandidate> rows;
        for(const auto &c:src.elements) if(c.elementLabel==q.label) rows.append(c);
        std::stable_sort(rows.begin(),rows.end(),[&](const GoToCandidate &a,const GoToCandidate &b) {
            const int da=qAbs(dimensionOf(a.elementType)-dimensionOf(want)), db=qAbs(dimensionOf(b.elementType)-dimensionOf(want));
            if(da!=db) return da<db;
            return dimensionOf(a.elementType)<dimensionOf(b.elementType);
        });
        if(rows.size()>limit) rows.resize(limit);
        return rows;
    }
    }
    return {};
}

QVector<GoToCandidate> symbolCandidates(const FeIndex &ix,const QString &path)
{
    QVector<GoToCandidate> out;
    const QString file=QFileInfo(path).fileName();
    for(const auto &s:ix.symbols) {
        const QString kind=kindWord(s.kind);
        if(kind.isEmpty()) continue;
        GoToCandidate c; c.kind=kind; c.label=s.name; c.path=path;
        c.line=s.selection.line; c.column=s.selection.column;
        const QString about=s.detail.isEmpty()?s.value:s.detail;
        c.detail=QString("%1:%2").arg(file).arg(s.selection.line+1)+(about.isEmpty()?QString():QStringLiteral(" · ")+about.simplified());
        out.append(c);
    }
    return out;
}

QVector<GoToCandidate> elementCandidates(const FeIndex &ix,const QString &path,const QStringList &lines)
{
    QVector<GoToCandidate> out;
    const QString file=QFileInfo(path).fileName();
    static const QRegularExpression space(QStringLiteral("\\s+"));
    for(const auto &r:ix.rows) {
        const QString word=elementWord(int(r.type));
        if(word.isEmpty()) continue;
        GoToCandidate c; c.kind=word; c.label=word+u' '+QString::number(r.label); c.path=path;
        c.line=r.line; c.column=ix.symbols[r.symbol].selection.column;
        c.elementType=int(r.type); c.elementLabel=r.label;
        QString shape;
        if(r.type==SymbolKind::Vertex && r.line<lines.size()) {
            // The coordinates as written: the numbers after the label.
            QString code=lines[r.line]; const int comment=code.indexOf(QStringLiteral("/*"));
            if(comment>=0) code=code.left(comment);
            const QStringList words=code.split(space,Qt::SkipEmptyParts);
            QStringList coords;
            for(int i=1;i<words.size();++i) { bool ok=false; words[i].toDouble(&ok); if(!ok) break; coords<<words[i]; }
            if(!coords.isEmpty()) shape=u'('+coords.join(QStringLiteral(", "))+u')';
        } else if(r.type==SymbolKind::Edge && r.refs.size()==2) {
            shape=QString("%1 → %2").arg(r.refs[0]).arg(r.refs[1]);
        } else {
            QStringList refs; for(int v:r.refs) refs<<QString::number(v);
            shape=refs.join(u' ');
        }
        QStringList parts{QString("%1:%2").arg(file).arg(r.line+1)};
        if(!shape.isEmpty()) parts<<shape;
        if(!r.attributes.isEmpty()) parts<<r.attributes.join(u' ');
        c.detail=parts.join(QStringLiteral(" · "));
        out.append(c);
    }
    return out;
}

}
