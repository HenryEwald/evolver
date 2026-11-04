// Editor workspace Task 11: face loops and body closure (D-238).
#include "unit.h"
#include "ide/fetopology.h"

#include <QFile>

using namespace Ide;

namespace {
QString readFe(const QString &name)
{
    QFile f(QStringLiteral(EVOLVER_SOURCE_ROOT "/fe/")+name);
    return f.open(QIODevice::ReadOnly)?QString::fromUtf8(f.readAll()):QString();
}
QString lineOf(const QString &text,int line)
{
    QString l=text.split(u'\n').value(line);
    if(l.endsWith(u'\r')) l.chop(1);
    return l;
}
}

UNIT_SUITE(fetopology)
{
    const QString mound=readFe("mound.fe");
    const auto ix=FeIndex::build(mound,"mound.fe",false,1);
    const QChar arrow(0x2192);
    const QStringList chains{"1>2>6>5","2>3>7>6","3>4>8>7","4>1>5>8","5>6>7>8","9>10>11>12"};
    const int labels[]={1,2,3,4,5,7};
    for(int i=0;i<6;++i) {
        const auto loop=faceLoop(ix,ix.findElement(SymbolKind::Face,labels[i]));
        const QString want=QString(chains[i]).replace(u'>',arrow);
        u.check(loop.closed && chainText(loop.vertices)==want,
                QString("face %1 closes as %2 (%3)").arg(labels[i]).arg(want,chainText(loop.vertices)));
    }
    const int e10=ix.findElement(SymbolKind::Edge,10);
    u.check(verticesOfEdge(ix,e10)==QVector<int>({2,6}),"edge 10 runs 2 to 6");

    // Card D: -6 typed as 6 breaks face 2 at its third reference.
    QString broken=mound; broken.replace("2   2 11 -6 -10","2   2 11 6 -10");
    const auto bx=FeIndex::build(broken,"mound.fe",false,2);
    const int f2=bx.findElement(SymbolKind::Face,2);
    const auto loop=faceLoop(bx,f2);
    const QString why=QString("Edge 11 ends at vertex 7; edge 6 starts at vertex 6 (6 A 7). The reversed edge M"
                              "6 starts at 7 and closes the loop 2A3A7A6.").replace(u'A',arrow).replace(u'M',QChar(0x2212));
    u.check(!loop.closed && loop.breakIndex==2,QString("face 2 with 6 breaks at index 2 (%1)").arg(loop.breakIndex));
    u.check(loop.why==why,"the why text of card D: "+loop.why);
    bool ok=false;
    const QString fixed=applyEdits(broken,flipSignFix(broken,bx,f2,2),&ok);
    u.check(ok && fixed==mound,"flipSignFix restores -6");
    const auto again=FeIndex::build(fixed,"mound.fe",false,3);
    u.check(faceLoop(again,again.findElement(SymbolKind::Face,2)).closed,"face 2 closes again after the fix");

    const QString reversed=applyEdits(mound,reverseLoopFix(mound,ix,ix.findElement(SymbolKind::Face,1)),&ok);
    u.check(ok && lineOf(reversed,50)=="1   9 5 -10  -1","reverseLoopFix on face 1 gives 9 5 -10 -1, spacing kept: "+lineOf(reversed,50));
    const auto rx=FeIndex::build(reversed,"mound.fe",false,4);
    u.check(faceLoop(rx,rx.findElement(SymbolKind::Face,1)).closed,"the reversed face 1 still closes");

    QString whyBody;
    const auto cube=FeIndex::build(readFe("cube.fe"),"cube.fe",false,1);
    u.check(bodyCloses(cube,cube.findElement(SymbolKind::Body,1),&whyBody) && whyBody.isEmpty(),"body 1 of cube.fe closes");
    const bool moundCloses=bodyCloses(ix,ix.findElement(SymbolKind::Body,1),&whyBody);
    u.check(!moundCloses && whyBody=="Not closed: edges 1, 2, 3, 4 are not used once in each direction by the body's faces.",
            "mound's body 1 is open at the table: "+whyBody);

    const auto missing=FeIndex::build(QString(mound).replace("5   5  6  7   8","5   5  6  7   99"),"mound.fe",false,5);
    const auto bad=faceLoop(missing,missing.findElement(SymbolKind::Face,5));
    u.check(!bad.closed && bad.breakIndex==3 && bad.why=="Edge 99 is not defined in this file.","a missing edge breaks the loop");
}
