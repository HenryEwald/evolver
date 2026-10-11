#pragma once
#include <QMatrix4x4>
#include <QString>
#include <QVector>

// The GUI's copy of the engine's interactive camera (phase 09, D-029).
//
// Evolver leaves the camera to the device backend: graphgen publishes model
// display coordinates and every backend multiplies by the global `view`
// matrix itself. The GUI is a backend, so its camera *is* `view_matrix[][]`,
// and every navigation operation here is the same matrix the engine's own
// graphics commands use (`src/grapher.c` view_transform). That is what makes a
// typed `r` at the graphics prompt and a pointer drag the same operation.
//
// Nothing here is authoritative geometry. The camera is display state; the
// engine still owns it, and a local change is a preview until it is committed
// as ordinary `view_matrix[i][j] := value` commands at a ready boundary.
struct CameraParts {
    double scale = 1;              // cube root of the 3x3 block determinant
    double rotation[3][3] = {{1,0,0},{0,1,0},{0,0,1}};   // block / scale
    double translation[3] = {0,0,0};                      // rows 0..2 of the last column
    bool similarity = true;        // block == scale * orthonormal within 1e-9
};
class Camera
{
public:
    // HOMDIM: the engine's SDIM+1. Zero means no camera has been published.
    int dimension = 0;
    QVector<double> view;           // dimension x dimension, row major

    void apply(const QVector<double> &m);                     // view := m * view (public leftMultiply)
    CameraParts decompose() const;                            // dimension 4 only; otherwise similarity=false
    void compose(const CameraParts &parts);                   // dimension 4 only
    static QVector<double> translationMatrix(int dimension, const double q[3]);
    void viewPoint(const double model[3], double out[3]) const; // view * [p;1], rows 0..2
    // The view-space point under a pixel at view depth 0 (view x = 0 in 3D),
    // through exactly projection(aspect).
    void viewPointAtPixel(double px, double py, int width, int height, double out[3]) const;
    QMatrix4x4 perspectiveProjection(double aspect, double fovDegrees = 30) const;

    void setIdentity(int dimension);
    bool isEmpty() const { return dimension <= 0 || view.size() != dimension * dimension; }
    // A model with no geometry makes src/grapher.c resize() publish a
    // collapsed view (scale -1e-30); nothing can be drawn or navigated in it.
    bool degenerate() const;
    double at(int i, int j) const { return view.at(i * dimension + j); }

    // src/grapher.c's view_transform operations, left-multiplied exactly as the
    // engine does (`mat_mult(A,view,view)` is `view := A * view`).
    void spin(double radians);          // graphics 'r' (+) and 'l' (-)
    void tip(double radians);           // graphics 'u' (+) and 'd' (-)
    void roll(double radians);          // graphics 'c' (+) and 'C' (-)
    void zoom(double factor);           // graphics 'z' (>1) and 's' (<1)
    void translate(int axis, double distance);  // graphics arrow keys
    // src/grapher.c resize(): scale the bounding box into [-1,1]^3.
    void fit(const double low[3], const double high[3]);

    // The modelview matrix the screen backend builds from `view`
    // (src/glutgraph.c: rows and columns 0,1,2 and the homogeneous one).
    QMatrix4x4 modelView() const;
    // The projection the screen backend applies: the legacy orthographic
    // window and its axis rotation, so the same `view` frames the same picture.
    QMatrix4x4 projection(double aspect) const;
    // The axis rotation alone (src/glutgraph.c vt3/vt2). It sits in the
    // projection, so eye space after `modelView()` is not yet the viewer's
    // frame; shading has to go through this too or it lights the wrong axis.
    QMatrix4x4 axisRotation() const;

    // `view_matrix[i][j] := value` for every entry, as one engine command.
    // Values are printed at round-trip precision so committing an unchanged
    // camera cannot perturb it.
    QString commands() const;
    bool differsFrom(const Camera &other, double tolerance) const;

private:
    void leftMultiply(const QVector<double> &m);
    QVector<double> identity() const;
};
