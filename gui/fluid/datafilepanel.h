// gui/fluid/datafilepanel.h
#pragma once
#include "datafiledoc.h"
#include "../authoring/sourceimport.h"
#include <QWidget>
#include <functional>
class QPlainTextEdit;
class QListWidget;
class QLabel;
class QTimer;

// The Design workspace's Datafile dock: the whole .fe file, with the user's
// text editable and the generated blocks and the design block read-only.
class DatafilePanel : public QWidget {
public:
    explicit DatafilePanel(QWidget *parent = nullptr);
    void setText(const QByteArray &fileText);                   // computes locked ranges itself
    QByteArray text() const;
    void setDiagnostics(const QList<Authoring::SourceDiagnostic> &);
    void highlightLines(int first, int last);                   // 0-based, inclusive
    void finishFilling();                                       // puts the rest of a long text in at once
    void flushPendingEdit();                                    // applies a typing burst still in its pause
    std::function<void(const QByteArray &userText)> userTextEdited;
    std::function<void(int line)> caretLine;
    std::function<void()> saveAs;
    std::function<void()> unlink;
    std::function<void()> compare;
    std::function<void(bool redo)> undoRedo;                    // Ctrl+Z / Ctrl+Y in the editor
protected:
    bool eventFilter(QObject *, QEvent *) override;
private:
    QPlainTextEdit *editor = nullptr;
    QListWidget *diagnostics = nullptr;
    QLabel *status = nullptr;
    QVector<Fluid::LockedRange> locked;                         // character positions in the editor
    bool touchesLocked(int begin, int end) const;
    QTimer *pause = nullptr;
    bool crlf = false;
    bool settingText = false;
    int highlightFirst = -1;
    int highlightLast = -1;
    QString accepted;                                           // the last text whose blocks were intact
    void replaceText(const QString &plain);
    QTimer *fill = nullptr;                                     // runs while a long text goes in piece by piece
    qsizetype filled = 0;
    int keptLine = 0, keptColumn = 0, keptScroll = 0;
    bool filling() const;
    void addPiece();
    void finishText();
    void refuse();
    void refreshSelections();
};
