#pragma once
// D-275 Task 15: one setting as a row, used by the Settings window and (Task
// 23) the page popover. The row writes through the store with source "you"
// and follows the store's changed signal, so a page control and the row show
// the same value in the same event-loop turn.
//
// Engine rows send through the store's engine sender; a refused send puts the
// control back to the published value and shows the reason on the note line.
// Secret rows never show their value: "Set" or "Not set" and an Edit… button
// run the handler the owner gives. Action rows are one button.
#include "settings/settingspec.h"
#include <QFrame>
#include <QJsonObject>
#include <QList>
#include <QPair>
#include <functional>

class QLabel;
class QPushButton;
class QToolButton;
class SettingsStore;
namespace Settings { class HoverPreviewer; }

class SettingRow : public QFrame
{
public:
    // Returns why an Engine row cannot be changed now, or an empty string.
    using EngineNote=std::function<QString(const Settings::Spec &)>;

    SettingRow(const Settings::Spec &spec,SettingsStore *store,QWidget *parent=nullptr);

    const Settings::Spec &spec() const { return setting; }
    QWidget *control() const { return editor; }
    QWidget *previewIndicator() const { return previewWidget; }
    // Action and Secret rows: the button text and what it runs.
    void setAction(const QString &label,std::function<void()> run);
    void setEngineNote(EngineNote fn) { engineNote=std::move(fn); refresh(); }
    // Task 17: the published engine state the command chip is built from.
    void setEngineState(std::function<QJsonObject()> fn) { engineState=std::move(fn); updateCommand(); }
    // The command chip text: the command that sets the control's value.
    QString commandText() const;
    // Reads the value, the modified state and the engine availability again.
    void refresh();
    QString note() const;
    // Task 30: the agent inventory reads these; a secret gives only its state text.
    QVariant currentValue() const { return controlValue(); }
    QString secretText() const;
    // The row that holds `object`, or nullptr.
    static SettingRow *owning(QObject *object);
    // Secret and Action rows have no reset: a secret is cleared from its own
    // dialog (which also updates the running AI help), an action has no value.
    bool resettable() const;

    static QString objectSuffix(const QString &key);   // key with / and . as _
    // Task 24: the "Also on" links call this with the row, its key and the page.
    static std::function<void(QWidget *,const QString &,const QString &)> revealer;

    // Search (Task 16): matched spans of the title and summary, drawn with
    // the selection colours; empty lists show plain text.
    void setHighlight(const QList<QPair<int,int>> &titleSpans,const QList<QPair<int,int>> &summarySpans);
    QList<QPair<int,int>> titleHighlight() const { return titleMarks; }
    // The keyboard selection of the search: an accent outline.
    void setSelected(bool on);
    bool isSelected() const { return selected; }

protected:
    void changeEvent(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    bool eventFilter(QObject *watched,QEvent *event) override;

private:
    void buildControl(class QHBoxLayout *line);
    void showValue(const QVariant &value);
    void commit(const QVariant &value);
    void updateModified();
    void updateNote();
    void recolour();
    void renderText();
    QVariant controlValue() const;
    void updateCommand();

    Settings::Spec setting;
    SettingsStore *store;
    EngineNote engineNote;
    std::function<QJsonObject()> engineState;
    std::function<void()> runAction;
    QFrame *bar=nullptr;
    QLabel *icon=nullptr,*scopeMark=nullptr,*noteLabel=nullptr,*secretState=nullptr,*title=nullptr,*summary=nullptr,*commandChip=nullptr;
    QWidget *editor=nullptr,*preview=nullptr,*previewWidget=nullptr;  // preview: holder; previewWidget: Task 20 indicator
    Settings::HoverPreviewer *hoverer=nullptr;   // Task 22: hover preview of the control, or null
    QPushButton *actionButton=nullptr;
    QToolButton *resetButton=nullptr;
    QString availabilityNote,resultNote;
    bool showing=false;     // true while showValue() writes the control
    bool selected=false;
    QList<QPair<int,int>> titleMarks,summaryMarks;
};
