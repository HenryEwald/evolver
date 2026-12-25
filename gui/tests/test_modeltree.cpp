#include "unit.h"
#include "modeltree.h"
#include <QJsonDocument>
UNIT_SUITE(modelTree)
{
    // Exact published shapes (gui/protocol/schema.json): counts are decimal
    // strings and the datafile is not a published field, so the shell passes
    // the path it loaded beside the state.
    const auto state = QJsonDocument::fromJson(R"({
      "model_present":true,"representation":"soapfilm","model_type":"linear","space_dimension":"3",
      "surface_dimension":"2","detail_truncated":false,
      "parameters":[{"name":"angle","type":"real","value":"90","optimizing":false,"read_only":false,"forces_recalc":false},
                    {"name":"label","type":"string","text":"top","optimizing":false,"read_only":false,"forces_recalc":false}],
      "parameters_listed":"2",
      "bodies":[{"id":"1","ordinal":"1","volume":"1","pressure":"5.1","target_volume":"1","volconst":"0",
                 "fixed_volume":true,"prescribed_pressure":false}],
      "constraints":[{"number":"1","global":false,"nonnegative":false,"nonpositive":false,"convex":false,"nonwall":false,
                      "energy":false,"content":false,"quantity_energy":false,"content_rank":"0","formula":"z = 0"}],
      "boundaries":[],
      "quantities":[{"name":"area_q","index":"1","kind":"info","value":"6","target":"0","modulus":"1","pressure":"0",
                     "default_quantity":false,"stale":false,
                     "methods":[{"name":"area_part","index":"1","method":"facet_area","element_type":"facet","value":"6",
                                  "modulus":"1","global":true,"ignore_constraints":false,"ignore_fixed":false,"stale":false}]}],
      "symbols":[{"name":"go_more","kind":"procedure","type":"","permanent":false,"read_only":false},
                 {"name":"area_q_m","kind":"method_instance","type":"","permanent":false,"read_only":false},
                 {"name":"f","kind":"function","type":"real","permanent":false,"read_only":false},
                 {"name":"v","kind":"variable","type":"real","permanent":false,"read_only":false}],
      "counts":{"vertices":"8","edges":"12","facets":"6","bodies":"1","facetedges":"24","quantities":"1","parameters":"2"}
    })").object();
    const QVector<NamedView> views{{"Home",3,{}},{"Side",3,{}}};
    const auto nodes = ModelTree::build(state, views, "cube.fe");
    std::function<const TreeNode *(const QVector<TreeNode> &, const QString &)> walk =
        [&](const QVector<TreeNode> &list, const QString &key) -> const TreeNode * {
            for (const auto &n : list) { if (n.key == key) return &n; if (auto c = walk(n.children, key)) return c; }
            return nullptr; };
    auto find = [&](const QString &key) { return walk(nodes, key); };
    u.check(find("model") && find("model")->text.contains("cube.fe"), "model node names the datafile");
    u.check(find("model") && find("model")->value.contains("soapfilm") && find("model")->value.contains("linear"),
            "model node shows representation and order");
    u.check(find("parameters/angle") && find("parameters/angle")->value == "90", "parameter value verbatim");
    u.check(find("parameters/label") && find("parameters/label")->value == "top", "string parameter text verbatim");
    u.check(find("bodies/1") && find("bodies/1")->value.contains("5.1"), "body shows published pressure");
    u.check(find("bodies/1") && find("bodies/1")->value.contains("target 1"), "fixed body shows its target");
    u.check(find("constraints/1") && find("constraints/1")->value.contains("z = 0"), "constraint formula verbatim");
    u.check(find("boundaries") && find("boundaries")->children.isEmpty() && find("boundaries")->value == "0",
            "published empty boundary list is none");
    u.check(find("quantities/area_q") && find("quantities/area_q")->value.contains("6"), "quantity value");
    u.check(find("method_instances/area_q_m"), "method instance from symbols");
    u.check(find("quantities/area_q") && find("quantities/area_q")->children.size() == 1 &&
            find("method_instances/area_part") && find("method_instances/area_part")->value.contains("facet_area"),
            "published method instance under its quantity");
    u.check(find("procedures/go_more") && find("procedures/go_more")->kind == "procedure", "procedure from symbols");
    u.check(find("procedures/f") && find("procedures/f")->kind == "function", "function from symbols");
    u.check(!find("procedures/v"), "variables are not procedures");
    u.check(find("elements/facets") && find("elements/facets")->value == "6", "facet count");
    u.check(find("elements/vertices") && find("elements/vertices")->value == "8", "vertex count");
    u.check(find("views/Home") && find("views/Side"), "views listed");
    u.check(!find("procedures/x"), "nothing invented");

    // A negative content rank comes in its own field (FIX-423).
    auto rank = [](const char *text) { return ModelTree::contentRank(QJsonDocument::fromJson(text).object()); };
    u.check(rank(R"({"content_rank":"2"})") == "2" && rank(R"({"content_rank":"0"})") == "0", "published content rank");
    u.check(rank(R"({"content_rank":"0","content_rank_signed":"-3"})") == "-3", "negative content rank as declared");

    // Absent optional lists are unknown, never empty.
    auto sparse = state; sparse.remove("constraints"); sparse.remove("symbols");
    const auto partial = ModelTree::build(sparse, {}, {});
    u.check(walk(partial, "constraints") && walk(partial, "constraints")->value == "not published",
            "absent constraint list is unknown");
    u.check(walk(partial, "procedures") && walk(partial, "procedures")->value == "not published",
            "absent symbol list is unknown");
    u.check(walk(partial, "model") && walk(partial, "model")->text == "Model", "no datafile, no invented name");

    // Truncated lists say how many the engine listed.
    auto truncated = state; truncated["parameters_listed"] = "2";
    auto counts = truncated["counts"].toObject(); counts["parameters"] = "40"; truncated["counts"] = counts;
    const auto cut = ModelTree::build(truncated, {}, {});
    u.check(walk(cut, "parameters") && walk(cut, "parameters")->value == "40 (2 listed)", "truncated parameter list");

    const auto none = ModelTree::build(QJsonDocument::fromJson(R"({"model_present":false})").object(), views, {});
    u.check(walk(none, "model") && walk(none, "model")->value == "no model loaded", "no model");
    u.check(!walk(none, "parameters") && !walk(none, "elements") && walk(none, "views/Home"),
            "no model keeps only views");
    u.check(ModelTree::build({}, {}, {}).size() == 2, "no state: model and views only");
}
