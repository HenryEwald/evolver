// Guided tutorials: lesson loader, module expansion and validation (see lesson.h).
#include "tutorial/lesson.h"
#include "help/controlhelp.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSet>

namespace Tutorial {

QString Diagnostic::text() const
{
    QStringList where;
    if (!file.isEmpty()) where << QFileInfo(file).fileName();
    if (!module.isEmpty()) where << "module " + module;
    if (!step.isEmpty() && step != module) where << "step " + step;
    if (!field.isEmpty()) where << "field " + field;
    return (where.isEmpty() ? QString() : where.join(", ") + ": ") + message;
}

bool Lesson::onDesign() const
{
    if (!practiceDesign.isEmpty() || !practiceModel.isEmpty()) return !practiceDesign.isEmpty();
    for (const auto &s : steps)
        if (!s.workspace.isEmpty()) return s.workspace == "Design";
    return false;
}

int Lesson::indexOf(const QString &instanceId) const
{
    for (int i = 0; i < steps.size(); ++i)
        if (steps[i].instanceId == instanceId) return i;
    return -1;
}

// The catalog. Object names are the production widgets' own names; the
// player resolves them in the live window and the tutorial route checks that
// every entry resolves in its workspace.
const QList<TargetInfo> &targets()
{
    static const QList<TargetInfo> list = {
        {"workspace.bar", "", "workspaceBar", "Workspace bar", "Switches between Evolve, Editor and Design."},
        {"workspace.evolve", "", "workspaceEvolve", "Evolve", "Opens the Evolve workspace."},
        {"workspace.editor", "", "workspaceEditor", "Editor", "Opens the Editor workspace."},
        {"workspace.design", "", "workspaceDesign", "Design", "Opens the Design workspace."},
        {"workspace.lessonChip", "", "workspaceLessonChip", "Lesson chip",
         "Shows the open lesson and its progress in every workspace; opens the lesson map."},
        {"search.actions", "", "ribbonSearch", "Search actions", "Finds any operation by name (Ctrl+Shift+A)."},
        {"evolve.viewport", "Evolve", "modelViewport", "Viewport", "Shows the live surface the engine published."},
        {"evolve.step", "Evolve", "stepAction", "Step", "Runs one iteration (F10)."},
        {"evolve.run", "Evolve", "runAction", "Run", "Runs the number of iterations beside it (F5)."},
        {"evolve.runCount", "Evolve", "runCount", "Iterations", "The iteration count Run uses."},
        {"evolve.stop", "Evolve", "stopAction", "Stop", "Requests a safe stop (Shift+F5)."},
        {"evolve.modelTree", "Evolve", "model", "Model tree", "Lists the bodies, constraints and quantities."},
        {"evolve.inspector", "Evolve", "inspector", "Inspector", "Shows the published engine values."},
        {"evolve.console", "Evolve", "console", "Console", "Sends commands to the engine."},
        {"evolve.consoleInput", "Evolve", "consoleInput", "Command input", "Type an engine command; Enter sends it."},
        {"evolve.history", "Evolve", "history", "History", "Records every command that was sent."},
        {"evolve.panelRail", "Evolve", "evolvePanelRail", "Panel rail", "Opens the Evolve panels."},
        {"evolve.openModel", "Evolve", "openModelAction", "Open model", "Loads an Evolver datafile."},
        {"evolve.refine", "Evolve", "refineAction", "Refine", "Subdivides the whole mesh once (Ctrl+R)."},
        {"design.viewport", "Design", "modelViewport", "Viewport", "Shows the design and its generated mesh."},
        {"design.ribbon", "Design", "designRibbon", "Ribbon", "Holds the Design tools, grouped by task."},
        {"design.ribbonTabs", "Design", "designRibbonTabs", "Ribbon tabs", "Chooses a task: sketch, fluid, mesh, study."},
        {"design.browser", "Design", "designBrowser", "Browser", "Lists the design's features."},
        {"design.properties", "Design", "designProperties", "Properties", "Edits the selected feature."},
        {"design.history", "Design", "designHistory", "History bar", "Steps back through design edits."},
        {"design.documentStrip", "Design", "designDocumentStrip", "Document strip", "Names the design and its apply state."},
        {"design.applyOpenEvolve", "Design", "ribbonApplyOpenEvolve", "Apply and open Evolve", "Loads the generated datafile into the live engine."},
        {"design.study", "Design", "designStudyDock", "Study panel", "Generates, previews, applies and detaches the design's datafile."},
        {"design.detach", "Design", "designStudy_detach", "Detach", "Opens the generated datafile as a new Editor document.", "designStudyDock"},
        {"design.fluid", "Design", "designFluidDock", "Fluid setup panel", "Sets the fluids, gravity, tide and steady spin."},
        {"design.mesh", "Design", "designMeshDock", "Mesh panel", "Sizes the mesh and checks it against a mesh target."},
        {"design.results", "Design", "designResultsDock", "Results panel", "Shows reports, STL export and saved sequences."},
        {"editor.tabs", "Editor", "ideTabs", "Documents", "The open source documents."},
        {"editor.projectTree", "Editor", "ideProjectTree", "Project", "Files beside the current document."},
        {"editor.applyOpenEvolve", "Editor", "ideApplyOpenEvolve", "Apply and open Evolve", "Loads this document into the live engine."},
        {"editor.activity", "Editor", "ideActivity", "Activity bar", "Switches the Editor side panel."},
        {"editor.problems", "Editor", "ideBottom", "Problems", "Lists the local and engine diagnostics of the current document."},
    };
    return list;
}

const QList<EventInfo> &events()
{
    static const QList<EventInfo> list = {
        {"continue", "The learner chooses Continue."},
        {"target.activated", "The learner triggers the step's target (button, menu or shortcut).", true},
        {"target.changed", "The learner commits a new value in the step's target (a list, tick box, number, text or slider).", true},
        {"workspace.Evolve", "The Evolve workspace is shown."},
        {"workspace.Editor", "The Editor workspace is shown."},
        {"workspace.Design", "The Design workspace is shown."},
        {"model.loaded", "A model load the learner started during this step succeeds."},
        {"engine.commandSucceeded", "A command sent during this step finishes without error."},
        {"engine.stepSucceeded", "A Step sent during this step finishes without error."},
        {"engine.runSucceeded", "A Run sent during this step finishes without error."},
        {"evolve.appliedDocumentShown", "Apply and open Evolve, chosen during this step, loads the document and shows Evolve."},
        {"exercise.passed", "The exercise check reports correct and the learner chooses Continue."},
        {"design.detachedDocumentOpened", "Detach opens the lesson's practice design as a new Editor document."},
        {"evolve.appliedPracticeShown", "Apply and open Evolve loads the checked practice copy and shows Evolve."},
        // Milestone 5: independent practice.
        {"engine.refineSucceeded", "A whole-mesh refine sent during this step (Refine, Ctrl+R, r) finishes without error."},
        {"prediction.explained", "A run sent after the learner records a prediction matches it, and the learner chooses Continue.", false, "predict"},
        {"challenge.completed", "The step's challenge operations are all observed, in order, during this step.", false, "challenge"},
        // Format version 2 (D-251): tours and quizzes in the coach card.
        {"tour.finished", "The learner chooses Next on the tour's last stop.", false, "stops"},
        {"quiz.passed", "The learner's answer to the step's quiz is correct, and the learner chooses Next.", false, "quiz"},
        {"design.valueChanged", "The learner commits an edit to the open Design document during this step."},
        {"try.passed", "Every criterion of the step's try passes on a check the learner asked for, and the learner chooses Next.", false, "try"},
    };
    return list;
}

const QList<CheckerInfo> &checkers()
{
    static const QList<CheckerInfo> list = {
        {"integer", "exercise.blanks[].check", "The blank holds a whole number listed in accept."},
        {"token", "exercise.blanks[].check", "The blank holds a spelling listed in accept, with its case and whitespace rules."},
        {"engine", "exercise.blanks[].check", "The blank is judged by an exercise.engine check that names it."},
        {"engine check", "exercise.engine[]", "The disposable engine loads the learner's text; a published value must be within tolerance of equals."},
        {"repair", "exercise.repair", "The disposable engine loads the repaired text without error; Problems offers the entry the pattern matches."},
        {"prediction", "predict", "The direction of a published value across the learner's run (decrease, increase, unchanged) matches the prediction."},
        {"challenge", "challenge.operations[]", "Each listed operation succeeds in order during the step; Step and Run may count iterations."},
        {"single", "quiz.type", "Exactly one choice is correct; each wrong choice may explain itself."},
        {"multi", "quiz.type", "Every correct choice and no wrong one is chosen."},
        {"numeric", "quiz.type", "The number is within tolerance of answer; feedback names expected wrong values."},
        {"hotspot", "quiz.type", "The click lands in the correct region of the quiz's target."},
        {"blank", "quiz.type", "Each slot in the card's text passes its integer or token check."},
        {"try criterion", "try.criteria[]", "A published value or expression is within tolerance of equals (or below, above), a Design value has the text, or an outcome was seen during the step."},
    };
    return list;
}

const QStringList &lessonFields()
{
    static const QStringList l = {"format_version", "kind", "id", "title", "summary", "objective",
                                  "requires", "result", "practice", "modules", "library", "checkpoints",
                                  "category", "group", "icon", "level", "minutes", "skills", "tools",
                                  "problems", "prerequisites", "runs_on", "offer_on"};   // format version 3
    return l;
}
const QStringList &moduleFileFields() { static const QStringList l = {"format_version", "kind", "library"}; return l; }
const QStringList &stepFields()
{
    static const QStringList l = {"id", "workspace", "title", "text", "target", "complete", "tag",
                                  "annotations", "hints", "hint", "solution", "success", "requires",
                                  "exercise", "feedback", "manual", "predict", "challenge",
                                  "kind", "stops", "quiz", "card", "scrim", "try", "agent_hints",    // format version 2
                                  "skill", "skip_if", "recorded"};                                    // format version 3
    return l;
}
const QStringList &version2StepFields()
{
    static const QStringList l = {"kind", "stops", "quiz", "card", "scrim", "try", "agent_hints"};
    return l;
}

const QStringList &version3LessonFields()
{
    static const QStringList l = {"category", "group", "icon", "level", "minutes", "skills", "tools",
                                  "problems", "prerequisites", "runs_on", "offer_on"};
    return l;
}
const QStringList &version3StepFields() { static const QStringList l = {"skill", "skip_if", "recorded"}; return l; }
const QStringList &categoryNames() { static const QStringList l = {"tool", "problem", "fix"}; return l; }
const QStringList &levelNames() { static const QStringList l = {"basic", "intermediate", "advanced"}; return l; }
const QStringList &runsOnNames() { static const QStringList l = {"practice", "own"}; return l; }
const QStringList &offerSources()
{
    static const QStringList l = {"engine-error", "engine-warning", "load-error", "editor-problem", "design-check"};
    return l;
}
const QStringList &offerOnFields() { static const QStringList l = {"source", "match"}; return l; }

QString inferKind(const Step &s)
{
    if (s.exercise.present()) return s.exercise.repair.present() ? "repair" : "blank";
    if (s.predict.present()) return "predict";
    if (s.challenge.present()) return "challenge";
    if (s.complete == "continue") return "read";
    return "action";
}
const QStringList &groupFields() { static const QStringList l = {"title", "steps", "skip_if"}; return l; }
const QStringList &annotationFields() { static const QStringList l = {"target", "label", "text", "placement"}; return l; }
const QStringList &placementNames() { static const QStringList l = {"auto", "right", "left", "above", "below"}; return l; }
const QStringList &workspaceNames() { static const QStringList l = {"Evolve", "Editor", "Design"}; return l; }

bool validManualLink(const QString &link)
{
    static const QRegularExpression re("^(\\.\\./gui/)?[A-Za-z0-9_][A-Za-z0-9_.-]*\\.html?(#[^#]+)?$");
    return re.match(link).hasMatch();
}

const TargetInfo *findTarget(const QString &id)
{
    for (const auto &t : targets()) if (t.id == id) return &t;
    return nullptr;
}

const EventInfo *findEvent(const QString &id)
{
    for (const auto &e : events()) if (e.id == id) return &e;
    return nullptr;
}

QString blankTarget(const QString &target)
{
    return target.startsWith(QLatin1String("blank:")) ? target.mid(6) : QString();
}

QString featureTarget(const QString &target)
{
    return target.startsWith(QLatin1String("feature:")) ? target.mid(8).trimmed() : QString();
}

bool parameterisedTarget(const QString &target, QString *workspace, QString *problem)
{
    static const QList<QPair<QString, QString>> forms = {
        {"design.parameter:", "Design"}, {"evolve.inspector:", "Evolve"}, {"editor.line:", "Editor"}};
    for (const auto &f : forms) {
        if (!target.startsWith(f.first)) continue;
        if (workspace) *workspace = f.second;
        const QString rest = target.mid(f.first.size()).trimmed();
        QString why;
        if (rest.isEmpty()) why = "\"" + f.first + "\" needs a name after the colon";
        else if (f.first == "editor.line:") {
            bool ok = false;
            const int n = rest.toInt(&ok);
            if (!ok || n < 1) why = "\"editor.line:\" needs a line number of at least 1";
        }
        if (problem) *problem = why;
        return true;
    }
    return false;
}

QString targetParameter(const QString &target)
{
    const int colon = target.indexOf(':');
    return colon < 0 ? QString() : target.mid(colon + 1).trimmed();
}

QString controlTarget(const QString &target)
{
    return target.startsWith(QLatin1String("control:")) ? target.mid(8).trimmed() : QString();
}

bool knownWorkspace(const QString &w)
{
    return workspaceNames().contains(w);
}

FileReader fileSystemReader()
{
    return [](const QString &path, QByteArray *bytes) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) return false;
        *bytes = f.readAll();
        return true;
    };
}

