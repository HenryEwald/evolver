#pragma once
// V08-01 - named quantity and method instance authoring.
//
// Quantities and method instances are rows of the GUI-owned author document,
// and naming a quantity on an element is an author-document edit: nothing here
// submits a command or evaluates an integrand.  The method browser lists every
// compiled src/quantity.c basic_gen_methods[] row with its element type and
// what its datafile form must supply; the integrand editor offers exactly the
// scalar, vector (q1..qN), k-vector or 2-form (q1..qN(N-1)/2) fields that
// method reads in the model's dimension.  Integrand text is exact, from the V06
// Expression builder or typed text checked in the MethodIntegrand context.
//
// 21p adds compound quantities (a function of method instance and quantity
// values, built with the Expression builder), the starting Lagrange
// multiplier, an instance's element_modulus attribute, the measured needs of
// the knot, curvature and elastic families in the browser and the method
// checks, and manual links for each.
#include "authoring/modeldocument.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QTableWidget;
class Shell;

class QuantityPanel : public QWidget
{
public:
    QuantityPanel(Shell *shell,QWidget *parent=nullptr);
    void refresh();

    Authoring::AuthorId selectedQuantity() const;
    Authoring::AuthorId selectedInstance() const;
    void selectDeclaration(const Authoring::AuthorId &id);
    // The method editor's fields as one method instance (name as typed).
    Authoring::MethodInstance editorInstance() const;
    // Where an Expression builder commit goes: the selected quantity's method
    // `methodIndex` (or the selected named instance), the field chosen in
    // `builderField`.  Returns false with a reason when nothing fits.
    bool integrandTarget(Authoring::AuthorId *owner,int *method,QString *kind,int *component,
                         QString *why) const;

    QLabel *space=nullptr,*methodCount=nullptr,*methodDetail=nullptr,*integrandKind=nullptr,
           *selectionSummary=nullptr,*status=nullptr;
    QLineEdit *methodFilter=nullptr,*instanceName=nullptr,*methodName=nullptr,*instanceModulus=nullptr,
              *kVectorOrder=nullptr,*scalarIntegrand=nullptr,*quantityName=nullptr,*quantityTarget=nullptr,
              *quantityModulus=nullptr,*quantityTolerance=nullptr,*quantityVolconst=nullptr;
    QVector<QLineEdit *> components;
    QListWidget *methodList=nullptr,*diagnostics=nullptr,*sourceMap=nullptr;
    QCheckBox *instanceGlobal=nullptr,*globalMethod=nullptr;
    QComboBox *quantityRole=nullptr,*methodSource=nullptr,*builderField=nullptr,*assignTarget=nullptr;
    QSpinBox *methodIndex=nullptr;
    QTableWidget *quantityTable=nullptr,*instanceTable=nullptr;
    // 21p
    QComboBox *quantityKind=nullptr,*elementModulus=nullptr;
    QLineEdit *quantityLagrange=nullptr,*quantityFunction=nullptr;
    QPushButton *functionFromBuilder=nullptr;
    QList<QPushButton *> manuals;
    QPushButton *declareInstance=nullptr,*updateInstance=nullptr,*removeInstance=nullptr,
                *declareQuantity=nullptr,*updateQuantity=nullptr,*addMethod=nullptr,*removeQuantity=nullptr,
                *integrandFromBuilder=nullptr,*nameOnSelection=nullptr,*stopNaming=nullptr;

private:
    Shell *shell;
    QFormLayout *componentForm=nullptr;
    bool refreshing=false;
    void populateMethods();
    void rebuildIntegrandFields();
    void loadInstance(const Authoring::MethodInstance &instance);
    void loadSelectedIntoForms();
    Authoring::QuantityMethod editorMethod() const;
    Authoring::Quantity editorQuantity() const;
    void report(bool ok,const QString &done,const QString &why);
    void refreshSourceMap();
};
