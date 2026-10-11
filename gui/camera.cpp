#include "camera.h"
#include <QStringList>
#include <cmath>

// The legacy screen backend's orthographic window (src/glutgraph.c). The GUI
// is a device backend, so it uses the same window; otherwise the same engine
// `view` would frame a different picture here than in the legacy display.
static constexpr double kScreenHalfWidth = 1.4;

QVector<double> Camera::identity() const
{
    QVector<double> m(dimension * dimension, 0.0);
    for (int i = 0; i < dimension; ++i) m[i * dimension + i] = 1.0;
    return m;
}

void Camera::setIdentity(int n)
{
    dimension = n > 0 ? n : 0;
    view = dimension ? identity() : QVector<double>();
}

void Camera::leftMultiply(const QVector<double> &m)
{
    if (isEmpty() || m.size() != view.size()) return;
    // view := m * view, exactly as src/grapher.c's mat_mult(a,view,view).
    QVector<double> result(view.size(), 0.0);
    for (int i = 0; i < dimension; ++i)
        for (int j = 0; j < dimension; ++j) {
            const double a = m.at(i * dimension + j);
            if (a == 0.0) continue;
            for (int k = 0; k < dimension; ++k)
                result[i * dimension + k] += a * view.at(j * dimension + k);
        }
    view = result;
}

void Camera::spin(double radians)
{
    if (isEmpty() || dimension < 3) return;
    auto m = identity();
    const double c = std::cos(radians), s = std::sin(radians);
    m[0 * dimension + 0] = c; m[1 * dimension + 1] = c;
    m[1 * dimension + 0] = s; m[0 * dimension + 1] = -s;
    leftMultiply(m);
}

void Camera::tip(double radians)
{
    // tipup/tipdown touch component 2, which only exists as a model axis once
    // SDIM is at least three; a plane model has nothing to tip.
    if (isEmpty() || dimension < 4) return;
    auto m = identity();
    const double c = std::cos(radians), s = std::sin(radians);
    m[0 * dimension + 0] = c; m[2 * dimension + 2] = c;
    m[2 * dimension + 0] = s; m[0 * dimension + 2] = -s;
    leftMultiply(m);
}

void Camera::roll(double radians)
{
    if (isEmpty() || dimension < 4) return;
    auto m = identity();
    const double c = std::cos(radians), s = std::sin(radians);
    m[1 * dimension + 1] = c; m[2 * dimension + 2] = c;
    m[2 * dimension + 1] = -s; m[1 * dimension + 2] = s;
    leftMultiply(m);
}

void Camera::zoom(double factor)
{
    if (isEmpty() || factor <= 0) return;
    auto m = identity();
    const int scaled = qMin(dimension - 1, 3);
    for (int i = 0; i < scaled; ++i) m[i * dimension + i] = factor;
    leftMultiply(m);
}

void Camera::translate(int axis, double distance)
{
    if (isEmpty() || axis < 0 || axis >= dimension - 1) return;
    auto m = identity();
    m[axis * dimension + (dimension - 1)] = distance;
    leftMultiply(m);
}

void Camera::fit(const double low[3], const double high[3])
{
    if (dimension <= 0) return;
    // src/grapher.c resize(): scale the bounding box into the [-1,1] cube.
    // The snapshot publishes at most three components, so a higher-dimensional
    // model is fitted on the three it emits, which is what is drawn.
    const int axes = qMin(dimension - 1, 3);
    double size = 0, mid[3] = {0, 0, 0};
    for (int i = 0; i < axes; ++i) {
        mid[i] = (low[i] + high[i]) / 2;
        if (high[i] - low[i] > size) size = high[i] - low[i];
    }
    view = identity();
    if (size == 0.0) return;
    for (int i = 0; i < dimension - 1; ++i) {
        view[i * dimension + i] = 2 / size;
        view[i * dimension + (dimension - 1)] = i < axes ? -mid[i] * 2 / size : 0.0;
    }
}

QMatrix4x4 Camera::modelView() const
{
    QMatrix4x4 m;
    m.setToIdentity();
    if (isEmpty()) return m;
    // src/glutgraph.c builds its GL modelview from rows and columns 0, 1, 2 and
    // the homogeneous one, so a four-dimensional model drops its fourth axis.
    const int last = dimension - 1;
    auto map = [last](int k) { return k < 3 ? qMin(k, last) : last; };
    for (int row = 0; row < 4; ++row)
        for (int column = 0; column < 4; ++column)
            m(row, column) = float(at(map(row), map(column)));
    if (dimension == 3) {          // SDIM 2: the legacy backend zeroes the z row/column
        for (int k = 0; k < 3; ++k) { m(k, 2) = 0; m(2, k) = 0; }
        m(2, 2) = 1;
    }
    return m;
}

QMatrix4x4 Camera::projection(double aspect) const
{
    QMatrix4x4 m;
    m.setToIdentity();
    if (aspect <= 0) aspect = 1;
    // glOrtho with the legacy window; bottom and top are deliberately swapped,
    // as they are in src/glutgraph.c.
    const double h = kScreenHalfWidth;
    if (aspect >= 1.0) m.ortho(float(-h), float(h), float(aspect * h), float(-aspect * h), -20, 20);
    else m.ortho(float(-h / aspect), float(h / aspect), float(h), float(-h), -20, 20);
    return m * axisRotation();
}

