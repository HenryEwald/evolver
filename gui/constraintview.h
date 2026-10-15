#pragma once
#include <QMatrix4x4>
class QWidget;
class Shell;
class Engine;
class Viewport;
class SceneRenderer;
class Camera;
struct Snapshot;
struct SectionPlane;
QWidget *buildConstraintView(Shell &);
void refreshConstraintView(Shell &);
void showConstraintView(Shell &);
void paintConstraintView(Viewport &,SceneRenderer &,const Snapshot &,const Camera &,const QMatrix4x4 &,const SectionPlane *clip=nullptr);
int verifyConstraintSurfaces(Shell &,Engine &,const QString &);
