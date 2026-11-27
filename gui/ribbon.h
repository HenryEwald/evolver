// gui/ribbon.h
#pragma once
#include "ribbonmodel.h"
#include <QHash>
#include <QWidget>
#include <functional>
class ElidedLabel;
class QHBoxLayout;
class QLabel;
class QStackedWidget;
class QTabBar;
class QToolButton;
class QVBoxLayout;

// D-174 / RD-1, revised by D-244: the Design ribbon. Row 1, the document
// strip: document name, its save state, Save/Undo/Redo and the combined
// Apply. Row 2, the task row generated from Ribbon::build (contextual SKETCH
// included) with a direct Finish sketch while a sketch is open. Row 3: the
// current task's command groups. The workspace switch is the shared bar above.
class RibbonBar : public QWidget {
public:
    explicit RibbonBar(const QList<RibbonTab> &tabs, QWidget *parent = nullptr);
    std::function<void(const QString &actionId)> triggered;
    std::function<void(const QString &)> tabActivated;
    void setCurrentTab(const QString &name);
    QString currentTab() const;
    void setContextualVisible(const QString &name, bool visible);
    // The document strip: name (elided in the middle; the tooltip keeps the
    // full path) and its state text ("Unsaved", "Saved", ...); tone is
    // "warning", "good" or empty.
    void setDocument(const QString &name, const QString &path, const QString &state, const QString &tone = QString());
    QString documentName() const;
    QString documentState() const;
    // D-244 stage 5: the source binding ("Applied", "Changed since apply",
    // "Not applied"), how the live model relates to this design, and the
    // combined Apply. Buttons report through triggered():
    // workspace.apply_open_evolve, workspace.cancel_apply, design.open,
    // design.new and design.open_embedded.
    void setApplyState(const QString &state, const QString &tone);
    QString applyState() const;
    void setLiveRelation(const QString &text, const QString &detail, bool offerDesignFiles, bool offerEmbedded);
    QString liveRelation() const;
    void setHandoff(bool pending, bool sketching, const QString &message, bool allowed);
    void addGroupWidget(const QString &tab, const QString &group, QWidget *widget);
    QToolButton *button(const QString &actionId) const;
    void setActionEnabled(const QString &actionId, bool enabled, const QString &tooltip);
    void setActionChecked(const QString &actionId, bool checked);
    // D-244: on a short window the command row drops its group captions
    // (each group's buttons and its folded menu stay) and the strip gives up
    // 2 px, so the ribbon keeps the 96 px it had before the document strip.
    // QA-023: 1366x768 at 150% is a 911x512 window, which must still fit
    // Design with the Console. Below CompactHeight the window is short.
    static constexpr int CompactHeight = 650;
    void setCompact(bool compact);
    bool compact() const { return compactRows; }
protected:
    void resizeEvent(QResizeEvent *) override;
    bool event(QEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;
private:
    bool settingTab = false;
    bool compactRows = false;
    QWidget *stripRow = nullptr;
    QVBoxLayout *columnLayout = nullptr;
    QWidget *watchedWindow = nullptr;
    struct GroupView {
        QString tab;
        QString name;
        QWidget *expanded = nullptr;
        QToolButton *collapsed = nullptr;
        QHBoxLayout *row = nullptr;
        QToolButton *label = nullptr;
        bool grid = false;
    };
    QList<RibbonTab> model;
    QTabBar *tabs = nullptr;
    QStackedWidget *pages = nullptr;
    ElidedLabel *documentLabel = nullptr;
    QLabel *stateLabel = nullptr;
    QToolButton *finishSketch = nullptr;
    QHBoxLayout *stripLayout = nullptr;
    QLabel *applyStateLabel = nullptr;
    ElidedLabel *relationLabel = nullptr;
    QToolButton *openDesign = nullptr, *newDesign = nullptr, *openEmbedded = nullptr;
    QToolButton *applyOpen = nullptr, *cancelApply = nullptr;
    QLabel *finishHint = nullptr;
    QList<GroupView> groups;
    QHash<QString, QToolButton *> buttons;
    QWidget *buildGroup(const QString &tab, const RibbonGroup &group);
    void relayout();
};
