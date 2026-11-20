#pragma once
#include "fluiddesign.h"
class Shell;
class QFormLayout;
class QWidget;
namespace Fluid {
struct AccelerationReference { double omega=0,extremity=0,acceleration=0,bond=0; QString regime,error; };
AccelerationReference accelerationReference(const FluidDesign &);
QWidget *fieldArrowOverlay(Shell &);
void buildAccelerationPanel(Shell &,QFormLayout *);
}
