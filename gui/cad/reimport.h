#pragma once
// D-259 Task 28: re-import of a changed CAD file. Features converted from a
// reference keep a link (reference id, face index, face fingerprint). When
// the source file's SHA-256 no longer matches, the file is read again and
// each linked face is matched in the new data (same fingerprint, else the
// nearest face of the same surface type). The review lists every linked
// value with its value now, at import and in the file; a value edited by
// hand since import is marked kept and is not accepted by default.
#include "refcache.h"
#include "../fluid/fluiddesign.h"
#include <QHash>
namespace Cad {
struct LinkedValue {
    Fluid::Id feature;
    QString featureName, key;                // key: a Patch dim, or "outline" for the loops
    QString now, imported, file;             // design units, as the design writes them
    int newFace = -1;
    bool changed = false;                    // the file differs from the import
    bool kept = false;                       // edited by hand since import
};
struct ReimportReview {
    QVector<LinkedValue> values;
    int linked = 0, differences = 0;
    QStringList notes;                       // linked features the review cannot refit, and unmatched faces
    QHash<Fluid::Id, Fluid::FeatureLink> links;          // matched features: their link to the new face
    QHash<Fluid::Id, QVector<Fluid::PatchLoop>> outlines;   // the new loops of each matched Patch
};
// The new face matching an old one, or -1 when no face of that type remains.
int matchFace(const RefData &before, int face, const RefData &after);
ReimportReview reviewReimport(const Fluid::FluidDesign &, const Fluid::ReferenceBody &, const RefData &before, const RefData &after);
// The design with the accepted rows applied (accept[i] for review.values[i];
// only changed rows apply), every matched link moved to its new face, and
// the reference's source hash and cache set to the new file.
Fluid::FluidDesign applyReimport(const Fluid::FluidDesign &, const Fluid::Id &reference, const ReimportReview &, const QVector<bool> &accept,
                                 const QString &sha256, const QString &cache);
// Every feature linked to the reference made plain (no link).
Fluid::FluidDesign unlinkReference(const Fluid::FluidDesign &, const Fluid::Id &reference);
}
