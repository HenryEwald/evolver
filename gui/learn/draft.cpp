// D-297 Task 37: a tutorial being made (see draft.h).
#include "learn/draft.h"

#include "learn/stepchoices.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUndoCommand>

namespace Learn {

namespace {

const QString lessonName = QStringLiteral("lesson.json");
const QString root = QStringLiteral(":/draft/");   // where check() pretends the draft is

// One part of a field path: a key, or an index when `key` is empty.
struct Part {
    QString key;
    int index = -1;
};

QList<Part> parsePath(const QString &path)
{
    static const QRegularExpression whole("^[^.\\[\\]]+(\\[\\d{1,6}\\])*(\\.[^.\\[\\]]+(\\[\\d{1,6}\\])*)*$");
    static const QRegularExpression part("\\[(\\d+)\\]|([^.\\[\\]]+)");
    QList<Part> parts;
    if (!whole.match(path).hasMatch()) return parts;
    for (auto it = part.globalMatch(path); it.hasNext();) {
        const auto m = it.next();
        if (m.capturedLength(2) > 0) parts << Part{m.captured(2), -1};
        else parts << Part{QString(), m.captured(1).toInt()};
    }
    return parts;
}

QJsonValue valueAt(QJsonValue node, const QList<Part> &parts)
{
    for (const auto &p : parts)
        node = p.key.isEmpty() ? node.toArray().at(p.index) : node.toObject().value(p.key);
    return node;
}

// `node` with `value` at parts[from...]. The caller has made sure that a value
// to remove exists. Clears *ok when the path does not fit.
QJsonValue withValue(const QJsonValue &node, const QList<Part> &parts, int from, const QJsonValue &value, bool *ok)
{
    if (from == parts.size()) return value;
    const auto &p = parts[from];
    const bool missing = node.isUndefined() || node.isNull();
    if (p.key.isEmpty()) {
        auto a = node.toArray();
        if ((!missing && !node.isArray()) || p.index > a.size()) { *ok = false; return node; }
        const auto child = withValue(p.index < a.size() ? a.at(p.index) : QJsonValue(QJsonValue::Undefined),
                                     parts, from + 1, value, ok);
        if (child.isUndefined()) a.removeAt(p.index);
        else if (p.index == a.size()) a.append(child);
        else a[p.index] = child;
        return a;
    }
    if (!missing && !node.isObject()) { *ok = false; return node; }
    auto o = node.toObject();
    const auto child = withValue(o.value(p.key), parts, from + 1, value, ok);
    if (child.isUndefined()) o.remove(p.key);
    else o.insert(p.key, child);
    return o;
}

// Sets `path` in `object`; false when nothing changed or the path does not
// fit. `typing` tells whether the change may join the one before.
bool setPath(QJsonObject *object, const QString &path, const QJsonValue &value, bool *typing)
{
    const auto parts = parsePath(path);
    if (parts.isEmpty()) return false;
    const auto before = valueAt(*object, parts);
    if (before == value) return false;
    bool ok = true;
    const auto after = withValue(*object, parts, 0, value, &ok);
    if (!ok) return false;
    *object = after.toObject();
    const auto plain = [](const QJsonValue &v) { return v.isString() || v.isDouble() || v.isUndefined(); };
    // Adding or removing a list item moves the others, so it stands alone.
    const bool item = parts.last().key.isEmpty() && (before.isUndefined() || value.isUndefined());
    *typing = plain(before) && plain(value) && !item;
    return true;
}

QString uniqueId(const QJsonObject &library, const QString &base)
{
    QString id = base;
    for (int n = 2; library.contains(id); ++n) id = base + "-" + QString::number(n);
    return id;
}

QJsonObject emptyLesson()
{
    return {{"format_version", Tutorial::FormatVersion}, {"kind", "evolver-tutorial"}, {"id", "tutorial"},
            {"title", ""}, {"modules", QJsonArray()}, {"library", QJsonObject()}};
}

// What the kind fixes. The rest is left to the author.
QJsonObject newStep(const QString &kind)
{
    QJsonObject o{{"kind", kind}, {"title", ""}, {"text", ""}};
    if (kind == "quiz") o.insert("quiz", quizAs({}, "single"));
    if (kind == "try") o.insert("try", QJsonObject());
    if (kind == "blank" || kind == "repair") {
        o.insert("workspace", "Editor");
        o.insert("complete", "exercise.passed");
        o.insert("exercise", kind == "repair" ? QJsonObject{{"repair", QJsonObject()}} : QJsonObject());
    }
    if (kind == "predict") {
        o.insert("workspace", "Evolve");
        o.insert("complete", "prediction.explained");
        o.insert("predict", QJsonObject{{"value", "total_energy"}});
    }
    if (kind == "challenge") {
        o.insert("complete", "challenge.completed");
        o.insert("challenge", QJsonObject());
    }
    return o;
}

// The kind of a version 1 step, as Tutorial::inferKind.
QString kindOf(const QJsonObject &o)
{
    if (o.contains("exercise")) return o.value("exercise").toObject().contains("repair") ? "repair" : "blank";
    if (o.contains("predict")) return "predict";
    if (o.contains("challenge")) return "challenge";
    return o.value("complete").toString() == "continue" ? "read" : "action";
}

// Expands a lesson's modules as the loader does, but keeps each step's JSON
// and does not need the steps to be valid.
struct Flattener {
    const Tutorial::FileReader &reader;
    const QString lessonPath;
    QHash<QString, QJsonObject> parsed;      // lesson and module files, by path
    QHash<QString, QString> taken;           // a file read, to its name in the draft
    QMap<QString, QByteArray> files;
    QJsonArray order;
    QJsonObject steps;
    QStringList stack;
    QSet<QString> used;                      // entries of the lesson's own library
    QString why;