QMatrix4x4 Camera::axisRotation() const
{
    QMatrix4x4 axes;
    if (dimension == 3) {
        // src/glutgraph.c vt2: the plane model is drawn upside down and doubled.
        axes.setToIdentity();
        axes(0, 0) = 2; axes(1, 1) = -2; axes(2, 2) = 2;
    } else {
        // src/glutgraph.c vt3: screen x is model y, screen y is -model z,
        // depth is model x.
        const float values[16] = { 0,1,0,0,  0,0,-1,0,  1,0,0,0,  0,0,0,1 };
        axes = QMatrix4x4(values);   // row major
    }
    return axes;
}

QString Camera::commands() const
{
    if (isEmpty()) return QString();
    QStringList parts;
    parts.reserve(dimension * dimension);
    for (int i = 0; i < dimension; ++i)
        for (int j = 0; j < dimension; ++j)
            parts << QString("view_matrix[%1][%2] := %3")
                         .arg(i + 1).arg(j + 1)
                         .arg(QString::number(at(i, j), 'g', 17));
    return parts.join("; ");
}

bool Camera::differsFrom(const Camera &other, double tolerance) const
{
    if (isEmpty() || other.isEmpty()) return true;
    if (dimension != other.dimension) return true;
    for (int i = 0; i < view.size(); ++i)
        if (std::fabs(view.at(i) - other.view.at(i)) > tolerance) return true;
    return false;
}

void Camera::apply(const QVector<double> &m) { leftMultiply(m); }

QVector<double> Camera::translationMatrix(int dimension, const double q[3])
{
    QVector<double> m(dimension * dimension, 0.0);
    for (int i = 0; i < dimension; ++i) m[i * dimension + i] = 1.0;
    for (int i = 0; i < qMin(3, dimension - 1); ++i) m[i * dimension + (dimension - 1)] = q[i];
    return m;
}

bool Camera::degenerate() const
{
    if (isEmpty()) return false;
    const int n = qMin(dimension - 1, 3);
    double largest = 0;
    for (int i = 0; i < n; ++i) for (int j = 0; j < n; ++j) {
        if (!std::isfinite(at(i, j))) return true;
        largest = qMax(largest, std::fabs(at(i, j)));
    }
    return n > 0 && largest < 1e-12;
}

CameraParts Camera::decompose() const
{
    CameraParts p;
    if (dimension != 4 || isEmpty()) { p.similarity = false; return p; }
    double m[3][3];
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) m[i][j] = at(i, j);
    const double det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1])
                     - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
                     + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    p.scale = std::cbrt(det);
    if (!(p.scale > 0) || !std::isfinite(p.scale)) { p.similarity = false; p.scale = 1; }
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) p.rotation[i][j] = m[i][j] / p.scale;
        p.translation[i] = at(i, 3);
    }
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) {
        double d = 0;
        for (int k = 0; k < 3; ++k) d += p.rotation[i][k] * p.rotation[j][k];
        if (std::fabs(d - (i == j ? 1.0 : 0.0)) > 1e-9) p.similarity = false;
    }
    return p;
}

void Camera::compose(const CameraParts &p)
{
    if (dimension != 4) return;
    view = identity();
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) view[i * 4 + j] = p.scale * p.rotation[i][j];
        view[i * 4 + 3] = p.translation[i];
    }
}

void Camera::viewPoint(const double model[3], double out[3]) const
{
    const int last = dimension - 1, axes = qMin(3, last);
    for (int i = 0; i < 3; ++i) {
        out[i] = 0;
        if (i >= last) continue;
        for (int j = 0; j < axes; ++j) out[i] += at(i, j) * model[j];
        out[i] += at(i, last);
    }
}

void Camera::viewPointAtPixel(double px, double py, int width, int height, double out[3]) const
{
    // Inverse of projection(): pixel -> NDC -> ortho window -> axis rotation.
    const double aspect = double(qMax(1, height)) / qMax(1, width);
    const double h = kScreenHalfWidth;
    const double hx = aspect >= 1.0 ? h : h / aspect, hy = aspect >= 1.0 ? aspect * h : h;
    const double xn = 2 * px / qMax(1, width) - 1, yn = 1 - 2 * py / qMax(1, height);
    if (dimension == 3) {            // vt2: diag(2,-2,2) under the swapped ortho
        out[0] = xn * hx / 2; out[1] = yn * hy / 2; out[2] = 0;
    } else {                         // vt3: screen x = view y, screen up = view z
        out[0] = 0; out[1] = xn * hx; out[2] = yn * hy;
    }
}

QMatrix4x4 Camera::perspectiveProjection(double aspect, double fovDegrees) const
{
    // Frames the same +-1.4 window at view depth 0 as projection(): the eye
    // sits at distance D in front of depth 0, and y is flipped the same way.
    if (aspect <= 0) aspect = 1;
    const double h = kScreenHalfWidth;
    const double halfHeight = aspect >= 1.0 ? aspect * h : h;
    const double D = halfHeight / std::tan(fovDegrees * M_PI / 360.0);
    QMatrix4x4 m;
    m.perspective(float(fovDegrees), float(1.0 / aspect), float(qMax(0.01, D - 20)), float(D + 20));
    m.scale(1, -1, 1);
    m.translate(0, 0, float(-D));
    return m * axisRotation();
}
