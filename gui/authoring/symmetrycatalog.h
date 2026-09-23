#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace Authoring {

// V08-03: the engine's registered symmetry groups.  Every row of
// src/registry.c sym_register[] is listed here in table order with its flags;
// the --verify-periodic gate re-reads src/registry.c at run time and compares
// names and flags, so the chooser cannot offer a group the engine lacks.
// `parameters` are the global variables the group's wrap function reads
// (src/quotient.c); they are ordinary document parameters.
struct SymmetryGroupParameter {
    QString name;          // exact global variable name
    QString engineDefault; // value the engine creates when undeclared, or empty when required
    QString meaning;
};

struct SymmetryGroupInfo {
    QString name;                  // exact registered spelling
    QStringList flags;             // HAS_FIXED_PTS, NEED_FORM_UNWRAPPING, DOUBLE_AXIAL
    QList<SymmetryGroupParameter> parameters;
    bool usesPeriods=false;        // reads the torus period matrix
    QString summary;
};

const QList<SymmetryGroupInfo> &symmetryGroups();
// Case-insensitive, as the datafile reader compares with stricmp().
const SymmetryGroupInfo *findSymmetryGroup(const QString &name);

} // namespace Authoring
