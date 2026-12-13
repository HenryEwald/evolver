#include "unit.h"
#include "assist/uilayout.h"
#include <QApplication>
#include <QDockWidget>
#include <QJsonObject>
#include <QIcon>
#include <QLabel>
#include <QMainWindow>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QTabBar>
#include <QToolButton>

UNIT_SUITE(uiLayout)
{
    QWidget window;
    window.setObjectName("layoutFixture");
    window.setAttribute(Qt::WA_ShowWithoutActivating);
    window.setGeometry(-4000,-4000,300,200);
    QLabel clipped("This is a very long label",&window), low("Low contrast",&window);
    clipped.setObjectName("clipped");
    clipped.setGeometry(5,5,12,20);
    low.setObjectName("lowContrast");
    low.setGeometry(10,30,200,24);
    auto palette=low.palette();
    palette.setColor(QPalette::WindowText,Qt::white);
    palette.setColor(QPalette::Window,Qt::white);
    low.setPalette(palette);
    QPushButton a("A",&window), b("B",&window), off("Outside",&window), zero(&window);
    a.setGeometry(10,60,75,30);
    a.setObjectName("overlapA");
    b.setGeometry(70,60,75,30);
    b.setObjectName("overlapB");
    off.setGeometry(270,110,90,30);
    off.setObjectName("offWindow");
    zero.setGeometry(10,100,0,0);
    zero.setObjectName("zeroSize");
    QTabBar tabs(&window);
    tabs.setElideMode(Qt::ElideRight);
    tabs.setObjectName("elidingTabs");
    tabs.setGeometry(120,100,70,30);
    tabs.addTab("An intentionally elided tab label");
    window.show();
    QApplication::processEvents();
    const auto findings=Assist::layoutFindings(window);
    auto found=[&](const QString &kind,const QString &name) {
        for (const auto &v : findings) {
            const auto row=v.toObject();
            if (row.value("kind")==kind && row.value("object_path").toString().endsWith("/"+name)) return true;
        }
        return false;
    };
    u.check(found("clipped_text","clipped"),"labels with clipped text are reported");
    u.check(found("contrast","lowContrast"),"text contrast below 4.5:1 is reported");
    u.check(found("overlap","overlapA") || found("overlap","overlapB"),"intersecting sibling controls are reported");
    u.check(found("off_window","offWindow"),"a control leaving the window is reported");
    u.check(found("zero_size","zeroSize"),"a zero-sized visible control is reported");
    u.check(!found("clipped_text","elidingTabs"),"intentionally elided tab text is exempt");

    // Ribbon buttons put the text under the icon, so it has the full width;
    // QMainWindow parks the tab bars of untabified docks outside the window.
    QMainWindow main;
    main.setAttribute(Qt::WA_ShowWithoutActivating);
    main.setGeometry(-4000,-3700,300,200);
    QToolButton under(&main);
    under.setObjectName("textUnderIcon");
    under.setText("Insert");
    under.setIcon(QIcon(QPixmap(32,32)));
    under.setIconSize(QSize(32,32));
    under.setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    under.setGeometry(10,10,under.fontMetrics().horizontalAdvance("Insert")+16,60);
    QTabBar parked(&main);
    parked.setObjectName("parkedTabs");
    parked.addTab("Console");
    parked.setGeometry(-2000,-2000,200,26);
    // A dock behind another dock's tab is parked outside the window too, and
    // a button below a scroll area's fold is reached by scrolling.
    QDockWidget dock(&main);
    dock.setFloating(false);
    QPushButton docked("Docked",&dock);
    docked.setObjectName("parkedDockButton");
    dock.setGeometry(-2000,-2000,120,80);
    docked.setGeometry(10,30,80,26);
    QScrollArea scroll(&main);
    scroll.setGeometry(150,10,120,100);
    auto *page=new QWidget;
    page->resize(100,400);
    QPushButton below("Below",page);
    below.setObjectName("belowFold");
    below.setGeometry(5,350,80,26);
    scroll.setWidget(page);
    main.show();
    QApplication::processEvents();
    const auto ribbon=Assist::layoutFindings(main);
    auto foundIn=[&](const QString &kind,const QString &name) {
        for (const auto &v : ribbon)
            if (v.toObject().value("kind")==kind && v.toObject().value("object_path").toString().endsWith("/"+name)) return true;
        return false;
    };
    u.check(!foundIn("clipped_text","textUnderIcon"),"text under a tool button's icon is measured at the full width");
    u.check(!foundIn("off_window","parkedTabs") && !foundIn("overlap","parkedTabs"),"a dock tab bar parked outside the window is exempt");
    u.check(!foundIn("off_window","parkedDockButton"),"a control in a dock parked behind another tab is exempt");
    u.check(!foundIn("off_window","belowFold"),"a control below a scroll area's fold is exempt");
}
