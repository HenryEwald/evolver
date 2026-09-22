#pragma once

#include "modeldocument.h"

#include <QStringList>
#include <QVector>
#include <QVector3D>

namespace Authoring {

// V07: the sign and behaviour flags of one level-set constraint.
struct ConstraintFlags {
    bool nonnegative=false,nonpositive=false,global=false,convex=false,nonwall=false;
};

// The editable, GUI-owned portion of an author document.  It deliberately has
// no Engine pointer: applying source and changing a simulation are later,
// explicit operations, while every operation here is exactly undoable.
class EditorDocument
{
public:
    struct Selection {
        QStringList vertices;
        QStringList edges;
        QStringList facets;
        QStringList bodies;
        bool operator==(const Selection &other) const {
            return vertices==other.vertices && edges==other.edges &&
                   facets==other.facets && bodies==other.bodies;
        }
    };

    // V05 advisory geometry.  A normal is derived from the author document's
    // own coordinate text, is defined only when every coordinate of the loop
    // parses as a finite number, and is never sent to the engine: it exists so
    // a reversed facet is visible before a simulation is asked about it.
    struct FacetReport {
        AuthorId authorId;
        QString label;
        bool valid=true;          // no validation error names this facet
        bool hasNormal=false;
        QVector3D normal;
        QVector3D centroid;
        QString problem;
    };
    struct BodyReport {
        AuthorId authorId;
        QString label;
        bool valid=true;
        QString targetVolume;
        QString problem;
    };
    struct ValidityReport {
        bool valid=false;
        QList<Diagnostic> diagnostics;
        QVector<FacetReport> facets;
        QVector<BodyReport> bodies;
        QString summary;
    };

    EditorDocument();

    void newEmpty(const QString &representation="soapfilm",int dimension=3);
    void useTemplate(const QString &name);
    const ModelDocument &model() const { return current.document; }
    const Selection &selection() const { return current.selection; }
    QByteArray source() const { return current.source; }

    void setSnap(bool enabled,const QString &spacing);
    bool snapEnabled() const { return snapping; }
    QString snapSpacing() const { return spacing; }
    QVector<QString> snapped(const QVector<QString> &coordinates) const;

    AuthorId addVertex(const QVector<QString> &coordinates);
    bool setVertexCoordinate(const AuthorId &vertex,int axis,const QString &value);
    AuthorId connect(const AuthorId &tail,const AuthorId &head);
    bool removeSelection();
    void setSelection(const Selection &selection);

    // ---- V05 facet and body construction --------------------------------
    // `makeFacet` orients the given edges into one closed loop itself and
    // refuses, with a reason, anything that is not a single closed loop: the
    // oriented loop is computed, never guessed from click order.
    AuthorId makeFacet(const QVector<AuthorId> &edges,QString *why=nullptr);
    // The explicit form. It keeps exactly the boundary it is given, including
    // a deliberately broken one, so an incidence error can be authored, seen
    // in the validity overlay, and refused before any simulation runs.
    AuthorId makeFacetFromRefs(const QVector<OrientedRef> &boundary,QString *why=nullptr);
    bool reverseFacet(const AuthorId &facet);
    // `makeBody` propagates one consistent orientation across the shared
    // edges of the given facets and refuses a shell that is not closed or not
    // orientable. `targetVolume` may be empty for a body with no volume.
    AuthorId makeBody(const QVector<AuthorId> &facets,const QString &targetVolume,
                      QString *why=nullptr);
    AuthorId makeBodyFromRefs(const QVector<OrientedRef> &boundary,
                              const QString &targetVolume,QString *why=nullptr);
    bool reverseBody(const AuthorId &body);
    bool setBodyVolume(const AuthorId &body,const QString &targetVolume);
    // V06: declare or update one scalar parameter whose value is exact
    // expression text. One author-history entry; returns the parameter ID.
    AuthorId setParameter(const QString &name,const QString &value);

    // ---- V07 declarations and assignments --------------------------------
    // Each successful call is exactly one author-history entry. A candidate
    // is refused, with `why`, when document validation reports an error on
    // the declaration or element it changes (syntax, arity, dimension,
    // boundary-parameter domain, constraint/boundary conflict); a name the
    // document does not declare is only a warning, because the engine decides.
    // An empty label takes the next free positive integer.
    AuthorId declareConstraint(const QString &formula,const QString &label={},
                               const ConstraintFlags &flags={},QString *why=nullptr);
    bool updateConstraint(const AuthorId &constraint,const QString &formula,
                          const ConstraintFlags &flags,QString *why=nullptr);
    bool setConstraintFormula(const AuthorId &constraint,const QString &formula,QString *why=nullptr);
    AuthorId declareBoundary(int parameterCount,const QVector<QString> &components,
                             const QString &label={},bool convex=false,bool nonwall=false,
                             QString *why=nullptr);
    // A changed parameter count is refused while an assigned vertex would be
    // left with the wrong number of parameter values.
    bool updateBoundary(const AuthorId &boundary,int parameterCount,const QVector<QString> &components,
                        bool convex,bool nonwall,QString *why=nullptr);
    bool setBoundaryComponent(const AuthorId &boundary,int axis,const QString &formula,
                              QString *why=nullptr);
    // Refused while any element or expression still uses the declaration.
    bool removeDeclaration(const AuthorId &declaration,QString *why=nullptr);
    // Assignments act on the current selection (vertices, edges, facets).
    bool assignConstraint(const AuthorId &constraint,bool on,QString *why=nullptr);
    // Vertices receive `parameters` (one exact value per boundary parameter)
    // in place of coordinates; edges and facets are marked on the boundary.
    bool assignBoundary(const AuthorId &boundary,const QVector<QString> &parameters,
                        QString *why=nullptr);
    // The selection leaves its boundary. A vertex keeps the same point: its
    // coordinates become the boundary components with p substituted, as
    // exact expressions that only the engine evaluates.
    bool releaseBoundary(QString *why=nullptr);
    bool setFixed(bool fixed,QString *why=nullptr);
    // Document validity plus per-facet normals, for the viewport overlay and
    // the author tables. Nothing here runs a command or reaches an engine.
    ValidityReport report() const;

    // ---- V05 explicit apply ---------------------------------------------
    // The author document records what it last handed to a simulation. It is
    // a note about this document, not engine state: the engine's own topology
    // changes afterwards never write back here, and the author history is
    // unaffected by applying, evolving or reloading.
    void noteApplied(const QString &path);
    bool appliedMatchesDocument() const { return applied==current.source && !appliedPath.isEmpty(); }
    QString appliedModelPath() const { return appliedPath; }

    bool canUndo() const { return cursor>0; }
    bool canRedo() const { return cursor+1<history.size(); }
    QString undoText() const;
    QString redoText() const;
    bool undo();
    bool redo();
    int historySize() const { return history.size(); }
    int historyCursor() const { return cursor; }
    QStringList historyActions() const;
    bool isDirty() const { return cursor!=baseline; }

private:
    struct State {
        ModelDocument document;
        Selection selection;
        QByteArray source;
        QString action;
    };
    State current;
    QVector<State> history;
    int cursor=0,baseline=0;
    bool snapping=false;
    QString spacing="0.25";
    QByteArray applied;
    QString appliedPath;

    void establish(ModelDocument document,const QString &name);
    void commit(ModelDocument document,Selection selection,const QString &action);
    // V07: commit only when validation reports no error owned by `owners`.
    bool commitChecked(ModelDocument document,Selection selection,const QString &action,
                       const QStringList &owners,QString *why);
    static QString nextLabel(int count);
};

} // namespace Authoring
