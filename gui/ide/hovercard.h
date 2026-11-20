#pragma once
// Editor workspace (D-238, plan 5.3 and 5.5, mockup legend 11 and card I):
// the hover card. A child of the editor's viewport that shows one
// HoverRecord; the workspace owns the 450 ms open and 300 ms close timing.
#include "ide/fehover.h"

#include <QFrame>
#include <functional>

class QLabel;

namespace Ide {

class HoverCard : public QFrame {
public:
    explicit HoverCard(QWidget *viewport);
    void showRecord(const HoverRecord &,QPoint anchor,bool dark);
    const HoverRecord &record() const { return current; }
    std::function<void(bool inside)> pointerInside;      // keeps the card open while the pointer is on it
protected:
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;
private:
    QLabel *header=nullptr, *body=nullptr, *footer=nullptr;
    HoverRecord current;
};

}
