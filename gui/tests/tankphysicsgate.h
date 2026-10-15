#pragma once
#include <QStringList>
#include <QVector>
#include <QRegularExpression>
#include <cmath>
namespace TankPhysicsGate {
constexpr double TankVolume=5.864306286700947;
constexpr double IdentityTolerance=1e-14;
constexpr double VolumeTolerance=1e-7;
constexpr double ContainmentTolerance=1e-9;
constexpr double ObstacleTolerance=1e-8;
constexpr double ObstacleHalfThickness=.02;
struct Point {
    double x=0,y=0,z=0;
};
struct Observation {
    double fill=0,bond=0,area=0,energy=0,volume=0;
    Point gas,liquid;
    double containment=0,deepest=0,obstacle=0,volumeResidual=0;
    int crossings=0,iterations=0,converged=0,vertices=0,edges=0,facets=0;
};
struct Topology {
    double fill=0,bond=0;
    int invalidFacets=0;
};
struct Parsed {
    QVector<Observation> observations;
    QVector<Topology> topology;
    int malformedRows=0;
    int malformedTopology=0;
};
inline QString cleanTranscript(const QString &raw)
{
    const QRegularExpression prompts("^(?:(?:Enter command:|more>)\\s*)+");
    QStringList lines;
    for(auto line:raw.split('\n'))
        lines.append(line.trimmed().remove(prompts));
    return lines.join('\n');
}
inline Parsed parse(const QString &text)
{
    Parsed result;
    for(const auto &line:text.split('\n')) {
        const auto fields=line.trimmed().split(',');
        if(line.trimmed().startsWith("PT11_TOPOLOGY")) {
            bool fillOk=false,bondOk=false,countOk=false;
            Topology audit;
            if(fields.size()==4&&fields[0]=="PT11_TOPOLOGY") {
                audit.fill=fields[1].toDouble(&fillOk);
                audit.bond=fields[2].toDouble(&bondOk);
                audit.invalidFacets=fields[3].toInt(&countOk);
            }
            if(fillOk&&bondOk&&countOk&&std::isfinite(audit.fill)&&std::isfinite(audit.bond)&&audit.invalidFacets>=0)
                result.topology.append(audit);
            else
                ++result.malformedTopology;
            continue;
        }
        if(!line.trimmed().startsWith("PT11_ROW"))
            continue;
        if(fields.size()!=22||fields[0]!="PT11_ROW") {
            ++result.malformedRows;
            continue;
        }
        bool valid=true;
        auto real=[&](int i) {
            bool ok=false;
            const double value=fields[i].toDouble(&ok);
            valid=valid&&ok&&std::isfinite(value);
            return value;
        };
        auto integer=[&](int i) {
            bool ok=false;
            const int value=fields[i].toInt(&ok);
            valid=valid&&ok&&value>=0;
            return value;
        };
        Observation row;
        row.fill=real(1);
        row.bond=real(2);
        row.area=real(3);
        row.energy=real(4);
        row.volume=real(5);
        row.gas={real(6),real(7),real(8)};
        row.liquid={real(9),real(10),real(11)};
        row.containment=real(12);
        row.crossings=integer(13);
        row.deepest=real(14);
        row.iterations=integer(15);
        row.converged=integer(16);
        row.vertices=integer(17);
        row.edges=integer(18);
        row.facets=integer(19);
        row.obstacle=real(20);
        row.volumeResidual=real(21);
        if(valid)
            result.observations.append(row);
        else
            ++result.malformedRows;
    }
    return result;
}
inline bool identity(const Observation &row,double fill,double bond)
{
    return std::fabs(row.fill-fill)<=IdentityTolerance&&std::fabs(row.bond-bond)<=IdentityTolerance;
}
inline bool values(const Observation &row,double fill,double bond)
{
    const double target=(1-fill)*TankVolume;
    return identity(row,fill,bond)&&row.area>0&&row.volume>0&&row.volume<TankVolume
        &&std::fabs(row.volume-target)/target<=VolumeTolerance&&row.volumeResidual>=0
        &&row.volumeResidual<=VolumeTolerance&&row.iterations>0&&row.iterations<=6000
        &&row.converged<=1&&row.vertices>0&&row.edges>0&&row.facets>0&&row.facets<=40000;
}
inline bool validResiduals(const Observation &row)
{
    // Apply the same independent obstacle audit to generated, reference and
    // replay rows. A shallow rim crossing is permitted by PT-6; the count
    // records only crossings deeper than the study's .02 half-thickness.
    return row.containment>=-ContainmentTolerance&&row.obstacle>=-ObstacleTolerance
        &&row.volumeResidual>=0&&row.volumeResidual<=VolumeTolerance
        &&row.crossings==0&&row.deepest>=0&&row.deepest<=ObstacleHalfThickness;
}
inline bool complete(const Parsed &parsed,const QVector<double> &fills,double bond)
{
    if(parsed.malformedRows||parsed.observations.size()!=fills.size())
        return false;
    for(int i=0;i<fills.size();++i)
        if(!values(parsed.observations[i],fills[i],bond))
            return false;
    return true;
}
inline bool validTopology(const Parsed &parsed,const QVector<double> &fills,double bond)
{
    if(parsed.malformedTopology||parsed.topology.size()!=fills.size())
        return false;
    for(int i=0;i<fills.size();++i) {
        const auto &audit=parsed.topology[i];
        if(std::fabs(audit.fill-fills[i])>IdentityTolerance||std::fabs(audit.bond-bond)>IdentityTolerance||audit.invalidFacets!=0)
            return false;
    }
    return true;
}
inline const Observation *find(const QVector<Observation> &rows,double fill,double bond)
{
    const Observation *found=nullptr;
    for(const auto &row:rows)
        if(identity(row,fill,bond)) {
            if(found)
                return nullptr; // Duplicate identity is ambiguous evidence.
            found=&row;
        }
    return found;
}
inline bool converged(const QVector<Observation> &rows)
{
    if(rows.isEmpty())
        return false;
    for(const auto &row:rows)
        if(row.converged!=1)
            return false;
    return true;
}
}
