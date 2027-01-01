#pragma once
// SE-FIT E1 (D-EXP-2): the live reader and the Results dock "Export STL" tab.
//
// The Results dock form is rebuilt on every render (designpanels.cpp), so the
// export state lives in one persistent controller (a QObject child of Shell)
// and the tab is a view rebuilt from it. The controller pages vertices and
// facets of the current revision through Engine::queryElements, one bounded
// page at a time at a ready boundary, and hands them to the pure StlExport
// core. Coordinates are the engine's decimal strings, never display buffers.
#include "stlexport.h"
#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <functional>
#include <memory>

class Shell;
class Engine;
class QWidget;
class QTemporaryDir;
namespace Mcp { class HeadlessWorkspace; class Policy; }

class StlExportController : public QObject
{
    Q_OBJECT
public:
    // The Shell's controller, created on first use.
    static StlExportController *of(Shell *shell);
    explicit StlExportController(Shell *shell);
    ~StlExportController() override;

    enum class Phase { Empty, Reading, Ready, Failed };
    Phase phase() const { return state; }
    const StlExport::Source &source() const { return src; }
    const StlExport::Plan &plan() const { return planned; }
    const StlExport::Options &options() const { return opts; }
    bool acknowledged() const { return ack; }
    QString status() const { return message; }
    int pagesRead() const { return pages; }
    // FIX-480: whole-window refreshes that this read caused or met, and its time.
    int refreshesWhileReading() const { return publishedWhileReading; }
    qint64 readMilliseconds() const { return readTook; }

    // Reads the current revision of the loaded model. Refused (with the
    // reason in status()) when no model is loaded.
    bool read();
    // Reads a saved mesh (.dmp or .fe) in a separate sandboxed headless
    // engine, so the live engine and document are never touched. The file's
    // SHA-256 is the retained identity; Save refuses when the file changed.
    bool readRetained(const QString &path);
    // Saved-mesh reader workspaces not yet destroyed (their engines are
    // shut down and the workspace deleted after each read).
    int readerEngines() const { return readersAlive; }
    QString retainedPath() const { return src.kind == "retained" ? retainedFile : QString(); }
    // Stops a read in progress; the previous preview, if any, is dropped.
    void cancel();
    void setOptions(const StlExport::Options &options);
    void setAcknowledged(bool on);

    StlExport::Identity identity() const;
    QString staleReason() const;
    // Why Save is unavailable now; empty when a save may proceed.
    QString saveBlocked() const;
    // Writes path (no dialog). False with why set when refused or failed;
    // a refused or failed write leaves the destination as it was.
    bool saveTo(const QString &path, QString *why);
    // The Save STL... button: asks choosePath, then saveTo.
    void saveInteractive();
    QString suggestedPath() const;

    // Route and test hooks. choosePath returns an empty string on cancel.
    std::function<QString(const QString &suggested)> choosePath;
    StlExport::Writer writer;
    // "Saved mesh..." source: returns the chosen file, empty on cancel.
    std::function<QString()> chooseMesh;

    QWidget *buildView();
    // SE-FIT Screen 12 (D-EXP-5): while a built Export STL page is visible and
    // the plan is writable, the viewport draws the plan instead of the live
    // surface; hiding the page, a failed plan or a cleared preview restores it.
    bool previewShown() const { return previewOn; }
    void updatePreview();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

signals:
    void changed();

private:
    void published();          // Shell::exportStateChanged
    void pump();
    void finishRead(const QString &problem);
    void replan();
    QString waitReason() const;
    void receivePage(const QJsonObject &page);
    void pumpRetained();
    void retainedState(const QJsonObject &values, const QString &error);
    void retainedPage(const QJsonObject &page, const QString &error);
    void closeRetained();
    StlExport::Identity retainedIdentity(bool fresh) const;

    QPointer<Shell> shell;
    QPointer<QWidget> view;    // the most recently built page
    bool previewOn = false;
    QPointer<Engine> readEngine;
    Phase state = Phase::Empty;
    StlExport::Source src, reading;
    StlExport::Plan planned;
    StlExport::Options opts;
    bool ack = false;
    QString message;
    QString pageType;          // "vertex" or "facet" while reading
    StlExport::ElementWalk walk;
    quint64 request = 0;
    QElapsedTimer shownProgress;
    quint64 attempt = 0;       // increments per read; stale timers check it
    int pages = 0, waits = 0;
    qint64 readTook = 0;
    QElapsedTimer readClock;
    int publishedWhileReading = 0;   // window refreshes during this read
    QString modelKey;          // label#generation of the last completed read
    // Retained-mesh reader: a disposable headless engine in a scratch folder.
    Mcp::HeadlessWorkspace *headless = nullptr;
    std::shared_ptr<Mcp::Policy> policy;
    std::shared_ptr<QTemporaryDir> scratch;
    QString retainedFile, readingFile;
    qint64 expectedFacets = -1;
    int readersAlive = 0;
    struct ShaCache { qint64 size = -1; qint64 modified = 0; QByteArray sha; };
    mutable ShaCache shaCache;
};
