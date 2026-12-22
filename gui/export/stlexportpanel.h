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
#include <QObject>
#include <QPointer>
#include <functional>

class Shell;
class Engine;
class QWidget;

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

    // Reads the current revision of the loaded model. Refused (with the
    // reason in status()) when no model is loaded.
    bool read();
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

    QWidget *buildView();

signals:
    void changed();

private:
    void published();          // Shell::exportStateChanged
    void pump();
    void finishRead(const QString &problem);
    void replan();
    bool engineIdle() const;

    QPointer<Shell> shell;
    QPointer<Engine> readEngine;
    Phase state = Phase::Empty;
    StlExport::Source src, reading;
    StlExport::Plan planned;
    StlExport::Options opts;
    bool ack = false;
    QString message;
    QString pageType;          // "vertex" or "facet" while reading
    qint64 offset = 0;
    quint64 request = 0;
    quint64 attempt = 0;       // increments per read; stale timers check it
    int pages = 0, waits = 0;
    QString modelKey;          // label#generation of the last completed read
};
