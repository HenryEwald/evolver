// Editor workspace Task 15: the local manual index (D-238, plan 5.5).
#include "unit.h"
#include "ide/fekeywords.h"
#include "help/controlhelp.h"
#include "ide/manualindex.h"

#include <QElapsedTimer>

#include <algorithm>

using namespace Ide;

UNIT_SUITE(manualindex)
{
    QElapsedTimer timer; timer.start();
    const auto ix=ManualIndex::load(QStringLiteral(EVOLVER_SOURCE_ROOT "/doc"));
    const qint64 ms=timer.elapsed();
    u.check(ix.size()>500,QString("MEASURED %1 topics loaded in %2 ms").arg(ix.size()).arg(ms));
    u.check(ms<300,QString("loading takes under 300 ms (%1 ms)").arg(ms));
    u.check(ix.topic("portfolio.htm","tool-families") && ix.topic("labs.htm","cube-lab")
            && ix.topic("labs.htm","rings-lab") && ix.topic("labs.htm","mesh-tools"),
            "Field guide and experiment sections are searchable");
    u.check(ix.topic("construction.htm","tetrahedron") && ix.topic("construction.htm","signed-volume")
            && ix.topic("construction.htm","sliding-plane") && ix.topic("construction.htm","ring-chords")
            && ix.topic("construction.htm","footprint"),"Construction and measurement lessons are searchable");
    u.check(ix.topic("physics.htm","quantity-pair") && ix.topic("physics.htm","wall-work")
            && ix.topic("physics.htm","gravity-test") && ix.topic("physics.htm","shape-check"),
            "Energy and stability lessons are searchable");
    u.check(ix.topic("modes.htm","two-pushes") && ix.topic("modes.htm","recover-film")
            && ix.topic("bending.htm","sphere-test") && ix.topic("bending.htm","solver-help")
            && ix.topic("flux.htm","wall-section"),"Mode, bending and wall experiments are searchable");
    const Topic *hessian=ix.find("hessian");
    u.check(hessian && hessian->file=="commands.htm" && hessian->anchor=="hessian" && !hessian->text.isEmpty(),
            "hessian finds commands.htm#hessian: "+(hessian?hessian->text.left(80):QString()));
    // contexts.csv and the manual both put no_refine in elements.htm.
    const Topic *noRefine=ix.find("no_refine");
    u.check(noRefine && noRefine->file=="elements.htm","no_refine finds elements.htm#no_refine");
    u.check(hessian && hessian->text.size()<=600 && !hessian->text.contains(u'<'),"topic text is plain and capped at 600");
    // Every curated anchor resolves to a topic.
    QStringList missing;
    for(Context c:{Context::Header,Context::VertexAttr,Context::EdgeAttr,Context::FaceAttr,Context::BodyAttr,
                   Context::ConstraintBlock,Context::BoundaryBlock,Context::QuantityDecl,Context::MethodInstanceDecl,
                   Context::Read})
        for(const auto &k:keywords(c)) {
            if(k.manualAnchor.isEmpty()) continue;
            const QString ref=QString(k.manualAnchor).remove("doc/");
            if(!ix.topic(ref.section('#',0,0),ref.section('#',1))) missing<<k.manualAnchor;
        }
    missing.removeDuplicates();
    u.check(missing.isEmpty(),QString("every contexts.csv anchor resolves (%1 missing) %2").arg(missing.size()).arg(missing.join(", ")));
    u.check(!ix.search(u"refine").isEmpty(),"search finds refine topics");
    u.check(!ix.find("no_such_keyword_here"),"an unknown keyword has no topic");
    // FIX-151: the stepped build gives the same topics, one file per call;
    // the slowest step bounds what one GUI event-loop turn pays.
    auto stepped=ManualIndex::begin(QStringLiteral(EVOLVER_SOURCE_ROOT "/doc"));
    int steps=0; qint64 slowest=0;
    for(bool done=stepped.complete();!done;++steps) {
        QElapsedTimer one; one.start();
        done=stepped.loadNext();
        slowest=std::max(slowest,one.elapsed());
    }
    bool same=stepped.size()==ix.size();
    for(int i=0;same && i<ix.size();++i) {
        const auto &a=ix.all().at(i); const auto &b=stepped.all().at(i);
        same=a.file==b.file && a.anchor==b.anchor && a.title==b.title && a.text==b.text;
    }
    u.check(steps>1 && stepped.complete() && stepped.loadNext(),QString("MEASURED stepped build: %1 steps, slowest %2 ms").arg(steps).arg(slowest));
    u.check(same,"stepped build matches load topic for topic");
    u.check(slowest<50,QString("one step stays under 50 ms (%1 ms)").arg(slowest));
    // FIX-496: manual_lookup finds the section of every manual link of the control help.
    const auto guided=ManualIndex::loadWithGuide(QStringLiteral(EVOLVER_SOURCE_ROOT "/doc"));
    QStringList lost; int links=0;
    for(const auto &e:Help::catalog()) {
        if(e.manual.isEmpty()) continue;
        ++links;
        const Topic *t=guided.lookup(e.manual);
        if(!t || guided.section(*t,4000).size()<20 || t->file.compare(e.manual.section('#',0,0),Qt::CaseInsensitive)
           || (e.manual.contains('#') && t->anchor.compare(e.manual.section('#',1),Qt::CaseInsensitive))) lost<<e.id+" "+e.manual;
    }
    u.check(links>1700 && lost.isEmpty(),QString("each of %1 manual links of the control help has a section (%2 lost) %3")
                                             .arg(links).arg(lost.size()).arg(lost.mid(0,5).join(", ")));
    for(const char *q:{"../gui/user-guide.html#stl-export","user-guide.html#stl-export","gui/user-guide.html#stl-export","stl","stl export"}) {
        const Topic *t=guided.lookup(q);
        u.check(t && t->anchor=="stl-export" && t->title=="Export STL" && guided.section(*t,4000).startsWith("Export STL Design"),
                QString("lookup of %1 gives the guide's section: ").arg(q)+(t?t->file+"#"+t->anchor+" "+t->title:QString("none")));
    }
    const Topic *same1=guided.lookup("refine");
    u.check(same1 && ix.find("refine") && same1->anchor==ix.find("refine")->anchor && same1->file==ix.find("refine")->file
            && !guided.lookup("commands.htm#no_such_anchor") && !guided.lookup("no_such_keyword_here"),
            "a word of the manual still finds the manual, and an unknown name finds nothing");
}
