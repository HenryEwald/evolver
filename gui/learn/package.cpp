// D-297 Task 38: the shared tutorial file (see package.h).
#include "learn/package.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>

namespace Learn {

namespace {

const QString lessonName = QStringLiteral("lesson.json");

Tutorial::FileReader memory(const QByteArray &lesson, const QMap<QString, QByteArray> &files)
{
    return [lesson, files](const QString &path, QByteArray *bytes) {
        if (path == lessonName) {
            *bytes = lesson;
            return true;
        }
        const auto it = files.constFind(path);
        if (it == files.constEnd()) return false;
        *bytes = *it;
        return true;
    };
}

QString sha256(const QByteArray &bytes)
{
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

QString typeProblem(const QString &path)
{
    // Data files such as a research project's may be JSON; the lesson's own name stays its own.
    if (!path.section('/', -1).compare(lessonName, Qt::CaseInsensitive)) return "the name " + lessonName + " belongs to the tutorial itself";
    for (const auto &type : Package::fileTypes())
        if (path.endsWith(type, Qt::CaseInsensitive)) return QString();
    return "this type of file cannot be in a shared tutorial (allowed: " + Package::fileTypes().join(' ') + ")";
}

bool isScript(const QString &path)
{
    for (const char *type : {".fe", ".dmp", ".cmd"})
        if (path.endsWith(QLatin1String(type), Qt::CaseInsensitive)) return true;
    return false;
}

QString tooLarge() { return QString("larger than %1 MB").arg(Package::MaxBytes / (1024 * 1024)); }

} // namespace

QMap<QString, QByteArray> usedFiles(const Draft &draft)
{
    Draft copy;
    copy.fromLesson(lessonName, nullptr, memory(draft.toJson(), draft.files()));
    return copy.files();
}

QString pathProblem(const QString &path)
{
    // COM and LPT also take the superscript digits 1 to 3.
    static const QRegularExpression reserved(
        QString::fromUtf8("^(con|prn|aux|nul|conin\\$|conout\\$|(com|lpt)[0-9\u00b9\u00b2\u00b3])\\s*(\\..*)?$"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression forbidden("[\\x00-\\x1f\\x7f<>:\"\\\\|?*]");
    if (path.isEmpty()) return "a file has no name";
    if (path.size() > 180) return "the path is too long";
    if (path.startsWith('/')) return "the path must be relative";
    if (path.contains(forbidden)) return "the path has a drive letter or a character that Windows does not allow";
    for (const auto &part : path.split('/')) {
        if (part == "..") return "the path leaves the tutorial's folder";
        if (part.isEmpty() || part.endsWith('.') || part.endsWith(' ')) return "the path has a part that Windows does not allow";
        if (reserved.match(part).hasMatch()) return "\"" + part + "\" is a reserved Windows name";
    }
    return QString();
}

// Reads comments and strings as kblex() in src/lexyy.c does, byte by byte: a
// difference would let a command hide behind a quote. The engine also takes the
// Windows curly quotes, and a digit ends before a word ("5system" is two tokens).
QStringList outsideCommands(const QByteArray &s)
{
    QStringList found;
    QSet<QString> seen;
    int line = 1;
    const auto add = [&](const QString &what) {
        if (seen.contains(what)) return;   // the first place is enough
        seen << what;
        found << QString("%1 (line %2)").arg(what).arg(line);
    };
    const qsizetype n = s.size();
    const auto at = [&](qsizetype i) -> uchar { return i < n ? uchar(s[i]) : 0; };
    const auto letter = [](uchar c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
    const auto newline = [&](qsizetype i) { return at(i) == '\n' || (at(i) == '\r' && at(i + 1) != '\n'); };
    for (qsizetype i = 0; i < n; ++i) {
        const uchar c = at(i);
        if (newline(i)) {
            ++line;
        } else if (c == '/' && at(i + 1) == '/') {
            while (i + 1 < n && at(i + 1) != '\n' && at(i + 1) != '\r' && at(i + 1) != 0) ++i;
        } else if (c == '/' && at(i + 1) == '*') {
            for (i += 2; i < n && !(at(i) == '*' && at(i + 1) == '/'); ++i) line += newline(i);
            ++i;
        } else if (c == '"' || c == 0x93) {
            const auto start = ++i;
            for (; i < n && !((at(i) == '"' || at(i) == 0x94) && (i == start || at(i - 1) != '\\')); ++i) line += newline(i);
        } else if ((c == '\'' || c == 0x91) && (at(i + 2) == '\'' || at(i + 2) == 0x92) && !newline(i + 1)) {
            i += 2;   // one quoted letter, which may be a quote
        } else if (c == '|') {
            if (at(i + 1) == '|') ++i;   // or
            else add("a pipe");
        } else if (letter(c)) {
            const auto start = i;
            while (letter(at(i + 1)) || (at(i + 1) >= '0' && at(i + 1) <= '9')) ++i;
            const auto word = QString::fromLatin1(s.mid(start, i + 1 - start)).toLower();
            if (word == "system" || word == "exec" || word == "parallel_exec" || word == "geompipe") add(word);
        }
    }
    return found;
}

namespace {

// Every text in a JSON value, one on each line.
void texts(const QJsonValue &value, QString *out)
{
    if (value.isString()) *out += value.toString() + '\n';
    else if (value.isArray()) for (const auto item : value.toArray()) texts(item, out);
    else if (value.isObject()) for (const auto item : value.toObject()) texts(item, out);
}

QString personal(const QString &text, bool binary, const QStringList &names, bool lines)
{
    // Binary data has short strings that look like a path by chance.
    static const QRegularExpression windows(R"((?<![A-Za-z0-9])[A-Za-z]:[\\/]+[\w$.~-]{2,}[^\s"'<>|*?;]*)"),
        windowsLong(R"((?<![A-Za-z0-9])[A-Za-z]:[\\/]+[A-Za-z0-9$._~-]{5,})"),
        network(R"((?<![\\\w:])\\{2,4}[A-Za-z0-9][\w.-]*\\+[\w$.-]+)"),
        unix(R"((?<![\w.:/~-])/(?:home|Users|mnt|media|Volumes)/[^\s"'<>|*?;]+)");
    QStringList found;
    const auto look = [&](const QRegularExpression &pattern) {
        const auto m = pattern.match(text);
        if (!m.hasMatch()) return;
        found << m.captured().left(80) + (lines && !binary ? QString(" (line %1)").arg(QStringView(text).left(m.capturedStart()).count('\n') + 1) : QString());
    };
    if (binary) look(windowsLong);
    else for (const auto *p : {&windows, &network, &unix}) look(*p);
    for (const auto &name : names)
        look(QRegularExpression("(?<![\\p{L}\\p{N}])" + QRegularExpression::escape(name) + "(?![\\p{L}\\p{N}])",
                                QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption));
    return found.join(", ");
}

} // namespace

QStringList personalDetails(const Draft &draft, const QStringList &names)
{
    QStringList found;
    QString own;
    texts(draft.lesson(), &own);
    if (const auto what = personal(own, false, names, false); !what.isEmpty()) found << "The tutorial's text: " + what;
    const auto files = usedFiles(draft);
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        const bool binary = it->contains('\0');
        QString what = personal(it.key(), false, names, false);
        if (what.isEmpty()) what = personal(binary ? QString::fromLatin1(*it) : QString::fromUtf8(*it), binary, names, true);
        if (!what.isEmpty()) found << it.key() + ": " + what;
    }
    return found;
}

QStringList userNames()
{
    QStringList names;
    for (const auto &name : {qEnvironmentVariable("USERNAME"), qEnvironmentVariable("USER"), QDir::home().dirName()})
        if (name.size() >= 3 && !names.contains(name, Qt::CaseInsensitive)) names << name;
    return names;
}

namespace Package {

const QStringList &fileTypes()
{
    static const QStringList l = {".fe", ".dmp", ".evfd", ".stl", ".step", ".stp", ".iges", ".igs", ".csv", ".png", ".cmd", ".json"};
    return l;
}

QByteArray write(const Draft &draft, QStringList *problems)
{
    QStringList why;
    for (const auto &d : draft.check()) why << d.text();
    const auto used = usedFiles(draft);
    if (used.size() > MaxFiles) why << QString("the tutorial uses %1 files; %2 is the most").arg(used.size()).arg(MaxFiles);
    QJsonArray files;
    qint64 total = 0;
    QSet<QString> names;
    for (auto it = used.cbegin(); it != used.cend(); ++it) {
        QString bad = pathProblem(it.key());
        if (bad.isEmpty()) bad = typeProblem(it.key());
        if (bad.isEmpty() && names.contains(it.key().toLower())) bad = "two files have this name";
        names << it.key().toLower();
        if (!bad.isEmpty()) why << it.key() + ": " + bad;
        total += it->size();
        if (!why.isEmpty() || total > MaxBytes) continue;
        files.append(QJsonObject{{"path", it.key()}, {"size", it->size()}, {"sha256", sha256(*it)},
                                 {"data", QString::fromLatin1(it->toBase64())}});
    }
    QByteArray bytes;
    if (why.isEmpty() && total <= MaxBytes)
        bytes = QJsonDocument(QJsonObject{{"format", "evtutorial"}, {"version", Version}, {"lesson", draft.lesson()}, {"files", files}}).toJson();
    if (total > MaxBytes || bytes.size() > MaxBytes) {
        why << "the shared file would be " + tooLarge();
        bytes.clear();
    }
    if (problems) *problems = why;
    return bytes;
}

bool read(const QByteArray &bytes, Draft *draft, QStringList *problems, QStringList *warnings)
{
    QStringList why, warn;
    const auto finish = [&] {
        if (problems) *problems = why;
        if (warnings) *warnings = why.isEmpty() ? warn : QStringList();
        return why.isEmpty();
    };
    const auto refuse = [&](const QString &reason) {
        why << reason;
        return finish();
    };
    if (bytes.size() > MaxBytes) return refuse("the file is " + tooLarge());
    QJsonParseError e;
    const auto doc = QJsonDocument::fromJson(bytes, &e);
    if (e.error != QJsonParseError::NoError)
        return refuse(QString("the file is damaged or incomplete: invalid JSON at byte %1: %2").arg(e.offset).arg(e.errorString()));
    const auto top = doc.object();
    if (top.value("format").toString() != "evtutorial") return refuse("this is not a shared tutorial");
    const auto version = top.value("version");
    if (version.toInt() > Version) return refuse("the tutorial was made with a newer version of this program");
    if (version.toInt() != Version) return refuse("the format version is missing or wrong");
    if (!top.value("lesson").isObject()) return refuse("the file holds no tutorial");
    if (!top.value("files").isArray()) return refuse("the list of files is missing");
    const auto list = top.value("files").toArray();
    if (list.size() > MaxFiles) return refuse(QString("the tutorial has %1 files; %2 is the most").arg(list.size()).arg(MaxFiles));

    QMap<QString, QByteArray> files;
    QSet<QString> names, folders;   // in lower case, as Windows compares them
    for (const auto item : list) {
        const auto o = item.toObject();
        const QString path = o.value("path").toString(), lower = path.toLower();
        QString bad = pathProblem(path);
        if (bad.isEmpty()) bad = typeProblem(path);
        if (bad.isEmpty() && names.contains(lower)) bad = "two files have this name";
        QByteArray data;
        if (bad.isEmpty()) {
            const auto decoded = QByteArray::fromBase64Encoding(o.value("data").toString().toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
            data = decoded.decoded;
            if (!o.value("data").isString() || !decoded) bad = "the data is damaged";
            else if (o.value("size").toInteger(-1) != data.size()) bad = "the size is wrong";
            else if (o.value("sha256").toString().toLower() != sha256(data)) bad = "the checksum is wrong";
        }
        if (!bad.isEmpty()) {
            why << (path.isEmpty() ? bad : path + ": " + bad);
            continue;
        }
        names << lower;
        for (auto slash = lower.indexOf('/'); slash >= 0; slash = lower.indexOf('/', slash + 1)) folders << lower.left(slash);
        files.insert(path, data);
    }
    for (auto it = files.cbegin(); it != files.cend(); ++it)
        if (folders.contains(it.key().toLower())) why << it.key() + ": a file and a folder have this name";
    if (!why.isEmpty()) return finish();

    // The loader sees only the files in the package, so a lesson that names one
    // anywhere else is refused here.
    const auto reader = memory(QJsonDocument(top.value("lesson").toObject()).toJson(), files);
    Draft found;
    QString reason;
    if (!found.fromLesson(lessonName, &reason, reader)) return refuse(reason);
    for (const auto &d : found.check()) why << d.text();
    if (!why.isEmpty()) return finish();
    const auto kept = found.files();
    for (auto it = kept.cbegin(); it != kept.cend(); ++it) {
        if (!isScript(it.key())) continue;
        const auto commands = outsideCommands(*it);
        if (!commands.isEmpty()) warn << it.key() + " can run other programs: " + commands.join(", ");
    }
    draft->fromLesson(lessonName, nullptr, reader);
    return finish();
}

} // namespace Package

} // namespace Learn
