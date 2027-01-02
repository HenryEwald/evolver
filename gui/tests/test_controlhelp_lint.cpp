// D-258 Task 3: lint of the compiled-in control help catalog.
//
// Coverage: every ActionSpec and tutorial target has an entry. References:
// `related` ids, the `manual` file and anchor under doc/, and `sources`
// paths all resolve in the source tree. Completeness: entries of a workspace
// listed in gui/help/complete-workspaces.txt have no TODO and a `short` of
// at most Help::ShortLimit characters. `short` need not equal
// ActionSpec.summary (decision at Task 3: it is its own tooltip text).
#include "unit.h"
#include "actions.h"
#include "help/controlhelp.h"
#include "tutorial/lesson.h"

#include <QFile>
#include <QFileInfo>
#include <QDirIterator>
#include <QHash>
#include <QRegularExpression>
#include <QSet>

namespace {

const QString root = QStringLiteral(EVOLVER_SOURCE_ROOT);

// "n bad: a, b, c ..." for a check name; the first ten offenders only.
QString offenders(const QStringList &bad)
{
    if (bad.isEmpty()) return QString();
    return QString(" (%1 bad: %2%3)").arg(bad.size()).arg(QStringList(bad.mid(0, 10)).join(", "),
                                                         bad.size() > 10 ? " ..." : "");
}

QString readText(const QString &path)
{
    static QHash<QString, QString> cache;
    auto it = cache.find(path);
    if (it != cache.end()) return *it;
    QFile f(path);
    const QString text = f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readAll()) : QString();
    cache.insert(path, text);
    return text;
}

// A source reference with its "#anchor" or ":symbol" removed.
QString sourcePath(const QString &source)
{
    QString path = source.section('#', 0, 0);
    return path.section(':', 0, 0);
}

QStringList completeWorkspaces()
{
    QFile f(root + "/gui/help/complete-workspaces.txt");
    QStringList out;
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return out;
    for (const QString &line : QString::fromUtf8(f.readAll()).split('\n')) {
        const QString w = line.section('#', 0, 0).trimmed();
        if (!w.isEmpty()) out << w;
    }
    return out;
}

// FIX-477, FIX-504: the forms that are not always on screen, with the source
// file that builds each one and the name after "to open the" in `how`.
const QHash<QString, QString> &forms()
{
    static const QHash<QString, QString> list{
        {"gui/ide/renamepreview.cpp", "Rename preview dialog"},
        {"gui/fluid/savereview.cpp", "Review before saving dialog"},
        {"gui/learn/learnwindow.cpp", "Learn window"},
        {"gui/export/stlexportpanel.cpp", "Export STL tab"},
        {"gui/fluid/sweepdialog.cpp", "Sweep dialog"},
        {"gui/fluid/regimepanel.cpp", "Regime map form"},
        {"gui/appearancedialog.cpp", "Appearance dialog"},
        {"gui/bugreport.cpp", "Report a Bug dialog"},
        {"gui/assist/reportdialog.cpp", "Report broken dialog"},
        {"gui/cad/importdialog.cpp", "Import dialog"},
        {"gui/connectdialog.cpp", "Connect an agent dialog"},
        {"gui/consentdialog.cpp", "Automation dialog|Allow agent connection dialog"},
        {"gui/settings/settingswindow.cpp", "Settings window"},
        {"gui/settings/profilemenu.cpp", "Export settings dialog|Manage profiles dialog"},
        {"gui/startup.cpp", "Startup options dialog"},
        {"gui/tutorial/catalogview.cpp", "Tutorial author catalog dialog"},
        {"gui/actionform.cpp", "Operation form|Search actions window"}};
    return list;
}

// Dialog inputs in files that also build controls outside the dialog.
const QHash<QString, QString> &formInputs()
{
    static const QHash<QString, QString> list{
        {"cadSectionField", "Section to sketch dialog"}, {"cadFaceField", "Convert face dialog"},
        {"cadConvertBodyField", "Convert body dialog"}, {"reimportAccept", "Re-import dialog"},
        {"designTemplateList", "New design from template dialog"}, {"helpScope", "Command help dialog"},
        {"helpTopic", "Command help dialog"}, {"helpText", "Command help dialog"}, {"wdTarget", "Working directory dialog"}};
    return list;
}

// Files whose dialogs have no input, or whose entries are for controls outside
// the dialog that they also make (their dialog inputs are in formInputs()).
// A new file with a dialog belongs in forms().
const QSet<QString> &formsWithoutHelp()
{
    static const QSet<QString> list{
        "gui/about.cpp", "gui/assist/agentdrive.cpp", "gui/assist/assisthostimpl.cpp", "gui/cad/cadshell.cpp",
        "gui/cad/facespanel.cpp", "gui/fluid/designpanel.cpp", "gui/fluid/designworkspace.cpp", "gui/help/coveragedialog.cpp",
        "gui/learn/share.cpp", "gui/researchpanel.cpp", "gui/session.cpp", "gui/update/updatepanel.cpp"};
    return list;
}