QString resolvePath(const QString &declaring, const QString &relative)
{
    if (QDir::isAbsolutePath(relative) || relative.startsWith(":/")) return QDir::cleanPath(relative);
    return QDir::cleanPath(QFileInfo(declaring).path() + "/" + relative);
}

Annotation tagAnnotation(const QString &tag, const QString &target)
{
    Annotation a;
    a.target = target;
    a.placement = "auto";
    const int dot = tag.indexOf(QChar(0x00B7));
    a.label = (dot < 0 ? tag : tag.left(dot)).trimmed();
    a.text = dot < 0 ? QString() : tag.mid(dot + 1).trimmed();
    return a;
}

namespace {

QSet<QString> keySet(const QStringList &l) { return QSet<QString>(l.begin(), l.end()); }
const QSet<QString> lessonKeys = keySet(lessonFields());
const QSet<QString> moduleFileKeys = keySet(moduleFileFields());
const QSet<QString> stepKeys = keySet(stepFields());
const QSet<QString> groupKeys = keySet(groupFields());
const QSet<QString> annotationKeys = keySet(annotationFields());
const QSet<QString> placements = keySet(placementNames());

struct Loader {
    const FileReader &reader;
    QList<Diagnostic> &diags;
    const ControlLookup &controls;
    Loader(const FileReader &r, QList<Diagnostic> &d, const ControlLookup &c) : reader(r), diags(d), controls(c) {}
    QHash<QString, QJsonObject> files;   // parsed, by clean path
    QHash<QString, int> versions;        // each file's format_version
    QStringList order;                   // every file read, in order
    QCryptographicHash hash{QCryptographicHash::Sha256};
    QStringList stack;                   // module keys being expanded
    QList<SkipScope> skipStack;          // skip_if of the groups being expanded
    QSet<QString> instanceIds;
    Lesson lesson;

