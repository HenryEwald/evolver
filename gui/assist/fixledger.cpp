// D-258 Task 9: the fix ledger. See fixledger.h and plan section 4.7.
#include "assist/fixledger.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

namespace {

struct Parsed {
    FixEntry entry;
    int number = 0;
    int statusLine = -1, lastLine = -1; // indexes into the file's lines
};

const QStringList kinds{"broken", "unusable", "wrong-doc", "uncatalogued", "crash", "hang",
                        "covered", "small_target", "no_effect", "layout"};

// One line per field: the entry format keeps each field on its own bullet.
QString oneLine(const QString &s) { return s.simplified(); }

QList<Parsed> parse(const QStringList &lines)
{
    static const QRegularExpression heading("^### FIX-(\\d+): (.*)$");
    static const QRegularExpression field("^- ([A-Za-z][A-Za-z ]*):\\s?(.*)$");
    QList<Parsed> out;
    Parsed *cur = nullptr;
    QString *value = nullptr;
    for (int i = 0; i < lines.size(); ++i) {
        const QString &line = lines[i];
        if (line.startsWith('#')) {
            value = nullptr;
            const auto m = heading.match(line);
            if (!m.hasMatch()) { cur = nullptr; continue; }
            out.append(Parsed{});
            cur = &out.last();
            cur->number = m.captured(1).toInt();
            cur->entry.id = "FIX-" + m.captured(1);
            const QString title = m.captured(2);
            const int colon = title.indexOf(": ");
            cur->entry.target = (colon < 0 ? title : title.left(colon)).trimmed();
            cur->lastLine = i;
            continue;
        }
        if (!cur) continue;
        if (line.trimmed().isEmpty()) { value = nullptr; continue; }
        cur->lastLine = i;
        const auto m = field.match(line);
        if (!m.hasMatch()) {
            // An indented line continues the field above it.
            if (value && line.front().isSpace()) *value += ' ' + line.trimmed();
            continue;
        }
        FixEntry &e = cur->entry;
        const QString key = m.captured(1), text = m.captured(2).trimmed();
        value = nullptr;
        if (key == "Date") value = &e.date;
        else if (key == "Build") value = &e.build;
        else if (key == "Build hash") value = &e.buildHash;
        else if (key == "Capture") value = &e.capture;
        else if (key == "Card") value = &e.card;
        else if (key == "Triage") value = &e.triage;
        else if (key == "Repro steps") {
            for (const auto &step : QJsonDocument::fromJson(text.toUtf8()).array())
                if (step.isString()) e.reproSteps.append(step.toString());
        }
        else if (key == "Kind") value = &e.kind;
        else if (key == "Tried") value = &e.tried;
        else if (key == "Observed") value = &e.observed;
        else if (key == "Expected") value = &e.expected;
        else if (key == "Error text") value = &e.errorText;
        else if (key == "Workaround") value = &e.workaround;
        else if (key == "Session") value = &e.session;
        else if (key == "Status") { value = &e.status; cur->statusLine = i; }
        else if (key == "Seen again") { e.seenAgain.append(text); continue; }
        if (value) *value = text;
    }
    for (auto &p : out) {
        p.entry.status = p.entry.status.startsWith("fixed", Qt::CaseInsensitive) ? "fixed" : "open";
        if (p.entry.triage.isEmpty()) p.entry.triage="open";
    }
    return out;
}

bool readLines(const QString &path, QStringList *lines, QString *eol)
{
    QFile f(path);
    *eol = "\n";
    if (!f.exists()) return true;
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QString text = QString::fromUtf8(f.readAll());
    if (text.contains("\r\n")) *eol = "\r\n";
    *lines = text.split('\n');
    for (auto &l : *lines) if (l.endsWith('\r')) l.chop(1);
    return true;
}

// The heading's symptom: the first sentence of the observation.
QString symptom(const QString &observed)
{
    QString s = oneLine(observed);
    const int stop = s.indexOf(". ");
    if (stop > 0) s = s.left(stop);
    if (s.endsWith('.')) s.chop(1);
    return s.size() > 100 ? s.left(97) + "..." : s;
}

} // namespace

FixLedger::FixLedger(QString path) : file(std::move(path)) {}

QList<FixEntry> FixLedger::entries() const
{
    QStringList lines;
    QString eol;
    QList<FixEntry> out;
    if (!readLines(file, &lines, &eol)) return out;
    for (const auto &p : parse(lines)) out.append(p.entry);
    return out;
}

QList<FixEntry> FixLedger::open() const
{
    QList<FixEntry> out;
    for (const auto &e : entries()) if (e.status == "open") out.append(e);
    return out;
}

QList<FixEntry> FixLedger::forSession(const QString &session) const
{
    QList<FixEntry> out;
    for (const auto &e : entries()) {
        bool seen = e.session == session;
        for (const auto &s : e.seenAgain) seen = seen || s.endsWith(", " + session);
        if (seen) out.append(e);
    }
    return out;
}

QString FixLedger::record(FixEntry e, QString *error)
{
    return recordImpl(std::move(e),error,false);
}