// The names that a form's source gives to its inputs: setObjectName() after
// `x=new QLineEdit`, or the name that a helper such as `text("Title","name",...)`
// or `check("name",...)` gets. An input with a generated name ("family_"+id) or
// none counts with its helpObject.
QStringList inputNames(const QString &text)
{
    static const QRegularExpression made("\\b(\\w+)\\s*=\\s*new Q(?:LineEdit|ComboBox|SpinBox|DoubleSpinBox|CheckBox|RadioButton|PlainTextEdit|Slider|ListWidget)\\b");
    static const QRegularExpression helper("\\btext\\(\"[^\"]*\"(?:\\+\\w+\\+\"[^\"]*\")?,\\s*\"(\\w+)\"");
    static const QRegularExpression first("\\b(?:check|integer|number|consentCombo|line)\\(\"(\\w+)\"");
    QStringList names;
    for (auto it = made.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        const QString after = text.mid(m.capturedEnd(), 600), variable = m.captured(1);
        const QRegularExpression named("\\b" + variable + "->setObjectName\\((?:\"(\\w+)\"(\\+?)|(\\w+)\\))");
        const auto n = named.match(after);
        const QRegularExpression own("^[^;]*;\\s*" + variable + "->setProperty\\(Help::HelpObjectProperty,\\s*\"(\\w+)\"");
        if (const auto o = own.match(after); o.hasMatch()) { names << o.captured(1); continue; }
        if (!n.captured(3).isEmpty()) continue;   // the helper itself; its calls give the names
        if (n.captured(2).isEmpty()) { names << (n.hasMatch() ? n.captured(1) : "unnamed " + variable); continue; }
        const QRegularExpression shared("\\b" + variable + "->setProperty\\(Help::HelpObjectProperty,\\s*\"(\\w+)\"");
        const auto s = shared.match(after);
        names << (s.hasMatch() ? s.captured(1) : "no helpObject for " + n.captured(1));
    }
    for (auto it = helper.globalMatch(text); it.hasNext();) names << it.next().captured(1);
    for (auto it = first.globalMatch(text); it.hasNext();) names << it.next().captured(1);
    names.removeDuplicates();
    return names;
}

} // namespace

