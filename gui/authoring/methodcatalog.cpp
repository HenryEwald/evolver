#include "methodcatalog.h"

namespace Authoring {

namespace {

struct Row { const char *name, *element, *needs, *specs; };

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
        for(const auto &row: rows)
            result.append({QString::fromLatin1(row.name),QString::fromLatin1(row.element).toLower(),
                           flags(row.needs),flags(row.specs)});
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
