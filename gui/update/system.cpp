#include "system.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QLockFile>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QTemporaryFile>
#include <algorithm>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#endif

namespace Update {
namespace {
const QString uninstallKey = QStringLiteral("SOFTWARE/Microsoft/Windows/CurrentVersion/Uninstall/{7AADD921-AAD7-4914-91CA-7CCB4217D0DB}_is1");
const QString runOnceKey = QStringLiteral("HKEY_CURRENT_USER\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\RunOnce");
const QString runOnceName = QStringLiteral("SurfaceEvolverUpdate");

bool samePath(const QString &a, const QString &b)
{
    return !a.isEmpty() && QDir::cleanPath(QDir::fromNativeSeparators(a)).compare(QDir::cleanPath(QDir::fromNativeSeparators(b)), Qt::CaseInsensitive) == 0;
}
QString registryRoot(const QString &install)
{
    for (const auto &hive : {QStringLiteral("HKEY_CURRENT_USER/"), QStringLiteral("HKEY_LOCAL_MACHINE/")}) {
        const QString root = QString(hive + uninstallKey).replace('/', '\\');
        if (samePath(QSettings(root, QSettings::NativeFormat).value("InstallLocation").toString(), install)) return root;
    }
    return {};
}
QString friendly(const QString &file)
{
    const auto name = file.toLower();
    if (name == "evolver-gui.exe") return "a Surface Evolver window";
    if (name == "evolver-mcp.exe") return "the agent server";
    if (name == "evolver-engine.exe") return "a Surface Evolver engine";
    if (name == "evolver.exe") return "the Surface Evolver command line";
    return file;
}
} // namespace

QString Holder::text() const
{
    return program.left(1).toUpper() + program.mid(1) + (startedBy.isEmpty() ? QString() : ", started by " + startedBy) +
           QString(" (process %1)").arg(pid);
}

QList<Holder> holders(const QString &install, qint64 except)
{
    QList<Holder> found;
#ifdef Q_OS_WIN
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return found;
    struct Entry { qint64 parent; QString file; };
    QHash<qint64, Entry> all;
    PROCESSENTRY32W entry;
    entry.dwSize = sizeof entry;
    for (BOOL ok = Process32FirstW(snapshot, &entry); ok; ok = Process32NextW(snapshot, &entry))
        all.insert(entry.th32ProcessID, {entry.th32ParentProcessID, QString::fromWCharArray(entry.szExeFile)});
    CloseHandle(snapshot);
    // A junction or a short name leads to the same folder.
    const auto canonical = QFileInfo(install).canonicalFilePath();
    const auto folder = (canonical.isEmpty() ? QDir::cleanPath(install) : canonical) + '/';
    for (auto it = all.cbegin(); it != all.cend(); ++it) {
        if (it.key() == except || it.key() == QCoreApplication::applicationPid()) continue;
        const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, DWORD(it.key()));
        if (!process) continue;
        wchar_t path[32768];
        DWORD length = DWORD(std::size(path));
        const bool known = QueryFullProcessImageNameW(process, 0, path, &length);
        CloseHandle(process);
        if (!known) continue;
        const auto image = QDir::fromNativeSeparators(QString::fromWCharArray(path, int(length)));
        if (!image.startsWith(folder, Qt::CaseInsensitive)) continue;
        // An engine closes with the window that owns it.
        if (except && it->parent == except) continue;
        const auto parent = all.value(it->parent).file;
        const bool telling = !parent.isEmpty() && parent.compare("explorer.exe", Qt::CaseInsensitive) != 0;
        found.append({it.key(), friendly(it->file), telling ? parent : QString()});
    }
    std::sort(found.begin(), found.end(), [](const Holder &a, const Holder &b) { return a.pid < b.pid; });
#else
    Q_UNUSED(install) Q_UNUSED(except)
#endif
    return found;
}