UNIT_SUITE(controlHelpLint)
{
    const QList<Help::Entry> &catalog = Help::catalog();
    u.check(!catalog.isEmpty(), QString("catalog loads (%1 entries)").arg(catalog.size()));
    u.check(QFileInfo::exists(root + "/gui/help/complete-workspaces.txt"), "complete-workspaces.txt exists");

    QStringList bad;
    for (const ActionSpec &a : Actions::all())
        if (!Help::findByObject(a.id)) bad << a.id;
    u.check(bad.isEmpty(), "every ActionSpec id has an entry" + offenders(bad));

    bad.clear();
    for (const Tutorial::TargetInfo &t : Tutorial::targets())
        if (!Help::find(t.id)) bad << t.id;
    u.check(bad.isEmpty(), "every tutorial target id has an entry" + offenders(bad));

    bad.clear();
    for (const Help::Entry &e : catalog)
        for (const QString &r : e.related)
            if (!Help::find(r)) bad << e.id + "->" + r;
    u.check(bad.isEmpty(), "related ids exist" + offenders(bad));

    bad.clear();
    for (const Help::Entry &e : catalog) {
        if (e.manual.isEmpty()) continue;
        const QString file = e.manual.section('#', 0, 0), anchor = e.manual.section('#', 1);
        const QString path = root + "/doc/" + file;
        if (file.isEmpty() || !QFileInfo::exists(path)) { bad << e.id + ":" + e.manual; continue; }
        if (anchor.isEmpty()) continue;
        const QString text = readText(path);
        if (!text.contains(QString("name=\"%1\"").arg(anchor), Qt::CaseInsensitive)
            && !text.contains(QString("id=\"%1\"").arg(anchor), Qt::CaseInsensitive))
            bad << e.id + ":" + e.manual;
    }
    u.check(bad.isEmpty(), "manual files and anchors exist under doc/" + offenders(bad));

    bad.clear();
    for (const Help::Entry &e : catalog)
        for (const QString &s : e.sources)
            if (s != "TODO" && !QFileInfo::exists(root + "/" + sourcePath(s))) bad << e.id + ":" + s;
    u.check(bad.isEmpty(), "sources paths exist" + offenders(bad));

    // FIX-477: how to reach a control that is in a dialog or form.
    bad.clear();
    int inForms = 0;
    for (const Help::Entry &e : catalog)
        for (const QString &s : e.sources) {
            if (!s.contains(':') || !forms().contains(sourcePath(s))) continue;
            ++inForms;
            if (!forms().value(sourcePath(s)).split('|').contains(Help::opens(e))) bad << e.id;
        }
    for (auto it = formInputs().cbegin(); it != formInputs().cend(); ++it) {
        const Help::Entry *e = Help::findByObject(it.key());
        if (!e || Help::opens(*e) != it.value()) bad << it.key();
        else ++inForms;
    }
    u.check(inForms >= 100 && bad.isEmpty(), QString("how of each of %1 controls in a dialog or form starts with the way to open it").arg(inForms)
                + offenders(bad));
    // FIX-504: every input of these forms has an entry.
    bad.clear();
    for (auto it = forms().cbegin(); it != forms().cend(); ++it) {
        const QStringList names = inputNames(readText(root + "/" + it.key()));
        if (names.isEmpty() && it.key() != "gui/learn/learnwindow.cpp") bad << it.key() + " has no input";
        for (const QString &name : names)
            if (!Help::findByObject(name)) bad << name;
        if (it.key().endsWith("sweepdialog.cpp")) u.check(names.size() == 11, "the Sweep dialog has 11 inputs: " + names.join(", "));
        if (it.key().endsWith("regimepanel.cpp")) u.check(names.size() == 14, "the regime map has 14 kinds of input: " + names.join(", "));
    }
    u.check(bad.isEmpty(), "every input of these forms has an entry" + offenders(bad));
    u.check(inputNames("auto a=new QLineEdit;a->setObjectName(\"one\"); auto b=new QCheckBox(t); b->setObjectName(\"two_\"+id);")
                == QStringList({"one", "no helpObject for two_"}), "an input with a generated name needs a helpObject");
    bad.clear();
    QDirIterator files(root + "/gui", {"*.cpp"}, QDir::Files, QDirIterator::Subdirectories);
    static const QRegularExpression dialog("\\bnew QDialog\\b|\\bQDialog \\w+\\(|: QDialog\\(");
    while (files.hasNext()) {
        const QString path = files.next().mid(root.size() + 1);
        if (path.contains("third_party") || path.contains("/tests/") || path.contains("verify")) continue;
        if (readText(root + "/" + path).contains(dialog) && !forms().contains(path) && !formsWithoutHelp().contains(path)) bad << path;
    }
    u.check(bad.isEmpty(), "every file that makes a dialog is known here" + offenders(bad));

    // FIX-497: moving the camera sends nothing, and the catalog repeats the
    // command templates of the actions.
    bad.clear();
    for (const Help::Entry &e : catalog)
        if (e.id != "display.view_matrix" && (e.how + e.command).contains("view_matrix")) bad << e.id;
    u.check(bad.isEmpty(), "no camera control says that it sends view_matrix" + offenders(bad));
    bad.clear();
    for (const ActionSpec &a : Actions::all())
        if (const auto *e = Help::find(a.id); e && !a.commandTemplate.isEmpty() && e->command != a.commandTemplate) bad << a.id;
    u.check(bad.isEmpty(), "the catalog has the command of each action" + offenders(bad));

    const QStringList complete = completeWorkspaces();
    const QSet<QString> valid{"evolve", "design", "editor", "research", "global"};
    bad.clear();
    for (const QString &w : complete) if (!valid.contains(w)) bad << w;
    u.check(bad.isEmpty(), "complete-workspaces.txt names valid workspaces" + offenders(bad));

    bad.clear();
    for (const Help::Entry &e : catalog)
        if (complete.contains(e.workspace)) {
            const QStringList why = Help::incompleteReasons(e);
            if (!why.isEmpty()) bad << e.id + "[" + why.join('/') + "]";
        }
    u.check(bad.isEmpty(), QString("complete workspaces (%1) have no TODO and short <= %2")
                .arg(complete.isEmpty() ? "none" : complete.join(", ")).arg(Help::ShortLimit) + offenders(bad));

    // The completeness rule itself.
    Help::Entry e;
    e.what = "W"; e.shortText = "S"; e.sources = {"doc/single.htm#r"};
    u.check(Help::incompleteReasons(e).isEmpty(), "finished entry is complete");
    e.what = "TODO"; e.how = "TODO later"; e.sources = {"TODO"}; e.shortText = QString(81, 'x');
    u.check(Help::incompleteReasons(e) == QStringList({"what", "how", "sources", "short"}),
            "TODO fields and a long short are incomplete");
    u.check(sourcePath("src/trirevis.c:refine") == "src/trirevis.c"
            && sourcePath("doc/single.htm#r") == "doc/single.htm", "source references strip anchor and symbol");
}
