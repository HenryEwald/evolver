#include "unit.h"
#include "assist/uilayout.h"
#include <QApplication>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QTabBar>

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
}
