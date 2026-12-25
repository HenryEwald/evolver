#include "modeltree.h"
#include <QJsonArray>
#include <QSet>

// Every value below is copied from the published state as the engine wrote
// it. An optional list the engine did not publish is "not published", never
// an empty group: absence means unknown (schema.json, D-051).
namespace {
TreeNode node(const QString &key,const QString &text,const QString &value,const QString &kind)
{
    return TreeNode{key,text,value,kind,{}};
}

// The group's value: the engine's own count, and how many it listed when a
// list was truncated to fit one control frame.
QString groupCount(const QJsonObject &state,const QString &list,const QString &countKey)
{
    const auto counts=state.value("counts").toObject();
    const int published=state.value(list).toArray().size();
    const auto listed=state.contains(list+"_listed")?state.value(list+"_listed").toString()
                                                    :QString::number(published);
    const auto total=counts.contains(countKey)?counts.value(countKey).toString():listed;
    return total==listed?total:total+" ("+listed+" listed)";
}
}

QVector<TreeNode> ModelTree::build(const QJsonObject &state,const QVector<NamedView> &views,
                                   const QString &datafile)
{
    QVector<TreeNode> tree;
    const bool present=state.value("model_present").toBool();
    auto model=node("model",datafile.isEmpty()?QString("Model"):"Model: "+datafile,
                    present?QString():QString("no model loaded"),"model");
    if(present) {
        QStringList summary{state.value("representation").toString(),state.value("model_type").toString()};
        if(state.contains("lagrange_order") && state.value("model_type").toString()=="lagrange")
            summary.last()+=" order "+state.value("lagrange_order").toString();
        if(state.contains("space_dimension")) summary << "space "+state.value("space_dimension").toString();
        model.value=summary.join(", ");
        model.children << node("model/representation","Representation",state.value("representation").toString(),"setting")
                       << node("model/order","Model order",state.value("model_type").toString(),"setting");
        if(state.contains("space_dimension"))
            model.children << node("model/space_dimension","Space dimension",state.value("space_dimension").toString(),"setting");
        if(state.contains("surface_dimension"))
            model.children << node("model/surface_dimension","Surface dimension",state.value("surface_dimension").toString(),"setting");
        if(state.contains("total_energy"))
            model.children << node("model/energy","Total energy",state.value("total_energy").toString(),"setting");
    }
    tree << model;
    if(present) {
        auto group=[&](const QString &key,const QString &text,const QString &countKey) {
            auto g=node(key,text,state.contains(key)?groupCount(state,key,countKey):QString("not published"),"group");
            return g;
        };
        auto parameters=group("parameters","Parameters","parameters");
        for(const auto &item:state.value("parameters").toArray()) {
            const auto p=item.toObject();
            const auto name=p.value("name").toString();
            parameters.children << node("parameters/"+name,name,
                p.value("type").toString()=="string"?p.value("text").toString():p.value("value").toString(),"parameter");
        }
        tree << parameters;

        auto constraints=group("constraints","Constraints","constraints");
        for(const auto &item:state.value("constraints").toArray()) {
            const auto c=item.toObject();
            const auto number=c.value("number").toString();
            const auto name=c.value("name").toString();
            constraints.children << node("constraints/"+number,
                name.isEmpty()?"Constraint "+number:name+" ("+number+")",
                c.value("formula").toString()+(c.value("formula_truncated").toBool()?QString(" ..."):QString()),"constraint");
        }
        tree << constraints;

        auto boundaries=group("boundaries","Boundaries","boundaries");
        for(const auto &item:state.value("boundaries").toArray()) {
            const auto b=item.toObject();
            const auto number=b.value("number").toString();
            const auto name=b.value("name").toString();
            QStringList formulas;
            for(const auto &c:b.value("coordinates").toArray()) formulas << c.toObject().value("formula").toString();
            boundaries.children << node("boundaries/"+number,
                name.isEmpty()?"Boundary "+number:name+" ("+number+")",
                b.value("parameters").toString()+" parameter(s): "+formulas.join("; "),"boundary");
        }
        tree << boundaries;

        auto quantities=group("quantities","Quantities","quantities");
        QSet<QString> listedMethods;
        for(const auto &item:state.value("quantities").toArray()) {
            const auto q=item.toObject();
            const auto name=q.value("name").toString();
            auto quantity=node("quantities/"+name,name,
                q.value("value").toString()+" ("+q.value("kind").toString()+")","quantity");
            // A quantity's published method instances are its children.
            for(const auto &methodItem:q.value("methods").toArray()) {
                const auto m=methodItem.toObject();
                const auto method=m.value("name").toString();
                listedMethods.insert(method);
                quantity.children << node("method_instances/"+method,method,
                    m.value("method").toString()+" on "+m.value("element_type").toString()+": "+
                    m.value("value").toString(),"method_instance");
            }
            quantities.children << quantity;
        }
        for(const auto &item:state.value("symbols").toArray()) {
            const auto s=item.toObject();
            if(s.value("kind").toString()!="method_instance") continue;
            const auto name=s.value("name").toString();
            if(listedMethods.contains(name)) continue;
            quantities.children << node("method_instances/"+name,name,"method instance","method_instance");
        }
        tree << quantities;

        auto bodies=group("bodies","Bodies","bodies");
        for(const auto &item:state.value("bodies").toArray()) {
            const auto b=item.toObject();
            const auto ordinal=b.value("ordinal").toString();
            QStringList parts{"volume "+b.value("volume").toString()};
            if(b.value("fixed_volume").toBool()) parts << "target "+b.value("target_volume").toString();
            parts << QString(b.value("prescribed_pressure").toBool()?"prescribed pressure ":"pressure ")+
                     b.value("pressure").toString();
            const QString key="bodies/"+ordinal;
            auto body=node(key,"Body "+ordinal,parts.join(", "),"body");
            body.children << node(key+"/volume","Volume",b.value("volume").toString(),"setting");
            if(b.value("fixed_volume").toBool())
                body.children << node(key+"/target","Target",b.value("target_volume").toString(),"setting");
            body.children << node(key+"/pressure",b.value("prescribed_pressure").toBool()?
                "Prescribed pressure":"Pressure",b.value("pressure").toString(),"setting");
            bodies.children << body;
        }
        tree << bodies;

        auto elements=node("elements","Elements",QString(),"group");
        const auto counts=state.value("counts").toObject();
        const struct { const char *key,*text; } types[]={{"vertices","Vertices"},{"edges","Edges"},
            {"facets","Facets"},{"bodies","Bodies"},{"facetedges","Facetedges"}};
        for(const auto &t:types)
            if(counts.contains(t.key))
                elements.children << node(QString("elements/")+t.key,t.text,counts.value(t.key).toString(),"element");
        tree << elements;

        auto procedures=node("procedures","Procedures and functions",QString("not published"),"group");
        if(state.contains("symbols")) {
            for(const auto &item:state.value("symbols").toArray()) {
                const auto s=item.toObject();
                const auto kind=s.value("kind").toString();
                if(kind!="procedure" && kind!="function") continue;
                const auto name=s.value("name").toString();
                procedures.children << node("procedures/"+name,name,kind,kind);
            }
            procedures.value=QString::number(procedures.children.size());
        }
        tree << procedures;
    }
    auto viewGroup=node("views","Views",QString::number(views.size()),"group");
    for(const auto &v:views)
        viewGroup.children << node("views/"+v.name,v.name,"local view","view");
    tree << viewGroup;
    return tree;
}

QString ModelTree::contentRank(const QJsonObject &declaration)
{
    const auto negative=declaration.value("content_rank_signed").toString();
    return negative.isEmpty()?declaration.value("content_rank").toString():negative;
}