    void error(const QString &file, const QString &module, const QString &step,
               const QString &field, const QString &message)
    {
        diags.append({file, module, step, field, message});
    }

    // Version 3: what is wrong with a "control:ID" target of a step in
    // `workspace`; empty when nothing is, or for any other target.
    QString controlProblem(const QString &target, const QString &workspace, const QString &path) const
    {
        if (!target.startsWith(QLatin1String("control:"))) return {};
        const QString id = controlTarget(target);
        if (id.isEmpty()) return "\"control:\" needs a catalog id after the colon";
        if (versions.value(path, 1) < 3) return "\"" + target + "\" needs format_version 3";
        const auto *e = controls ? controls(id) : nullptr;
        if (!e) return "unknown control \"" + id + "\"";
        if (e->workspace == "global" || e->workspace == workspace.toLower()) return {};
        if (e->workspace == "research" && workspace == "Design") return {};   // a task of Design
        const QString home = e->workspace.left(1).toUpper() + e->workspace.mid(1);
        return "\"" + target + "\" is in " + home + (workspace.isEmpty() ? "; set the step's workspace" : ", not " + workspace);
    }

    void unknownKeys(const QJsonObject &o, const QSet<QString> &allowed, const QString &file,
                     const QString &module, const QString &step, const QString &prefix = QString())
    {
        for (auto it = o.begin(); it != o.end(); ++it)
            if (!allowed.contains(it.key()))
                error(file, module, step, prefix + it.key(), "unknown field");
    }

    // A version 3 list: non-empty strings. `allowed` limits the values.
    QStringList stringList(const QJsonObject &o, const char *key, const QString &file, const QString &module,
                           const QString &step, const QStringList &allowed = {})
    {
        const auto v = o.value(key);
        if (v.isUndefined()) return {};
        if (!v.isArray() || v.toArray().isEmpty()) {
            error(file, module, step, key, "must be a non-empty list");
            return {};
        }
        QStringList list;
        const auto a = v.toArray();
        for (int i = 0; i < a.size(); ++i) {
            const QString field = QString("%1[%2]").arg(key).arg(i), item = a[i].toString();
            if (item.trimmed().isEmpty()) error(file, module, step, field, "must be a non-empty string");
            else if (!allowed.isEmpty() && !allowed.contains(item))
                error(file, module, step, field, "unknown value \"" + item + "\" (" + allowed.join(", ") + ")");
            else list << item;
        }
        return list;
    }

    // The root object's version 3 fields.
    void readMetadata(const QJsonObject &o, const QString &path)
    {
        if (versions.value(path, 1) < 3) {
            for (const auto &f : version3LessonFields())
                if (o.contains(f))
                    error(path, QString(), QString(), f,
                          QString("needs format_version 3 (this file is version %1)").arg(versions.value(path, 1)));
            return;
        }
        auto str = [&](const char *key, const QStringList &allowed = {}) {
            const auto v = o.value(key);
            if (v.isUndefined()) return QString();
            if (!v.isString() || v.toString().trimmed().isEmpty())
                error(path, QString(), QString(), key, "must be a non-empty string");
            else if (!allowed.isEmpty() && !allowed.contains(v.toString()))
                error(path, QString(), QString(), key,
                      "unknown value \"" + v.toString() + "\" (" + allowed.join(", ") + ")");
            else return v.toString();
            return QString();
        };
        lesson.category = str("category", categoryNames());
        lesson.group = str("group");
        lesson.icon = str("icon");
        lesson.level = str("level", levelNames());
        const auto minutes = o.value("minutes");
        if (!minutes.isUndefined()) {
            const double m = minutes.toDouble();
            if (!minutes.isDouble() || !(m >= 1 && m <= MaxLessonMinutes) || m != int(m))
                error(path, QString(), QString(), "minutes",
                      QString("must be a whole number from 1 to %1").arg(MaxLessonMinutes));
            else lesson.minutes = int(m);
        }
        lesson.skills = stringList(o, "skills", path, QString(), QString());
        lesson.tools = stringList(o, "tools", path, QString(), QString());
        lesson.problems = stringList(o, "problems", path, QString(), QString());
        lesson.prerequisites = stringList(o, "prerequisites", path, QString(), QString());
        if (o.contains("runs_on")) lesson.runsOn = stringList(o, "runs_on", path, QString(), QString(), runsOnNames());
        const auto offers = o.value("offer_on");
        if (offers.isUndefined()) return;
        if (lesson.category != "fix")
            error(path, QString(), QString(), "offer_on", "only a lesson of category \"fix\" is offered on an error");
        if (!offers.isArray() || offers.toArray().isEmpty()) {
            error(path, QString(), QString(), "offer_on", "must be a non-empty list");
            return;
        }
        const auto a = offers.toArray();
        for (int i = 0; i < a.size(); ++i) {
            const QString field = QString("offer_on[%1]").arg(i);
            if (!a[i].isObject()) {
                error(path, QString(), QString(), field, "must be {\"source\": ..., \"match\": ...}");
                continue;
            }
            const auto oo = a[i].toObject();
            unknownKeys(oo, QSet<QString>(offerOnFields().begin(), offerOnFields().end()), path, QString(), QString(),
                        field + ".");
            const OfferOn offer{oo.value("source").toString(), oo.value("match").toString()};
            if (!offerSources().contains(offer.source))
                error(path, QString(), QString(), field + ".source",
                      "unknown source \"" + offer.source + "\" (" + offerSources().join(", ") + ")");
            const QRegularExpression re(offer.match);
            if (offer.match.isEmpty())
                error(path, QString(), QString(), field + ".match", "is required");
            else if (!re.isValid())
                error(path, QString(), QString(), field + ".match", "not a regular expression: " + re.errorString());
            lesson.offerOn << offer;
        }
    }

    bool read(const QString &path, QByteArray *bytes, const QString &fromFile, const QString &module,
              const QString &field = QString())
    {
        if (!reader(path, bytes)) {
            error(fromFile, module, QString(), field, "cannot read " + path);
            return false;
        }
        hash.addData(path.toUtf8());
        hash.addData(QByteArray(1, '\0'));
        hash.addData(*bytes);
        if (!order.contains(path)) order << path;   // templates and fixtures too
        return true;
    }

