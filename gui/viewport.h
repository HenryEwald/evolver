#pragma once
#include <QOpenGLWidget>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>

class Viewport : public QOpenGLWidget, protected QOpenGLFunctions
{
public:
    explicit Viewport(QWidget *parent = nullptr);
    ~Viewport() override;
    QString renderer, version, failure;
    QString notice="No engine connected";
    int frames = 0;
protected:
    void initializeGL() override;
    void paintGL() override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
private:
    QOpenGLShaderProgram program;
    QOpenGLBuffer buffer;
    QPoint last;
    float yaw = 25, pitch = 20;
};
