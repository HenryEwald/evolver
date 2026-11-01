#pragma once
#include <QJsonObject>
#include <QMap>
#include <QStringList>
#include <optional>
namespace Fluid {
// Apart from regime.h because FluidDesign holds one by value.
struct RegimeSettings {
    QStringList families;                  // FluidShape feature ids
    QString angles = "10:10:80";               // wetting only (U-7)
    QString stage = "existence";              // "existence" | "energy" (CC-12, U-11)
    QMap<QString,QString> derived;            // name -> "split:<family id>" (CC-22)
    QString vFrom = "0.2", vTo = "7", vStep = "0.1", vMinStep = "0.01";
    QString geometryParameter, geometryValues;
    QMap<QString,QString> seedVolumes;     // family id -> "1, 2, 3"
    QMap<QString,bool> events;             // absent = on
    QString tie = "1e-6";
    bool isDefault() const;
    QJsonObject toJson() const;
    static std::optional<RegimeSettings> fromJson(const QJsonObject &, QString *error);
};
}