    // Opens a lesson or module file once; null on failure (diagnosed).
    const QJsonObject *file(const QString &path, const QString &fromFile, const QString &module, bool lessonFile,
                            const QString &field = QString())
    {
        auto it = files.find(path);
        if (it != files.end()) return &it.value();
        QByteArray bytes;
        if (!read(path, &bytes, fromFile, module, field)) return nullptr;
        QJsonParseError pe;
        const auto doc = QJsonDocument::fromJson(bytes, &pe);
        if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
            error(path, QString(), QString(), QString(),
                  pe.error != QJsonParseError::NoError
                      ? QString("invalid JSON at byte %1: %2").arg(pe.offset).arg(pe.errorString())
                      : QString("the file is not a JSON object"));
            return nullptr;
        }
        const auto o = doc.object();
        const auto version = o.value("format_version");
        if (!version.isDouble() || version.toDouble() != version.toInt() || version.toInt() < 1 || version.toInt() > FormatVersion) {
            error(path, QString(), QString(), "format_version",
                  QString("unsupported version %1; this build reads versions 1 to %2")
                      .arg(version.isUndefined() ? QString("(missing)") : version.toVariant().toString())
                      .arg(FormatVersion));
            return nullptr;
        }
        versions.insert(path, version.toInt());
        const auto kind = o.value("kind").toString(lessonFile ? "evolver-tutorial" : "evolver-tutorial-modules");
        const QString expected = lessonFile ? "evolver-tutorial" : "evolver-tutorial-modules";
        if (kind != expected && !(!lessonFile && kind == "evolver-tutorial"))
            error(path, QString(), QString(), "kind", "expected \"" + expected + "\"");
        if (!lessonFile && kind == "evolver-tutorial-modules") unknownKeys(o, moduleFileKeys, path, QString(), QString());
        if (o.contains("library") && !o.value("library").isObject())
            error(path, QString(), QString(), "library", "must be an object of modules");
        return &files.insert(path, o).value();
    }

