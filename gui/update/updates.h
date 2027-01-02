#pragma once
// D-314: finds, downloads and prepares new versions while the program runs,
// and hands the installation to the updater when the program closes.
#include "../github.h"
#include <QElapsedTimer>
#include <QFile>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>
#include <atomic>
#include <functional>
#include <memory>
#include <thread>

class QAction;
class QLockFile;
class QMenu;
class QNetworkReply;
class Shell;

namespace Update {

class Updates : public QObject {
    Q_OBJECT
public:
    enum State { Idle, Checking, UpToDate, CheckFailed, Available, Downloading, Unpacking, Ready, DownloadFailed };
    // Everything a test replaces.
    struct Place {
        QString site, feed;       // the release site and its JSON list
        QString folder;           // downloads and staged versions
        QString install;          // empty when this copy cannot update itself
        QString version;          // the running one
        int retryMs = 4000;
        static Place real();
    };
    struct Launch { QString program; QStringList arguments; bool elevate = false; };

    Updates(QMenu *help, Shell &shell);
    ~Updates() override;
    void setPlace(const Place &place);
    const Place &place() const { return where; }

    State state() const { return now; }
    const GitHub::Release &release() const { return found; }
    QString error() const { return why; }
    double progress() const { return part; }          // of the download or the unpacking
    qint64 received() const { return have; }
    bool waitingForOther() const { return other; }     // another window downloads
    bool installable() const { return !where.install.isEmpty(); }
    // Programs that keep the installation in use, apart from this window.
    QStringList blockers() const;
    bool engineBusy() const;

    void check(bool manual);
    void download();
    void cancelDownload();
    void skip();
    bool restartAndUpdate();                           // false while something blocks it
    bool onClose() const;
    void setOnClose(bool on);
    bool restorePrevious();
    QString restorable() const;
    void showPanel();
    // What closing the program now would start (verification).
    std::function<void(const Launch &)> launcher;
    void leave();                                      // the program is closing

signals:
    void changed();

private:
    Shell &shell;
    Place where;
    QNetworkAccessManager network;
    QTimer daily, waiting;
    State now = Idle;
    GitHub::Release found;
    QString why;
    double part = 0;
    qint64 have = 0;
    int tries = 0;
    bool other = false, restartWanted = false, restoreWanted = false, left = false;
    QNetworkReply *reply = nullptr;
    std::unique_ptr<QFile> file;
    std::unique_ptr<QLockFile> lock;
    std::thread worker;
    std::atomic<bool> stop{false};

    void become(State state, const QString &error = {});
    QNetworkReply *get(const QUrl &url, qint64 from = 0);
    QString versionFolder(const QString &version) const;
    QString stage() const { return versionFolder(found.version()) + "/stage"; }
    bool takeReady();                                  // an update prepared earlier
    void forgetOld();
    void fetch();
    void fetched();
    void prepare();
    void join();
};

void addActions(QMenu *help, QWidget *window);
// Before the main window: an interrupted update is undone first. False when
// this start must end (the updater is at work, or starts the program again).
bool mayStart();
// A few seconds into a person's start: this version works, so what was kept
// for the update is not needed any more; shows What's new after an update.
void settled(Shell &shell);
// Where the program was before it restarted for an update; read once.
struct Resume {
    bool present = false;
    int workspace = 0;
    QString model, design, current;
    QStringList files;
};
Resume takeResume();
void restorePlace(Shell &shell, const Resume &resume);

} // namespace Update