    Flattener(const Tutorial::FileReader &r, const QString &path) : reader(r), lessonPath(path) {}

    bool fail(const QString &reason)
    {
        if (why.isEmpty()) why = reason;
        return false;
    }

    bool open(const QString &path)
    {
        if (parsed.contains(path)) return true;
        QByteArray bytes;
        const QString name = QFileInfo(path).fileName();
        if (!reader(path, &bytes)) return fail("cannot read " + path);
        QJsonParseError e;
        const auto doc = QJsonDocument::fromJson(bytes, &e);
        if (e.error != QJsonParseError::NoError)
            return fail(QString("%1: invalid JSON at byte %2: %3").arg(name).arg(e.offset).arg(e.errorString()));
        if (!doc.isObject()) return fail(name + ": the file is not a JSON object");
        const auto version = doc.object().value("format_version");
        if (version.toInt() < 1 || version.toInt() > Tutorial::FormatVersion)
            return fail(QString("%1: this build reads format versions 1 to %2").arg(name).arg(Tutorial::FormatVersion));
        parsed.insert(path, doc.object());
        return true;
    }

    // Takes in the file `ref` names and returns its name in the draft.
    QJsonValue take(const QJsonValue &ref, const QString &declaring)
    {
        if (ref.toString().isEmpty()) return ref;
        const QString path = Tutorial::resolvePath(declaring, ref.toString());
        if (taken.contains(path)) return taken.value(path);
        QByteArray bytes;
        if (!reader(path, &bytes)) return ref;
        const QString folder = Tutorial::resolvePath(lessonPath, "x").chopped(1);   // empty for a bare file name
        const bool inside = path.startsWith(folder) && !path.startsWith("../") && !(folder.isEmpty() && QDir::isAbsolutePath(path));
        const QString name = inside ? path.mid(folder.size()) : QFileInfo(path).fileName();
        const auto inUse = [&](const QString &n) {
            if (!n.compare(lessonName, Qt::CaseInsensitive)) return true;
            for (auto it = files.cbegin(); it != files.cend(); ++it)
                if (!it.key().compare(n, Qt::CaseInsensitive)) return true;
            return false;
        };
        const int dot = name.lastIndexOf('.') > name.lastIndexOf('/') ? name.lastIndexOf('.') : name.size();
        QString own = name;
        for (int n = 2; inUse(own); ++n) own = name.left(dot) + "-" + QString::number(n) + name.mid(dot);
        files.insert(own, bytes);
        taken.insert(path, own);
        return own;
    }

    // `skip` is the skip_if of the nearest group that has one. A step has room
    // for one list, so its own wins.
    void addStep(QJsonObject o, const QString &declaring, const QString &instance, const QJsonValue &skip)
    {
        o.remove("id");   // its key in the library
        if (!o.contains("kind")) o.insert("kind", kindOf(o));
        if (!skip.isUndefined() && !o.contains("skip_if")) o.insert("skip_if", skip);
        if (o.value("exercise").isObject()) {
            auto e = o.value("exercise").toObject();
            const auto document = e.value("document");
            if (document.isString() && document.toString() != "detached") e.insert("document", take(document, declaring));
            if (auto repair = e.value("repair").toObject(); repair.value("solved").isString()) {
                repair.insert("solved", take(repair.value("solved"), declaring));
                e.insert("repair", repair);
            }
            o.insert("exercise", e);
        }
        const QString id = uniqueId(steps, instance);
        steps.insert(id, o);
        order.append(id);
    }

