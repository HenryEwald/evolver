// gui/settings/settingswindow.cpp: D-275 Task 14, the Settings window.
#include "settings/settingswindow.h"
#include "settings/settingsstore.h"
#include "settings/settingspec.h"
#include "settings/settingssearch.h"
#include "appsettings.h"
#include "theme.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QJsonObject>
#include <QKeyEvent>
#include <QSet>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QTimer>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

using namespace Settings;

namespace {

constexpr int categoryRole=Qt::UserRole;

} // namespace

QString SettingsWindow::rowName(const QString &key)
{
    return "settingRow_"+SettingRow::objectSuffix(key);
}

SettingsWindow::SettingsWindow(SettingsStore *store,std::function<QString()> engineLabel,QWidget *parent)
    : QDialog(parent),store(store),engineLabel(std::move(engineLabel))
{
    setObjectName("settingsWindow");
    setWindowTitle("Settings");
    setModal(false);
    setSizeGripEnabled(true);
    resize(900,640);
    build();
    refresh();
    if(store) connect(store,&SettingsStore::changed,this,[this] { refresh(); });
}

void SettingsWindow::build()
{
    auto root=new QVBoxLayout(this);
    root->setContentsMargins(10,10,10,8);
    root->setSpacing(8);

    auto top=new QHBoxLayout;
    search=new QLineEdit;
    search->setObjectName("settingsSearch");
    search->setPlaceholderText("Search settings…");
    search->setClearButtonEnabled(true);
    search->addAction(Theme::icon("search"),QLineEdit::LeadingPosition);
    top->addWidget(search,1);
    auto chip=[&](const QString &name,const QString &text,const QString &icon,const QString &tip) {
        auto button=new QToolButton;
        button->setObjectName(name);
        button->setText(text);
        button->setToolTip(tip);
        button->setCheckable(true);
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        Theme::themed(button,icon);
        top->addWidget(button);
        return button;
    };
    modifiedChip=chip("settingsFilterModified","Modified","circle-dot","Show only settings that differ from their default");
    engineChip=chip("settingsFilterEngine","Engine","cpu","Show only the loaded model's engine settings");
    restartChip=chip("settingsRestartChip","0","refresh-cw","Changes waiting for an engine restart");
    restartChip->setCheckable(false);
    restartChip->hide();
    connect(modifiedChip,&QToolButton::toggled,this,[this] { applyFilter(true); });
    connect(engineChip,&QToolButton::toggled,this,[this] { applyFilter(true); });
    connect(search,&QLineEdit::textChanged,this,[this] { applyFilter(true); });
    search->installEventFilter(this);
    root->addLayout(top);

    auto body=new QHBoxLayout;
    body->setSpacing(8);
    categoriesList=new QListWidget;
    categoriesList->setObjectName("settingsCategories");
    categoriesList->setIconSize(QSize(18,18));
    categoriesList->setFixedWidth(230);
    pages=new QStackedWidget;
    pages->setObjectName("settingsPages");
    bool divided=false;
    for(const auto &category : categories()) {
        if(category.engine && !divided) {
            auto divider=new QListWidgetItem;
            divider->setFlags(Qt::NoItemFlags);
            divider->setData(Qt::AccessibleTextRole,"Engine settings");
            categoriesList->addItem(divider);
            divided=true;
        }
        auto item=new QListWidgetItem(Theme::icon(category.icon),category.title);
        item->setData(categoryRole,category.id);
        categoriesList->addItem(item);

        auto page=new QWidget;
        auto layout=new QVBoxLayout(page);
        layout->setContentsMargins(12,8,12,12);
        layout->setSpacing(4);
        auto heading=new QLabel(category.title);
        QFont font=heading->font();
        font.setPointSizeF(font.pointSizeF()*1.4);
        font.setBold(true);
        heading->setFont(font);
        layout->addWidget(heading);
        for(const auto *spec : inCategory(category.id)) {
            auto row=new SettingRow(*spec,store);
            rows.insert(spec->key,row);
            layout->addWidget(row);
        }
        layout->addStretch();
        auto scroll=new QScrollArea;
        scroll->setObjectName("settingsPage_"+category.id);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidget(page);
        pageIndex.insert(category.id,pages->addWidget(scroll));
    }
    // Task 17: the engine categories without a model.
    engineEmpty=new QWidget;
    engineEmpty->setObjectName("settingsEngineEmpty");
    {
        auto layout=new QVBoxLayout(engineEmpty);
        layout->setContentsMargins(12,32,12,12);
        layout->setSpacing(10);
        auto text=new QLabel("Load a model to see its engine settings");
        text->setObjectName("settingsEngineEmptyText");
        text->setTextFormat(Qt::PlainText);
        text->setAlignment(Qt::AlignHCenter);
        layout->addWidget(text);
        auto open=new QPushButton("Open…");
        open->setObjectName("settingsEngineOpen");
        Theme::setRole(open,"command","folder-open");
        connect(open,&QPushButton::clicked,this,[this] { if(openModel) openModel(); });
        layout->addWidget(open,0,Qt::AlignHCenter);
        layout->addStretch();
    }
    pages->addWidget(engineEmpty);
    connect(categoriesList,&QListWidget::currentItemChanged,this,[this](QListWidgetItem *item) {
        if(!item) return;
        const QString id=item->data(categoryRole).toString();
        if(pageIndex.contains(id)) { lastCategory=id;showPage(); }
        resetPageButton->setEnabled(!resetPageKeys().isEmpty());
    });
    body->addWidget(categoriesList);
    auto right=new QVBoxLayout;
    right->setSpacing(4);
    auto pageBar=new QHBoxLayout;
    pageBar->addStretch();
    resetPageButton=new QPushButton("Reset page");
    resetPageButton->setObjectName("settingsResetPage");
    resetPageButton->setToolTip("Return every modified setting on this page to its default or load-time value");
    Theme::setRole(resetPageButton,"command","rotate-ccw");
    connect(resetPageButton,&QPushButton::clicked,this,[this] { resetPage(); });
    pageBar->addWidget(resetPageButton);
    right->addLayout(pageBar);
    right->addWidget(pages,1);
    noMatch=new QLabel("No settings match. <a href=\"actions\">Search actions instead ›</a>");
    noMatch->setObjectName("settingsNoMatch");
    noMatch->setTextFormat(Qt::RichText);
    noMatch->setAlignment(Qt::AlignHCenter|Qt::AlignTop);
    noMatch->setContentsMargins(0,24,0,0);
    connect(noMatch,&QLabel::linkActivated,this,[this] { if(actionSearch) actionSearch(searchWords()); });
    noMatch->hide();
    right->addWidget(noMatch,1);
    body->addLayout(right,1);
    root->addLayout(body,1);

    auto footer=new QHBoxLayout;
    auto button=[&](const QString &name,const QString &text,const QString &icon) {
        auto b=new QPushButton(text);
        b->setObjectName(name);
        Theme::setRole(b,"command",icon);
        b->setEnabled(false);
        b->setToolTip("Not available yet");
        footer->addWidget(b);
        return b;
    };
    button("settingsProfileButton","Profile: Default",QString());
    button("settingsHistoryButton","History","history");
    button("settingsExport","Export…","file-text");
    button("settingsImport","Import…","folder-open");
    footer->addStretch();
    undoBar=new QFrame;
    undoBar->setObjectName("settingsResetUndo");
    auto undoLayout=new QHBoxLayout(undoBar);
    undoLayout->setContentsMargins(0,0,0,0);
    undoText=new QLabel;
    undoText->setTextFormat(Qt::PlainText);
    undoLayout->addWidget(undoText);
    auto undoButton=new QPushButton("Undo");
    undoButton->setObjectName("settingsResetUndoButton");
    connect(undoButton,&QPushButton::clicked,this,[this] { undoReset(); });
    undoLayout->addWidget(undoButton);
    undoBar->hide();
    footer->addWidget(undoBar);
    undoTimer=new QTimer(this);
    undoTimer->setSingleShot(true);
    undoTimer->setInterval(resetUndoDelay);
    connect(undoTimer,&QTimer::timeout,undoBar,&QWidget::hide);
    storage=new QLabel;
    storage->setObjectName("settingsStorageLabel");
    storage->setTextInteractionFlags(Qt::TextSelectableByMouse);
    footer->addWidget(storage);
    root->addLayout(footer);

    selectCategory(categories().first().id);
}