    void addStep(const QJsonObject &o, const QString &path, const QString &moduleId, const QString &instance)
    {
        Step s;
        s.instanceId = instance;
        s.moduleId = moduleId;
        s.source = path;
        unknownKeys(o, stepKeys, path, moduleId, instance);
        auto str = [&](const char *key, bool required) {
            const auto v = o.value(key);
            if (v.isUndefined()) {
                if (required) error(path, moduleId, instance, key, "is required");
                return QString();
            }
            if (!v.isString()) { error(path, moduleId, instance, key, "must be a string"); return QString(); }
            if (required && v.toString().trimmed().isEmpty()) error(path, moduleId, instance, key, "must not be empty");
            return v.toString();
        };
        s.title = str("title", true);
        s.text = str("text", true);
        s.workspace = str("workspace", false);
        s.target = str("target", false);
        // Format version 2 (D-251): the kind, required there, decides the
        // default completion of reading, tour, quiz and recap steps.
        const int version = versions.value(path, 1);
        for (const auto &f : version2StepFields())
            if (version < 2 && o.contains(f))
                error(path, moduleId, instance, f, "needs format_version 2 (this file is version 1)");
        for (const auto &f : version3StepFields())
            if (version < 3 && o.contains(f))
                error(path, moduleId, instance, f,
                      QString("needs format_version 3 (this file is version %1)").arg(version));
        s.skips = skipStack;
        if (version >= 3) {
            s.skill = str("skill", false);
            if (o.contains("skill") && o.value("skill").isString() && s.skill.trimmed().isEmpty())
                error(path, moduleId, instance, "skill", "must not be empty");
            if (o.contains("recorded") && !o.value("recorded").isBool()) error(path, moduleId, instance, "recorded", "must be true or false");
            if (o.contains("skip_if")) s.skips << SkipScope{instance, stringList(o, "skip_if", path, moduleId, instance)};
        }
        if (version >= 2) {
            s.kind = str("kind", true);
            if (!s.kind.isEmpty() && !stepKinds().contains(s.kind))
                error(path, moduleId, instance, "kind", "unknown kind \"" + s.kind + "\" (" + stepKinds().join(", ") + ")");
        }
        const QString implied = s.kind == "tour" ? "tour.finished" : s.kind == "quiz" ? "quiz.passed"
                                : s.kind == "try" ? "try.passed"
                                : s.kind == "read" || s.kind == "recap" ? "continue" : QString();
        s.complete = implied.isEmpty() || o.contains("complete") ? str("complete", true) : implied;
        s.solution = str("solution", false);
        s.success = str("success", false);
        const auto feedback = str("feedback", false);
        checkValues(s.text, version, "text", path, moduleId, instance);
        checkValues(s.success, version, "success", path, moduleId, instance);
        checkValues(feedback, version, "feedback", path, moduleId, instance);
        if (!feedback.isEmpty() && s.success.isEmpty()) s.success = feedback;
        if (!s.workspace.isEmpty() && !knownWorkspace(s.workspace))
            error(path, moduleId, instance, "workspace", "unknown workspace \"" + s.workspace + "\" (Evolve, Editor or Design)");
        if (o.contains("exercise")) {
            if (!o.value("exercise").isObject()) error(path, moduleId, instance, "exercise", "must be an object");
            else {
                s.exercise = parseExercise(o.value("exercise").toObject(), path, [&](const QString &field, const QString &message) {
                    error(path, moduleId, instance, field, message);
                });
                for (int b = 0; b < s.exercise.blanks.size(); ++b)
                    if (!s.exercise.blanks[b].choices.isEmpty() && versions.value(path, 1) < 2)
                        error(path, moduleId, instance, QString("exercise.blanks[%1].choices").arg(b), "needs format_version 2");
                // Show solution reveals each blank's worked answer unless the
                // step gives its own.
                if (s.solution.isEmpty()) {
                    QStringList parts;
                    for (const auto &b : s.exercise.blanks)
                        if (!b.solution.isEmpty()) parts << b.label + ": " + b.solution;
                    s.solution = parts.join("; ");
                }
                if (s.workspace.isEmpty()) s.workspace = "Editor";
                else if (s.workspace != "Editor")
                    error(path, moduleId, instance, "workspace", "an exercise is done in the Editor workspace");
                if (s.complete != "exercise.passed")
                    error(path, moduleId, instance, "complete", "a step with an exercise completes on \"exercise.passed\"");
                if (s.exercise.fromDetached) {
                    // The source exists only once the learner detaches it; the
                    // edits' markers are checked now, their matches at the step.
                    QByteArray joined, source;
                    for (const auto &e : s.exercise.edits) joined += e.replace.toUtf8() + '\n';
                    QList<BlankRange> ranges;
                    QString why;
                    if (!instantiate(joined, s.exercise, &source, &ranges, &why))
                        error(path, moduleId, instance, "exercise.edits", why);
                } else if (!s.exercise.document.isEmpty()) {
                    QByteArray bytes, edited, source;
                    QList<BlankRange> ranges;
                    QString why;
                    if (!s.exercise.repair.solved.isEmpty()) read(s.exercise.repair.solved, &bytes, path, moduleId, "exercise.repair.solved");
                    if (read(s.exercise.document, &bytes, path, moduleId, "exercise.document")) {
                        bytes.replace("\r\n", "\n");
                        if (!applyEdits(bytes, s.exercise.edits, &edited, &why))
                            error(path, moduleId, instance, "exercise.edits", QFileInfo(s.exercise.document).fileName() + ": " + why);
                        else if (!instantiate(edited, s.exercise, &source, &ranges, &why))
                            error(path, moduleId, instance, "exercise.document", QFileInfo(s.exercise.document).fileName() + ": " + why);
                    }
                }
            }
        } else if (s.complete == "exercise.passed") {
            error(path, moduleId, instance, "complete", "\"exercise.passed\" needs an exercise");
        }
        // Milestone 5: predict, challenge and the manual help stage.
        auto object = [&](const char *key) {
            const auto v = o.value(key);
            if (!v.isUndefined() && !v.isObject()) error(path, moduleId, instance, key, "must be an object");
            return v.isObject() ? v.toObject() : QJsonObject();
        };
        auto fieldError = [&](const QString &field, const QString &message) { error(path, moduleId, instance, field, message); };
        if (o.contains("predict")) {
            s.predict = parsePredict(object("predict"), fieldError);
            if (s.predict.run.isEmpty()) s.predict.run = "engine.runSucceeded";
            if (s.complete != "prediction.explained")
                error(path, moduleId, instance, "complete", "a step with a prediction completes on \"prediction.explained\"");
            if (s.workspace.isEmpty()) s.workspace = "Evolve";
            else if (s.workspace != "Evolve") error(path, moduleId, instance, "workspace", "a prediction is run in the Evolve workspace");
            if (s.exercise.present()) error(path, moduleId, instance, "predict", "a step has an exercise or a prediction, not both");
            s.requiresModel = true;
        }
        if (o.contains("challenge")) {
            s.challenge = parseChallenge(object("challenge"), fieldError);
            if (s.complete != "challenge.completed")
                error(path, moduleId, instance, "complete", "a step with a challenge completes on \"challenge.completed\"");
            // Independent practice: no outline and no tags. Hints say where to look.
            for (const char *k : {"target", "tag", "annotations"})
                if (o.contains(k))
                    error(path, moduleId, instance, k, "a challenge hides its controls; give guidance in hints instead");
            if (s.exercise.present() || o.contains("predict"))
                error(path, moduleId, instance, "challenge", "a challenge step has no exercise or prediction");
        }
        for (const auto &e : events())
            if (e.id == s.complete && !e.needs.isEmpty() && !o.contains(e.needs))
                error(path, moduleId, instance, "complete", "\"" + e.id + "\" needs a \"" + e.needs + "\" object");
        const auto manual = o.value("manual");
        if (manual.isString()) s.manual = manual.toString();
        else if (manual.isObject()) {
            unknownKeys(manual.toObject(), {"page", "label"}, path, moduleId, instance, "manual.");
            s.manual = manual.toObject().value("page").toString();
            s.manualLabel = manual.toObject().value("label").toString();
        } else if (!manual.isUndefined()) error(path, moduleId, instance, "manual", "must be \"page.htm#anchor\" or {\"page\": ..., \"label\": ...}");
        if (!manual.isUndefined() && !validManualLink(s.manual))
            error(path, moduleId, instance, "manual", "\"" + s.manual + "\" is not a manual page: use \"commands.htm#refine\" (a page in doc/ and an anchor)");
        auto blankKnown = [&](const QString &t) { return !blankTarget(t).isEmpty() && s.exercise.indexOf(blankTarget(t)) >= 0; };
        const TargetInfo *target = nullptr;
        // A design feature is pinned by the Design view, so its step is in Design.
        auto featureOk = [&](const QString &t, const QString &field) {
            if (featureTarget(t).isEmpty()) error(path, moduleId, instance, field, "\"feature:\" needs a feature name");
            else if (s.workspace != "Design")
                error(path, moduleId, instance, field, "a design feature is shown in Design; set the step's workspace to Design");
        };
        if (!s.target.isEmpty() && s.target.startsWith(QLatin1String("feature:"))) {
            featureOk(s.target, "target");
            if (s.complete == "target.activated")
                error(path, moduleId, instance, "complete", "a design feature cannot be activated; use another event");
        } else if (!s.target.isEmpty() && !blankTarget(s.target).isEmpty()) {
            if (!blankKnown(s.target))
                error(path, moduleId, instance, "target", "no blank \"" + blankTarget(s.target) + "\" in this step's exercise");
        } else if (QString w, why; !s.target.isEmpty() && parameterisedTarget(s.target, &w, &why)) {
            if (!why.isEmpty()) error(path, moduleId, instance, "target", why);
            else if (versions.value(path, 1) < 2) error(path, moduleId, instance, "target", "\"" + s.target + "\" needs format_version 2");
            else if (!s.workspace.isEmpty() && s.workspace != w)
                error(path, moduleId, instance, "target", "\"" + s.target + "\" is in " + w + ", not " + s.workspace);
            if (s.complete == "target.activated")
                error(path, moduleId, instance, "complete", "\"" + s.target + "\" cannot be activated; use another event");
        } else if (s.target.startsWith(QLatin1String("control:"))) {
            if (const QString why = controlProblem(s.target, s.workspace, path); !why.isEmpty())
                error(path, moduleId, instance, "target", why);
            else if (const auto *e = controls(controlTarget(s.target)); s.complete == "target.activated" && e->act != "trigger")
                error(path, moduleId, instance, "complete", "\"" + s.target + "\" is not a button or command; use another event");
            else if (s.complete == "target.changed" && (e->act.isEmpty() || e->act == "trigger"))
                error(path, moduleId, instance, "complete", "\"" + s.target + "\" holds no value to change; use another event");
        } else if (!s.target.isEmpty()) {
            target = findTarget(s.target);
            if (!target) error(path, moduleId, instance, "target", "unknown target \"" + s.target + "\"");
            else if (!target->workspace.isEmpty() && !s.workspace.isEmpty() && target->workspace != s.workspace)
                error(path, moduleId, instance, "target",
                      "\"" + s.target + "\" is in " + target->workspace + ", not " + s.workspace);
        }
        if (s.complete == "target.changed"
            && (s.target.startsWith(QLatin1String("feature:")) || !blankTarget(s.target).isEmpty()
                || s.target.startsWith(QLatin1String("editor.line:"))))
            error(path, moduleId, instance, "complete", "\"" + s.target + "\" holds no value to change; use another event");
        if (!s.complete.isEmpty()) {
            const auto *event = findEvent(s.complete);
            if (!event) error(path, moduleId, instance, "complete", "unknown event \"" + s.complete + "\"");
            else if (event->needsTarget && s.target.isEmpty())
                error(path, moduleId, instance, "complete", "\"" + s.complete + "\" needs a target");
        }
        const auto requires_ = o.value("requires");
        if (!requires_.isUndefined()) {
            if (requires_.toString() == "model") s.requiresModel = true;
            else error(path, moduleId, instance, "requires", "only \"model\" is supported");
        }
        const auto hints = o.contains("hints") ? o.value("hints") : o.value("hint");
        if (hints.isString()) s.hints << hints.toString();
        else if (hints.isArray()) {
            for (const auto h : hints.toArray()) {
                if (h.isString() && !h.toString().trimmed().isEmpty()) s.hints << h.toString();
                else error(path, moduleId, instance, "hints", "each hint must be a non-empty string");
            }
        } else if (!hints.isUndefined()) error(path, moduleId, instance, "hints", "must be a string or a list of strings");
        const auto tag = str("tag", false);
        if (!tag.isEmpty()) {
            if (s.target.isEmpty()) error(path, moduleId, instance, "tag", "a tag needs the step's target");
            else s.annotations << tagAnnotation(tag, s.target);
        }
        const auto notes = o.value("annotations");
        if (!notes.isUndefined() && !notes.isArray())
            error(path, moduleId, instance, "annotations", "must be a list");
        int n = 0;
        for (const auto item : notes.toArray()) {
            const QString field = QString("annotations[%1]").arg(n++);
            if (!item.isObject()) { error(path, moduleId, instance, field, "must be an object"); continue; }
            const auto a = item.toObject();
            unknownKeys(a, annotationKeys, path, moduleId, instance, field + ".");
            Annotation an;
            an.target = a.value("target").toString();
            an.label = a.value("label").toString().trimmed();
            an.text = a.value("text").toString().trimmed();
            an.placement = a.value("placement").toString("auto");
            if (an.target.isEmpty()) an.target = s.target;
            const auto *t = findTarget(an.target);
            if (an.target.startsWith(QLatin1String("feature:"))) {
                featureOk(an.target, field + ".target");
            } else if (!blankTarget(an.target).isEmpty()) {
                if (!blankKnown(an.target))
                    error(path, moduleId, instance, field + ".target", "no blank \"" + blankTarget(an.target) + "\" in this step's exercise");
            } else if (an.target.isEmpty()) error(path, moduleId, instance, field + ".target", "is required (the step has no target)");
            else if (QString w, why; parameterisedTarget(an.target, &w, &why)) {
                if (!why.isEmpty()) error(path, moduleId, instance, field + ".target", why);
                else if (!s.workspace.isEmpty() && s.workspace != w)
                    error(path, moduleId, instance, field + ".target", "\"" + an.target + "\" is in " + w + ", not " + s.workspace);
            }
            else if (an.target.startsWith(QLatin1String("control:"))) {
                if (const QString why = controlProblem(an.target, s.workspace, path); !why.isEmpty())
                    error(path, moduleId, instance, field + ".target", why);
            }
            else if (!t) error(path, moduleId, instance, field + ".target", "unknown target \"" + an.target + "\"");
            else if (!t->workspace.isEmpty() && !s.workspace.isEmpty() && t->workspace != s.workspace)
                error(path, moduleId, instance, field + ".target", "\"" + an.target + "\" is in " + t->workspace + ", not " + s.workspace);
            if (an.label.isEmpty()) error(path, moduleId, instance, field + ".label", "is required");
            if (!placements.contains(an.placement))
                error(path, moduleId, instance, field + ".placement", "unknown placement \"" + an.placement + "\"");
            s.annotations << an;
        }
        if (version >= 2) addActivities(o, path, moduleId, instance, s);
        if (s.kind.isEmpty()) s.kind = inferKind(s);
        lesson.steps << s;
    }