QString FixLedger::recordImpl(FixEntry e, QString *error,bool importing)
{
    QString ignored;
    if (!error) error = &ignored;
    error->clear();
    e.target = oneLine(e.target);
    e.observed = oneLine(e.observed);
    e.kind = oneLine(e.kind);
    if (e.target.isEmpty()) { *error = "The entry needs a target (control or tool id)."; return {}; }
    if (e.observed.isEmpty()) { *error = "The entry needs an observation."; return {}; }
    if (!kinds.contains(e.kind)) { *error = "Unknown Kind: " + e.kind; return {}; }
    if (!e.triage.isEmpty() && !QStringList{"unconfirmed","open","reproduced"}.contains(e.triage)) {
        *error = "Triage must be unconfirmed, open or reproduced."; return {};
    }
    if (e.date.isEmpty()) e.date = QDate::currentDate().toString(Qt::ISODate);
    if (e.status.isEmpty()) e.status = "open";
    auto given = [](const QString &s, const QString &fallback) {
        const QString t = oneLine(s);
        return t.isEmpty() ? fallback : t;
    };
    const QString build = given(e.build, "unknown"), session = given(e.session, "unknown");

    if (!QDir().mkpath(QFileInfo(file).absolutePath())) { *error="Cannot create the ledger directory."; return {}; }
    QLockFile lock(file+".lock");
    if (!lock.tryLock(2000)) { *error="Cannot lock the fix ledger " + file + "."; return {}; }
    QStringList lines;
    QString eol;
    if (!readLines(file, &lines, &eol)) { *error = "Cannot read the fix ledger " + file + "."; return {}; }
    const QList<Parsed> parsed = parse(lines);
    QString id;
    int next = 0;
    for (const auto &p : parsed) {
        next = qMax(next, p.number);
        if (importing && p.entry.target==e.target && oneLine(p.entry.observed)==e.observed) return {};
        if (id.isEmpty() && p.entry.status == "open" && p.entry.target == e.target
            && oneLine(p.entry.observed) == e.observed) {
            const int at = p.statusLine >= 0 ? p.statusLine : p.lastLine + 1;
            lines.insert(at, "- Seen again: " + oneLine(e.date) + ", " + build + ", " + session);
            id = p.entry.id;
        }
    }
    if (id.isEmpty()) {
        id = QString("FIX-%1").arg(next + 1, 3, 10, QChar('0'));
        if (lines.isEmpty()) lines = QStringList{"# Fix ledger", "", "## Entries", ""};
        while (!lines.isEmpty() && lines.last().trimmed().isEmpty()) lines.removeLast();
        lines << "" << "### " + id + ": " + e.target + ": " + symptom(e.observed) << ""
              << "- Date: " + oneLine(e.date) << "- Build: " + build << "- Kind: " + e.kind
              << "- Tried: " + given(e.tried, "not given") << "- Observed: " + e.observed
              << "- Expected: " + given(e.expected, "not given");
        if (!oneLine(e.errorText).isEmpty()) lines << "- Error text: " + oneLine(e.errorText);
        lines << "- Workaround: " + given(e.workaround, "none") << "- Session: " + session;
        if (!e.buildHash.isEmpty()) lines << "- Build hash: " + oneLine(e.buildHash);
        if (!e.capture.isEmpty()) lines << "- Capture: " + oneLine(e.capture);
        if (!e.card.isEmpty()) lines << "- Card: " + oneLine(e.card);
        if (!e.reproSteps.isEmpty()) lines << "- Repro steps: " +
            QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(e.reproSteps)).toJson(QJsonDocument::Compact));
        if (!e.triage.isEmpty()) lines << "- Triage: " + e.triage;
        if (importing) for (const auto &seen : e.seenAgain) lines << "- Seen again: " + oneLine(seen);
        lines << "- Status: " + oneLine(e.status) << "";
    }

    QSaveFile out(file);
    if (!out.open(QIODevice::WriteOnly)
        || out.write(lines.join(eol).toUtf8()) < 0 || !out.commit()) {
        *error = "Cannot write the fix ledger " + file + ": " + out.errorString();
        return {};
    }
    return id;
}

int FixLedger::mergeReproduced(const QStringList &sources,QString *error)
{
    error->clear();
    int merged=0;
    for (const auto &source : sources) {
        QStringList lines;
        QString eol;
        if (!QFileInfo(source).isFile() || !readLines(source,&lines,&eol)) {
            *error="Cannot read source ledger " + source + ".";
            return merged;
        }
        for (const auto &p : parse(lines)) {
            if (p.entry.triage!="reproduced" || p.entry.status!="open") continue;
            if (!recordImpl(p.entry,error,true).isEmpty()) ++merged;
            if (!error->isEmpty()) return merged;
        }
    }
    return merged;
}

QString fixLedgerBuildHash()
{
    static const QString hash=[] {
        QFile executable(QCoreApplication::applicationFilePath());
        QCryptographicHash sha(QCryptographicHash::Sha256);
        if (!executable.open(QIODevice::ReadOnly) || !sha.addData(&executable)) return QString();
        return QString::fromLatin1(sha.result().toHex());
    }();
    return hash;
}

QString defaultFixLedgerPath(const QString &from)
{
    QDir dir(from.isEmpty() ? QCoreApplication::applicationDirPath() : from);
    for (;;) {
        if (QFileInfo::exists(dir.filePath("planning/gui/DECISIONS.md")))
            return dir.filePath("planning/gui/fix-ledger.md");
        if (!dir.cdUp()) break;
    }
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/SurfaceEvolver/automation/fix-ledger.md";
}

QString configuredFixLedgerPath()
{
    QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, "SurfaceEvolver", "evolver-gui");
    const QString chosen = settings.value("automation/fixLedger").toString();
    return chosen.isEmpty() ? defaultFixLedgerPath() : chosen;
}

QString fixLedgerBuild()
{
    const QFileInfo exe(QCoreApplication::applicationFilePath());
    return exe.fileName() + " built " + exe.lastModified().date().toString(Qt::ISODate);
}
