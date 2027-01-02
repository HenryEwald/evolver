#pragma once
#include "fluiddesign.h"
class Shell;
class QFormLayout;
class QWidget;
class QPainter;
namespace Fluid {
struct AccelerationReference { double omega=0,extremity=0,acceleration=0,bond=0; QString regime,error; };
AccelerationReference accelerationReference(const FluidDesign &);
// The field on the viewport and the inspector window are separate: the field is
// turned on by the toolbar, the View menu or the Design form; the icon on the
// field opens and closes the inspector.
void setFieldShown(Shell &,bool);
bool fieldShown(const Shell &);
// Design edits shared by the Acceleration form and the inspector.
QString accelerationModel(const FluidDesign &);
void setAccelerationModel(FluidDesign &,const QString &key);
void setOrbitBody(FluidDesign &,const QString &body);
void setOrbitMu(FluidDesign &,const QString &);
void setOrbitRadius(FluidDesign &,const QString &);
void paintField(QWidget *,QPainter &);
void buildAccelerationPanel(Shell &,QFormLayout *);
}
