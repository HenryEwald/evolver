#pragma once

#include "modeldocument.h"
#include "sourceimport.h"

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
        // V08-04 simplex facets: the vertex list, the permutation sign it
        // states and the advisory oriented content (cone from the origin).
        QString vertices;
        QString orientation;
        std::optional<double> content;
    };
    struct BodyReport {
        AuthorId authorId;
        QString label;
        bool valid=true;
        QString targetVolume;
        QString problem;
        std::optional<double> content;   // V08-04: simplex hypersurface bodies
        // 21k: the advisory enclosed volume of a closed soap-film body in R^3
        // (parameters substituted) and its orientation text: "outward",
        // "inward", or why it is not evaluated.
        std::optional<double> volume;
        QString orientation;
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
    // V08-02: swap an edge's tail and head.  Facets that use the edge flip
    // their reference, so every oriented loop is unchanged.  An edge's
    // direction matters to oriented edge methods (edge_area) and strings.
    bool reverseEdge(const AuthorId &edge);
    bool removeSelection();
    void setSelection(const Selection &selection);

    // ---- V05 facet and body construction --------------------------------
    // `makeFacet` orients the given edges into one closed loop itself and
    // refuses, with a reason, anything that is not a single closed loop: the
    // oriented loop is computed, never guessed from click order.  In a string
    // model (V08-02) any other selection keeps its order as the facet's edges,
    // and a body takes the selected facets as they are.
    AuthorId makeFacet(const QVector<AuthorId> &edges,QString *why=nullptr);
    // The explicit form. It keeps exactly the boundary it is given, including
    // a deliberately broken one, so an incidence error can be authored, seen
    // in the validity overlay, and refused before any simulation runs.
    AuthorId makeFacetFromRefs(const QVector<OrientedRef> &boundary,QString *why=nullptr);
    bool reverseFacet(const AuthorId &facet);
    // `makeBody` propagates one consistent orientation across the shared
    // edges of the given facets and refuses a shell that is not closed or not
    // orientable; 21j: an edge on one facet only is allowed when it lies on
    // a constraint or boundary (a rim its content integral can close).
    // `targetVolume` may be empty for a body with no volume.
    AuthorId makeBody(const QVector<AuthorId> &facets,const QString &targetVolume,
                      QString *why=nullptr);
    AuthorId makeBodyFromRefs(const QVector<OrientedRef> &boundary,
                              const QString &targetVolume,QString *why=nullptr);
    bool reverseBody(const AuthorId &body);
    bool setBodyVolume(const AuthorId &body,const QString &targetVolume);
    // V06: declare or update one scalar parameter whose value is exact
    // expression text. One author-history entry; returns the parameter ID.
    AuthorId setParameter(const QString &name,const QString &value);
    // 21e: `parameter NAME parameter_file "FILE"`: the values come from FILE
    // when the engine loads the datafile; a value set later replaces it.
    AuthorId setParameterFile(const QString &name,const QString &file,QString *why);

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
    // 21j: a constraint's or boundary's energy and content integrands and
    // content_rank (one Author entry), refused with `why` when validation
    // reports an error on the declaration (component count, context,
    // syntax).  `partnerHitting` is a boundary flag; for a constraint it must
    // be false.
    bool setIntegrands(const AuthorId &declaration,const DeclarationIntegrands &integrands,
                       bool partnerHitting=false,QString *why=nullptr);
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
    // 21k: one valued property of every selected element (color,
    // frontcolor, backcolor, density or its alias tension, tag, original;
    // for bodies pressure, volconst, density, original); an empty value
    // removes it.  One Author entry, refused with `why` when an element
    // type does not take the keyword or validation reports an error.
    bool setElementValue(const QString &keyword,const QString &value,QString *why=nullptr);
    // The keywords an element type ("vertex", "edge", "facet", "body") takes.
    static QStringList elementValueKeywords(const QString &kind);
    // 21l: one element flag (fixed, efixed, no_refine, bare, hit_partner,
    // noncontent, no_display or nodisplay) set or cleared on every selected
    // element.  One Author entry, refused with `why` when an element type's
    // reader ignores the flag.  `efixed` is the spelling written; clearing
    // fixed or efixed clears the flag.  `nodisplay` is no_display (alias).
    bool setElementFlag(const QString &flag,bool on,QString *why=nullptr);
    // The flag spellings an element type ("vertex", "edge", "facet") takes.
    static QStringList elementFlagKeywords(const QString &kind);
    // ---- 21n optimizing parameters and warning controls ---------------------
    // Make a parameter optimizing or fixed and set its pdelta and pscale
    // (constant expressions, empty for the engine defaults 0.0001 and 1).
    // One Author entry, refused with `why` when validation reports an error
    // on the parameter or nothing changes.
    bool setParameterOptimization(const AuthorId &parameter,bool optimizing,const QString &delta,
                                  const QString &scale,QString *why=nullptr);
    // Append one `suppress_warning N` or `unsuppress_warning N` line, change
    // one, or remove one (one Author entry each).
    AuthorId addWarningControl(bool suppress,int number,QString *why=nullptr);
    bool updateWarningControl(const AuthorId &control,bool suppress,int number,QString *why=nullptr);
    bool removeWarningControl(const AuthorId &control,QString *why=nullptr);
    // ---- 21m extra attributes ---------------------------------------------
    // Declare, change or remove one `define <element> attribute` (one Author
    // entry each), refused with `why` when validation reports an error on it
    // (name, datatype, sizes) or on an element value it would break.  A
    // declaration some element still gives a value is not removed.
    AuthorId declareAttribute(ExtraAttribute attribute,QString *why=nullptr);
    bool updateAttribute(const AuthorId &attribute,ExtraAttribute value,QString *why=nullptr);
    bool removeAttribute(const AuthorId &attribute,QString *why=nullptr);
    AuthorId declareHeaderArray(HeaderArray array,QString *why=nullptr);
    bool updateHeaderArray(const AuthorId &id,HeaderArray array,QString *why=nullptr);
    bool removeHeaderArray(const AuthorId &id,QString *why=nullptr);
    // The initial value of `attribute` on every selected element: an
    // initializer (attributeInitializerText() of the editor's entries), or
    // empty to clear it.  Refused with `why` when a selected element is not
    // of the attribute's element type or the value is not an initializer.
    bool setAttributeValue(const AuthorId &attribute,const QString &value,QString *why=nullptr);

    // ---- V08-01 quantities and method instances --------------------------
    // Each successful call is one author-history entry, refused with `why`
    // when validation reports an error on the declaration it changes (method
    // name, integrand kind and component count, role/target, names).  Missing
    // AuthorIds (the quantity and its inline instances) are assigned here.
    AuthorId declareMethodInstance(MethodInstance instance,QString *why=nullptr);
    bool updateMethodInstance(const AuthorId &instance,MethodInstance value,QString *why=nullptr);
    AuthorId declareQuantity(Quantity quantity,QString *why=nullptr);
    bool updateQuantity(const AuthorId &quantity,Quantity value,QString *why=nullptr);
    // One integrand field: of a named instance (`method` is -1) or of a
    // quantity's inline method `method`.  `kind` is scalar, vector or form;
    // `component` is zero-based and may be one past the end to append.
    bool setIntegrand(const AuthorId &owner,int method,const QString &kind,int component,
                      const QString &text,QString *why=nullptr);
    // The selected vertices, edges and facets name (or stop naming) a
    // quantity or a named method instance.
    bool assignQuantity(const AuthorId &target,bool on,QString *why=nullptr);
    // ---- V08-02 representation, element order and integration -------------
    // One author-history entry each.  Settings are refused, with `why`, when
    // validation reports an error on the document or on an edge (for example
    // lagrange_order without lagrange, a quadratic boundary edge without an
    // explicit midpoint).  The space dimension is chosen with New empty.
    bool setModelSettings(const ModelSettings &settings,QString *why=nullptr);
    // A quadratic edge's midpoint: an author vertex (a curved edge), or empty
    // for the generated chord midpoint.
    bool setEdgeMidpoint(const AuthorId &edge,const AuthorId &vertex,QString *why=nullptr);
    // ---- V08-03 periodic and symmetry models --------------------------------
    // The periodic settings (torus, periods, display periods, symmetry group)
    // are part of setModelSettings().  An edge's torus wrap (one -1/0/+1 per
    // axis) or symmetry-group wrap code is one Author entry, refused with
    // `why` on a non-periodic model, a wrong axis count, a duplicate crossing
    // or a facet whose wraps would stop cancelling.  In a periodic model,
    // Connect accepts a second edge between the same vertices, which is
    // invalid until its wrap differs; Reverse edge negates a torus wrap.
    bool setEdgeWrap(const AuthorId &edge,const QVector<int> &wrap,const QString &wrapCode,
                     QString *why=nullptr);
    // ---- V08-04 simplex incidence -----------------------------------------
    // A simplex facet is its vertices in the given order; that order is its
    // orientation and is never reordered here.  One Author entry, refused
    // with `why` outside a simplex model, for a vertex count other than
    // surface_dimension + 1, a repeated or missing vertex.  Reverse facet
    // swaps a simplex facet's first two vertices (an odd permutation), and
    // makeBody() orients selected simplex facets so every ridge cancels.
    AuthorId makeSimplexFacet(const QVector<AuthorId> &vertices,QString *why=nullptr);
    bool setSimplexFacetVertices(const AuthorId &facet,const QVector<AuthorId> &vertices,QString *why=nullptr);
    // Vertex labels ("3 2 4 5") to AuthorIds, in order; nothing on an
    // unknown label, with `why`.
    std::optional<QVector<AuthorId>> verticesByLabel(const QString &labels,QString *why=nullptr) const;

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
    // ---- 21a model text, files and synchronization ------------------------
    // A model opened from a datafile or typed into the text pane keeps its
    // exact text.  A widget edit of a field the importer links to its token
    // (a coordinate, a boundary parameter, a parameter value, a constraint
    // formula, a boundary component, a body volume) rewrites only that token
    // and is checked by importing the result again.  Any other edit
    // regenerates the canonical text when no part of the text is kept as
    // source-only; otherwise it is refused (takeRefusal() says why), because
    // the generated text would drop that source.  Open, Apply text and Format
    // are Author history entries; invalid text changes nothing.
    bool openSource(const QByteArray &bytes,const QString &path,QString *why,
                    QList<SourceDiagnostic> *diagnostics=nullptr);
    bool applyText(const QByteArray &bytes,QString *why,QList<SourceDiagnostic> *diagnostics=nullptr);
    bool formatText(QString *why);
    bool textPreserved() const { return current.preserved; }
    const QVector<OpaqueRegion> &sourceOnlyRegions() const { return current.opaque; }
    // 21d: the kept text's alias spellings (faces:, vertex, tension ...).
    const QVector<AliasSpelling> &aliasSpellings() const { return current.aliases; }
    // 21e: the kept text's macros, read section and startup files, and what
    // regenerating the text would drop (Format and a structural edit that
    // cannot be patched are refused while this is not empty).
    const QVector<MacroDefinition> &macros() const { return current.macros; }
    const std::optional<ProgramSection> &readSection() const { return current.read; }
    const QVector<StartupReference> &startupFiles() const { return current.startup; }
    const QStringList &keptSource() const { return current.kept; }
    // The macros a node's text uses: each use inside one of its links.
    struct MacroBinding { QString name; QString body; QString expansion; int line=0; };
    QVector<MacroBinding> macroBindings(const AuthorId &owner) const;
    // What owns each byte offset of the kept text: "vertex 5", "constraint 2",
    // "parameter angle", "macro VOL", "the header" ... The offsets ascend.
    // `steps` counts the spans and offsets handled (FIX-508: it must stay
    // proportional to the text).
    QStringList ownersAt(const QVector<qsizetype> &offsets,qint64 *steps=nullptr) const;
    // One Author entry: macro `index`'s replacement set to `body`; only its
    // bytes change and the text must import again.
    bool setMacroBody(int index,const QString &body,QString *why);
    QString takeRefusal() { const auto why=refusal; refusal.clear(); return why; }
    // The saved author document: ModelDocument::toJson(), plus the kept text
    // (base64 bytes under "source") when the text is preserved.  Opening one
    // imports that text with the saved nodes as the label hint, so AuthorIds
    // persist.  One history baseline, like openSource().
    QByteArray serializeDocument() const;
    bool openDocument(const QByteArray &json,QString *why);

    bool isDirty() const { return cursor!=baseline; }
    // V13: the document was saved to `path` (a .fe file) and is its baseline
    // now; isDirty() is false until the next edit.  A new or template
    // document has no saved path.
    void markSaved(const QString &path) { baseline=cursor; savedPath=path; }
    QString savedModelPath() const { return savedPath; }
    // 21a: the document was saved as an author document (JSON) at `path`.
    void markDocumentSaved(const QString &path) { baseline=cursor; documentPath=path; }
    QString savedDocumentPath() const { return documentPath; }

private:
    // The oriented loop of a closed edge selection, or nothing with `why`.
    std::optional<QVector<OrientedRef>> orientLoop(const QVector<AuthorId> &edges,QString *why) const;
    std::optional<QVector<OrientedRef>> orientSimplexShell(const QVector<AuthorId> &facets,QString *why) const;
    struct State {
        ModelDocument document;
        Selection selection;
        QByteArray source;
        QString action;
        bool preserved=false;             // 21a: `source` is kept text, not the emission
        QVector<OpaqueRegion> opaque;     // its source-only regions
        QVector<AliasSpelling> aliases;   // 21d: its keyword alias spellings
        QVector<MacroDefinition> macros;  // 21e: its #define macros
        QVector<StartupReference> startup;
        std::optional<ProgramSection> read;
        QStringList kept;                 // what the generated text would drop
        QHash<AuthorId,QVector<SourceLink>> links;
    };
    static void takeImport(State &state,const SourceDocument &imported);
    State current;
    // Reuse the current kept text's already checked projection for the next
    // preserving edit. History changes invalidate this one-entry cache.
    std::optional<SourceDocument> currentImport;
    QVector<State> history;
    int cursor=0,baseline=0;
    bool snapping=false;
    QString spacing="0.25";
    QByteArray applied;
    QString appliedPath,savedPath,documentPath,refusal;

    void establish(ModelDocument document,const QString &name);
    void establishState(const State &state);
    void push(const State &state);
    // False (with takeRefusal()) when a kept text cannot take the change.
    bool commit(ModelDocument document,Selection selection,const QString &action);
    // V07: commit only when validation reports no error owned by `owners`.
    bool commitChecked(ModelDocument document,Selection selection,const QString &action,
                       const QStringList &owners,QString *why);
    static QString nextLabel(int count);
    // 21c: one more than the largest numeric label in use, so an imported
    // file with gaps (fe/mound.fe faces 1-5 and 7) or a deletion never gets
    // a repeated label.  Equal to nextLabel(count) while labels are 1..count.
    template<typename List> static QString freshLabel(const List &items) {
        int largest=0;
        for(const auto &item:items) largest=qMax(largest,item.sourceLabel.toInt());
        return QString::number(largest+1);
    }
};

} // namespace Authoring
