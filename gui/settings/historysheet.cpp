// gui/settings/historysheet.cpp: D-275 Task 27, the History side sheet.
#include "settings/historysheet.h"
#include "settings/settingspec.h"
#include "theme.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace Settings {

QString relativeTime(const QDateTime &then,const QDateTime &now)
{
    const qint64 seconds=then.secsTo(now);
    if(seconds<45) return QStringLiteral("just now");
    if(seconds<90) return QStringLiteral("1 min ago");
    if(seconds<3600) return QString("%1 min ago").arg((seconds+30)/60);
    if(seconds<86400) return QString("%1 h ago").arg(seconds/3600);
    return then.toString("d MMM HH:mm");
}

QString sourceIcon(const QString &source)
{
    if(source==QLatin1String("page")) return "layers";
    if(source.startsWith("profile:")) return "file-diff";
    if(source==QLatin1String("agent")) return "bot";
    if(source==QLatin1String("reset")) return "rotate-ccw";
    return "user-round";
}

QString sourceText(const QString &source)
{
    if(source==QLatin1String("page")) return "Page";
    if(source.startsWith("profile:")) return "Profile "+source.mid(8);
    if(source==QLatin1String("agent")) return "Agent";
    if(source==QLatin1String("reset")) return "Reset";
    return "You";
}

QString historyValue(const QString &key,const QVariant &value)
{
    const auto *spec=find(key);
    if(spec && spec->type==Type::Secret) return SettingsStore::secretMask;
    if(value.toString()==SettingsStore::secretMask) return SettingsStore::secretMask;
    if(spec && spec->type==Type::Bool) return value.toBool()?QStringLiteral("on"):QStringLiteral("off");
    if(spec && spec->type==Type::Choice)
        for(const auto &choice : spec->choices) if(choice.value==value.toString()) return choice.label;
    const QString text=value.toString();
    return text.isEmpty()?QStringLiteral("(empty)"):text;
}

QString historyTitle(const SettingsStore::HistoryEntry &entry)
{
    if(!entry.label.isEmpty()) return entry.label;
    const auto *spec=find(entry.key);
    return spec && !spec->title.isEmpty()?spec->title:entry.key;
}

QString historyChange(const SettingsStore::HistoryEntry &entry)
{
    if(entry.changes.size()>1) return QString("%1 settings").arg(entry.changes.size());
    return historyValue(entry.key,entry.before)+QStringLiteral(" → ")+historyValue(entry.key,entry.after);
}

} // namespace Settings

using namespace Settings;

HistorySheet::HistorySheet(SettingsStore *store,QWidget *parent)
    : QFrame(parent),store(store)
{
    setObjectName("settingsHistory");
    setFrameShape(QFrame::StyledPanel);
    setFixedWidth(320);
    auto root=new QVBoxLayout(this);
    root->setContentsMargins(8,8,8,8);
    root->setSpacing(6);

    auto top=new QHBoxLayout;
    auto heading=new QLabel("History");
    QFont font=heading->font();
    font.setBold(true);
    heading->setFont(font);
    top->addWidget(heading);
    top->addStretch();
    undoButton=new QPushButton("Undo");
    undoButton->setObjectName("settingsHistoryUndo");
    undoButton->setToolTip("Undo the last settings change (Ctrl+Z)");
    Theme::setRole(undoButton,"command","undo-2");
    top->addWidget(undoButton);
    redoButton=new QPushButton("Redo");
    redoButton->setObjectName("settingsHistoryRedo");
    redoButton->setToolTip("Redo the last undone change (Ctrl+Shift+Z)");
    Theme::setRole(redoButton,"command","redo-2");
    top->addWidget(redoButton);
    auto close=new QToolButton;
    close->setObjectName("settingsHistoryClose");
    close->setToolTip("Close history");
    close->setAccessibleName("Close history");
    Theme::themed(close,"x");
    top->addWidget(close);
    root->addLayout(top);

    note=new QLabel;
    note->setObjectName("settingsHistoryNote");
    note->setTextFormat(Qt::PlainText);
    note->setWordWrap(true);
    note->setForegroundRole(QPalette::PlaceholderText);
    root->addWidget(note);
    empty=new QLabel("No changes yet");
    empty->setObjectName("settingsHistoryEmpty");
    empty->setAlignment(Qt::AlignHCenter);
    empty->setForegroundRole(QPalette::PlaceholderText);
    root->addWidget(empty);

    list=new QWidget;
    listLayout=new QVBoxLayout(list);
    listLayout->setContentsMargins(0,0,0,0);
    listLayout->setSpacing(2);
    listLayout->addStretch();
    auto scroll=new QScrollArea;
    scroll->setObjectName("settingsHistoryList");
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(list);
    root->addWidget(scroll,1);

    clock=new QTimer(this);
    clock->setInterval(30000);
    connect(clock,&QTimer::timeout,this,[this] { rebuild(); });
    connect(undoButton,&QPushButton::clicked,this,[this] { if(this->store) this->store->undo(); });
    connect(redoButton,&QPushButton::clicked,this,[this] { if(this->store) this->store->redo(); });
    connect(close,&QToolButton::clicked,this,&QWidget::hide);
    if(store) connect(store,&SettingsStore::historyChanged,this,[this] { rebuild(); });
    rebuild();
}

