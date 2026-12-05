#pragma once
#include "report.h"
#include <QJsonObject>
#include <cmath>
#include "fluiddesign.h"
#include <QDateTime>
namespace Fluid {
struct PhysicalResults {
    struct Body { QString name; double volume=NAN,target=NAN,pressure=NAN,height=NAN,freeArea=NAN; Vec3 centroid{NAN,NAN,NAN}; };
    struct Complement { QString container; double volume=NAN; Vec3 centroid{NAN,NAN,NAN}; Id containerId; QString phase="Liquid"; };
    struct ObstacleEstimate { double halfThickness=NAN, volume=NAN; };
    // Plan 2026-12-05 R7: the second-order contact angle (fit on linear meshes,
    // patch on quadratic ones) from the explicit listing after the report;
    // method is empty and unavailable says why when there is none.
    struct SecondOrderAngle { QString method, unavailable; int count=0; double mean=NAN,min=NAN,max=NAN; };
    struct Wall { QString name; double wettedArea=NAN,contactLength=NAN,angleMean=NAN,angleMin=NAN,angleMax=NAN,normalForce=NAN,inputAngle=NAN; bool planar=true; SecondOrderAngle secondOrder; };
    QVector<Body> bodies; QVector<Wall> walls; QMap<QString,double> bond;
    QVector<Complement> complements;
    QVector<ObstacleEstimate> obstacleEstimates;
    int obstacleCrossings = -1;
    double obstacleDeepest = NAN;
    double capillaryLength=NAN,energy=NAN,energyConstant=NAN,sigma0=NAN,L0=NAN,reportLength=NAN;
    QString reportLabel;
    QMap<QString,double> virtualForces;QStringList warnings;QString stability;
    QString interfaceShape;   // Task 39: the advisory classifier class of the starting-shape body
    // Plan 2026-12-05 step 2 (R6): how the generated solve's final loop ended,
    // read from the engine's published gui_converge_* variables. Model units.
    struct Solve {
        bool recorded = false;          // false: the datafile records no outcome
        int reason = -1;                // see generator.cpp: -1 none, 0 incomplete, 1 tolerance, 2 limit, 3 Stop, 4 nonfinite, 5 Newton step rejected (step 3)
        double iterations=NAN, limit=NAN, tolerance=NAN, change=NAN, start=NAN, scale0=NAN, scale=NAN, energy=NAN, current=NAN;
        bool window = false;
        // Plan 2026-12-05 step 3: the opt-in Hessian polish (gui_polish_*).
        // polishState -2: the datafile has no polish; otherwise as generated:
        // -1 not run, 0 started without an end, 1 accepted, 2 a Newton step
        // rejected, 4 nonfinite. guardPending: an interrupted polish left the
        // user's check_increase state unrestored (gui_polish_active).
        int polishState = -2, polishNewton = 0, polishRejected = 0;
        double polishStart=NAN, polishSeek=NAN, polishEnergy=NAN;
        bool guardPending = false;
    } solve;
    double volumeResidual = NAN;      // max |V - target| / |target| over bodies with a target
    int junctionCount = -1; double junctionMean=NAN, junctionMin=NAN, junctionMax=NAN; // SI height along -g
};
// The stop classification shown in Results (plan 2026-12-05 step 2).
struct SolveOutcome { QString kind, text; QStringList warnings; };
SolveOutcome solveOutcome(const PhysicalResults::Solve &);
// Plan 2026-12-05 step 3: an interrupted Hessian polish left the user's
// check_increase unrestored (published gui_polish_active is 1). Read from the
// engine's published parameters, so it needs no report.
bool polishGuardPending(const QJsonObject &state);
extern const char *const polishGuardWarning;
struct ResultRow { QString quantity,value,unit; };
// D-211 / VA-01: where a report came from. Conversions use these units, not
// the units of whatever design is open now.
struct ReportSource {
    QString designId, designName, designHash;
    Units units;
    QDateTime made;
    QString session;
    quint64 generation = 0, revision = 0;
};
QString provenanceLine(const ReportSource &);
// The CSV with "# " provenance lines before the existing header (D-211).
QByteArray toCsv(const PhysicalResults &, const ReportSource &);
// VA-07: compact display of an exact decimal (or a comma list of them).
// Text that is not numeric is returned unchanged.
QString displayValue(const QString &exact, int significant = 7);

PhysicalResults toPhysical(const GeneratedStudy &,const QJsonObject &,const ReportResult &);
// Plan 2026-12-05 R7: fills each wall's secondOrder from parseContactAngles.
// modelType is the published model_type. Only plane and sphere walls, where
// the estimators were validated against the audit, get a value.
void addContactAngles(PhysicalResults &,const GeneratedStudy &,const QVector<ContactAngleResult> &,const QString &modelType,const QString &listingError={});
QVector<ResultRow> resultRows(const PhysicalResults &,const Units &);
QByteArray toCsv(const PhysicalResults &,const Units &);
QString virtualWorkCommand(const QString &parameter);
QString stabilityCommand();
QString stabilityCommand(const QStringList &pins);
QString stabilityCommand(const QStringList &pins,double gapConstant);
struct StabilityResult { bool valid=false; int negative=0; QVector<double> values; int neutral=0; double lambdaMin=NAN; };
StabilityResult parseStability(const QString &);
}