QString SettingsWindow::storageText() const
{
    if(store && store->verification()) return "Stored in: memory (verification)";
    if(QSettings::defaultFormat()==QSettings::NativeFormat) return "Stored in: registry";
    return "Stored in: "+appSettings().fileName();
}

void SettingsWindow::refresh()
{
    int total=0;
    for(int i=0;i<categoriesList->count();++i) {
        auto item=categoriesList->item(i);
        const QString id=item->data(categoryRole).toString();
        if(id.isEmpty()) {
            item->setText("─  "+(engineLabel?engineLabel():QString("Engine · no model"))+"  ─");
            continue;
        }
        int count=0;
        for(const auto *spec : inCategory(id)) if(store && store->isModified(spec->key)) ++count;
        total+=count;
        QString title;
        for(const auto &category : categories()) if(category.id==id) title=category.title;
        item->setText(count?QString("%1   %2").arg(title).arg(count):title);
        item->setToolTip(count?QString("%1 modified").arg(count):QString());
    }
    for(auto *row : std::as_const(rows)) row->refresh();
    resetPageButton->setEnabled(!resetPageKeys().isEmpty());
    modifiedChip->setText(total?QString("Modified %1").arg(total):QString("Modified"));
    storage->setText(storageText());
    applyFilter();
    showPage();
}