std::unique_ptr<QLockFile> updaterLock()
{
    auto lock = std::make_unique<QLockFile>(QDir::temp().filePath("SurfaceEvolver-updater.lock"));
    lock->setStaleLockTime(0);
    return lock;
}

bool shuttingDown()
{
#ifdef Q_OS_WIN
    return GetSystemMetrics(SM_SHUTTINGDOWN);
#else
    return false;
#endif
}

bool writable(const QString &folder)
{
    QTemporaryFile probe(QDir(folder).filePath(".evolver-write-probe-XXXXXX"));   // ACLs, unlike QFileInfo
    return probe.open();
}

bool elevated()
{
#ifdef Q_OS_WIN
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_ELEVATION elevation{};
    DWORD size = 0;
    const bool ok = GetTokenInformation(token, TokenElevation, &elevation, sizeof elevation, &size);
    CloseHandle(token);
    return ok && elevation.TokenIsElevated;
#else
    return false;
#endif
}

bool waitForExit(qint64 pid, int milliseconds)
{
#ifdef Q_OS_WIN
    const HANDLE process = pid > 0 ? OpenProcess(SYNCHRONIZE, FALSE, DWORD(pid)) : nullptr;
    if (!process) return true;
    const bool ended = WaitForSingleObject(process, DWORD(milliseconds)) == WAIT_OBJECT_0;
    CloseHandle(process);
    return ended;
#else
    Q_UNUSED(pid) Q_UNUSED(milliseconds)
    return true;
#endif
}

Start startElevated(const QString &program, const QStringList &arguments)
{
#ifdef Q_OS_WIN
    // Arguments here are options, numbers and folders; a folder cannot hold a quote.
    QStringList quoted;
    for (auto argument : arguments) {
        while (argument.endsWith('\\')) argument.chop(1);
        quoted << '"' + argument + '"';
    }
    const auto line = quoted.join(' ').toStdWString(), file = QDir::toNativeSeparators(program).toStdWString();
    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof info;
    info.fMask = SEE_MASK_NOASYNC;
    info.lpVerb = L"runas";
    info.lpFile = file.c_str();
    info.lpParameters = line.c_str();
    info.nShow = SW_SHOWNORMAL;
    if (ShellExecuteExW(&info)) return Start::Started;
    return GetLastError() == ERROR_CANCELLED ? Start::Declined : Start::Failed;
#else
    Q_UNUSED(program) Q_UNUSED(arguments)
    return Start::Failed;
#endif
}

bool startNormally(const QString &program)
{
    const QFileInfo info(program);
    if (!elevated()) return QProcess::startDetached(program, {}, info.absolutePath());
    // Explorer runs without administrator rights and hands them on to no one.
    return QProcess::startDetached(qEnvironmentVariable("WINDIR", "C:\\Windows") + "\\explorer.exe", {QDir::toNativeSeparators(program)});
}

bool registered(const QString &install) { return !registryRoot(install).isEmpty(); }

void registerVersion(const QString &install, const QString &version)
{
    const auto root = registryRoot(install);
    if (root.isEmpty()) return;
    QSettings entry(root, QSettings::NativeFormat);
    const auto base = version.section('-', 0, 0);
    if (base.isEmpty() || entry.value("DisplayVersion").toString() == base) return;
    entry.setValue("DisplayVersion", base);
    entry.setValue("DisplayName", "Surface Evolver " + base);
}

void armRecovery(const QString &install, const QString &program)
{
    // Windows runs no RunOnce entry longer than 260 characters.
    const auto command = QString("\"%1\" --recover-update \"%2\"").arg(QDir::toNativeSeparators(program), QDir::toNativeSeparators(install));
    if (registered(install) && command.size() <= 260) QSettings(runOnceKey, QSettings::NativeFormat).setValue(runOnceName, command);
}
void disarmRecovery(const QString &install)
{
    if (!registered(install)) return;
    QSettings once(runOnceKey, QSettings::NativeFormat);
    if (once.contains(runOnceName)) once.remove(runOnceName);
}

} // namespace Update
