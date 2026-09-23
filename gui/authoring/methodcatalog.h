#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace Authoring {

// V08: the engine's compiled quantity methods.  Every row of
// src/quantity.c basic_gen_methods[] is listed, in table order, by the
// generated methodcatalog.inc (gui/authoring/generate_method_catalog.py).
// The browser describes what a method needs; the engine still decides.
struct MethodInfo {
    QString name;          // exact registered spelling
    QString element;       // vertex, edge, facet, body or facetedge
    QStringList needs;     // NEED_* and ORIENTABLE_METHOD flags
    QStringList specs;     // SPEC_* datafile flags

    bool scalarIntegrand() const { return specs.contains("SPEC_SCALAR"); }
    bool vectorIntegrand() const { return specs.contains("SPEC_VECTOR"); }
    bool kVectorIntegrand() const { return specs.contains("SPEC_KVECTOR"); }
    bool formIntegrand() const { return specs.contains("SPEC_2FORM"); }
    // SPEC_EXTRADIM: the scalar integrand is parsed with 2N coordinates, so it
    // also sees x(N+1)..x(2N) (src/lexinit2.c read_instance_attr()).
    bool extraDimensions() const { return specs.contains("SPEC_EXTRADIM"); }
    bool usesDensity() const { return specs.contains("SPEC_USE_DENSITY"); }
    bool orientable() const { return needs.contains("ORIENTABLE_METHOD"); }
    // A one-line statement of what the datafile must supply.
    QString integrandSummary(int spaceDimension) const;
};

const QList<MethodInfo> &methodCatalog();
// Case-insensitive, as new_method_instance() compares with stricmp().
const MethodInfo *findMethod(const QString &name);
// Components the engine reads for each integrand (read_instance_attr):
// a vector N, a k-vector (N-k)*N, a 2-form N(N-1)/2.
int vectorComponents(int spaceDimension);
int kVectorComponents(int spaceDimension,int order);
int formComponents(int spaceDimension);

} // namespace Authoring
