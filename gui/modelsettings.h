#pragma once
// V08-02 - representation, element order and integration orders.
//
// The model settings are fields of the GUI-owned author document, changed as
// one Author history entry each; nothing here submits a command.  The form
// states what each setting means for the document: the representation's
// element kinds, the points per edge and facet of the chosen order, and which
// quadratic midpoints are author vertices and which the emitter generates on
// the chord. Lagrange edge and facet point lists are emitted and imported.
//
// V08-03 adds the periodic and symmetry form: torus / torus_filled, the
// period matrix, display periods, a symmetry group chosen from the engine's
// registry with its parameters, and each edge's wrap with the crossing it
// encodes.
//
// V08-04 adds the higher-dimensional and simplex form: surface_dimension, the
// author viewport's projection of R^N onto three chosen axes, and the simplex
// incidence table, where each facet is an ordered vertex list whose
// permutation sign is its orientation.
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

class ModelSettingsPanel : public QWidget
{
public:
    ModelSettingsPanel(Shell *shell,QWidget *parent=nullptr);
    void refresh();
    // The form's fields as settings (dimension from the document).
    Authoring::ModelSettings editorSettings() const;

    QComboBox *representation=nullptr,*order=nullptr;
    QSpinBox *lagrangeOrder=nullptr;
    QLineEdit *integralOrder=nullptr,*integralOrder1D=nullptr,*integralOrder2D=nullptr;
    // 21e: load switches and dynamic libraries.
    QCheckBox *keepMacros=nullptr,*keepOriginals=nullptr;
    QCheckBox *symmetricContent=nullptr;   // 21l
    QPushButton *symmetricContentManual=nullptr;
    QLineEdit *loadLibraries=nullptr;
    // 21n: constraint_tolerance and scale_limit (Apply tolerances), and the
    // ordered suppress_warning / unsuppress_warning lines.
    QLineEdit *constraintTolerance=nullptr,*scaleLimit=nullptr;
    QPushButton *constraintToleranceManual=nullptr,*scaleLimitManual=nullptr,*applyTolerances=nullptr;
    QTableWidget *warningTable=nullptr;
    QSpinBox *warningNumber=nullptr;
    QPushButton *suppressWarning=nullptr,*unsuppressWarning=nullptr,*updateWarning=nullptr,*removeWarning=nullptr,
                *warningManual=nullptr;
    QLabel *suppressedWarnings=nullptr;
    // 21o: the header's evolution settings (Apply evolution settings).
    QCheckBox *evolutionAutopop=nullptr,*evolutionAutopopQuartic=nullptr,*evolutionAutochop=nullptr,
              *evolutionAreaNormalization=nullptr,*evolutionEffectiveArea=nullptr,*evolutionJiggle=nullptr,
              *evolutionRungeKutta=nullptr,*evolutionDiffusion=nullptr,*evolutionScaleFixed=nullptr;
    QLineEdit *evolutionAutochopLength=nullptr,*evolutionDiffusionCoefficient=nullptr,*evolutionScale=nullptr;
    QPushButton *applyEvolution=nullptr;
    QList<QPushButton *> evolutionManuals;
    QLabel *evolutionNote=nullptr;
    // 21q: gravitational energy declared in the datafile header.
    QLineEdit *gravityConstant=nullptr;
    QPushButton *applyGravity=nullptr,*gravityManual=nullptr;
    QMap<QString,QLineEdit *> legacyEnergyFields;
    QMap<QString,QLineEdit *> physicalFields;
    QCheckBox *normalCurvature=nullptr,*boundaryCurvature=nullptr;
    QTableWidget *mobilityTensor=nullptr;
    QPushButton *applyPhysical=nullptr;
    QMap<QString,QLabel *> identityValues;
    QCheckBox *approximateCurvature=nullptr;
    QPushButton *chooseWulff=nullptr,*applyLegacyEnergies=nullptr;
    // 21p: default method names and hessian_special_normal_vector (Apply
    // default methods).  Each method choice lists the compiled methods of
    // the element it sums over and the model's named method instances.
    QComboBox *lengthMethod=nullptr,*areaMethod=nullptr,*volumeMethod=nullptr;
    QCheckBox *hessianNormal=nullptr;
    QVector<QLineEdit *> hessianComponents;
    QComboBox *hessianBuilderTarget=nullptr;
    QPushButton *hessianFromBuilder=nullptr,*applyMethodDefaults=nullptr;
    QList<QPushButton *> methodDefaultManuals;
    QLabel *methodDefaultsNote=nullptr;
    // 21u: the metric, view and display defaults (Apply metric and view):
    // a metric grid or conformal factor of formula cells, klein_metric, the
    // homogeneous view matrix, display origin, clip and slice planes as
    // constant cells, interp_bdry_param and the zoom vertex and radius.
    QComboBox *metricKind=nullptr,*zoomVertex=nullptr;
    QCheckBox *kleinMetric=nullptr,*interpBdryParam=nullptr;
    QTableWidget *metricTable=nullptr,*viewMatrixTable=nullptr,*displayOriginTable=nullptr,
                 *clipTable=nullptr,*sliceTable=nullptr;
    QLineEdit *conformalMetric=nullptr,*zoomRadius=nullptr;
    QSpinBox *clipCount=nullptr;
    QPushButton *applyMetricView=nullptr;
    QList<QPushButton *> metricViewManuals;
    QString selectedWarningId() const;
    QLabel *loadLibraryState=nullptr;
    QPushButton *applySettings=nullptr,*useVertexAsMidpoint=nullptr,*generatedMidpoint=nullptr;
    QLabel *domain=nullptr,*status=nullptr;
    QTableWidget *midpointTable=nullptr;
    QListWidget *diagnostics=nullptr,*sourceMap=nullptr;
    // V08-03: the quotient (torus / torus_filled, a registered symmetry
    // group), the period and display-period matrices as N x N tables of exact
    // expressions, the chosen group's parameters, and the selected edge's wrap
    // (one - * + per axis, or a group wrap code) with every edge's crossing.
    QComboBox *periodic=nullptr,*symmetryGroup=nullptr;
    // 21t1: the startup torus display mode (first read-section command).
    QComboBox *torusDisplay=nullptr;
    QTableWidget *periodTable=nullptr,*displayPeriodTable=nullptr,*groupParameters=nullptr,*wrapTable=nullptr;
    QCheckBox *displayPeriods=nullptr;
    QPushButton *applyPeriodic=nullptr,*setGroupParameters=nullptr,*setWrap=nullptr;
    QLabel *periodicDomain=nullptr;
    QVector<QComboBox *> wrapAxes;
    QLineEdit *wrapCode=nullptr;
    QComboBox *viewTransformKind=nullptr;
    QSpinBox *viewTransformCount=nullptr;
    QTableWidget *viewTransformTable=nullptr;
    void shapeViewTransforms(int count,int dimension);
    // V08-04: surface_dimension (simplex only), the viewport projection (the
    // space axis each of the viewport's X, Y, Z shows) and the simplex
    // incidence tools: an ordered vertex-label list, a facet from it or from
    // the selected vertex rows, and the incidence table.
    QSpinBox *surfaceDimension=nullptr;
    QVector<QComboBox *> projectionAxes;
    QLabel *dimensionDomain=nullptr,*projectionText=nullptr;
    QLineEdit *simplexVertices=nullptr;
    QPushButton *useSelectedVertices=nullptr,*addSimplexFacet=nullptr,*setSimplexFacet=nullptr;
    QTableWidget *simplexTable=nullptr;

private:
    QFormLayout *hessianForm=nullptr;
    void shapeHessian(int dimension);
    void populateMethodChoices();
    Shell *shell;
    bool refreshing=false;
    QWidget *wrapAxisRow=nullptr,*projectionRow=nullptr;
    void shapeProjection(int dimension);
    void loadSettings(const Authoring::ModelSettings &settings);
    void loadGroupParameters(const QString &group);
    void shapeTables(int dimension);
    void report(bool ok,const QString &done,const QString &why);
};
