#pragma once
// Draws one frame of the loading screen with OpenGL 2.1 (D-309). It needs a
// current context and nothing else, so the splash window's render thread and
// the verification route's off-screen buffers share every pixel of it.
#include "boottiming.h"
#include <QImage>
#include <QOpenGLFunctions>
#include <QSize>
#include <QStringList>
#include <array>
#include <memory>
#include <vector>

class QOpenGLFramebufferObject;
class QOpenGLShaderProgram;

namespace Boot {

class Scene : protected QOpenGLFunctions {
public:
    Scene();
    ~Scene();                    // the same context must be current
    bool initialize();           // false when a shader does not build
    QString error;
    double cornerRadius = 0;     // device pixels
    // D-314: the updater window draws the same picture smaller, with its own
    // captions. Set both before the first draw.
    double fixedScale = 0;       // device pixels per mockup unit; 0 fits the canvas to the window
    QStringList names;           // indexed by Frame::step; empty for the start-up's captions
    // `size` in device pixels; `target` is the framebuffer object to fill.
    void draw(const Frame &frame, QSize size, GLuint target, double opacity = 1);

private:
    struct Texture { GLuint id = 0; QSize size; };
    std::unique_ptr<QOpenGLShaderProgram> icon, back, picture, bar, corner, melt;
    std::unique_ptr<QOpenGLFramebufferObject> iconBuffer;
    Texture title;
    std::vector<Texture> captions;   // the start-up's last step has one per outcome
    QSize size;
    double scale = 0;

    Texture upload(const QImage &image);
    void drop(Texture &texture);
    void resize(QSize wanted);
    void paintIcon(const Pose &pose);
    void use(QOpenGLShaderProgram &program);
    void quad(QOpenGLShaderProgram &program, const std::array<QPointF, 4> &device, const QRectF &local);
    void quad(QOpenGLShaderProgram &program, const QRectF &device, const QRectF &local);
    void image(GLuint texture, const QRectF &device, double opacity, bool flipped);
    QRectF placed(double x, double y, double w, double h) const;   // mockup coordinates, centred group
};

} // namespace Boot