    // D-297 Task 5: the {value:...} markers of a text.
    void checkValues(const QString &text, int version, const QString &field, const QString &path, const QString &moduleId,
                     const QString &instance)
    {
        if (!hasValues(text)) return;
        QString why;
        if (version < 3) error(path, moduleId, instance, field, QString("{value:...} needs format_version 3 (this file is version %1)").arg(version));
        else if (!validValues(text, &why)) error(path, moduleId, instance, field, why);
    }

    // Format version 2: tours, quizzes, the card hints and the scrim, and
    // the kind each step declares checked against what the step holds.
    void addActivities(const QJsonObject &o, const QString &path, const QString &moduleId, const QString &instance, Step &s)
    {
        auto fieldError = [&](const QString &field, const QString &message) { error(path, moduleId, instance, field, message); };
        auto targetOk = [&](const QString &t, const QString &field) {
            if (t.isEmpty()) return;
            if (!featureTarget(t).isEmpty()) {
                if (s.workspace != "Design") fieldError(field, "a design feature is shown in Design; set the step's workspace to Design");
                return;
            }
            if (QString w, why; parameterisedTarget(t, &w, &why)) {
                if (!why.isEmpty()) fieldError(field, why);
                else if (!s.workspace.isEmpty() && s.workspace != w) fieldError(field, "\"" + t + "\" is in " + w + ", not " + s.workspace);
                return;
            }
            if (t.startsWith(QLatin1String("control:"))) {
                if (const QString why = controlProblem(t, s.workspace, path); !why.isEmpty()) fieldError(field, why);
                return;
            }
            const auto *info = findTarget(t);
            if (!info) fieldError(field, "unknown target \"" + t + "\"");
            else if (!info->workspace.isEmpty() && !s.workspace.isEmpty() && info->workspace != s.workspace)
                fieldError(field, "\"" + t + "\" is in " + info->workspace + ", not " + s.workspace);
        };
        if (o.contains("stops")) {
            const auto stops = o.value("stops");
            if (!stops.isArray() || stops.toArray().isEmpty()) fieldError("stops", "a tour lists at least one stop");
            int n = 0;
            for (const auto item : stops.toArray()) {
                const QString field = QString("stops[%1]").arg(n++);
                if (!item.isObject()) { fieldError(field, "must be an object"); continue; }
                const auto so = item.toObject();
                unknownKeys(so, keySet(tourStopFields()), path, moduleId, instance, field + ".");
                TourStop stop;
                stop.target = so.value("target").toString();
                stop.title = so.value("title").toString();
                stop.text = so.value("text").toString();
                checkValues(stop.text, versions.value(path, 1), field + ".text", path, moduleId, instance);
                if (stop.target.isEmpty()) fieldError(field + ".target", "is required");
                else targetOk(stop.target, field + ".target");
                if (stop.title.trimmed().isEmpty()) fieldError(field + ".title", "is required");
                int k = 0;
                for (const auto a : so.value("annotations").toArray()) {
                    const QString af = QString("%1.annotations[%2]").arg(field).arg(k++);
                    const auto ao = a.toObject();
                    Annotation an;
                    an.target = ao.value("target").toString(stop.target);
                    an.label = ao.value("label").toString().trimmed();
                    an.text = ao.value("text").toString().trimmed();
                    an.placement = ao.value("placement").toString("auto");
                    targetOk(an.target, af + ".target");
                    if (an.label.isEmpty()) fieldError(af + ".label", "is required");
                    if (!placements.contains(an.placement)) fieldError(af + ".placement", "unknown placement \"" + an.placement + "\"");
                    stop.annotations << an;
                }
                s.stops << stop;
            }
        }
        if (o.contains("quiz")) {
            if (!o.value("quiz").isObject()) fieldError("quiz", "must be an object");
            else s.quiz = parseQuiz(o.value("quiz").toObject(), fieldError);
            if (s.quiz.type == "hotspot") targetOk(s.quiz.hotspotTarget, "quiz.target");
            // Reveal answer shows the answer unless the step gives its own solution.
            if (s.solution.isEmpty()) {
                QStringList right;
                for (const auto &c : s.quiz.choices)
                    if (c.correct) right << c.text;
                for (const auto &r : s.quiz.regions)
                    if (r.correct) right << r.id;
                if (s.quiz.type == "numeric") right << QString::number(s.quiz.answer, 'g', 12) + (s.quiz.units.isEmpty() ? QString() : " " + s.quiz.units);
                for (const auto &b : s.quiz.blanks)
                    right << b.label + ": " + (b.solution.isEmpty() ? b.check.accept.value(0) : b.solution);
                s.solution = right.join("; ");
            }
        }
        if (o.contains("card")) {
            if (!o.value("card").isObject()) fieldError("card", "must be an object");
            else s.card = parseCard(o.value("card").toObject(), fieldError);
        }
        if (o.contains("try")) {
            if (!o.value("try").isObject()) fieldError("try", "must be an object");
            else s.tryIt = parseTry(o.value("try").toObject(), fieldError);
            if (!s.tryIt.checkpoint.isEmpty() && !lesson.checkpoints.contains(s.tryIt.checkpoint))
                fieldError("try.checkpoint", "no checkpoint \"" + s.tryIt.checkpoint + "\" in the lesson's checkpoints");
        }
        if (o.contains("scrim")) {
            s.scrim = o.value("scrim").toString();
            if (!scrimNames().contains(s.scrim)) fieldError("scrim", "must be dim, block or none");
        }
        // D-258 Task 17: the author's hint ladder for an attached agent.
        if (o.contains("agent_hints")) {
            const auto list = o.value("agent_hints");
            bool good = list.isArray();
            for (const auto h : list.toArray()) {
                if (h.isString() && !h.toString().trimmed().isEmpty()) s.agentHints << h.toString();
                else good = false;
            }
            if (!good) fieldError("agent_hints", "must be a list of non-empty strings");
        }
        // The kind matches what the step holds.
        const QString &k = s.kind;
        if (k == "tour" && s.stops.isEmpty()) fieldError("stops", "a tour step lists its stops");
        if (k != "tour" && o.contains("stops")) fieldError("stops", "only a tour step has stops");
        if (k == "quiz" && !s.quiz.present()) fieldError("quiz", "a quiz step needs a quiz object");
        if (k == "try" && !s.tryIt.present() && !o.contains("try")) fieldError("try", "a try step needs a try object");
        if (k != "try" && o.contains("try")) fieldError("try", "only a try step has a try");
        if (k == "try" && s.complete != "try.passed") fieldError("complete", "a try step completes on \"try.passed\"");
        if (k != "quiz" && o.contains("quiz")) fieldError("quiz", "only a quiz step has a quiz");
        if (k == "tour" && s.complete != "tour.finished") fieldError("complete", "a tour step completes on \"tour.finished\"");
        if (k == "quiz" && s.complete != "quiz.passed") fieldError("complete", "a quiz step completes on \"quiz.passed\"");
        if ((k == "read" || k == "recap") && s.complete != "continue")
            fieldError("complete", "a " + k + " step completes on \"continue\"");
        if (k == "blank" && (!s.exercise.present() || s.exercise.repair.present()))
            fieldError("kind", "a blank step has an exercise with blanks");
        if (k == "repair" && !s.exercise.repair.present()) fieldError("kind", "a repair step has an exercise with repair");
        if (k == "predict" && !s.predict.present()) fieldError("kind", "a predict step has a predict object");
        if (k == "challenge" && !s.challenge.present()) fieldError("kind", "a challenge step has a challenge object");
        if (k == "action" && (s.complete == "continue" || s.exercise.present() || s.predict.present() || s.challenge.present()))
            fieldError("kind", "an action step completes on an outcome event and holds no exercise, prediction or challenge");
        if (k != "blank" && k != "repair" && s.exercise.present()) fieldError("kind", "a step with an exercise is a blank or repair step");
        if (k != "predict" && s.predict.present()) fieldError("kind", "a step with a prediction is a predict step");
        if (k != "challenge" && s.challenge.present()) fieldError("kind", "a step with a challenge is a challenge step");
        if (k == "quiz" && s.quiz.type == "hotspot" && s.scrim.isEmpty()) s.scrim = "block";
    }

