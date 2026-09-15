#include "viewport.h"
#include <QMatrix4x4>
#include <QMouseEvent>
#include <QPainter>

Viewport::Viewport(QWidget *parent) : QOpenGLWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName("Provisional OpenGL viewport");
    setMinimumSize(240, 180);
}

Viewport::~Viewport()
{
    if (context()) {
        makeCurrent();
        buffer.destroy();
        program.removeAllShaders();
        doneCurrent();
    }
}

void Viewport::initializeGL()
{
    initializeOpenGLFunctions();
    renderer = QString::fromLatin1(reinterpret_cast<const char *>(glGetString(GL_RENDERER)));
    version = QString::fromLatin1(reinterpret_cast<const char *>(glGetString(GL_VERSION)));
    // A fixed tetrahedron tests GPU drawing only; it is never engine geometry.
    const float vertices[] = {
        0,1,0, .25f,.75f,.95f, -1,-1,1, .25f,.75f,.95f, 1,-1,1, .25f,.75f,.95f,
        0,1,0, .95f,.65f,.25f, 1,-1,1, .95f,.65f,.25f, 0,-1,-1, .95f,.65f,.25f,
        0,1,0, .5f,.85f,.5f, 0,-1,-1, .5f,.85f,.5f, -1,-1,1, .5f,.85f,.5f,
        -1,-1,1, .7f,.5f,.9f, 0,-1,-1, .7f,.5f,.9f, 1,-1,1, .7f,.5f,.9f
    };
    if (!program.addShaderFromSourceCode(QOpenGLShader::Vertex,
        "attribute vec3 position; attribute vec3 color; varying vec3 rgb;"
        "uniform mat4 matrix; void main(){rgb=color;gl_Position=matrix*vec4(position,1.0);}") ||
        !program.addShaderFromSourceCode(QOpenGLShader::Fragment,
        "varying vec3 rgb; void main(){gl_FragColor=vec4(rgb,1.0);}") || !program.link()) {
        failure = program.log();
        return;
    }
    if (!buffer.create() || !buffer.bind()) {
        failure = "Cannot create GPU vertex buffer";
        return;
    }
    buffer.allocate(vertices, sizeof(vertices));
    buffer.release();
    glEnable(GL_DEPTH_TEST);
}

void Viewport::paintGL()
{
    glClearColor(.08f,.10f,.14f,1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (failure.isEmpty() && program.isLinked()) {
        // QPainter changes GL state; re-establish it for every scene frame.
        glEnable(GL_DEPTH_TEST);
        QMatrix4x4 matrix;
        matrix.perspective(40, float(width()) / qMax(1, height()), .1f, 100);
        matrix.translate(0,0,-6);
        matrix.rotate(pitch,1,0,0);
        matrix.rotate(yaw,0,1,0);
        program.bind();
        buffer.bind();
        program.setUniformValue("matrix", matrix);
        program.enableAttributeArray("position");
        program.enableAttributeArray("color");
        program.setAttributeBuffer("position", GL_FLOAT, 0, 3, 6*sizeof(float));
        program.setAttributeBuffer("color", GL_FLOAT, 3*sizeof(float), 3, 6*sizeof(float));
        glDrawArrays(GL_TRIANGLES,0,12);
        program.disableAttributeArray("position");
        program.disableAttributeArray("color");
        buffer.release();
        program.release();
        if (glGetError() != GL_NO_ERROR)
            failure = "OpenGL drawing error";
        ++frames;
    }
    QPainter painter(this);
    painter.setPen(Qt::white);
    painter.drawText(rect().adjusted(16,16,-16,-16), Qt::AlignTop | Qt::TextWordWrap,
        failure.isEmpty() ? "PROVISIONAL GPU FIXTURE — drag to rotate\nNo engine connected" : failure);
}

void Viewport::mousePressEvent(QMouseEvent *event)
{
    setFocus();
    last = event->position().toPoint();
}

void Viewport::mouseMoveEvent(QMouseEvent *event)
{
    if (event->buttons() & Qt::LeftButton) {
        const QPoint delta = event->position().toPoint() - last;
        yaw += delta.x();
        pitch += delta.y();
        last = event->position().toPoint();
        update();
    }
}