QString SettingsWindow::searchWords() const
{
    QStringList words;
    for(const auto &token : search->text().split(' ',Qt::SkipEmptyParts))
        if(!token.startsWith('@')) words<<token;
    return words.join(' ');
}

// Rows follow the search text and the two chips together. @modified is the
// store's own test (Engine rows against their load-time values), so it is
// taken out of the query; @engine, @restart and words go to Settings::search.
// reselect (typing, a chip) selects the best match; a refresh keeps the
// selection while its row stays visible.
void SettingsWindow::applyFilter(bool reselect)
{
    bool modifiedOnly=modifiedChip->isChecked();
    QStringList query;
    for(const auto &token : search->text().split(' ',Qt::SkipEmptyParts)) {
        if(token.compare("@modified",Qt::CaseInsensitive)==0) modifiedOnly=true;
        else query<<token;
    }
    const bool engineOnly=engineChip->isChecked();
    const bool active=modifiedOnly || engineOnly || !query.isEmpty();
    QHash<QString,Match> found;
    QStringList best;
    if(store) for(const auto &match : Settings::search(query.join(' '),*store,QJsonObject())) {
        found.insert(match.spec->key,match);
        best<<match.spec->key;
    }

    visibleOrder.clear();
    QSet<QString> shown;
    bool engineShown=false;
    for(const auto &category : categories())
        for(const auto *spec : inCategory(category.id)) {
            auto *r=rows.value(spec->key);
            if(!r) continue;
            const bool engineRow=spec->scope==Scope::Engine || spec->scope==Scope::EngineStartup;
            const auto it=found.constFind(spec->key);
            const bool show=(!store || it!=found.cend()) && (!modifiedOnly || (store && store->isModified(spec->key))) && (!engineOnly || engineRow);
            r->setVisible(show);
            if(show && it!=found.cend()) r->setHighlight(it->titleSpans,it->summarySpans);
            else r->setHighlight({},{});
            if(!show) continue;
            visibleOrder<<spec->key;
            shown.insert(category.id);
            if(category.engine) engineShown=true;
        }
    for(int i=0;i<categoriesList->count();++i) {
        auto item=categoriesList->item(i);
        const QString id=item->data(categoryRole).toString();
        item->setHidden(active && (id.isEmpty()?!engineShown:!shown.contains(id)));
    }
    const bool none=active && visibleOrder.isEmpty();
    noMatch->setVisible(none);
    pages->setVisible(!none);

    if(!active) {
        if(reselect) selectRow(QString());
    } else if(reselect || !visibleOrder.contains(selectedRow)) {
        QString first;
        for(const auto &key : std::as_const(best)) if(visibleOrder.contains(key)) { first=key;break; }
        if(first.isEmpty() && !visibleOrder.isEmpty()) first=visibleOrder.first();
        selectRow(first);
    }
}

void SettingsWindow::selectRow(const QString &key)
{
    if(auto *old=rows.value(selectedRow)) old->setSelected(false);
    selectedRow=key;
    auto *r=rows.value(key);
    if(!r) return;
    r->setSelected(true);
    selectCategory(r->spec().category);
    if(auto *scroll=qobject_cast<QScrollArea *>(pages->currentWidget())) scroll->ensureWidgetVisible(r);
}

void SettingsWindow::moveSelection(int step)
{
    if(visibleOrder.isEmpty()) return;
    int at=visibleOrder.indexOf(selectedRow);
    at=at<0?(step>0?0:visibleOrder.size()-1):qBound(0,at+step,int(visibleOrder.size())-1);
    selectRow(visibleOrder.at(at));
}

// Down/Up move between visible rows, Enter focuses the row's control, Esc
// clears the search; with the search empty Esc reaches QDialog, which closes.
bool SettingsWindow::eventFilter(QObject *watched,QEvent *event)
{
    if(watched==search && event->type()==QEvent::KeyPress) {
        const int key=static_cast<QKeyEvent *>(event)->key();
        if(key==Qt::Key_Down || key==Qt::Key_Up) { moveSelection(key==Qt::Key_Down?1:-1);return true; }
        if(key==Qt::Key_Return || key==Qt::Key_Enter) {
            if(auto *r=rows.value(selectedRow)) if(auto *c=r->control()) c->setFocus(Qt::TabFocusReason);
            return true;
        }
        if(key==Qt::Key_Escape && !search->text().isEmpty()) { search->clear();return true; }
    }
    return QDialog::eventFilter(watched,event);
}