    // Expands one reference declared in `declaring`.
    void expand(const QString &ref, const QString &declaring, const QString &prefix, const QString &fieldName)
    {
        const int hashAt = ref.indexOf('#');
        const QString filePath = hashAt < 0 ? declaring : resolvePath(declaring, ref.left(hashAt));
        const QString id = hashAt < 0 ? ref : ref.mid(hashAt + 1);
        if (id.isEmpty()) { error(declaring, QString(), QString(), fieldName, "empty module reference \"" + ref + "\""); return; }
        const QString key = filePath + "#" + id;
        if (stack.contains(key)) {
            error(declaring, id, QString(), fieldName, "reference cycle: " + (stack + QStringList{key}).join(" -> "));
            return;
        }
        const auto *f = file(filePath, declaring, id, false, fieldName);
        if (!f) return;
        const auto entry = f->value("library").toObject().value(id);
        if (!entry.isObject()) {
            error(declaring, id, QString(), fieldName,
                  "no module \"" + id + "\" in " + QFileInfo(filePath).fileName());
            return;
        }
        QString instance = prefix.isEmpty() ? id : prefix + "/" + id;
        if (prefix.isEmpty() && instanceIds.contains(instance)) {
            int k = 2;
            while (instanceIds.contains(instance + "~" + QString::number(k))) ++k;
            instance += "~" + QString::number(k);
        }
        stack << key;
        expandEntry(entry.toObject(), filePath, id, instance);
        stack.removeLast();
    }

    void expandEntry(const QJsonObject &o, const QString &path, const QString &id, const QString &instance)
    {
        if (!o.contains("steps")) {
            if (instanceIds.contains(instance))
                error(path, id, instance, "id", "duplicate step instance \"" + instance + "\"");
            instanceIds << instance;
            addStep(o, path, id, instance);
            return;
        }
        unknownKeys(o, groupKeys, path, id, QString());
        const auto steps = o.value("steps");
        if (!steps.isArray() || steps.toArray().isEmpty()) {
            error(path, id, QString(), "steps", "must be a non-empty list");
            return;
        }
        const auto outerSkips = skipStack.size();
        if (o.contains("skip_if")) {
            const int version = versions.value(path, 1);
            if (version < 3)
                error(path, id, QString(), "skip_if",
                      QString("needs format_version 3 (this file is version %1)").arg(version));
            else skipStack << SkipScope{instance, stringList(o, "skip_if", path, id, QString())};
        }
        int n = 0;
        for (const auto item : steps.toArray()) {
            const QString field = QString("steps[%1]").arg(n++);
            if (item.isString()) expand(item.toString(), path, instance, field);
            else if (item.isObject()) {
                const auto so = item.toObject();
                const QString local = so.value("id").toString(QString::number(n));
                const QString inst = instance + "/" + local;
                if (instanceIds.contains(inst))
                    error(path, id, inst, field + ".id", "duplicate step instance \"" + inst + "\"");
                instanceIds << inst;
                addStep(so, path, id, inst);
            } else error(path, id, QString(), field, "must be a module reference or a step object");
        }
        skipStack.resize(outerSkips);
    }
};

} // namespace

