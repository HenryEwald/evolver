// Editor workspace (D-312): the joins behind the model preview. The pages are
// synthetic; the real engine's are covered by the ide-preview route.
#include "unit.h"
#include "ide/previewmodel.h"
#include "selection.h"

#include <QJsonArray>

using namespace Ide;

namespace {
// A packed ID as the join reads it: a per-type base plus the ordinal.
quint64 idOf(int type,int ordinal) { return (quint64(type+1)<<20)+quint64(ordinal); }

QJsonObject element(int type,int ordinal,int label,QJsonObject more={})
{
    const quint64 id=idOf(type,ordinal);
    more["id"]=QString::number(id); more["ordinal"]=QString::number(ordinal);
    more["valid"]=true; more["inverted"]=false;
    more["original"]=QString::number(label?id-quint64(ordinal)+quint64(label):0);
    return more;
}
QJsonObject on(const QString &constraint)
{
    return {{"constraints",QJsonArray{QJsonObject{{"number",constraint}}}}};
}
QJsonObject page(const char *type,const QJsonArray &elements) { return {{"type",type},{"elements",elements}}; }
}

UNIT_SUITE(previewmodel)
{
    const int V=ElementKey::Vertex, E=ElementKey::Edge, F=ElementKey::Facet, B=ElementKey::Body;
    const QString text=QStringLiteral(
        "parameter angle = 90\n"
        "#define WALLT (-cos(angle*pi/180))\n"
        "quantity area energy method facet_area global\n"
        "constraint 1\n"
        "formula: z = 0\n"
        "energy:\n"
        "e1: WALLT*y\n"
        "e2: 0\n"
        "e3: 0\n"
        "constraint 2\n"
        "formula: z = 1\n"
        "vertices\n"
        "1 0 0 0 constraint 1\n"
        "2 1 0 0 constraint 1\n"
        "5 0 1 0\n"
        "edges\n"
        "1 1 2 constraint 1\n"
        "2 2 5\n"
        "3 5 1\n"
        "faces\n"
        "1 1 2 3\n"
        "bodies\n"
        "1 1 volume 1\n");
    const auto index=std::make_shared<const FeIndex>(FeIndex::build(text,"model.fe",false,7));
    const QJsonObject side{{"front_body",QJsonObject{{"id",QString::number(idOf(B,1))}}}};
    // The load put a centre (ordinal 4, no original) in face 1 and split it.
    const QList<QJsonObject> pages{
        page("vertex",{element(V,1,1,on("1")),element(V,2,2,on("1")),element(V,3,5),element(V,4,0)}),
        page("edge",{element(E,1,1,on("1")),element(E,2,2),element(E,3,3),element(E,4,0)}),
        page("facet",{element(F,1,1,side),element(F,2,1,side)}),
        page("body",{element(B,1,1)})};
    const auto model=PreviewModel::build(7,index,text,{}, {}, {},pages);

    using Set=QSet<quint64>;
    u.check(model->revision==7 && model->index==index,"the model names the text it was built from");
    u.check(model->primary("vertex:5")==qMakePair(V,idOf(V,3)),"a row label finds its element, not the ordinal");
    u.check(model->vertexNumbers().value(idOf(V,3))=="5" && !model->vertexNumbers().contains(idOf(V,4)),
            "vertex numbers are the text's; a vertex the load made has none");
    u.check(model->elementsOf("face:1").value(F)==Set{idOf(F,1),idOf(F,2)},"a split face keeps every facet");
    u.check(model->elementsOf("body:1").value(F).size()==2,"a body shows its facets");

    const auto floor=model->elementsOf("constraint:1");
    u.check(floor.value(V)==Set{idOf(V,1),idOf(V,2)} && floor.value(E)==Set{idOf(E,1)},
            "a constraint shows the elements on it");
    u.check(model->elementsOf("constraint:2").isEmpty(),"an unused constraint shows nothing");
    u.check(model->elementsOf("macro:WALLT")==floor,"a macro shows what the constraint that uses it shows");
    u.check(model->elementsOf("parameter:angle")==floor,"a parameter follows its uses through a macro");
    u.check(model->elementsOf("quantity:area").value(F).size()==2 && !model->elementsOf("quantity:area").contains(V),
            "a global quantity shows every element its method reads");

    u.check(model->keysOf(V,idOf(V,1))==QStringList{"vertex:1","constraint:1","parameter:angle","macro:WALLT"},
            "a picked vertex gives its row, then its declarations: "+model->keysOf(V,idOf(V,1)).join(' '));
    u.check(model->keysOf(F,idOf(F,2))==QStringList{"face:1","body:1","quantity:area"},
            "a picked facet gives its face, body and quantity: "+model->keysOf(F,idOf(F,2)).join(' '));
    u.check(model->keysOf(V,idOf(V,4)).isEmpty(),"an element the load made has no row");

    bool round=true;
    for(const auto &s:index->symbols)
        if(const auto key=previewKey(s); !key.isEmpty()) {
            const int at=symbolForKey(*index,key);
            round=round && at>=0 && previewKey(index->symbols[at])==key;
        }
    u.check(round,"every key finds its symbol again");
    u.check(symbolForKey(*index,"vertex:99")<0 && symbolForKey(*index,"")<0 && previewKeyTitle("constraint:1")=="Constraint 1",
            "an unknown key finds none, and a key reads as a title");
}