QString SettingsWindow::currentCategory() const
{
    auto item=categoriesList->currentItem();
    return item?item->data(categoryRole).toString():QString();
}

bool SettingsWindow::selectCategory(const QString &category)
{
    for(int i=0;i<categoriesList->count();++i)
        if(categoriesList->item(i)->data(categoryRole).toString()==category) {
            categoriesList->setCurrentRow(i);
            return true;
        }
    return false;
}

void SettingsWindow::open(const QString &category)
{
    refresh();
    if(!category.isEmpty()) selectCategory(category);
    else if(!lastCategory.isEmpty()) selectCategory(lastCategory);
    if(!isVisible()) {
        // A move before show sets WA_Moved, so QDialog does not pull the
        // window onto the desktop: verification shells stay off-screen.
        if(lastGeometry.isValid()) setGeometry(lastGeometry);
        else if(auto *owner=parentWidget()) move(owner->frameGeometry().center()-QPoint(width()/2,height()/2));
    }
    show();
    raise();
    activateWindow();
    search->setFocus();
}

void SettingsWindow::hideEvent(QHideEvent *event)
{
    lastGeometry=geometry();
    QDialog::hideEvent(event);
}

void SettingsWindow::setActionHandler(const QString &key,const QString &label,std::function<void()> run)
{
    if(auto *r=rows.value(key)) r->setAction(label,std::move(run));
}

void SettingsWindow::setEngineNote(SettingRow::EngineNote fn)
{
    for(auto *r : std::as_const(rows)) r->setEngineNote(fn);
}

QStringList SettingsWindow::resetPageKeys() const
{
    QStringList keys;
    const QString category=currentCategory();
    if(!store || category.isEmpty()) return keys;
    for(const auto *spec : inCategory(category)) {
        const auto *r=rows.value(spec->key);
        if(r && r->resettable() && store->isModified(spec->key)) keys<<spec->key;
    }
    return keys;
}

// One history group, so one undo brings every row back. Engine rows send
// their load-time values one by one; a send refused while the engine is busy
// with the previous one shows its reason on that row's note line.
void SettingsWindow::resetPage()
{
    const auto keys=resetPageKeys();
    if(keys.isEmpty()) return;
    QStringList titles;
    for(const auto &key : keys) titles<<rows.value(key)->spec().title;
    QString title=currentCategory();
    for(const auto &category : categories()) if(category.id==title) title=category.title;
    const bool go=confirmReset?confirmReset(titles):
        QMessageBox::question(this,"Reset page","Reset these settings on "+title+"?\n\n• "+titles.join("\n• "),
                              QMessageBox::Reset|QMessageBox::Cancel,QMessageBox::Cancel)==QMessageBox::Reset;
    if(!go) return;
    resetLabel="Reset page: "+title;
    store->beginGroup(resetLabel);
    for(const auto &key : keys) store->reset(key);
    store->endGroup();
    refresh();
    undoText->setText(QString("Reset %1 %2 on %3.").arg(keys.size()).arg(keys.size()==1?"setting":"settings",title));
    undoBar->show();
    undoTimer->start();
}

void SettingsWindow::undoReset()
{
    undoTimer->stop();
    undoBar->hide();
    if(!store || !store->canUndo() || store->history().constLast().label!=resetLabel) return;
    store->undo();
    refresh();
}

// The current category's page, or settingsEngineEmpty for an engine category
// (not Engine startup, which lives in the app settings) with no model loaded.
void SettingsWindow::showPage()
{
    const QString id=currentCategory();
    if(!pageIndex.contains(id)) return;
    bool engine=false;
    for(const auto &category : categories()) if(category.id==id) engine=category.engine && id!="startup";
    const bool empty=engine && haveModel && !haveModel();
    pages->setCurrentWidget(empty?engineEmpty:pages->widget(pageIndex.value(id)));
}

bool SettingsWindow::engineEmptyShown() const
{
    return pages->currentWidget()==engineEmpty;
}

void SettingsWindow::setEngineState(std::function<QJsonObject()> fn)
{
    for(auto *r : std::as_const(rows)) r->setEngineState(fn);
}

void SettingsWindow::setEngineModel(std::function<bool()> have,std::function<void()> open)
{
    haveModel=std::move(have);
    openModel=std::move(open);
    showPage();
}
