#include "assist/uilayout.h"
#include "assist/uiinventory.h"
#include "theme.h"
#include <QAbstractButton>
#include <QCheckBox>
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
        if (auto *tool=qobject_cast<QToolButton *>(button); tool && tool->toolButtonStyle()==Qt::ToolButtonIconOnly &&
            !tool->icon().isNull()) return {};
        const int width=button->style()->subElementRect(component,&option,button).width() -
            (button->icon().isNull() ? 0 : button->iconSize().width()+4);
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
        if (rect.isEmpty()) append("zero_size",*widget);
        else if (!windowRect.contains(rect)) append("off_window",*widget);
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
