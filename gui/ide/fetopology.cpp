// Editor workspace (D-238): see fetopology.h. The why texts follow mockup
// card D.
#include "ide/fetopology.h"

#include <QMap>

namespace Ide {
namespace {

const QChar arrow(0x2192), minus(0x2212);

QString signedText(int ref) { return ref<0?QString(minus)+QString::number(-ref):QString::number(ref); }

// The references of a row in order: the index's Reference entries on the
// row's lines with an element role.
QVector<int> rowReferences(const FeIndex &ix,int row)
{
    QVector<int> out;
    const auto &def=ix.symbols[ix.rows[row].symbol].definition;
    for(int r=0;r<ix.references.size();++r) {
        const auto &ref=ix.references[r];
        if(ref.role==u"use" || ref.range.line<def.line || ref.range.line>def.endLine) continue;
        out.append(r);
    }
    return out;
}

// UTF-16 offset of (line, column) in text.
qsizetype offsetOf(const QString &text,int line,int column)
{
    qsizetype at=0;
    for(int l=0;l<line && at>=0;++l) { at=text.indexOf(u'\n',at); if(at>=0) ++at; }
    return at<0?-1:at+column;
}

bool ends(const FeIndex &ix,int signedEdge,int *start,int *end)
{
    const int row=ix.findElement(SymbolKind::Edge,qAbs(signedEdge));
    if(row<0) return false;
    const auto v=verticesOfEdge(ix,row);
    if(v.size()!=2) return false;
    *start=signedEdge<0?v[1]:v[0]; *end=signedEdge<0?v[0]:v[1];
    return true;
}

}

QString chainText(const QVector<int> &vertices)
{
    QStringList parts; for(int v:vertices) parts<<QString::number(v);
    return parts.join(arrow);
}

QVector<int> verticesOfEdge(const FeIndex &ix,int edgeRow)
{
    if(edgeRow<0 || edgeRow>=ix.rows.size() || ix.rows[edgeRow].type!=SymbolKind::Edge) return {};
    const auto &refs=ix.rows[edgeRow].refs;
    return refs.size()>=2?QVector<int>{refs[0],refs[1]}:QVector<int>{};
}

LoopResult faceLoop(const FeIndex &ix,int faceRow)
{
    LoopResult out;
    if(faceRow<0 || faceRow>=ix.rows.size() || ix.rows[faceRow].type!=SymbolKind::Face) { out.why="not a face"; return out; }
    const auto &refs=ix.rows[faceRow].refs;
    if(ix.shape.representation==u"simplex") { out.vertices=refs; out.closed=true; return out; }
    if(refs.isEmpty()) { out.breakIndex=0; out.why="the face lists no edges"; return out; }
    QVector<int> starts, finishes;
    for(int i=0;i<refs.size();++i) {
        int s=0,e=0;
        if(!ends(ix,refs[i],&s,&e)) {
            out.breakIndex=i; out.why=QString("Edge %1 is not defined in this file.").arg(qAbs(refs[i]));
            return out;
        }
        starts<<s; finishes<<e;
    }
    out.vertices=starts;
    for(int i=0;i<refs.size();++i) {
        const int prev=(i+refs.size()-1)%refs.size();
        if(starts[i]==finishes[prev]) continue;
        out.breakIndex=i;
        const int e=refs[i];
        out.why=QString("Edge %1 ends at vertex %2; edge %3 starts at vertex %4 (%5 %6 %7).")
                    .arg(qAbs(refs[prev])).arg(finishes[prev]).arg(signedText(e)).arg(starts[i])
                    .arg(starts[i]).arg(arrow).arg(finishes[i]);
        // When the reversed edge would fit, say so with the loop it makes.
        if(finishes[i]==finishes[prev]) {
            QVector<int> fixed=refs; fixed[i]=-e;
            FeIndex probe=ix;
            probe.rows[faceRow].refs=fixed;
            const auto again=faceLoop(probe,faceRow);
            if(again.closed)
                out.why+=QString(" The reversed edge %1 starts at %2 and closes the loop %3.")
                             .arg(signedText(-e)).arg(finishes[prev]).arg(chainText(again.vertices));
        }
        return out;
    }
    out.closed=true;
    return out;
}

bool bodyCloses(const FeIndex &ix,int bodyRow,QString *why)
{
    auto fail=[&](const QString &w) { if(why) *why=w; return false; };
    if(bodyRow<0 || bodyRow>=ix.rows.size() || ix.rows[bodyRow].type!=SymbolKind::Body) return fail("not a body");
    QMap<int,int> uses;    // edge label -> signed use count
    for(int face:ix.rows[bodyRow].refs) {
        const int row=ix.findElement(SymbolKind::Face,qAbs(face));
        if(row<0) return fail(QString("Face %1 is not defined in this file.").arg(qAbs(face)));
        for(int edge:ix.rows[row].refs) uses[qAbs(edge)]+=(face<0?-1:1)*(edge<0?-1:1);
    }
    QStringList open;
    for(auto it=uses.cbegin();it!=uses.cend();++it) if(it.value()!=0) open<<QString::number(it.key());
    if(open.isEmpty()) { if(why) why->clear(); return true; }
    return fail(QString("Not closed: %1 %2 not used once in each direction by the body's faces.")
                    .arg(open.size()==1?"edge":"edges").arg(open.join(", ")+(open.size()==1?" is":" are")));
}

QVector<TextEdit> flipSignFix(const QString &text,const FeIndex &ix,int faceRow,int refIndex)
{
    if(faceRow<0 || faceRow>=ix.rows.size()) return {};
    const auto refs=rowReferences(ix,faceRow);
    if(refIndex<0 || refIndex>=refs.size() || refIndex>=ix.rows[faceRow].refs.size()) return {};
    const auto &ref=ix.references[refs[refIndex]];
    const qsizetype b=offsetOf(text,ref.range.line,ref.range.column), e=offsetOf(text,ref.range.endLine,ref.range.endColumn);
    if(b<0 || e<b) return {};
    const int label=ix.rows[faceRow].refs[refIndex];
    return {TextEdit{b,e,QString::number(-label)}};
}

QVector<TextEdit> reverseLoopFix(const QString &text,const FeIndex &ix,int faceRow)
{
    if(faceRow<0 || faceRow>=ix.rows.size() || ix.rows[faceRow].type!=SymbolKind::Face) return {};
    const auto refs=rowReferences(ix,faceRow);
    const auto &labels=ix.rows[faceRow].refs;
    if(refs.size()!=labels.size()) return {};
    QVector<TextEdit> out;
    // Reversing a loop lists its edges backwards, each with the other sign;
    // only the reference tokens change, the spacing stays.
    for(int i=0;i<refs.size();++i) {
        const auto &ref=ix.references[refs[i]];
        const qsizetype b=offsetOf(text,ref.range.line,ref.range.column), e=offsetOf(text,ref.range.endLine,ref.range.endColumn);
        if(b<0 || e<b) return {};
        out.append({b,e,QString::number(-labels[labels.size()-1-i])});
    }
    return out;
}

}