void HistorySheet::showEvent(QShowEvent *event)
{
    rebuild();
    clock->start();
    QFrame::showEvent(event);
}

void HistorySheet::hideEvent(QHideEvent *event)
{
    clock->stop();
    QFrame::hideEvent(event);
}

void HistorySheet::rebuild()
{
    while(listLayout->count()>1) {
        auto item=listLayout->takeAt(0);
        if(auto w=item->widget()) {
            // A Revert click can land here: rename now, delete after the click.
            w->hide();
            for(auto child : w->findChildren<QObject *>()) child->setObjectName(QString());
            w->setObjectName(QString());
            w->deleteLater();
        }
        delete item;
    }
    const auto entries=store?store->history():QList<SettingsStore::HistoryEntry>();
    const auto now=QDateTime::currentDateTime();
    shown=entries.size();
    for(int n=0;n<entries.size();++n) {
        const auto entry=entries.at(entries.size()-1-n);
        auto frame=new QFrame;
        frame->setObjectName(QString("settingsHistoryEntry_%1").arg(n));
        frame->setProperty("settingKey",entry.key);
        frame->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
        auto layout=new QHBoxLayout(frame);
        layout->setContentsMargins(4,4,4,4);
        layout->setSpacing(6);
        auto icon=new QLabel;
        icon->setPixmap(Theme::icon(sourceIcon(entry.source)).pixmap(16,16));
        icon->setToolTip(sourceText(entry.source));
        icon->setAccessibleName(sourceText(entry.source));
        layout->addWidget(icon,0,Qt::AlignTop);
        auto text=new QVBoxLayout;
        text->setSpacing(0);
        auto title=new QLabel(historyTitle(entry));
        title->setObjectName("settingsHistoryTitle");
        title->setTextFormat(Qt::PlainText);
        title->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        title->setToolTip(title->text());
        text->addWidget(title);
        auto change=new QLabel(historyChange(entry));
        change->setObjectName("settingsHistoryChange");
        change->setTextFormat(Qt::PlainText);
        change->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        change->setToolTip(change->text());
        text->addWidget(change);
        auto when=new QLabel(sourceText(entry.source)+QStringLiteral(" · ")+relativeTime(entry.time,now));
        when->setObjectName("settingsHistoryTime");
        when->setTextFormat(Qt::PlainText);
        when->setForegroundRole(QPalette::PlaceholderText);
        text->addWidget(when);
        layout->addLayout(text,1);
        auto revert=new QPushButton("Revert");
        revert->setObjectName(QString("settingsHistoryRevert_%1").arg(n));
        revert->setToolTip("Set "+historyTitle(entry)+" back to its earlier value as a new change");
        Theme::setRole(revert,"command","rotate-ccw");
        bool revertible=false;
        for(const auto &c : entry.changes) {
            const auto *spec=Settings::find(c.key);
            if(spec && spec->type!=Type::Secret && spec->type!=Type::Action) revertible=true;
        }
        revert->setEnabled(revertible);
        connect(revert,&QPushButton::clicked,this,[this,entry] { if(store) store->revert(entry); });
        layout->addWidget(revert,0,Qt::AlignTop);
        listLayout->insertWidget(listLayout->count()-1,frame);
    }
    empty->setVisible(entries.isEmpty());
    const QString text=store?store->historyNote():QString();
    note->setText(text);
    note->setVisible(!text.isEmpty());
    undoButton->setEnabled(store && store->canUndo());
    redoButton->setEnabled(store && store->canRedo());
}
