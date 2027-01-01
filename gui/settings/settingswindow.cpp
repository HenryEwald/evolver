// gui/settings/settingswindow.cpp: D-275 Task 14, the Settings window.
#include "settings/settingswindow.h"
#include "settings/enginesettings.h"
#include "settings/historysheet.h"
#include "settings/profilemenu.h"
#include "settings/settingsstore.h"
#include "settings/settingspec.h"
#include "settings/settingssearch.h"
#include "appsettings.h"
#include "theme.h"
#include "feedback.h"
#include "testwritepolicy.h"

#include <QAbstractSpinBox>
#include <QClipboard>
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QGuiApplication>
#include <QStandardPaths>
#include <QFrame>
#include <QGridLayout>
#include <QDir>
#include <array>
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
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace {
// D-275 Task 32: QScrollArea::sizeHint lays out its whole page, and the page
// stack asks every page on first show (about 70 ms over the registry). The
// window has a fixed start size, so a page needs no content-based hint.
class PageScroll : public QScrollArea
{
public:
    using QScrollArea::QScrollArea;
    QSize sizeHint() const override { return QSize(560,480); }
};
}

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
    // Task 32: no refresh here; open() refreshes before the first show.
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
    search->setAccessibleName("Search settings");
    search->setPlaceholderText("Search settings…");
    search->setClearButtonEnabled(true);
    Theme::themed(search->addAction(QIcon(),QLineEdit::LeadingPosition),"search");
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
    connect(restartChip,&QToolButton::clicked,this,[this] { selectCategory("startup"); });
    connect(modifiedChip,&QToolButton::toggled,this,[this] { applyFilter(true); });
    connect(engineChip,&QToolButton::toggled,this,[this] { applyFilter(true); });
    connect(search,&QLineEdit::textChanged,this,[this] { applyFilter(true); });
    search->installEventFilter(this);
    root->addLayout(top);

    // Task 29: Engine startup changes wait for a restart. The banner offers it
    // now; Later hides the banner until the waiting keys change.
    restartBanner=new QFrame;
    restartBanner->setObjectName("settingsRestartBanner");
    restartBanner->setFrameShape(QFrame::StyledPanel);
    restartBanner->setAutoFillBackground(true);
    recolour();
    auto bannerLine=new QHBoxLayout(restartBanner);
    bannerLine->setContentsMargins(10,6,8,6);
    auto bannerIcon=new QLabel;
    Theme::themed(bannerIcon,"refresh-cw");
    bannerLine->addWidget(bannerIcon);
    restartBannerText=new QLabel;
    restartBannerText->setObjectName("settingsRestartBannerText");
    restartBannerText->setTextFormat(Qt::PlainText);
    bannerLine->addWidget(restartBannerText,1);
    restartNowButton=new QPushButton("Restart engine");
    restartNowButton->setObjectName("settingsRestartNow");
    restartNowButton->setToolTip("Restart the engine with the new startup options");
    restartNowButton->setEnabled(false);
    Theme::setRole(restartNowButton,"caution","power");
    connect(restartNowButton,&QPushButton::clicked,this,[this] { if(restartRun) restartRun(); refreshRestart(); });
    bannerLine->addWidget(restartNowButton);
    auto laterButton=new QPushButton("Later");
    laterButton->setObjectName("settingsRestartLater");
    laterButton->setToolTip("Hide this until another change waits for a restart");
    connect(laterButton,&QPushButton::clicked,this,[this] {
        restartDismissed=restartKeys();
        refreshRestart();
    });
    bannerLine->addWidget(laterButton);
    restartBanner->hide();
    root->addWidget(restartBanner);

    auto body=new QHBoxLayout;
    body->setSpacing(8);
    categoriesList=new QListWidget;
    categoriesList->setObjectName("settingsCategories");
    categoriesList->setAccessibleName("Settings categories");
    categoriesList->setIconSize(QSize(18,18));
    categoriesList->setFixedWidth(230);
    // Task 32: the page stack, each scroll area and each page get their
    // parents before their rows, so no populated page is reparented
    // (each reparent repolishes and recolours every row below it).
    pages=new QStackedWidget(this);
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
        auto item=new QListWidgetItem(category.title);
        Theme::themed(item,category.icon);
        item->setData(categoryRole,category.id);
        categoriesList->addItem(item);

        auto scroll=new PageScroll(pages);
        scroll->setObjectName("settingsPage_"+category.id);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setFocusPolicy(Qt::NoFocus);   // Task 31: Tab goes to the rows, not the page frame
        pageIndex.insert(category.id,pages->addWidget(scroll));
        auto page=new QWidget;
        scroll->setWidget(page);
        auto layout=new QVBoxLayout(page);
        layout->setContentsMargins(12,8,12,12);
        layout->setSpacing(4);
        auto heading=new QLabel(category.title,page);
        QFont font=heading->font();
        font.setPointSizeF(font.pointSizeF()*1.4);
        font.setBold(true);
        heading->setFont(font);
        layout->addWidget(heading);
        for(const auto *spec : inCategory(category.id)) {
            auto row=new SettingRow(*spec,store,page);
            rows.insert(spec->key,row);
            layout->addWidget(row);
        }
        if(category.id=="automation") layout->addWidget(buildAutomationSummary());
        if(category.id=="startup") layout->addWidget(buildStartupBar());
        layout->addStretch();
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
    // Task 28: engine changes as commands, on engine pages and in the footer.
    exportMenu=new QMenu(this);
    exportMenu->setObjectName("engineSettingsExport");
    {
        auto copy=exportMenu->addAction("Copy changes as commands");
        Theme::themed(copy,"copy");
        copy->setObjectName("engineSettingsCopy");
        connect(copy,&QAction::triggered,this,[this] { copyEngineChanges(); });
        auto save=exportMenu->addAction("Save as command file…");
        Theme::themed(save,"save");
        save->setObjectName("engineSettingsSave");
        connect(save,&QAction::triggered,this,[this] { saveEngineChanges(); });
        auto editor=exportMenu->addAction("Open in Editor");
        Theme::themed(editor,"file-code");
        editor->setObjectName("engineSettingsOpenEditor");
        connect(editor,&QAction::triggered,this,[this] {
            const auto text=engineChangeText();
            if(!text.isEmpty() && editorOpener) editorOpener(text);
        });
        connect(exportMenu,&QMenu::aboutToShow,this,[this,copy,save,editor] {
            const bool any=!engineChangeText().isEmpty();
            copy->setEnabled(any);save->setEnabled(any);editor->setEnabled(any && editorOpener);
            exportMenu->setToolTipsVisible(true);
            const QString why=any?QString():QStringLiteral("No engine setting has changed since the model loaded");
            copy->setToolTip(why);save->setToolTip(why);editor->setToolTip(why);
        });
    }
    pageExport=new QToolButton;
    pageExport->setObjectName("settingsEngineExportPage");
    pageExport->setText("Commands");
    pageExport->setToolTip("Engine settings changed since the model loaded, as commands");
    pageExport->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    pageExport->setPopupMode(QToolButton::InstantPopup);
    pageExport->setMenu(exportMenu);
    Theme::themed(pageExport,"terminal");
    pageExport->hide();
    pageBar->addWidget(pageExport);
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
    noMatch->setTextInteractionFlags(Qt::LinksAccessibleByMouse|Qt::LinksAccessibleByKeyboard);
    connect(noMatch,&QLabel::linkActivated,this,[this] { if(actionSearch) actionSearch(searchWords()); });
    noMatch->hide();
    right->addWidget(noMatch,1);
    body->addLayout(right,1);
    history=new HistorySheet(store);
    history->hide();
    body->addWidget(history);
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
    auto profileButton=button("settingsProfileButton","Profile: Default",QString());
    auto historyButton=button("settingsHistoryButton","History","history");
    auto exportButton=button("settingsExport","Export…","file-text");
    auto importButton=button("settingsImport","Import…","folder-open");
    auto commandsButton=button("settingsEngineExportButton","Engine commands","terminal");
    commandsButton->setEnabled(true);
    commandsButton->setToolTip("Engine settings changed since the model loaded, as commands");
    commandsButton->setMenu(exportMenu);
    // Task 27: the History side sheet and the window's undo keys.
    historyButton->setEnabled(true);
    historyButton->setCheckable(true);
    historyButton->setToolTip("Show the settings changes made in this session");
    connect(historyButton,&QPushButton::toggled,this,[this](bool on) { showHistory(on); });
    history->installEventFilter(this);
    historyToggle=historyButton;
    auto undoKey=new QShortcut(QKeySequence::Undo,this);
    undoKey->setObjectName("settingsUndoShortcut");
    connect(undoKey,&QShortcut::activated,this,[this] { if(this->store) this->store->undo(); });
    auto redoKey=new QShortcut(QKeySequence(Qt::CTRL|Qt::SHIFT|Qt::Key_Z),this);
    redoKey->setObjectName("settingsRedoShortcut");
    connect(redoKey,&QShortcut::activated,this,[this] { if(this->store) this->store->redo(); });
    // Task 26: profiles.
    auto profileMenu=new QMenu(profileButton);
    profileMenu->setObjectName("settingsProfileMenu");
    Settings::attachProfileMenu(profileMenu,store,this);
    profileButton->setMenu(profileMenu);
    profileButton->setEnabled(true);
    profileButton->setToolTip("Apply, save, export or import a settings profile");
    auto showProfile=[profileButton](const QString &name) { profileButton->setText("Profile: "+name); };
    showProfile(store->activeProfile());
    connect(store,&SettingsStore::activeProfileChanged,profileButton,showProfile);
    exportButton->setEnabled(true);
    exportButton->setToolTip("Save settings to a profile file");
    connect(exportButton,&QPushButton::clicked,this,[this] { Settings::exportProfileFile(store,this); });
    importButton->setEnabled(true);
    importButton->setToolTip("Apply settings from a profile file");
    connect(importButton,&QPushButton::clicked,this,[this] { Settings::importProfileFile(store,this); });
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
    applyTabOrder();
}


