#include "methodcatalog.h"

#include <QHash>

namespace Authoring {

namespace {

struct Row { const char *name, *element, *needs, *specs, *gradient, *hessian; };

const Row rows[]={
#include "methodcatalog.inc"
};

QStringList flags(const char *text)
{
    return QString::fromLatin1(text).split('|',Qt::SkipEmptyParts);
}

} // namespace

const QList<MethodInfo> &methodCatalog()
{
    static const QList<MethodInfo> catalog=[] {
        QList<MethodInfo> result;
        for(const auto &row: rows) {
            MethodInfo info{QString::fromLatin1(row.name),QString::fromLatin1(row.element).toLower(),
                            flags(row.needs),flags(row.specs)};
            info.gradient=*row.gradient!=0;
            info.hessian=*row.hessian!=0;
            result.append(info);
        }
        return result;
    }();
    return catalog;
}

const MethodInfo *findMethod(const QString &name)
{
    for(const auto &method: methodCatalog())
        if(method.name.compare(name,Qt::CaseInsensitive)==0) return &method;
    return nullptr;
}

namespace {

// 21p: the measured family table.  Families follow the manual's method list
// (doc/quants.htm); every error number is the one the CLI printed.
QHash<QString,MethodNotes> buildNotes()
{
    QHash<QString,MethodNotes> notes;
    const QStringList knot={"knot_energy","charge_gradient","uniform_knot_energy","uniform_knot_energy_normalizer",
        "uniform_knot_normalizer1","uniform_knot_normalizer2","edge_knot_energy_normalizer",
        "simon_knot_energy_normalizer","edge_min_knot_energy","edge_knot_energy","edge_edge_knot_energy",
        "facet_knot_energy","facet_knot_energy_fix","bi_surface","buck_knot_energy","proj_knot_energy",
        "sin_knot_energy","circle_knot_energy","twist","writhe","average_crossings","sphere_knot_energy",
        "knot_thickness_0","knot_thickness","knot_thickness_p","knot_thickness_p2","knot_thickness2",
        "knot_local_thickness","johndust","true_writhe","true_average_crossings","ackerman","carter_energy",
        "ddd_gamma_sq"};
    const QStringList curvature={"sqcurve_string","sqcurve_string_marked","sqcurve2_string","sqcurve3_string",
        "sq_mean_curv_cyl","sq_gaussian_curv_cyl","mean_curvature_integral","mean_curvature_integral_A",
        "gauss_curvature_integral","levine_energy","star_gauss_curvature","sq_gauss_curvature","sq_mean_curvature",
        "eff_area_sq_mean_curvature","normal_sq_mean_curvature","star_sq_mean_curvature",
        "star_eff_area_sq_mean_curvature","star_normal_sq_mean_curvature","star_perp_sq_mean_curvature",
        "circle_willmore","laplacian_mean_curvature","curvature_function","curvature_binormal"};
    const QStringList elastic={"hooke_energy","hooke2_energy","hooke3_energy","local_hooke_energy","dihedral_hooke",
        "linear_elastic","general_linear_elastic","linear_elastic_B","relaxed_elastic","relaxed_elastic1",
        "relaxed_elastic2","relaxed_elastic_A","relaxed_elastic1_A","relaxed_elastic2_A","dirichlet_elastic",
        "SVK_elastic","neo_hookean"};
    for(const auto &name: knot) notes[name].family="knot";
    for(const auto &name: curvature) notes[name].family="curvature";
    for(const auto &name: elastic) notes[name].family="elastic";
    // A string model has no 2-D facets: the init refuses the method.
    const QList<QPair<QString,QString>> facets={{"mean_curvature_integral","1594"},
        {"mean_curvature_integral_A","4594"},{"gauss_curvature_integral","1590"},{"levine_energy","1573"},
        {"sq_gauss_curvature","1573"},{"star_sq_mean_curvature","1610"},{"star_eff_area_sq_mean_curvature","1610"},
        {"star_normal_sq_mean_curvature","1610"},{"star_perp_sq_mean_curvature","1610"},{"circle_willmore","3222"},
        {"linear_elastic","2150"},{"general_linear_elastic","4022"},{"linear_elastic_B","2157"},
        {"relaxed_elastic","2160"},{"relaxed_elastic1","2160"},{"relaxed_elastic2","2160"},
        {"relaxed_elastic_A","2164"},{"relaxed_elastic1_A","2164"},{"relaxed_elastic2_A","2164"},
        {"dirichlet_elastic","4150"},{"SVK_elastic","2812"},{"neo_hookean","2829"}};
    for(const auto &[name,error]: facets) notes[name].facetsError=error;
    notes["circle_willmore"].soapfilmOnly=true;
    // Refused outside the linear model (`M 2` on the CLI).
    const QList<QPair<QString,QString>> linear={{"sqcurve_string","2864"},{"sqcurve_string_marked","2865"},
        {"sqcurve2_string","3211"},{"sqcurve3_string","4864"},{"sq_mean_curv_cyl","2486"},
        {"sq_gaussian_curv_cyl","4486"},{"mean_curvature_integral","1595"},{"mean_curvature_integral_A","4595"},
        {"gauss_curvature_integral","1592"},{"star_gauss_curvature","2869"},{"sq_gauss_curvature","2867"},
        {"sq_mean_curvature","1758"},{"eff_area_sq_mean_curvature","1758"},{"normal_sq_mean_curvature","1758"},
        {"star_sq_mean_curvature","1611"},{"star_eff_area_sq_mean_curvature","1611"},
        {"star_normal_sq_mean_curvature","1611"},{"star_perp_sq_mean_curvature","1611"},{"circle_willmore","4007"},
        {"laplacian_mean_curvature","3745"},{"hooke_energy","1766"},{"hooke2_energy","1451"},
        {"hooke3_energy","1767"},{"dihedral_hooke","1575"},{"linear_elastic","2529"},
        {"general_linear_elastic","4015"},{"linear_elastic_B","2155"},{"relaxed_elastic","2159"},
        {"relaxed_elastic1","2159"},{"relaxed_elastic2","2159"},{"relaxed_elastic_A","2163"},
        {"relaxed_elastic1_A","2163"},{"relaxed_elastic2_A","2163"},{"dirichlet_elastic","4529"},
        {"SVK_elastic","2811"},{"neo_hookean","2819"}};
    for(const auto &[name,error]: linear) notes[name].linearError=error;
    // Facet extra attributes the elastic inits look up by name.
    auto facet=[](const QString &name,const QString &error,QVector<int> sizes={},const QString &sizeError={}) {
        return MethodAttribute{"facet",name,sizes,error,sizeError,true};
    };
    notes["linear_elastic"].attributes={facet("poisson_ratio","3200"),facet("form_factors","2152",{3},"2153")};
    notes["general_linear_elastic"].attributes={facet("elastic_coeff","3201",{6},"3205"),
                                                facet("elastic_basis","3203",{2,2},"3204")};
    notes["linear_elastic_B"].attributes={facet("poisson_ratio","2156")};
    for(const auto *name: {"relaxed_elastic","relaxed_elastic1","relaxed_elastic2"})
        notes[name].attributes={facet("poisson_ratio","2161")};
    for(const auto *name: {"relaxed_elastic_A","relaxed_elastic1_A","relaxed_elastic2_A"})
        notes[name].attributes={facet("poisson_ratio","2165"),facet("form_factors","2166",{3},"2167")};
    notes["dirichlet_elastic"].attributes={facet("form_factors","4152",{3},"4153")};
    notes["SVK_elastic"].attributes={facet("SVK_lambda","2813"),facet("SVK_mu","2814"),facet("SVK_alpha","2815"),
                                     facet("SVK_theta","2816"),facet("form_factors","2817",{3},"2818")};
    notes["neo_hookean"].attributes={facet("neo_lambda","2837"),facet("neo_mu","2838"),
                                     facet("form_factors","2839",{3},"2850")};
    // An edge attribute of any type marks the edges (src/sqcurve2.c).
    notes["sqcurve_string_marked"].attributes={{"edge","sqcurve_string_mark",{},"2184",{},false}};
    notes["ackerman"].maxSpaceDimension=3;
    notes["ackerman"].maxDimensionError="1580";
    notes["sqcurve2_string"].maxSpaceDimension=2;
    notes["sqcurve2_string"].maxDimensionError="5915";
    return notes;
}

const QHash<QString,MethodNotes> &allNotes()
{
    static const auto notes=buildNotes();
    return notes;
}

} // namespace

MethodNotes methodNotes(const QString &name)
{
    const auto *info=findMethod(name);
    return info?allNotes().value(info->name):MethodNotes{};
}

QStringList familyMethods()
{
    QStringList names;
    for(const auto &method: methodCatalog()) if(allNotes().contains(method.name)) names<<method.name;
    return names;
}

int vectorComponents(int spaceDimension) { return spaceDimension; }
int kVectorComponents(int spaceDimension,int order) { return (spaceDimension-order)*spaceDimension; }
int formComponents(int spaceDimension) { return spaceDimension*(spaceDimension-1)/2; }

QString MethodInfo::integrandSummary(int n) const
{
    QStringList parts;
    if(scalarIntegrand())
        parts<<(extraDimensions()?QString("scalar_integrand over x1..x%1 (coordinates and x%2..x%1 "
                                          "direction components)").arg(2*n).arg(n+1)
                                 :QString("scalar_integrand over x1..x%1").arg(n));
    if(vectorIntegrand()) parts<<QString("vector_integrand q1..q%1").arg(vectorComponents(n));
    if(kVectorIntegrand()) parts<<QString("k_vector_order k and vector_integrand q1..q(N-k)*N");
    if(formIntegrand()) parts<<QString("form_integrand q1..q%1 (2-form in R^%2)").arg(formComponents(n)).arg(n);
    if(usesDensity()) parts<<"uses each element's density";
    return parts.isEmpty()?QString("no integrand"):parts.join("; ");
}

} // namespace Authoring
