#pragma once
// D-258 Task 11: the agent overlay (plan section 4.2).
//
// The layer an attached agent points with: a Tutorial::Coach per top-level
// window, with no scrim (ScrimPolicy::None), the agent accent (Theme token
// agentAccent, violet, apart from the tutorial's accent), thin numbered
// rings and callout notes. It never takes input or focus and sends nothing
// to the engine. A lesson's coach may show at the same time; this layer is
// raised above it on every refresh.
//
// Targets: a control help catalog id (gui/help/controls.json), or one of
// the dynamic forms
//   evolve.inspector:KEY   an Inspector row by caption, parameter or object name
//   editor.range:FROM-TO   lines FROM to TO (1-based) of the current Editor document
//   design.feature:NAME    a visible point of the named feature in the Design view
// A target that is not visible resolves to where it lives ("Design >
// Properties") so the agent can say where to look.
//
// Shell clears the overlay on a workspace switch and on Revoke; the agent
// clears it with ui_clear (Task 12) or an `afterMs` delay.
#include <QList>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <functional>

class QWidget;
namespace Help { struct Entry; }
namespace Ide { class FeEditor; }
namespace Tutorial { class Coach; }

namespace Assist {

class AgentOverlay : public QObject
{
public:
    struct Resolved {
        QPointer<QWidget> widget;   // the control, or the window for a feature
        QRect rect;                 // its visible part, in its top-level window's coordinates
        QString where;              // "Design > Properties"; the workspace alone when nothing finer is known
        bool visible = false;
    };
    struct Host {
        QWidget *window = nullptr;                              // the main window
        std::function<QString()> workspace;                     // "evolve", "design" or "editor"
        std::function<QRect(const QString &feature)> featureRect;  // window coordinates, null when hidden
        std::function<Ide::FeEditor *()> editor;                // the current Editor document
    };
    // One highlighted or called-out target.
    struct Item {
        QString id;
        int number = 0;
        bool callout = false;
        QString title, text, placement;
    };

    explicit AgentOverlay(const Host &host);
    ~AgentOverlay() override;

    Resolved resolve(const QString &id) const;
    // Task 12 (ui_snapshot): the catalog entries of `workspace` and global
    // whose control is exposed, at most one entry per widget, in catalog
    // order. One pass over the window rather than a resolve per entry.
    QList<QPair<const Help::Entry *, Resolved>> exposedEntries(const QString &workspace) const;
    // Replaces the highlighted set. A target with a number gets a numbered
    // marker and its catalog title as a tag; a single highlight is drawn as
    // the primary ring.
    void highlight(const QStringList &ids, const QMap<QString, int> &numbers);
    // Adds or replaces the callout on `id`. `placement` is auto, right,
    // left, above or below.
    void callout(const QString &id, const QString &title, const QString &text, const QString &placement);
    // Now, or after `afterMs` (a later highlight or callout cancels it).
    void clear(int afterMs = 0);

    // For verification.
    const QList<Item> &items() const { return items_; }
    Tutorial::Coach *layer(QWidget *window) const;
    bool clearPending() const { return clearTimer_.isActive(); }
    void refresh();

private:
    QString title(const QString &id) const;
    QWidget *findControl(const QString &object, bool *exposed) const;
    Resolved resolveInspector(const QString &key) const;
    Resolved resolveEditorRange(const QString &range) const;
    QString whereOf(QWidget *widget, const QString &workspace) const;
    Tutorial::Coach *layerFor(QWidget *window);
    void changed();

    Host host_;
    QList<Item> items_;
    QMap<QWidget *, QPointer<Tutorial::Coach>> layers_;
    QTimer refreshTimer_, clearTimer_;
};

} // namespace Assist
