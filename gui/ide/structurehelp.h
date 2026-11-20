#pragma once
// Editor workspace (D-238, plan 5.5, mockup card C): what a shaped block
// needs, each part marked present (✓) or missing (○). A child of the editor's
// viewport; it never takes the focus.
#include "ide/fehover.h"

#include <QFrame>

class QLabel;

namespace Ide {

class StructureHelp : public QFrame {
public:
    explicit StructureHelp(QWidget *viewport);
    void showShape(const BlockShape &,QPoint topLeft,bool dark);
    QString checklist() const;                  // "✓x1 ○x2 ○x3", as shown
private:
    QLabel *title=nullptr, *help=nullptr, *parts=nullptr;
    QString plain;
};

}
