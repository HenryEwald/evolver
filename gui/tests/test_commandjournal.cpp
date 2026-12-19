// gui/tests/test_commandjournal.cpp
// Architecture B1: the journal owner's IDs, groups, settlement and drawer
// window, without Shell, engine or widgets.
#include "unit.h"
#include "commandhistory.h"

using namespace CommandHistory;

static Record row(const QString &command,Kind kind=Kind::Action)
{
    Record r;
    r.command=command;
    r.outcome="sent";
    r.kind=kind;
    return r;
}

UNIT_SUITE(commandJournal)
{
    Journal j;
    u.check(j.size()==0 && !j.contains(0) && !j.contains(-1),"empty journal holds no rows");

    QList<int> pending;
    const int a=j.append(row("g 5"),pending);
    pending<<a;
    const int b=j.append(row("y"),pending);  // a reply while "g 5" waits
    pending<<b;
    u.check(a==0 && b==1 && j.contains(1) && !j.contains(2),"IDs are append offsets");
    u.check(j.at(a).id==a && j.at(b).id==b,"stored rows carry their own ID");
    u.check(j.at(a).group==a && j.at(b).group==a,"a row sent while another waits joins its group");
    u.check(j.group(a)==QList<int>({a,b}) && j.group(b).isEmpty(),"group lookup lists members in ID order");

    Record kept=j.at(a);
    const int c=j.append(row("r"),{});
    u.check(j.at(c).group==c,"a row sent with nothing pending starts its own group");
    u.check(kept.command=="g 5" && kept.outcome=="sent","a copied row is independent of later appends");

    Settlement s;
    s.outcome="error";
    s.boundary="prompt";
    s.revision="7";
    s.endGeneration=9;
    s.time="2026-12-16T00:00:00.000Z";
    s.elapsed=1500;
    s.error="diagnostic";
    j.settle({a,b,42,-1},s);
    u.check(j.at(a).outcome=="error" && j.at(b).outcome=="error" && j.at(c).outcome=="sent",
            "settlement touches only the named rows and ignores unknown IDs");
    u.check(j.at(a).error=="diagnostic" && j.at(b).endGeneration==9 && j.at(a).revision=="7" &&
            j.at(b).boundary=="prompt" && j.at(a).elapsed==1500,"settlement copies every field");
    s.outcome="ok";
    s.error="stale";
    j.settle({c},s);
    u.check(j.at(c).error.isEmpty(),"an error text is kept only for an error outcome");

    u.check(resultLabel(row("x"))=="Running","a sent row reads Running");
    u.check(resultLabel(j.at(a))==QString::fromUtf8("Failed \xc2\xb7 1.500 s"),"an error row reads Failed with seconds");
    u.check(resultLabel(j.at(c))==QString::fromUtf8("Succeeded \xc2\xb7 1.500 s"),"an ok row reads Succeeded");
    Record cancelled=row("x");
    cancelled.outcome="cancelled";
    Record other=row("x");
    other.outcome="restart";
    u.check(resultLabel(cancelled).startsWith("Cancelled") && resultLabel(other).startsWith("Interrupted"),
            "cancelled and any other outcome are named");

    Journal w;
    u.check(w.windowStart(3)==0,"an empty journal starts its window at 0");
    w.append(row("1"),{});
    w.append(row("2"),{});
    w.append(row("d",Kind::Display),{});
    w.append(row("3"),{});
    w.append(row("4"),{});
    u.check(w.windowStart(10)==0,"a short journal shows from its first row");
    u.check(w.windowStart(2)==3,"the window counts the newest non-Display rows");
    u.check(w.windowStart(3)==1,"Display rows inside the window are not counted");
}
