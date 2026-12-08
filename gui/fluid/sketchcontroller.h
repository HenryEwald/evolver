// gui/fluid/sketchcontroller.h
#pragma once
#include "sketchinfer.h"
#include "sketchsolver.h"
#include <QLineF>
#include <QMap>
#include <QRectF>
#include <QStringList>
#include <QSet>
#include <functional>
#include <optional>

namespace Fluid {
enum class SketchTool { Select, Line, Rectangle, Circle, Arc, Dimension,
    // R4 (RD-9), appended so earlier indices keep their meaning.
    CentreRectangle, Circle2, Circle3, Arc3, TangentArc, Point, Polygon, Slot, Spline,
    Trim, Extend, Break, Offset, Fillet, Mirror, Pattern, CircularPattern, Project,
    // CC-19 (Task 35), appended for the same reason.
    Ellipse };
// The ribbon id suffix of each tool, in enum order (design.sketch_tool_<name>).
QStringList sketchToolNames();
enum class SketchInputKind { Length, Angle, Width, Height, Diameter, Value, Sides, Distance, Radius, Count, Spacing, Count2, Spacing2 };
struct SketchInput {
    SketchInputKind kind = SketchInputKind::Length;
    QPointF anchor;
    QString text;
    bool locked = false;
};
struct SketchGlyph {
    int constraintId = -1;
    ConstraintKind kind = ConstraintKind::Coincident;
    QPointF anchor;
};
struct SketchDimensionView {
    int constraintId = -1;
    QPointF from;
    QPointF to;
    QPointF label;
    QString text;
    bool driven = false;
    ConstraintKind kind = ConstraintKind::Distance;
};
// True when the sketch painter draws this constraint as a dimension label
// (not as an alignment glyph). A non-driven axis distance that evaluates to
// zero is an alignment glyph.
bool drawnAsDimension(const SketchConstraint &, const Evaluator &);
struct PendingCurve {
    QPointF centre;
    QPointF start;
    QPointF end;
    double radius = 0;
    bool full = false;
};
using NewParameters = QVector<QPair<QString, QString>>;   // name, expression

struct SketchView {
    QPointF cursor;
    Snap snap;
    QVector<QLineF> pendingLines;
    QVector<PendingCurve> pendingCurves;
    QVector<SketchConstraint> inferred;
    QVector<SketchInput> inputs;
    QVector<SketchGlyph> glyphs;
    QVector<SketchDimensionView> dimensions;
    std::optional<SketchDimensionView> dimensionPreview;
    QVector<int> dimensionPoints;
    QVector<int> dimensionEntities;
    SketchSelection selection;
    int hoverPoint = -1;
    int hoverEntity = -1;
    int hoverConstraint = -1;
    std::optional<QRectF> window;
    bool crossing = false;
    QString hint;
    QString message;
    bool offerDriven = false;
};

class SketchController {
public:
    using Commit = std::function<void(const Sketch &after, const QString &what, int mergeKey, const NewParameters &added)>;
    using EvaluatorFor = std::function<Evaluator(const NewParameters &added)>;
    SketchController(const Sketch &, EvaluatorFor, Commit);
    void reset(const Sketch &);
    const Sketch &sketch() const { return current; }
    const SketchView &view() const { return shown; }
    const SolveResult &status() const { return lastSolve; }
    SketchTool tool() const { return active; }
    double pixelsPerUnit() const { return ppu; }
    bool constructionMode() const { return construction; }
    void setTool(SketchTool);
    void setPixelsPerUnit(double);
    void setSnapSettings(const SnapSettings &);
    void setConstruction(bool on) { construction = on; }
    void move(QPointF, Qt::KeyboardModifiers);
    void press(QPointF, Qt::KeyboardModifiers);
    void release(QPointF, Qt::KeyboardModifiers);
    bool key(int qtKey, Qt::KeyboardModifiers);
    bool setInput(int index, const QString &text);
    bool applyConstraint(ConstraintKind);   // sketchselect.cpp
    void chooseConstraint(ConstraintKind);
    bool toggleConstruction();              // sketchselect.cpp
    bool makeDriven();                      // sketchdimension.cpp
    bool makeDriven(const QString &text);    // validate the current canvas input first
    bool projectLoops(const QVector<QVector<QPointF>> &);
    bool projectPolylines(const QVector<QVector<QPointF>> &);   // D-259 Task 16

private:
    struct Pick {
        int point = -1;
        int entity = -1;
        int constraint = -1;
    };
    Sketch current;
    EvaluatorFor evaluatorFor;
    Commit commit;
    SketchView shown;
    SolveResult lastSolve;
    SketchTool active = SketchTool::Select;
    std::optional<ConstraintKind> pendingConstraint;
    double ppu = 1;
    SnapSettings snaps;
    bool construction = false;
    Qt::KeyboardModifiers modifiers;
    QPointF cursor;
    Snap hoverSnap;
    QVector<Snap> clicks;
    QMap<int, QString> locked;          // int(SketchInputKind) -> typed text
    QSet<int> rejectedInputs;
    int chainStartPoint = -1;
    int chainPreviousLine = -1;
    int chainKey = 0;
    int nextKey = 1;
    QVector<int> dimensionPoints;
    QVector<int> dimensionEntities;
    std::optional<QPointF> dimensionLabel;
    int editingDimension = -1;
    std::optional<SketchConstraint> refusedDimension;
    NewParameters refusedParameters;
    std::optional<QPointF> pressAt;
    int dragCandidate = -1;
    int dragPoint = -1;
    int dragKey = 0;

