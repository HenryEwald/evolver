#include "unit.h"
#include "console/transcriptview.h"

#include <QTextBlock>
#include <QTextDocument>

// S1: card boundaries come from the dispatch echo and the protocol completion
// of one journal group. Printed text that looks like either is plain output.
UNIT_SUITE(consoleCards)
{
    Console::TranscriptView view;
    view.autoFold=false;
    auto last=[&] { return view.document()->lastBlock(); };

    view.appendPlainText("> g 5");
    u.check(view.cards().isEmpty() && !view.lastCard().isValid(),"a printed echo line opens no card");

    view.appendPlainText("> g 5");
    view.markHead(last(),7);
    view.appendPlainText("1. energy: 6");
    view.appendPlainText("> not a command, printed by the model");
    view.appendPlainText("[execution 3 completed: ok at READY_MAIN]");
    auto card=view.lastCard();
    u.check(card.isValid() && card.group==7 && !card.finished && card.lines==3,
            "marker-like output stays inside the open card ("+QString::number(card.lines)+" lines)");

    view.appendPlainText("[execution 4 completed: ok at READY_MAIN]");
    view.markEnd(last(),99,"ok");
    card=view.lastCard();
    u.check(card.isValid() && !card.finished && card.last==last(),"a hidden command's completion does not close another card");

    view.appendPlainText("[execution 5 completed: error at READY_MAIN]");
    const auto end=last();
    view.markEnd(end,7,"error");
    card=view.lastCard();
    u.check(card.finished && card.outcome=="error" && card.error && card.last==end,"the group's own completion closes its card");
    view.markEnd(end,8,"ok");
    u.check(view.lastCard().outcome=="error","a completion line is marked once");

    view.appendPlainText("trailing output");
    u.check(!view.cardAt(last()).isValid() && view.cardAt(end).isValid(),"text after the end belongs to no card");

    view.appendPlainText("> r");
    view.markHead(last(),8);
    u.check(view.cards().size()==2 && view.lastCard().group==8,"a second echo opens the next card");

    view.clear();
    u.check(view.cards().isEmpty(),"clear retires every card");
}