    bool expand(const QString &ref, const QString &declaring, const QString &prefix, const QJsonValue &skip)
    {
        const int hash = ref.indexOf('#');
        const QString path = hash < 0 ? declaring : Tutorial::resolvePath(declaring, ref.left(hash));
        const QString id = ref.mid(hash + 1), key = path + "#" + id;
        if (stack.contains(key)) return fail("module \"" + id + "\" refers to itself");
        if (!open(path)) return false;
        const auto entry = parsed.value(path).value("library").toObject().value(id);
        if (!entry.isObject()) return fail("no module \"" + id + "\" in " + QFileInfo(path).fileName());
        if (path == lessonPath) used << id;
        QString instance = prefix.isEmpty() ? id : prefix + "/" + id;
        if (prefix.isEmpty() && groups.contains(instance)) {
            int n = 2;
            while (groups.contains(instance + "~" + QString::number(n))) ++n;
            instance += "~" + QString::number(n);
        }
        groups << instance;
        const auto o = entry.toObject();
        if (!o.contains("steps")) {
            addStep(o, path, instance, skip);
            return true;
        }
        if (!o.value("steps").isArray()) return fail("module \"" + id + "\" has no list of steps");
        const auto inner = o.contains("skip_if") ? o.value("skip_if") : skip;
        stack << key;
        int n = 0;
        for (const auto item : o.value("steps").toArray()) {
            ++n;
            if (item.isString()) {
                if (!expand(item.toString(), path, instance, inner)) return false;
            } else if (item.isObject()) {
                const auto step = item.toObject();
                addStep(step, path, instance + "/" + step.value("id").toString(QString::number(n)), inner);
            } else {
                return fail(QString("module \"%1\": step %2 is not a step").arg(id).arg(n));
            }
        }
        stack.removeLast();
        return true;
    }

    bool run(Draft::State *state)
    {
        if (!open(lessonPath)) return false;
        auto lesson = parsed.value(lessonPath);
        if (lesson.value("kind").toString("evolver-tutorial") != "evolver-tutorial")
            return fail(QFileInfo(lessonPath).fileName() + " is not a tutorial");
        if (lesson.value("practice").isObject()) {
            auto practice = lesson.value("practice").toObject();
            for (const char *key : {"model", "design"})
                if (practice.contains(key)) practice.insert(key, take(practice.value(key), lessonPath));
            if (practice.value("files").isArray()) {
                QJsonArray list;
                for (const auto file : practice.value("files").toArray()) list.append(take(file, lessonPath));
                practice.insert("files", list);
            }
            lesson.insert("practice", practice);
        }
        if (lesson.value("checkpoints").isObject()) {
            auto checkpoints = lesson.value("checkpoints").toObject();
            for (const auto &key : checkpoints.keys()) checkpoints.insert(key, take(checkpoints.value(key), lessonPath));
            lesson.insert("checkpoints", checkpoints);
        }
        const auto modules = lesson.value("modules");
        if (!modules.isUndefined() && !modules.isArray()) return fail("\"modules\" is not a list");
        for (const auto m : modules.toArray()) {
            if (!m.isString()) return fail("\"modules\" holds something other than a module reference");
            if (!expand(m.toString(), lessonPath, QString(), QJsonValue::Undefined)) return false;
        }
        // A module that no step uses is the author's text too: keep it.
        const auto library = lesson.value("library").toObject();
        for (auto it = library.begin(); it != library.end(); ++it)
            if (!used.contains(it.key()) && !steps.contains(it.key())) steps.insert(it.key(), it.value());
        lesson.insert("format_version", Tutorial::FormatVersion);
        lesson.insert("kind", "evolver-tutorial");
        lesson.insert("modules", order);
        lesson.insert("library", steps);
        *state = {lesson, files};
        return true;
    }

