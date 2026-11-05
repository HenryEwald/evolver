#pragma once
// Editor workspace (D-238, plan 5.1, mockup `.mini`): one bar per line in the
// colour of the line's dominant token class, the view window and problem
// dots. Click and drag scroll the editor. The classes come from FeLexer with
// the same element overlay as FeStyler, never from the index.
#include "ide/festylerpalette.h"

#include <QPointer>
#include <QTimer>
#include <QVector>
#include <QWidget>

namespace Ide {

class FeEditor;

class Minimap : public QWidget {
public:
    explicit Minimap(QWidget *parent=nullptr);
    void setEditor(FeEditor *);                 // the current document's editor, or null
    FeEditor *editor() const { return view; }
    void setScheme(Theme::Scheme);
    // (line, severity) of each problem: 0 error, 1 warning, 2 info.
    void setProblems(const QVector<QPair<int,int>> &);
    struct Bar { Style style=Style::Default; int length=0; };
    const QVector<Bar> &bars() const { return lineBars; }
    double pitch() const;                       // pixels per document line
    int lineAt(int y) const;
    QRect viewWindow() const;
    QSize sizeHint() const override { return {62,400}; }

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;

private:
    QPointer<FeEditor> view;
    QVector<Bar> lineBars;
    QVector<QPair<int,int>> marks;
    Theme::Scheme scheme=Theme::Scheme::Dark;
    QTimer rebuild;
    QMetaObject::Connection textConnection, scrollConnection;
    void rebuildBars();
    void scrollTo(int y);
};

}