    // sketchcontroller.cpp
    double radius() const;
    Snap snapAt(QPointF at, std::optional<QPointF> from) const;
    bool busy() const;
    void endGesture();
    std::optional<QString> lockedText(SketchInputKind) const;
    bool parseValue(const QString &text, QString *expression, NewParameters *added, double *value, QString *why) const;
    bool solveAndCommit(const Sketch &after, const QString &what, int key, const NewParameters &added, bool dimension, QString *why);
    void lineClick(const Snap &);
    bool commitLine(Snap end);
    // sketchshapes.cpp
    void shapeClick(const Snap &);
    bool commitRectangle(const Snap &corner);
    bool commitCircle(const Snap &edge);
    bool commitArc(const Snap &end);
    // sketchdimension.cpp
    void dimensionClick(QPointF);
    std::optional<SketchConstraint> dimensionConstraint(const QString &expression) const;
    double measuredDimension() const;
    bool commitDimension(bool driven);
    // sketchselect.cpp
    void selectPress(QPointF);
    void selectMove(QPointF);
    void selectRelease(QPointF);
    bool deleteSelection();
    // sketchpick.cpp
    Pick pickAt(QPointF) const;
    void rebuildView();
    // sketchannotate.cpp
    void annotate();
    // sketchshapes2.cpp (R4 create tools)
    bool shapeClick2(const Snap &);
    bool commitCentreRectangle(const Snap &corner);
    bool commitCircle2(const Snap &);
    bool commitCircle3(const Snap &);
    bool commitArc3(const Snap &);
    bool startTangentArc(const Snap &);
    bool commitTangentArc(const Snap &);
    bool commitPoint(const Snap &);
    bool keyCommit();
    void previewTools(SketchView &) const;
    void addInput(SketchView &, SketchInputKind, QPointF anchor, const QString &measured) const;
    QString toolHint() const;
    int tangentArcEntity = -1;
    QPointF tangentArcDirection;
    // sketchshapes3.cpp
    bool commitPolygon(const Snap &vertex);
    bool commitSlot(const Snap &side);
    bool commitEllipse(const Snap &minor);
    QPointF ellipseAxisEnd(QPointF centre, QPointF cursor) const;
    bool commitSpline(bool closed);
    void previewTools3(SketchView &) const;
    // sketchedittools.cpp (R4 edit controller glue)
    void editClick(QPointF);
    bool commitEdit();
    bool finishEdit(const std::optional<Sketch> &, const QString &, const NewParameters &, QString);
    void previewEdits(SketchView &) const;
    int editEntityAt(QPointF) const;
    QVector<int> editChain(int) const;
    double offsetDistance() const;
    int editEntity = -1;
    int editPoint = -1;
    QVector<int> editEntities;
};

int addPoint(Sketch &, QPointF);
int pointForSnap(Sketch &, const Snap &);
}
