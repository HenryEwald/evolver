#pragma once
#include "report.h"
#include <QJsonObject>
#include <cmath>
#include "fluiddesign.h"
#include <QDateTime>
namespace Fluid {
// N3 (FIX-089): the numbers called Bond for one body. coefficient is the emitted bond_<body>
// parameter, the gravity energy coefficient (D-270 scales a direct dimensionless Bo by the
// body tension). tension is the emitted tension_<body>. signedBond is coefficient/tension, the
// density-adjusted Bo by the body's own tension: negative for a body lighter than the ambient,
// NaN when the tension is missing or not positive. It need not equal a typed Bo.
struct BondDetail { double coefficient=NAN, tension=NAN, signedBond=NAN; };
QMap<QString,BondDetail> bondDetails(const QMap<QString,double> &parameters);
struct PhysicalResults {
    struct Body { QString name; double volume=NAN,target=NAN,pressure=NAN,height=NAN,freeArea=NAN; Vec3 centroid{NAN,NAN,NAN}; };
    struct Complement { QString container; double volume=NAN; Vec3 centroid{NAN,NAN,NAN}; Id containerId; QString phase="Liquid"; };
    struct ObstacleEstimate { double halfThickness=NAN, volume=NAN; };
    struct Wall { QString name; double wettedArea=NAN,contactLength=NAN,angleMean=NAN,angleMin=NAN,angleMax=NAN,normalForce=NAN,inputAngle=NAN; bool planar=true; };
    // bond keeps its D-270 meaning: signed Bo, with tension 1 when the tension is absent.
    QVector<Body> bodies; QVector<Wall> walls; QMap<QString,double> bond; QMap<QString,BondDetail> bondDetail;
    QVector<Complement> complements;
    QVector<ObstacleEstimate> obstacleEstimates;
    int obstacleCrossings = -1;
    double obstacleDeepest = NAN;
    double capillaryLength=NAN,energy=NAN,energyConstant=NAN,sigma0=NAN,L0=NAN,reportLength=NAN;
    QString reportLabel;
    QMap<QString,double> virtualForces;QStringList warnings;QString stability;
    QString interfaceShape;   // Task 39: the advisory classifier class of the starting-shape body
};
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

// N1 step 3 (FIX-083, D-278): one field-level reading of published engine values, shared by
// toPhysical, the centroid table and MCP moments_get/results_get. A quantity is available when
// it is listed, finite, not marked stale and values_stale is not set (any mutation after the
// last recalculation advances the timestamp every stored value is compared with). A body volume
// is available when it is listed, finite and volumes_current is not false. Entries cut by
// detail_truncated are simply absent: present entries keep their own validity. Explicit report
// values are authoritative and replace published ones.
struct StateFields {
    QMap<QString,double> parameters;           // by engine name
    QMap<QString,double> quantities, volumes;  // case-folded quantity name; body ordinal
    QStringList staleQuantities;               // listed but refused as stale, engine names
    bool valuesStale=false, volumesCurrent=true;
    double quantity(const QString &name) const { return quantities.value(name.toCaseFolded(),NAN); }
    double volume(const QString &ordinal) const { return volumes.value(ordinal,NAN); }
};
StateFields stateFields(const QJsonObject &state,const ReportResult &report=ReportResult());
PhysicalResults toPhysical(const GeneratedStudy &,const QJsonObject &,const ReportResult &);
QVector<ResultRow> resultRows(const PhysicalResults &,const Units &);
QByteArray toCsv(const PhysicalResults &,const Units &);
QString virtualWorkCommand(const QString &parameter);
QString stabilityCommand();
QString stabilityCommand(const QStringList &pins);
QString stabilityCommand(const QStringList &pins,double gapConstant);
// FIX-059: neutral counts Ritz values with |lambda| <= neutralThreshold, an absolute
// threshold in model units, like the eigenprobe that counts negative values. nearZero
// counts the positive values above it that form the bottom cluster of the spectrum,
// each at most nearZeroRatio of the next Ritz value (a rigid sliding mode on an
// unbounded wall looks like this); nearZeroGap is the cluster's top value over the next.
// It qualifies the summary and does not reclassify the values.
struct StabilityResult { bool valid=false; int negative=0; QVector<double> values; int neutral=0; double lambdaMin=NAN;
    int nearZero=0; double nearZeroGap=NAN; };
inline constexpr double neutralThreshold=1e-6, nearZeroRatio=1e-2;
StabilityResult parseStability(const QString &);
// The summary shared by Results and MCP: "Stable: ...; N neutral (|lambda| <= 1e-6, model units); ..."
QString stabilitySummary(const StabilityResult &);
}
