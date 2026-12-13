#include "assist/uilayout.h"
#include "assist/uiinventory.h"
#include "theme.h"
#include <QAbstractButton>
#include <QAbstractScrollArea>
#include <QCheckBox>
#include <QDockWidget>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QStyle>
#include <QStyleOption>
#include <QTabBar>
#include <QToolButton>
#include <QJsonObject>
#include <QTextDocumentFragment>

namespace Assist {
namespace {

struct Label {
    QString text;
    int width;
    QPalette::ColorRole ink, paper;
};

QList<Label> labels(QWidget &widget)
{
    if (auto *tabs=qobject_cast<QTabBar *>(&widget)) {
        QList<Label> out;
        for (int i=0;i<tabs->count();++i)
            if (tabs->isTabVisible(i))
                out.append({QString(tabs->tabText(i)).remove('&'),
                            tabs->elideMode()==Qt::ElideNone ? tabs->tabRect(i).width() : -1,
                            QPalette::WindowText,QPalette::Window});
        return out;
    }
    if (auto *label=qobject_cast<QLabel *>(&widget)) {
        const auto text=label->textFormat()==Qt::RichText ||
                        (label->textFormat()==Qt::AutoText && Qt::mightBeRichText(label->text()))
                        ? QTextDocumentFragment::fromHtml(label->text()).toPlainText() : label->text();
        return {{text,label->wordWrap() ? -1 : label->contentsRect().width()-2*label->margin(),
                 label->foregroundRole(),label->backgroundRole()}};
    }
    if (auto *button=qobject_cast<QAbstractButton *>(&widget)) {
        QStyleOptionButton option;
        option.initFrom(button);
        option.text=button->text();
        option.icon=button->icon();
        option.iconSize=button->iconSize();
        auto component=QStyle::SE_PushButtonContents;
        QPalette::ColorRole ink=QPalette::ButtonText, paper=QPalette::Button;
        if (qobject_cast<QCheckBox *>(button)) {
            component=QStyle::SE_CheckBoxContents;
            ink=QPalette::WindowText; paper=QPalette::Window;
        }
        if (qobject_cast<QRadioButton *>(button)) {
            component=QStyle::SE_RadioButtonContents;
            ink=QPalette::WindowText; paper=QPalette::Window;
        }
        auto *tool=qobject_cast<QToolButton *>(button);
        if (tool && tool->toolButtonStyle()==Qt::ToolButtonIconOnly && !tool->icon().isNull()) return {};
        // Text under the icon (ribbon buttons) has the full width; only
        // text beside the icon shares it.
        const bool beside=!button->icon().isNull() && !(tool && (tool->toolButtonStyle()==Qt::ToolButtonTextUnderIcon ||
                                                                  tool->toolButtonStyle()==Qt::ToolButtonTextOnly));
        const int width=button->style()->subElementRect(component,&option,button).width() -
            (beside ? button->iconSize().width()+4 : 0);
        return {{QString(button->text()).replace("&&",QChar(0xF000)).remove('&').replace(QChar(0xF000),'&'),width,ink,paper}};
    }
    if (auto *line=qobject_cast<QLineEdit *>(&widget); line && !line->text().isEmpty())
        return {{line->echoMode()==QLineEdit::Normal ? line->text() : line->displayText(),-1,QPalette::Text,QPalette::Base}};
    return {};
}

QRect screenRect(const QWidget &widget)
{
    return QRect(widget.mapToGlobal(QPoint()),widget.size());
}

// A control the user reaches without the window being too small: inside a
// scroll area's viewport (scrolling brings it into view) or inside a dock
// that QMainWindow parked outside the window behind another dock's tab.
bool reachableOutside(const QWidget &widget,const QRect &windowRect)
{
    for (auto *parent=widget.parentWidget(); parent && !parent->isWindow(); parent=parent->parentWidget()) {
        if (auto *area=qobject_cast<QAbstractScrollArea *>(parent->parentWidget());
            area && area->viewport()==parent && windowRect.contains(screenRect(*parent))) return true;
        if (qobject_cast<QDockWidget *>(parent) && !windowRect.intersects(screenRect(*parent))) return true;
    }
    return false;
}

}

QJsonArray layoutFindings(QWidget &root)
{
    QJsonArray result;
    QHash<QWidget *,QList<QWidget *>> siblings;
    const auto windowRect=screenRect(*root.window());
    auto append=[&](const char *kind,QWidget &widget,QJsonObject details={}) {
        details["kind"]=QString::fromLatin1(kind);
        details["object_path"]=widgetPath(widget);
        result.append(details);
    };
    auto widgets=root.findChildren<QWidget *>();
    widgets.prepend(&root);
    for (auto *widget : widgets) {
        if (!widget->isVisible() || widget->window()!=root.window()) continue;
        for (const auto &label : labels(*widget)) {
            if (label.text.isEmpty()) continue;
            int required=0;
            for (const auto &line : label.text.split('\n'))
                required=qMax(required,widget->fontMetrics().horizontalAdvance(line));
            if (label.width>=0 && required>label.width)
                append("clipped_text",*widget,{{"required",required},{"available",label.width}});
            if (!widget->isEnabled()) continue;
            const auto palette=widget->palette();
            const double ratio=Theme::contrast(palette.color(label.ink),palette.color(label.paper));
            if (ratio<4.5) append("contrast",*widget,{{"ratio",ratio}});
        }
        if (!interactiveWidget(widget)) continue;
        const auto rect=screenRect(*widget);
        // QMainWindow parks the tab bars of docks that are not tabified
        // outside the window; nobody can see or reach them.
        if (qobject_cast<QTabBar *>(widget) && widget->parentWidget() && widget->parentWidget()->inherits("QMainWindow") &&
            !windowRect.intersects(rect)) continue;
        if (rect.isEmpty()) append("zero_size",*widget);
        else if (!windowRect.contains(rect) && !reachableOutside(*widget,windowRect)) append("off_window",*widget);
        if (!rect.isEmpty() && widget->parentWidget()) siblings[widget->parentWidget()].append(widget);
    }
    for (const auto &group : siblings)
        for (int i=0;i<group.size();++i)
            for (int j=i+1;j<group.size();++j)
                if (screenRect(*group[i]).intersects(screenRect(*group[j])))
                    append("overlap",*group[i],{{"other",widgetPath(*group[j])}});
    return result;
}
}
