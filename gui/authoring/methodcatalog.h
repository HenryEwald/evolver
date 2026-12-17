#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QVector>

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
    // 21p: the row's gradient and Hessian functions are real (not the
    // null_q_grad / null_q_hess placeholders).  Without a gradient the
    // method can only be info_only: an energy, fixed or conserved quantity
    // is engine error 1578 at the first iteration (measured).
    bool gradient=true;
    bool hessian=true;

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

// 21p: an extra attribute a method's init function looks up by name
// (src/method4.c, src/method5.c, src/sqcurve2.c).  `sizes` is empty for a
// scalar; `error` is the engine error when it is missing, `sizeError` when
// its sizes differ.  `real` says the method reads the value as REAL.
struct MethodAttribute {
    QString element, name;
    QVector<int> sizes;
    QString error, sizeError;
    bool real=true;
};

// 21p: what the knot, curvature and elastic families need from the model,
// measured on the CLI (planning/gui/validation/21p-quantity-methods): a
// method refused in a string model (its init checks for 2-D facets, or the
// soap film representation), refused outside the linear model (`M 2`
// reports the error), the extra attributes it needs, and the largest space
// dimension (ackerman's phase space is 2N coordinates of MAXCOORD 6).
struct MethodNotes {
    QString family;              // knot, curvature, elastic or empty
    QString facetsError;         // needs 2-D facets: engine error in a string model
    bool soapfilmOnly=false;     // circle_willmore: the soapfilm representation itself
    QString linearError;         // refused outside the linear model
    QVector<MethodAttribute> attributes;
    int maxSpaceDimension=0;     // 0: any
    QString maxDimensionError;
};

const QList<MethodInfo> &methodCatalog();
// Family notes of one method (empty notes for a method of no family).
MethodNotes methodNotes(const QString &name);
// The names of every method with a family, in catalog order.
QStringList familyMethods();
// Case-insensitive, as new_method_instance() compares with stricmp().
const MethodInfo *findMethod(const QString &name);
// Components the engine reads for each integrand (read_instance_attr):
// a vector N, a k-vector (N-k)*N, a 2-form N(N-1)/2.
int vectorComponents(int spaceDimension);
int kVectorComponents(int spaceDimension,int order);
int formComponents(int spaceDimension);

} // namespace Authoring