namespace {
// The widgets under `root` that Tab stops on, in child order. The parts
// inside a spin box or combo box follow their owner and are left out.
QList<QWidget *> tabStops(QWidget *root)
{
    QList<QWidget *> out;
    if(!root) return out;
    for(auto *w : root->findChildren<QWidget *>()) {
        if(w->isWindow() || !(w->focusPolicy()&Qt::TabFocus)) continue;
        bool inner=false;
        for(auto *p=w->parentWidget();p && p!=root;p=p->parentWidget())
            if(p->isWindow() || qobject_cast<QAbstractSpinBox *>(p) || qobject_cast<QComboBox *>(p)) { inner=true;break; }
        if(!inner) out<<w;
    }
    return out;
}
} // namespace

// Task 31: Tab runs search, filters, the restart banner, the category list,
// the rows of each page top to bottom, the page buttons, the no-match link,
// the History sheet and the footer. Hidden pages stay in the chain; Qt skips
// widgets that are not visible.
void SettingsWindow::applyTabOrder()
{
    QList<QWidget *> chain{search,modifiedChip,engineChip,restartChip,restartNowButton,
                           findChild<QPushButton *>("settingsRestartLater"),categoriesList};
    for(int i=0;i<pages->count();++i) {
        auto *page=pages->widget(i);
        if(auto *scroll=qobject_cast<QScrollArea *>(page)) chain<<tabStops(scroll->widget());
        else chain<<tabStops(page);
    }
    chain<<pageExport<<resetPageButton<<noMatch<<tabStops(history);
    for(const char *name : {"settingsProfileButton","settingsHistoryButton","settingsExport","settingsImport",
                            "settingsEngineExportButton","settingsResetUndoButton"})
        chain<<findChild<QPushButton *>(name);
    chain.removeAll(nullptr);
    for(int i=1;i<chain.size();++i) setTabOrder(chain.at(i-1),chain.at(i));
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
    refreshRestart();
    refreshAutomation();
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
            setRowVisible(r,show);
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
    if(automationPanel) if(auto *r=rows.value("automation/*")) automationPanel->setVisible(rowShown(r));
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

void SettingsWindow::showHistory(bool on)
{
    history->setVisible(on);
    if(historyToggle && historyToggle->isChecked()!=on) historyToggle->setChecked(on);
}

// Down/Up move between visible rows, Enter focuses the row's control, Esc
// clears the search; with the search empty Esc reaches QDialog, which closes.
bool SettingsWindow::eventFilter(QObject *watched,QEvent *event)
{
    if(watched==history && event->type()==QEvent::HideToParent && historyToggle) historyToggle->setChecked(false);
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

// FIX-479: the colours that are set by hand; Theme::apply() renews the icons.
void SettingsWindow::recolour()
{
    const auto fill=Theme::selectedFill(Theme::current());
    QPalette p=restartBanner->palette();
    p.setColor(QPalette::Window,fill);
    p.setColor(QPalette::WindowText,Theme::readableOn(fill));
    restartBanner->setPalette(p);
    refreshAutomation();
}

void SettingsWindow::changeEvent(QEvent *event)
{
    QDialog::changeEvent(event);
    // Later: the new style sheet still puts the old palettes of the parts back.
    if((event->type()==QEvent::PaletteChange || event->type()==QEvent::StyleChange) && restartBanner && !recolourQueued) {
        recolourQueued=true;
        QTimer::singleShot(0,this,[this] { recolourQueued=false;recolour(); });
    }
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

// D-275 Task 24: Show in Settings. Clears a search or filter that hides the
// row, opens the window at its category, selects it and flashes it.
bool SettingsWindow::showRow(const QString &key)
{
    auto *r=rows.value(key);
    if(!r) return false;
    if(!rowShown(r)) {
        modifiedChip->setChecked(false);engineChip->setChecked(false);
        search->clear();
        applyFilter();
    }
    open(r->spec().category);
    selectRow(key);
    r->setProperty("settingFlashes",r->property("settingFlashes").toInt()+1);
    Feedback::flash(r);
    return true;
}

void SettingsWindow::hideEvent(QHideEvent *event)
{
    lastGeometry=geometry();
    if(store) store->endPreview();   // Task 22: a hover preview never outlives the window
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
    // Task 32: rows of this page take the visibility the filter gave them
    // while the page was not shown (setRowVisible).
    for(auto it=pendingVisible.begin();it!=pendingVisible.end();) {
        if(it.key()->spec().category==id) { it.key()->setVisible(it.value());it=pendingVisible.erase(it); }
        else ++it;
    }
    pages->setCurrentWidget(empty?engineEmpty:pages->widget(pageIndex.value(id)));
    pageExport->setVisible(engine && !empty);
}

bool SettingsWindow::engineEmptyShown() const
{
    return pages->currentWidget()==engineEmpty;
}

void SettingsWindow::setEngineState(std::function<QJsonObject()> fn)
{
    engineState=fn;
    for(auto *r : std::as_const(rows)) r->setEngineState(fn);
}

void SettingsWindow::setEngineModel(std::function<bool()> have,std::function<void()> open)
{
    haveModel=std::move(have);
    openModel=std::move(open);
    showPage();
}

// Task 18: the Automation page. The rows mirror the Automation dialog, which
// stays the only place that changes them (it validates folders and budgets).
QWidget *SettingsWindow::buildAutomationSummary()
{
    automationPanel=new QFrame;
    automationPanel->setObjectName("settingsAutomationSummary");
    auto grid=new QGridLayout(automationPanel);
    grid->setContentsMargins(28,8,12,8);
    grid->setHorizontalSpacing(16);
    grid->setVerticalSpacing(8);
    auto value=[&](int at,const QString &title,const QString &name) {
        auto label=new QLabel(title);
        label->setTextFormat(Qt::PlainText);
        grid->addWidget(label,at,0);
        auto text=new QLabel;
        text->setObjectName(name);
        text->setTextFormat(Qt::PlainText);
        text->setTextInteractionFlags(Qt::TextSelectableByMouse);
        grid->addWidget(text,at,1);
        return text;
    };
    automationAttach=value(0,"Agent attachment","settingsAutomationAttach");
    automationFolders=value(1,"Project folders","settingsAutomationFolders");
    auto consentTitle=new QLabel("Agent consent");
    grid->addWidget(consentTitle,2,0);
    auto consent=new QWidget;
    auto line=new QHBoxLayout(consent);
    line->setContentsMargins(0,0,0,0);
    line->setSpacing(6);
    const QList<std::array<QString,3>> levels{{"explain","book-open","Explain"},
                                              {"ask","message-circle-question","Ask"},
                                              {"edit","pencil","Edit"}};
    for(const auto &level : levels) {
        auto mark=new QToolButton;
        mark->setObjectName("settingsConsent_"+level[0]);
        mark->setProperty("iconName",level[1]);
        mark->setText(level[2]);
        mark->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        mark->setAutoRaise(true);
        mark->setFocusPolicy(Qt::NoFocus);

        mark->setAccessibleName(level[2]);
        consentMarks.insert(level[0],mark);
        line->addWidget(mark);
    }
    line->addStretch();
    grid->addWidget(consent,2,1);
    automationBudget=value(3,"Budgets","settingsAutomationBudget");
    automationEditButton=new QPushButton("Edit…");
    automationEditButton->setObjectName("settingsAutomationEdit");
    automationEditButton->setToolTip("Open the Automation dialog");
    automationEditButton->setEnabled(false);
    Theme::setRole(automationEditButton,"command","pen-line");
    connect(automationEditButton,&QPushButton::clicked,this,[this] {
        if(automationEdit) automationEdit();
        refresh();
    });
    grid->addWidget(automationEditButton,4,1,Qt::AlignLeft);
    grid->setColumnStretch(1,1);
    return automationPanel;
}

QWidget *SettingsWindow::buildStartupBar()
{
    auto bar=new QWidget;
    bar->setObjectName("settingsStartupBar");
    auto line=new QHBoxLayout(bar);
    line->setContentsMargins(28,8,12,8);
    auto text=new QLabel("Changes here apply when the engine restarts.");
    text->setTextFormat(Qt::PlainText);
    line->addWidget(text,1);
    startupOpenButton=new QPushButton("Open Startup options…");
    startupOpenButton->setObjectName("settingsStartupOpen");
    startupOpenButton->setToolTip("Every engine option, with the command line it gives and Restart");
    startupOpenButton->setEnabled(false);
    Theme::setRole(startupOpenButton,"command","server-cog");
    connect(startupOpenButton,&QPushButton::clicked,this,[this] { if(startupOpen) startupOpen(); });
    line->addWidget(startupOpenButton);
    return bar;
}

void SettingsWindow::setAutomation(std::function<AutomationSummary()> read,std::function<void()> edit)
{
    automationRead=std::move(read);
    automationEdit=std::move(edit);
    automationEditButton->setEnabled(bool(automationEdit));
    // The summary's Edit… replaces the registry row's own button.
    if(auto *r=rows.value("automation/*"))
        if(auto *button=r->findChild<QPushButton *>("settingAction_"+SettingRow::objectSuffix("automation/*")))
            button->hide();
    refreshAutomation();
}

void SettingsWindow::refreshAutomation()
{
    if(!automationPanel) return;
    const AutomationSummary s=automationRead?automationRead():AutomationSummary();
    automationAttach->setText(s.attach?"Allowed":"Not allowed");
    automationFolders->setText(s.folders==1?QString("1 folder"):QString("%1 folders").arg(s.folders));
    automationBudget->setText(s.budget.isEmpty()?QString("Default"):s.budget);
    // The current level uses the selection pair (contrast checked in
    // test_settingssearch); the others keep the page colours.
    const auto fill=Theme::selectedFill(Theme::current());
    for(auto it=consentMarks.cbegin();it!=consentMarks.cend();++it) {
        auto *mark=it.value();
        const bool current=it.key()==s.consent;
        mark->setProperty("current",current);
        QPalette p=palette();
        if(current) {
            p.setColor(QPalette::Window,fill);
            p.setColor(QPalette::Button,fill);
            p.setColor(QPalette::WindowText,Theme::readableOn(fill));
            p.setColor(QPalette::ButtonText,Theme::readableOn(fill));
        }
        mark->setPalette(p);
        mark->setAutoFillBackground(current);
        mark->setIcon(Theme::icon(mark->property("iconName").toString()));
        mark->setToolTip(current?"Current consent level":QString());
    }
}

void SettingsWindow::setStartup(std::function<QVariantMap()> running,std::function<void()> open)
{
    startupRunning=std::move(running);
    startupOpen=std::move(open);
    startupOpenButton->setEnabled(bool(startupOpen));
    refreshRestart();
}

// Engine startup keys whose stored value is not what the running engine was
// started with. Paths compare without separator or case differences.
QStringList SettingsWindow::restartKeys() const
{
    if(!store || !startupRunning) return QStringList();
    return pendingRestartKeys(store,startupRunning());
}

QStringList SettingsWindow::pendingRestartKeys(const SettingsStore *store,const QVariantMap &running)
{
    QStringList keys;
    if(!store) return keys;
    for(const auto *spec : inCategory("startup")) {
        if(spec->scope!=Scope::EngineStartup) continue;
        const auto stored=store->value(spec->key);
        const auto now=running.value(spec->key,spec->defaultValue);
        const bool same=spec->type==Type::Path?
            QDir::cleanPath(QDir::fromNativeSeparators(stored.toString())).compare(
                QDir::cleanPath(QDir::fromNativeSeparators(now.toString())),Qt::CaseInsensitive)==0:
            // No -p option (0) runs one thread, like -p1.
            spec->key==QLatin1String("engineStartup/threads")?qMax(1,stored.toInt())==qMax(1,now.toInt()):
            stored.toString()==now.toString();
        if(!same) keys<<spec->key;
    }
    return keys;
}

void SettingsWindow::refreshRestart()
{
    const auto keys=restartKeys();
    QStringList titles;
    for(const auto &key : keys) if(const auto *spec=Settings::find(key)) titles<<spec->title;
    restartChip->setText(QString::number(keys.size()));
    restartChip->setToolTip(keys.isEmpty()?QString("Changes waiting for an engine restart"):
        QString("Waiting for an engine restart: %1").arg(titles.join(", ")));
    restartChip->setVisible(!keys.isEmpty());
    // A key that stops waiting leaves the dismissed set, so it shows again when it returns.
    for(int i=restartDismissed.size()-1;i>=0;--i) if(!keys.contains(restartDismissed.at(i))) restartDismissed.removeAt(i);
    restartBannerText->setText(keys.size()==1?QString("1 change applies when the engine restarts"):
        QString("%1 changes apply when the engine restarts").arg(keys.size()));
    restartBannerText->setToolTip(titles.join(", "));
    restartNowButton->setEnabled(bool(restartRun));
    bool fresh=false;     // a key that was not waiting when Later was pressed
    for(const auto &key : keys) fresh=fresh || !restartDismissed.contains(key);
    restartBanner->setVisible(fresh);
}

void SettingsWindow::setRestart(std::function<void()> restart)
{
    restartRun=std::move(restart);
    refreshRestart();
}

bool SettingsWindow::restartBannerShown() const
{
    return restartBanner && !restartBanner->isHidden();
}

// Task 28: the modified Engine rows as the commands that set them, under a
// comment naming the model and when it loaded.
QString SettingsWindow::engineChangeText() const
{
    if(!store || !store->haveEngineBaseline()) return QString();
    const auto commands=store->engineChangeCommands(engineState?engineState():QJsonObject());
    if(commands.isEmpty()) return QString();
    QString model=engineLabel?engineLabel():QString();
    const QString prefix=QStringLiteral("Engine · ");
    model=model.startsWith(prefix)?model.mid(prefix.size()):QString();
    if(model=="model" || model=="no model") model.clear();
    return EngineSettings::changeScript(commands,model,store->engineBaselineTime());
}

bool SettingsWindow::copyEngineChanges()
{
    const auto text=engineChangeText();
    if(text.isEmpty()) return false;
    QGuiApplication::clipboard()->setText(text);
    return true;
}

void SettingsWindow::saveEngineChanges()
{
    const auto text=engineChangeText();
    if(text.isEmpty()) return;
    const QString folder=QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    QString path=QFileDialog::getSaveFileName(this,"Save engine settings",folder+"/engine-settings.cmd",
                                              "Command file (*.cmd)");
    if(path.isEmpty()) return;
    if(!path.endsWith(".cmd",Qt::CaseInsensitive)) path+=".cmd";
    QString why;
    if(TestWritePolicy::writeRefused(path,&why)) {
        QMessageBox::warning(this,"Save engine settings",why);
        return;
    }
    QFile file(path);
    if(!file.open(QIODevice::WriteOnly|QIODevice::Truncate|QIODevice::Text)) {
        QMessageBox::warning(this,"Save engine settings","Cannot write "+path+": "+file.errorString());
        return;
    }
    file.write(text.toUtf8());
}

// D-275 Task 32: showing or hiding a row whose page is not on screen costs
// a polish and a layout pass each (about 0.3 ms), which put a cleared search
// over its 16 ms budget. Such rows keep the wanted state here and take it
// when showPage() brings their page up; rowShown() reads the wanted state.
void SettingsWindow::setRowVisible(SettingRow *r,bool show)
{
    if(r->parentWidget() && r->parentWidget()->isVisible()) {
        pendingVisible.remove(r);
        if(r->isHidden()==show) r->setVisible(show);
    } else if(r->isHidden()!=show) pendingVisible.remove(r);
    else pendingVisible.insert(r,show);
}

bool SettingsWindow::rowShown(SettingRow *r) const
{
    return pendingVisible.value(r,!r->isHidden());
}