    QSet<QString> groups;   // instance names given to references
};

} // namespace

class Draft::Change : public QUndoCommand {
public:
    Change(Draft *draft, const State &after, const QString &text, const QString &key)
        : QUndoCommand(text), draft_(draft), before_(draft->state_), after_(after), key_(key) {}
    void undo() override { draft_->state_ = before_; }
    void redo() override { draft_->state_ = after_; }
    int id() const override { return key_.isEmpty() ? -1 : 1; }
    bool mergeWith(const QUndoCommand *other) override
    {
        const auto *next = static_cast<const Change *>(other);   // only a Change has this id
        if (next->key_ != key_) return false;
        after_ = next->after_;
        if (after_ == before_) setObsolete(true);   // typed and taken back
        return true;
    }

private:
    Draft *draft_;
    State before_, after_;
    QString key_;
};

Draft::Draft() { state_.lesson = emptyLesson(); }

bool Draft::fromLesson(const QString &path, QString *why, const Tutorial::FileReader &reader)
{
    Flattener f(reader, QDir::cleanPath(path));
    State state;
    if (!f.run(&state)) {
        if (why) *why = f.why;
        return false;
    }
    undo_.clear();
    state_ = state;
    return true;
}

QByteArray Draft::toJson() const { return QJsonDocument(state_.lesson).toJson(QJsonDocument::Indented); }

int Draft::stepCount() const { return state_.lesson.value("modules").toArray().size(); }

QString Draft::stepId(int step) const { return state_.lesson.value("modules").toArray().at(step).toString(); }

int Draft::stepIndex(const QString &id) const
{
    const auto order = state_.lesson.value("modules").toArray();
    for (int i = 0; i < order.size(); ++i)
        if (order.at(i).toString() == id) return i;
    return -1;
}

QJsonObject Draft::step(int step) const
{
    return state_.lesson.value("library").toObject().value(stepId(step)).toObject();
}

bool Draft::apply(const State &after, const QString &text, const QString &mergeKey)
{
    if (after == state_) return false;
    undo_.push(new Change(this, after, text, mergeKey));
    return true;
}

int Draft::insertStep(const QString &baseId, const QJsonObject &step, int at, const QString &text)
{
    auto after = state_;
    auto order = after.lesson.value("modules").toArray();
    auto library = after.lesson.value("library").toObject();
    const QString id = uniqueId(library, baseId);
    if (at < 0 || at > order.size()) at = order.size();
    order.insert(at, id);
    library.insert(id, step);
    after.lesson.insert("modules", order);
    after.lesson.insert("library", library);
    return apply(after, text) ? at : -1;
}

int Draft::addStep(const QString &kind, int at)
{
    return Tutorial::stepKinds().contains(kind) ? insertStep(kind, newStep(kind), at, "Add step") : -1;
}

int Draft::duplicateStep(int from)
{
    if (from < 0 || from >= stepCount()) return -1;
    static const QRegularExpression number("-\\d+$");
    return insertStep(stepId(from).remove(number), step(from), from + 1, "Duplicate step");
}

int Draft::moveStep(int from, int to)
{
    if (from < 0 || from >= stepCount() || to < 0 || to >= stepCount() || from == to) return -1;
    auto after = state_;
    auto order = after.lesson.value("modules").toArray();
    const auto id = order.takeAt(from);
    order.insert(to, id);
    after.lesson.insert("modules", order);
    return apply(after, "Move step") ? to : -1;
}

bool Draft::removeStep(int at)
{
    if (at < 0 || at >= stepCount()) return false;
    auto after = state_;
    auto order = after.lesson.value("modules").toArray();
    auto library = after.lesson.value("library").toObject();
    library.remove(order.takeAt(at).toString());
    after.lesson.insert("modules", order);
    after.lesson.insert("library", library);
    return apply(after, "Remove step");
}

bool Draft::setField(int at, const QString &path, const QJsonValue &value)
{
    if (at < 0 || at >= stepCount()) return false;
    auto o = step(at);
    bool typing = false;
    if (!setPath(&o, path, value, &typing)) return false;
    if (path == "text") o.remove("recorded");   // the author has edited it
    auto after = state_;
    auto library = after.lesson.value("library").toObject();
    library.insert(stepId(at), o);
    after.lesson.insert("library", library);
    return apply(after, "Edit step", typing ? stepId(at) + "\n" + path : QString());
}

bool Draft::setLessonField(const QString &path, const QJsonValue &value)
{
    const auto parts = parsePath(path);
    if (parts.isEmpty() || QStringList{"modules", "library", "format_version", "kind"}.contains(parts.first().key)) return false;
    auto after = state_;
    bool typing = false;
    if (!setPath(&after.lesson, path, value, &typing)) return false;
    return apply(after, "Edit tutorial", typing ? "\n" + path : QString());
}

bool Draft::addFile(const QString &path, const QByteArray &bytes)
{
    const QString name = QDir::cleanPath(path);
    if (path.isEmpty() || name.startsWith('/') || name.contains(':') || name == "." || name == ".." || name.startsWith("../")
        || !name.compare(lessonName, Qt::CaseInsensitive))
        return false;
    auto after = state_;
    after.files.insert(name, bytes);
    return apply(after, "Add file");
}

QList<Tutorial::Diagnostic> Draft::check() const
{
    const Tutorial::FileReader reader = [this](const QString &path, QByteArray *bytes) {
        if (!path.startsWith(root)) return false;
        const QString name = path.mid(root.size());
        if (name == lessonName) {
            *bytes = toJson();
            return true;
        }
        const auto it = state_.files.constFind(name);
        if (it == state_.files.constEnd()) return false;
        *bytes = *it;
        return true;
    };
    QList<Tutorial::Diagnostic> found;
    Tutorial::load(root + lessonName, &found, reader);
    for (auto &d : found) {
        d.file = lessonName;
        if (d.step.isEmpty()) d.step = d.module;   // a module is one step here
        d.message.replace(root, QString());
    }
    return found;
}

} // namespace Learn
