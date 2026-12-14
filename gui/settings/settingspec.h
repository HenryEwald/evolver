#pragma once
// D-275: one row per user-visible setting. The table is data; SettingsStore
// and EngineSettings give it behaviour.
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QList>

namespace Settings {

enum class Scope { Application, Window, Engine, EngineStartup };
enum class Type { Bool, Choice, Int, Real, Text, Secret, Path, Action };
enum class Preview { None, ThemeSwatch, MotionSwatch, NumberSample, ImageChoice, MouseMap, SolverSketch };

struct Choice {
    QString value,label,icon;   // icon: optional Theme icon name for ImageChoice
};

struct Spec {
    QString key;                // appSettings key, or "engine/<state path>" for Engine rows
    Scope scope=Scope::Application;
    QString category;           // id from categories()
    Type type=Type::Bool;
    QVariant defaultValue;
    QString title,summary,keywords,icon;
    QList<Choice> choices;      // Choice
    double minimum=0,maximum=0,step=1;
    Preview preview=Preview::None;
    bool hoverPreview=false;
    QStringList pages;          // "Evolve › Display", "Edit › Preferences"; shown as "Also on"
    QStringList controls;       // object names of the page controls bound to this key
    QString manualFile,manualAnchor;
    QString actionId;           // Engine: the ActionSpec that changes it
    QString statePath;          // Engine: dotted path inside engine stateValues
    bool exportable=true;       // false for secrets and machine-local paths
    QStringList legacyKeys;     // read once, migrated, then removed
};

struct Category {
    QString id,title,icon;
    bool engine=false;          // listed under the "Engine · <model>" divider
};

const QList<Category> &categories();
const QList<Spec> &all();
const Spec *find(const QString &key);
QList<const Spec *> inCategory(const QString &category);
QList<const Spec *> onPage(const QString &page);
QString scopeBadge(Scope);      // "All windows", "This window", "Engine · this model", "Restart engine"
QString scopeIcon(Scope);       // "monitor", "app-window", "cpu", "power"
QString scopeId(Scope);         // Task 30: "application", "window", "engine", "engine_startup"
// Task 30: whether the agent may change the row through the UI drive.
// Automation, Secret and Action rows never are.
bool agentWritable(const Spec &);

} // namespace Settings
