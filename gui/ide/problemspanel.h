#pragma once
// Editor workspace Task 24 (D-238, plan 5.7, mockup legend 12): the Problems
// and Engine output tabs of the bottom panel. Problems lists the merged rows
// of one document with the mockup's severity and source toggles; Engine
// output quotes the preview engine's stdout and stderr verbatim.
#include "ide/problemsmodel.h"
#include "theme.h"

#include <QHash>
#include <QPlainTextEdit>
#include <QWidget>
#include <functional>

class QLabel;
class QToolButton;
class QTreeWidget;

namespace Ide {

class ProblemsPanel : public QWidget {
public:
    explicit ProblemsPanel(QWidget *parent=nullptr);
    void setProblems(const QString &fileName,const QVector<Problem> &);
    void applyTheme(Theme::Scheme);
    const QVector<Problem> &shown() const { return visible; }   // after the filters, in row order
    QTreeWidget *tree() const { return view; }
    // errors, warnings, info, local, engine
    QToolButton *filterButton(const QString &name) const;
    std::function<void(const Problem &)> activated;              // double-click or Enter: go there
    std::function<void(const Problem &,int fix)> fixRequested;   // the lightbulb (first fix) or its menu
    // D-297 Task 24: opens the fix guide for a problem's message; empty when there is none.
    std::function<std::function<void()>(const QString &message)> fixGuide;
private:
    void refresh();
    QTreeWidget *view=nullptr;
    QHash<QString,QToolButton *> toggles;
    QVector<Problem> all, visible;
    QString file;
    Theme::Scheme scheme=Theme::Scheme::Dark;
};

class EngineOutputView : public QPlainTextEdit {
public:
    explicit EngineOutputView(QWidget *parent=nullptr);
    // stdout in the text colour, then stderr in the error colour; bytes are
    // decoded as UTF-8 and otherwise shown as they are.
    void setOutput(const QString &heading,const QByteArray &out,const QByteArray &err);
    void applyTheme(Theme::Scheme);
    QString plainOutput() const { return outText+errText; }
private:
    void render();
    QString title, outText, errText;
    Theme::Scheme scheme=Theme::Scheme::Dark;
};

}
