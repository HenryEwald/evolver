#pragma once
// D-275: the one reader and writer of registry settings. Application and
// Engine startup rows live in appSettings() (or a given INI file in tests);
// Window rows live in memory. Engine rows are not stored here: EngineSettings
// sends them through Shell::dispatch, so setValue refuses them.
#include "settings/settingspec.h"
#include <QHash>
#include <QObject>
#include <QVariant>


class SettingsStore : public QObject
{
    Q_OBJECT
public:
    // iniPath: an INI file used instead of appSettings() (unit tests).
    // verification: serve defaults and keep writes in memory from the start,
    // so construction does not migrate the user's store either.
    explicit SettingsStore(QObject *parent=nullptr,const QString &iniPath=QString(),bool verification=false);
    ~SettingsStore() override;

    QVariant value(const QString &key) const;      // stored value, or the default
    void setValue(const QString &key,const QVariant &v,const QString &source="you");
    bool isModified(const QString &key) const;
    void reset(const QString &key,const QString &source="you");
    void setVerification(bool on);                 // defaults only; writes kept in memory
    bool verification() const { return verifying; }

    // The value as the row's type stores it, or an invalid QVariant when the
    // spec refuses it (choice not in list, number out of range, wrong type).
    static QVariant validated(const Settings::Spec &spec,const QVariant &v);

signals:
    void changed(const QString &key,const QVariant &value);

private:
    bool storedInMemory(const Settings::Spec &spec) const;
    void migrate();

    QString iniPath;
    bool verifying=false;
    QHash<QString,QVariant> memory;     // Window rows, and every row while verifying
};