Lesson load(const QString &lessonPath, QList<Diagnostic> *diagnostics, const FileReader &reader,
            const ControlLookup &controls)
{
    QList<Diagnostic> local;
    auto &diags = diagnostics ? *diagnostics : local;
    diags.clear();
    Loader loader(reader, diags, controls);
    const QString path = QDir::cleanPath(lessonPath);
    loader.lesson.path = path;
    const auto *root = loader.file(path, path, QString(), true);
    if (!root) return Lesson{};
    loader.unknownKeys(*root, lessonKeys, path, QString(), QString());
    auto &lesson = loader.lesson;
    lesson.id = root->value("id").toString();
    lesson.title = root->value("title").toString();
    lesson.summary = root->value("summary").toString();
    lesson.objective = root->value("objective").toString();
    lesson.requires_ = root->value("requires").toString();
    lesson.result = root->value("result").toString();
    static const QRegularExpression idPattern("^[A-Za-z0-9][A-Za-z0-9._-]*$");
    if (!idPattern.match(lesson.id).hasMatch())
        loader.error(path, QString(), QString(), "id", "must be letters, digits, '.', '_' or '-'");
    if (lesson.title.trimmed().isEmpty()) loader.error(path, QString(), QString(), "title", "is required");
    const auto practice = root->value("practice");
    if (!practice.isUndefined()) {
        const auto po = practice.toObject();
        const auto model = po.value("model").toString();
        const auto designFile = po.value("design").toString();
        if (!practice.isObject() || (model.isEmpty() && designFile.isEmpty()))
            loader.error(path, QString(), QString(), "practice",
                         "must be {\"model\": \"relative/path.fe\"} or {\"design\": \"relative/design.fe\"}");
        else {
            loader.unknownKeys(po, {"model", "design", "files"}, path, QString(), QString(), "practice.");
            QByteArray bytes;
            if (!model.isEmpty()) {
                lesson.practiceModel = resolvePath(path, model);
                loader.read(lesson.practiceModel, &bytes, path, QString(), "practice.model");
            }
            if (!designFile.isEmpty()) {
                // Milestone 4: a fluid design (.fe with its design block, or .evfd)
                // copied for the learner and opened in Design.
                lesson.practiceDesign = resolvePath(path, designFile);
                if (loader.read(lesson.practiceDesign, &bytes, path, QString(), "practice.design")
                    && !bytes.contains("evolver-fluid-design"))
                    loader.error(path, QString(), QString(), "practice.design",
                                 QFileInfo(lesson.practiceDesign).fileName() + " holds no fluid design");
            }
            // Sample files keep their relative path in the learner's folder, so none may leave it.
            const auto files = po.value("files");
            if (!files.isUndefined() && !files.isArray())
                loader.error(path, QString(), QString(), "practice.files", "must be an array of relative paths");
            const auto list = files.toArray();
            for (int i = 0; i < list.size(); ++i) {
                const QString field = QString("practice.files[%1]").arg(i), file = QDir::cleanPath(list[i].toString());
                if (list[i].toString().isEmpty() || QDir::isAbsolutePath(file) || file.startsWith(":") || file == "." || file == ".."
                    || file.startsWith("../")) {
                    loader.error(path, QString(), QString(), field, "must be a path inside the lesson's folder");
                    continue;
                }
                if (loader.read(resolvePath(path, file), &bytes, path, QString(), field)) lesson.practiceFiles << file;
            }
        }
    }
    loader.readMetadata(*root, path);
    // Format version 2: checkpoints, name to fixture, resolved and read like practice.model.
    const auto checkpoints = root->value("checkpoints");
    if (!checkpoints.isUndefined()) {
        if (loader.versions.value(path, 1) < 2)
            loader.error(path, QString(), QString(), "checkpoints", "needs format_version 2 (this file is version 1)");
        else if (!checkpoints.isObject() || checkpoints.toObject().isEmpty())
            loader.error(path, QString(), QString(), "checkpoints", "must be an object of name to fixture path");
        const auto co = checkpoints.toObject();
        for (auto it = co.begin(); it != co.end(); ++it) {
            const QString field = "checkpoints." + it.key();
            if (!idPattern.match(it.key()).hasMatch())
                loader.error(path, QString(), QString(), field, "a checkpoint name uses letters, digits, '.', '_' or '-'");
            if (!it.value().isString() || it.value().toString().isEmpty()) {
                loader.error(path, QString(), QString(), field, "must be a fixture path relative to the lesson");
                continue;
            }
            const QString fixture = resolvePath(path, it.value().toString());
            QByteArray bytes;
            if (loader.read(fixture, &bytes, path, QString(), field)) lesson.checkpoints.insert(it.key(), fixture);
        }
    }
    const auto modules = root->value("modules");
    if (!modules.isArray() || modules.toArray().isEmpty())
        loader.error(path, QString(), QString(), "modules", "must be a non-empty list of module references");
    int n = 0;
    for (const auto m : modules.toArray()) {
        const QString field = QString("modules[%1]").arg(n++);
        if (!m.isString()) { loader.error(path, QString(), QString(), field, "must be a module reference"); continue; }
        loader.expand(m.toString(), path, QString(), field);
    }
    // Milestone 4: events and exercises that depend on an earlier step or on
    // the practice design, checked once the order of the steps is known.
    bool detachedBefore = false, exerciseBefore = false;
    const Step *lastExercise = nullptr;
    // D-297 Task 23: a step the learner may skip must leave nothing that later steps need.
    auto needed = [&](const Step &s, const QString &why) {
        if (!s.skips.isEmpty()) loader.error(s.source, s.moduleId, s.instanceId, "skip_if", "later steps depend on this step: " + why);
    };
    static const QStringList opening = {"model.loaded", "design.detachedDocumentOpened", "evolve.appliedDocumentShown",
                                        "evolve.appliedPracticeShown"};
    for (const auto &s : lesson.steps) {
        if (!s.tryIt.checkpoint.isEmpty()) needed(s, "it uses a checkpoint");
        if (s.predict.present()) needed(s, "its prediction runs the model");
        if (opening.contains(s.complete)) needed(s, "\"" + s.complete + "\" opens a document or model");
        if (s.complete == "evolve.appliedPracticeShown" && lastExercise)
            needed(*lastExercise, "its practice copy is applied in \"" + s.instanceId + "\"");
        if (s.exercise.present()) lastExercise = &s;
        if (s.complete == "design.detachedDocumentOpened" && lesson.practiceDesign.isEmpty())
            loader.error(s.source, s.moduleId, s.instanceId, "complete",
                         "\"design.detachedDocumentOpened\" needs the lesson's practice.design");
        if (s.exercise.fromDetached && !detachedBefore)
            loader.error(s.source, s.moduleId, s.instanceId, "exercise.document",
                         "\"detached\" needs an earlier step that completes on \"design.detachedDocumentOpened\"");
        if (s.complete == "evolve.appliedPracticeShown" && !exerciseBefore)
            loader.error(s.source, s.moduleId, s.instanceId, "complete",
                         "\"evolve.appliedPracticeShown\" needs an earlier exercise step");
        detachedBefore |= s.complete == "design.detachedDocumentOpened";
        exerciseBefore |= s.exercise.present();
    }
    lesson.files = loader.order;
    lesson.contentVersion = QString::fromLatin1(loader.hash.result().toHex());
    if (!diags.isEmpty()) return Lesson{};
    lesson.formatVersion = loader.versions.value(path, 1);
    return lesson;
}

} // namespace Tutorial
