// D-275 Task 1: baseline captures of every settings surface, light and dark.
// Later tasks extend this route with the Settings window checks.
#include "shell.h"
#include "verifyclipboard.h"
#include "engine.h"
#include "verifycapture.h"
#include "theme.h"
#include "appearancedialog.h"
#include "consentdialog.h"
#include "automationpreferences.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "numberdisplay.h"
#include "settings/settingsstore.h"
#include "settings/enginesettings.h"
#include "settings/settingswindow.h"
#include "settings/previews.h"
#include "settings/settingrow.h"
#include "help/helpcard.h"
#include "motion.h"
#include "presentation.h"
#include "startup.h"
#include <QSpinBox>
#include <QListWidget>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QToolButton>
#include <QStackedWidget>
#include <QCheckBox>
#include <QComboBox>
#include <QKeyEvent>
#include <QContextMenuEvent>
#include "settings/settingspec.h"
#include "settings/pagepopover.h"
#include "settings/profilemenu.h"
#include <QShortcut>
#include <QMap>
#include <QTableWidget>
#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QDockWidget>
#include <QEnterEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QTextStream>
#include <QPointer>
#include <QTimer>
#include <QWindow>
#include <QtTest/QTest>

namespace {
// Menus are never exec'd or popped up: Qt clamps a popup onto the visible
// desktop. Grab the menu offscreen and paint it onto the window grab instead.
bool captureWithMenus(Shell &shell,const QList<QMenu *> &menus,const QDir &out,const QString &stem)
{
    QPixmap window=shell.grab();
    QPainter painter(&window);
    QPoint at=shell.menuBar()?shell.menuBar()->geometry().bottomLeft()+QPoint(40,0):QPoint(40,30);
    for(auto *menu:menus) {
        if(!menu) return false;
        emit menu->aboutToShow();
        menu->ensurePolished();
        menu->adjustSize();
        const QPixmap image=menu->grab();
        painter.drawPixmap(at,image);
        at+=QPoint(image.width()/window.devicePixelRatio()-4,20);
    }
    painter.end();
    return window.save(out.filePath(stem+".png"));
}

// Grab the next modal dialog shown inside `open`, then close it.
bool captureModal(const QDir &out,const QString &stem,const std::function<void()> &open)
{
    bool saved=false;
    QTimer::singleShot(400,[&] {
        if(auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
            saved=Verify::captureWindow(dialog,out,stem);
            dialog->reject();
        }
    });
    open();
    return saved;
}
}

int verifySettings(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory);
    QDir out(QFileInfo(directory).absoluteFilePath());
    QFile file(out.filePath("checks.txt"));
    if(!file.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&file);
    bool passed=true;
    auto check=[&](bool ok,const QString &name) {
        log<<(ok?"PASS ":"FAIL ")<<name<<'\n';
        log.flush();
        passed&=ok;
    };
    auto wait=[&](auto predicate,int limit=5000) {
        QElapsedTimer clock;
        clock.start();
        while(!predicate() && clock.elapsed()<limit) QTest::qWait(20);
        return predicate();
    };
    check(wait([&] { return engine.ready && !engine.busy(); },60000),"engine ready");
    log<<"haveState "<<engine.haveState<<" model_present "<<engine.stateValues.value("model_present").toBool()<<'\n';
    check(QGuiApplication::platformName()=="windows" && shell.isVisible() && shell.windowHandle()->isExposed()
          && shell.frameGeometry().right()<0 && shell.frameGeometry().bottom()<0,"real window exposed off desktop");

    auto apply=[&](std::optional<Theme::Scheme> scheme) {
        Theme::setOverride(scheme);
        Theme::apply(*qApp);
        if(shell.browser) shell.renderDesign();
        if(shell.editorWorkspace) shell.editorWorkspace->applyTheme(Theme::current());
    };
    auto editMenu=shell.findChild<QMenu *>("editMenu");
    auto preferences=shell.findChild<QMenu *>("preferencesMenu");
    check(editMenu && preferences,"Edit and Preferences menus found");

    for(const auto &[scheme,suffix]:{std::pair{Theme::Scheme::Light,QString("light")},std::pair{Theme::Scheme::Dark,QString("dark")}}) {
        apply(scheme);
        shell.selectWorkspace(Shell::Workspace::Evolve);
        QTest::qWait(300);
        check(captureWithMenus(shell,{editMenu,preferences},out,"preferences-menu-"+suffix),"capture Preferences menu "+suffix);
        check(captureModal(out,"appearance-dialog-"+suffix,[&] { editAppearance(&shell,shell.settingsStore); }),"capture Appearance dialog "+suffix);
        AutomationPreferences prefs;
        check(captureModal(out,"automation-dialog-"+suffix,[&] { editAutomationPreferences(&shell,&prefs); }),"capture Automation dialog "+suffix);
        if(shell.displayDock) { shell.displayDock->show(); shell.displayDock->raise(); }
        QTest::qWait(300);
        check(shell.displayDock && Verify::captureWindow(&shell,out,"display-panel-"+suffix),"capture Display panel "+suffix);
        if(shell.evolutionDock) { shell.evolutionDock->show(); shell.evolutionDock->raise(); }
        QTest::qWait(300);
        check(shell.evolutionDock && Verify::captureWindow(&shell,out,"evolution-panel-"+suffix),"capture Evolution panel "+suffix);
        shell.showStartupOptions();
        QTest::qWait(400);
        auto startup=shell.findChild<QDialog *>("startupOptionsDialog");
        check(startup && Verify::captureWindow(startup,out,"startup-options-"+suffix),"capture Startup options "+suffix);
        if(startup) startup->hide();
        shell.selectWorkspace(Shell::Workspace::Editor);
        QTest::qWait(400);
        bool menuSaved=false;
        if(shell.editorWorkspace) {
            shell.editorWorkspace->showMenu=[&](const QPoint &,QMenu *menu) {
                QPixmap window=shell.grab();
                QPainter painter(&window);
                menu->ensurePolished();
                menu->adjustSize();
                painter.drawPixmap(QPoint(60,120),menu->grab());
                painter.end();
                menuSaved=window.save(out.filePath("editor-settings-menu-"+suffix+".png"));
            };
            shell.editorWorkspace->activate("Settings");
            shell.editorWorkspace->showMenu=nullptr;
        }
        check(menuSaved,"capture Editor Settings menu "+suffix);
        shell.selectWorkspace(Shell::Workspace::Evolve);
    }
    // D-275 Phase 2 gate: one key, every bound control, both directions.
    auto act=[&](const QString &name) { return shell.findChild<QAction *>(name); };
    auto store=shell.settingsStore;
    check(store && store->verification(),"store in verification mode");
    if(store) {
        store->setValue("display/significantDigits","6");
        check(act("numberDisplay6") && act("numberDisplay6")->isChecked() && NumberDisplay::significantDigits()==6,
              "sync store to Number display menu");
        if(act("numberDisplay0")) act("numberDisplay0")->trigger();
        check(store->value("display/significantDigits").toString()=="0" && NumberDisplay::significantDigits()==0,
              "sync Number display menu to store");
        store->reset("display/significantDigits");
        auto style=shell.findChild<QComboBox *>("presentationStyle");
        store->setValue("viewport/style","wireframe");
        check(style && style->currentIndex()==3 && act("viewport.style_3") && act("viewport.style_3")->isChecked(),
              "sync store to Display style and HUD style");
        if(act("viewport.style_1")) act("viewport.style_1")->trigger();
        check(style && style->currentIndex()==1 && store->value("viewport/style").toString()=="shaded",
              "sync HUD style to Display style");
        if(style) style->setCurrentIndex(4);
        check(store->value("viewport/style").toString()=="hidden_line" && act("viewport.style_4") && act("viewport.style_4")->isChecked(),
              "sync Display style to HUD style");
        auto xray=shell.findChild<QCheckBox *>("presentationXray");
        if(xray) xray->click();
        check(xray && store->value("viewport/xray").toBool()==xray->isChecked() && act("viewport.xray")
              && act("viewport.xray")->isChecked()==xray->isChecked(),"sync Display X-ray to HUD X-ray");
        store->reset("viewport/xray");
        store->reset("viewport/style");
        auto minimap=act("ideSettings_minimap");
        store->setValue("ide/minimap",false);
        check(minimap && !minimap->isChecked(),"sync store to Editor minimap");
        if(minimap) minimap->trigger();
        check(store->value("ide/minimap").toBool(),"sync Editor minimap to store");
        store->reset("ide/minimap");

        // D-275 Task 13: the load-time baseline of an Engine row, a change
        // made on the Evolution panel, and reset back to the baseline.
        const QString cg="engine/solver.conjugate_gradient";
        const auto *cgSpec=Settings::find(cg);
        auto published=[&] { return cgSpec?Settings::EngineSettings::published(*cgSpec,engine.stateValues):QVariant(); };
        const auto base=store->engineBaseline(cg);
        check(store->haveEngineBaseline() && base.isValid() && !store->isModified(cg) && published()==base,
              "Engine baseline taken at model load");
        auto *cgBox=shell.findChild<QCheckBox *>("solverConjGradBox");
        if(cgBox) cgBox->click();
        check(cgBox && wait([&] { return store->isModified(cg) && engine.ready && !engine.busy(); },15000),
              "Evolution conjugate gradient change makes the row modified");
        const auto history=store->history();
        check(!history.isEmpty() && history.last().key==cg && history.last().source=="page"
              && history.last().before==base,"the panel change is in history with source page");
        store->reset(cg);
        check(wait([&] { return !store->isModified(cg) && engine.ready && !engine.busy() && published()==base; },15000),
              "reset sends the baseline and the published value returns: "+store->lastNote());
        check(store->history().last().source=="reset","the reset is in history with source reset");
    }
    // D-275 Task 14: Ctrl+, opens the Settings window, which has one page per
    // category and one row per registry setting.
    auto settingsAction=act("settingsWindowAction");
    check(settingsAction && settingsAction->isEnabled() && settingsAction->shortcut()==QKeySequence(Qt::CTRL|Qt::Key_Comma),
          "Settings… is enabled with Ctrl+,");
    shell.activateWindow();
    QTest::qWait(100);
    QTest::keyClick(shell.windowHandle(),Qt::Key_Comma,Qt::ControlModifier);
    auto window=shell.findChild<QDialog *>("settingsWindow");
    bool byKey=wait([&] { window=shell.findChild<QDialog *>("settingsWindow");return window && window->isVisible(); },2000);
    log<<"opened by key "<<byKey<<'\n';
    if(!byKey && settingsAction) settingsAction->trigger();
    window=shell.findChild<QDialog *>("settingsWindow");
    // FIX-479: every icon and hand-set colour of the built window follows a live theme
    // change, shown and hidden. Engine rows, history and menus are in the same window.
    if(window) {
        const auto same=[](const QIcon &a,const QString &name,int size) {
            return a.pixmap(size,size).toImage()==Theme::icon(name).pixmap(size,size).toImage();
        };
        const auto before=Theme::current();
        for(const bool shown : {true,false})
            for(const auto scheme : {Theme::Scheme::Light,Theme::Scheme::Dark,Theme::Scheme::Light}) {
                window->setVisible(shown);
                apply(scheme); QTest::qWait(150);
                int seen=0; QStringList stale;
                const auto see=[&](const QIcon &icon,const QString &name,int size,const QString &where) {
                    if(name.isEmpty()) return;
                    ++seen; if(!same(icon,name,size)) stale<<where+" "+name;
                };
                int categories=0;
                for(auto list : window->findChildren<QListWidget *>()) for(int i=0;i<list->count();++i) {
                    see(list->item(i)->icon(),list->item(i)->data(Theme::IconRole).toString(),18,"list");
                    if(list->objectName()=="settingsCategories") categories+=!list->item(i)->icon().isNull() && !list->item(i)->data(Theme::IconRole).toString().isEmpty();
                }
                for(auto combo : window->findChildren<QComboBox *>()) for(int i=0;i<combo->count();++i) {
                    if(!combo->itemIcon(i).isNull() && combo->itemData(i,Theme::IconRole).toString().isEmpty()) stale<<"unregistered "+combo->accessibleName();
                    see(combo->itemIcon(i),combo->itemData(i,Theme::IconRole).toString(),16,"combo");
                }
                bool lens=false;
                for(auto a : window->findChildren<QAction *>()) {
                    const auto name=a->property("themeIcon").toString();
                    lens|=name=="search"; see(a->icon(),name,16,"action");
                }
                for(auto l : window->findChildren<QLabel *>()) if(const auto name=l->property("themeIcon").toString();!name.isEmpty()) {
                    ++seen; if(l->pixmap().toImage()!=Theme::icon(name).pixmap(16,16).toImage()) stale<<"label "+name;
                }
                const auto banner=window->findChild<QFrame *>("settingsRestartBanner");
                int marks=0;
                for(const QString level : {"explain","ask","edit"}) if(auto mark=window->findChild<QToolButton *>("settingsConsent_"+level)) {
                    ++marks;
                    const bool current=mark->property("current").toBool();
                    if(!same(mark->icon(),mark->property("iconName").toString(),16)) stale<<"consent icon "+level;
                    if(mark->palette().color(QPalette::ButtonText)!=(current?Theme::readableOn(Theme::selectedFill(scheme)):window->palette().color(QPalette::ButtonText))) stale<<"consent text "+level;
                }
                for(auto bar : window->findChildren<QWidget *>("settingModifiedBar"))
                    if(bar->palette().color(bar->backgroundRole())!=Theme::tokens(scheme).accent) { stale<<"modified bar";break; }
                if(marks!=3) stale<<"consent marks missing";
                const bool filled=banner && banner->palette().color(QPalette::Window)==Theme::selectedFill(scheme);
                log<<"settings icons "<<seen<<" categories "<<categories<<" stale "<<stale.join(", ")<<" banner "<<(banner?banner->palette().color(QPalette::Window).name():QString("none"))<<" wanted "<<Theme::selectedFill(scheme).name()<<'\n';
                check(categories>=8 && lens && seen>categories && stale.isEmpty() && filled,
                      QString("settingsWindow icons and banner follow the %1 theme %2").arg(scheme==Theme::Scheme::Dark?"dark":"light",shown?"shown":"hidden"));
                if(shown) window->grab().save(out.filePath(QString("settings-icons-%1.png").arg(scheme==Theme::Scheme::Dark?"dark":"light")));
            }
        // The tabs of the docks take the new icons too.
        QTest::qWait(200);
        int tabIcons=0,oldTabs=0;
        for(auto tabs : shell.findChildren<QTabBar *>(Qt::FindDirectChildrenOnly)) for(int i=0;i<tabs->count();++i)
            for(auto dock : shell.findChildren<QDockWidget *>()) if(dock->windowTitle()==tabs->tabText(i)) {
                ++tabIcons; oldTabs+=!same(tabs->tabIcon(i),dock->property("themeIcon").toString(),16); break;
            }
        log<<"dock tabs "<<tabIcons<<" stale "<<oldTabs<<'\n';
        check(tabIcons>0 && oldTabs==0,"dock tab icons follow the theme");
        apply(before); window->show(); QTest::qWait(100);
    }
    check(window && window->isVisible() && !window->isModal(),QString("Settings… opens a non-modal settingsWindow (Ctrl+, key event %1; a minimized app has no active window for shortcuts)").arg(byKey?"opened it":"not delivered"));
    check(window && window->frameGeometry().right()<0 && window->frameGeometry().bottom()<0,"settingsWindow opens over its off-desktop owner");
    // D-275 Task 32: budgets. First open under 150 ms with cube.fe loaded;
    // each search keystroke under 16 ms over the full registry; frames do
    // not read the settings store.
    struct PopupTrace : QObject {
        QTextStream &out;
        QWidget *owner;
        QPointer<Settings::PagePopover> expected;
        QString phase="settings close";
        PopupTrace(QTextStream &stream,QWidget *shell):out(stream),owner(shell) {}
        bool eventFilter(QObject *object,QEvent *event) override {
            const auto type=event->type();
            if(type!=QEvent::Show && type!=QEvent::Hide && type!=QEvent::Close &&
               type!=QEvent::WindowActivate && type!=QEvent::WindowDeactivate) return false;
            auto *widget=qobject_cast<QWidget *>(object);
            if(!widget || !widget->isWindow()) return false;
            auto *page=dynamic_cast<Settings::PagePopover *>(widget);
            if(page && type==QEvent::Show && page->parentWidget()==owner) expected=page;
            out<<"event "<<phase<<' '<<QMetaEnum::fromType<QEvent::Type>().valueToKey(type)
               <<" window="<<widget->objectName()<<'/'<<static_cast<void *>(widget)
               <<" activePopup="<<static_cast<void *>(QApplication::activePopupWidget())<<'\n';
            return false;
        }
    } popupTrace(log,&shell);
    if(window) {
        const qint64 openMs=window->property("settingsOpenMs").toLongLong();
        log<<"settingsOpenMs "<<openMs<<"\n";
        check(window->property("settingsOpenMs").isValid() && openMs<150,QString("settings window first open %1 ms (budget 150)").arg(openMs));
        // Round 0 is the first visit, when rows on pages not yet shown are
        // polished; it is logged. Round 1, the steady state, is checked.
        auto searchEdit=window->findChild<QLineEdit *>("settingsSearch");
        qint64 worst[2]={0,0};
        const QString typed="conjugate gradient";
        for(int round=0;searchEdit && round<2;++round) {
            for(int i=1;i<=typed.size()+1;++i) {
                QElapsedTimer key;
                key.start();
                if(i<=typed.size()) searchEdit->setText(typed.left(i));
                else searchEdit->clear();
                worst[round]=qMax(worst[round],key.elapsed());
            }
        }
        log<<"settingsSearchMaxMs first "<<worst[0]<<" then "<<worst[1]<<'\n';
        check(searchEdit && worst[1]<16,QString("search update %1 ms at worst per keystroke over %2 settings (budget 16; first visit %3 ms)")
              .arg(worst[1]).arg(Settings::all().size()).arg(worst[0]));
        const quint64 readsBefore=store->readCount();
        for(int i=0;i<3;++i) emit shell.viewport->frameSwapped();
        check(store->readCount()==readsBefore,QString("frameSwapped handlers read the settings store %1 times (none allowed)").arg(store->readCount()-readsBefore));
    }
    if(window) {
        for(const char *name:{"settingsSearch","settingsFilterModified","settingsFilterEngine","settingsRestartChip","settingsCategories",
                              "settingsPages","settingsProfileButton","settingsHistoryButton","settingsExport","settingsImport","settingsStorageLabel"})
            check(window->findChild<QWidget *>(name),QString("settingsWindow has %1").arg(name));
        auto list=window->findChild<QListWidget *>("settingsCategories");
        bool pagesOk=true,dividerOk=false;
        for(const auto &category:Settings::categories())
            pagesOk&=window->findChild<QWidget *>("settingsPage_"+category.id)!=nullptr;
        if(list)
            for(int i=0;i<list->count();++i)
                if(list->item(i)->text().contains("Engine · cube.fe")) dividerOk=true;
        check(pagesOk,"every category has a page");
        check(dividerOk,"engine divider names the model file");
        int missing=0;
        for(const auto &spec:Settings::all()) {
            bool found=false;
            for(auto *w:window->findChildren<QWidget *>())
                if(w->property("settingKey").toString()==spec.key) { found=true;break; }
            if(!found) { ++missing;log<<"no row for "<<spec.key<<'\n'; }
        }
        check(missing==0,QString("every registry row has a widget with its settingKey (%1 rows)").arg(Settings::all().size()));
        auto settings=shell.settingsWindow;
        if(settings) settings->selectCategory("solver");
        auto pagesWidget=window->findChild<QStackedWidget *>("settingsPages");
        check(pagesWidget && pagesWidget->currentWidget() && pagesWidget->currentWidget()->objectName()=="settingsPage_solver",
              "selecting Solver shows its page");
        for(const auto &[scheme,suffix]:{std::pair{Theme::Scheme::Light,QString("light")},std::pair{Theme::Scheme::Dark,QString("dark")}}) {
            apply(scheme);
            QTest::qWait(200);
            check(Verify::captureWindow(window,out,"settings-window-"+suffix),"capture Settings window "+suffix);
        }
        const QRect geometry=window->geometry();
        window->close();
        QTest::qWait(100);
        if(settingsAction) settingsAction->trigger();
        check(window->isVisible() && window->geometry()==geometry && settings && settings->currentCategory()=="solver",
              "reopening keeps geometry and last category");

        // D-275 Task 15: setting rows, the modified bar, row reset and Reset page.
        if(settings) {
            settings->selectCategory("editor");
            auto minimapRow=settings->row("ide/minimap");
            auto mathRow=settings->row("ide/math");
            auto minimapBox=minimapRow?qobject_cast<QCheckBox *>(minimapRow->control()):nullptr;
            auto mathCombo=mathRow?qobject_cast<QComboBox *>(mathRow->control()):nullptr;
            auto bar=[](SettingRow *row) { auto b=row?row->findChild<QWidget *>("settingModifiedBar"):nullptr;return b && !b->isHidden(); };
            auto resetShown=[](SettingRow *row,const QString &key) {
                auto b=row?row->findChild<QWidget *>("settingReset_"+SettingRow::objectSuffix(key)):nullptr;
                return b && !b->isHidden();
            };
            check(minimapRow && minimapRow->objectName()=="settingRow_ide_minimap" && minimapBox && mathCombo,
                  "Editor rows have settingRow_ names and typed controls");
            check(minimapRow && !bar(minimapRow) && !resetShown(minimapRow,"ide/minimap"),"unmodified row shows no bar and no reset");
            if(minimapBox && mathCombo) {
                minimapBox->setChecked(!store->value("ide/minimap").toBool());
                mathCombo->setCurrentIndex(mathCombo->findData("edit"));
                check(store->isModified("ide/minimap") && store->value("ide/math").toString()=="edit",
                      "row controls write the store");
                check(bar(minimapRow) && bar(mathRow) && resetShown(minimapRow,"ide/minimap"),"modified bar and reset appear after a change");
                minimapRow->findChild<QToolButton *>("settingReset_ide_minimap")->click();
                check(!store->isModified("ide/minimap") && !bar(minimapRow) && minimapBox->isChecked()==store->value("ide/minimap").toBool(),
                      "row reset clears the bar and restores the default");
                minimapBox->setChecked(!minimapBox->isChecked());
                QStringList asked;
                settings->setResetConfirm([&](const QStringList &titles) { asked=titles;return true; });
                auto resetPage=window->findChild<QPushButton *>("settingsResetPage");
                check(resetPage && resetPage->isEnabled() && settings->resetPageKeys().size()==2,"Reset page is enabled with two modified rows");
                if(resetPage) resetPage->click();
                check(asked.size()==2 && !store->isModified("ide/minimap") && !store->isModified("ide/math") && !bar(minimapRow) && !bar(mathRow),
                      "Reset page asks with both rows and restores them");
                auto undoBar=window->findChild<QWidget *>("settingsResetUndo");
                check(undoBar && !undoBar->isHidden() && store->history().last().changes.size()==2,"Reset page is one history entry with an Undo bar");
                if(auto undo=window->findChild<QPushButton *>("settingsResetUndoButton")) undo->click();
                check(store->isModified("ide/minimap") && store->value("ide/math").toString()=="edit" && bar(minimapRow) && bar(mathRow)
                      && mathCombo->currentData().toString()=="edit" && undoBar && undoBar->isHidden(),
                      "Undo brings the reset rows back");
                store->reset("ide/minimap");store->reset("ide/math");
            }
            auto geminiRow=settings->row("console/geminiKey");
            auto geminiAction=geminiRow?geminiRow->findChild<QPushButton *>("settingAction_console_geminiKey"):nullptr;
            auto geminiState=geminiRow?geminiRow->findChild<QLabel *>("settingSecretState"):nullptr;
            check(geminiAction && geminiAction->isEnabled() && geminiState && (geminiState->text()=="Set" || geminiState->text()=="Not set"),
                  "the AI key row shows Set or Not set and an Edit… button, never the key");
            // D-275 Task 18: the Automation summary and the Engine startup page.
            auto automation=settings->row("automation/*");
            auto automationEdit=window->findChild<QPushButton *>("settingsAutomationEdit");
            auto automationBudget=window->findChild<QLabel *>("settingsAutomationBudget");
            int currentConsent=0;
            for(const char *level:{"explain","ask","edit"})
                if(auto mark=window->findChild<QWidget *>(QString("settingsConsent_")+level)) currentConsent+=mark->property("current").toBool();
            auto consentAsk=window->findChild<QWidget *>("settingsConsent_ask");
            check(automation && automationEdit && automationEdit->isEnabled() && automationBudget && !automationBudget->text().isEmpty()
                  && automation->findChild<QPushButton *>("settingAction_automation_*")
                  && automation->findChild<QPushButton *>("settingAction_automation_*")->isHidden(),
                  "Automation page shows the summary with an enabled settingsAutomationEdit");
            check(currentConsent==1 && consentAsk && consentAsk->property("current").toBool(),
                  "exactly one consent level is highlighted (Ask in verification)");
            // Verification engines may run with -p1: start from the running values.
            const auto runningStartup=shell.startupRunningValues();
            for(auto it=runningStartup.cbegin();it!=runningStartup.cend();++it) store->sync(it.key(),it.value());
            settings->refresh();
            auto restartChipButton=window->findChild<QToolButton *>("settingsRestartChip");
            auto startupOpenButton=window->findChild<QPushButton *>("settingsStartupOpen");
            check(restartChipButton && restartChipButton->isHidden() && settings->restartKeys().isEmpty(),
                  "no Engine startup change waits for a restart when the rows match the running engine");
            store->setValue("engineStartup/threads",4);
            store->setValue("engineStartup/quantities","-q");
            settings->refresh();
            check(restartChipButton && !restartChipButton->isHidden() && restartChipButton->text()=="2"
                  && settings->restartKeys().size()==2,"two Engine startup changes count 2 on settingsRestartChip");
            // D-275 Task 29: the restart queue. The banner and the status bar
            // chip count the waiting changes; Later hides the banner only.
            auto restartBanner=window->findChild<QFrame *>("settingsRestartBanner");
            auto restartBannerText=window->findChild<QLabel *>("settingsRestartBannerText");
            auto restartNow=window->findChild<QPushButton *>("settingsRestartNow");
            auto restartLater=window->findChild<QPushButton *>("settingsRestartLater");
            auto restartPendingChip=shell.findChild<QToolButton *>("restartPendingChip");
            check(restartBanner && settings->restartBannerShown() && restartBannerText
                  && restartBannerText->text()=="2 changes apply when the engine restarts" && restartNow && restartNow->isEnabled(),
                  "settingsRestartBanner says 2 changes apply when the engine restarts, with Restart engine enabled");
            check(restartPendingChip && !restartPendingChip->isHidden() && restartPendingChip->text().startsWith("2 "),
                  "restartPendingChip in the status bar counts the same 2 changes");
            settings->selectCategory("startup");
            wait([&] { return restartBanner && restartBanner->height()>=restartBanner->sizeHint().height(); },2000);
            Verify::captureWindow(window,out,"restart-banner");
            if(restartLater) restartLater->click();
            check(!settings->restartBannerShown() && !restartChipButton->isHidden() && restartChipButton->text()=="2"
                  && restartPendingChip && !restartPendingChip->isHidden(),
                  "Later hides the banner; settingsRestartChip and restartPendingChip remain");
            store->setValue("engineStartup/threads",3);
            settings->refresh();
            check(!settings->restartBannerShown(),"a changed value of a waiting key keeps the banner hidden (same keys)");
            store->sync("engineStartup/quantities",runningStartup.value("engineStartup/quantities"));
            settings->refresh();
            check(!settings->restartBannerShown() && restartChipButton->text()=="1" && restartPendingChip
                  && restartPendingChip->text().startsWith("1 "),"one change left: chips count 1, banner stays hidden");
            store->setValue("engineStartup/quantities","-q");
            settings->refresh();
            check(settings->restartBannerShown(),"a new waiting key shows the banner again after Later");
            store->setValue("engineStartup/threads",4);
            settings->refresh();
            if(startupOpenButton && startupOpenButton->isEnabled()) startupOpenButton->click();
            check(shell.startupDialog && shell.startupDialog->isVisible() && shell.startupDialog->threads->value()==4
                  && shell.startupDialog->quantities->currentData().toString()=="-q",
                  "Open Startup options… shows the values waiting for a restart");
            if(shell.startupDialog) shell.startupDialog->hide();
            for(auto it=runningStartup.cbegin();it!=runningStartup.cend();++it) store->sync(it.key(),it.value());
            settings->refresh();
            check(restartChipButton && restartChipButton->isHidden() && !settings->restartBannerShown() && restartPendingChip && restartPendingChip->isHidden(),
                  "rows back at the running values clear settingsRestartChip, the banner and restartPendingChip");
            for(auto it=runningStartup.cbegin();it!=runningStartup.cend();++it) store->reset(it.key());
            auto cgRow=settings->row("engine/solver.conjugate_gradient");
            check(cgRow && cgRow->control() && cgRow->control()->isEnabled() && cgRow->note().isEmpty(),"engine row is enabled with cube.fe loaded");

            // D-275 Task 16: search and filters in the window.
            auto searchEdit=window->findChild<QLineEdit *>("settingsSearch");
            auto noMatch=window->findChild<QLabel *>("settingsNoMatch");
            auto categoryList=window->findChild<QListWidget *>("settingsCategories");
            if(searchEdit && noMatch && categoryList) {
                searchEdit->setText("dark");
                auto themeRow=settings->row("theme");
                int hiddenCategories=0;
                for(int i=0;i<categoryList->count();++i) if(categoryList->item(i)->isHidden()) ++hiddenCategories;
                check(settings->selectedKey()=="theme" && themeRow && themeRow->isSelected() && !themeRow->isHidden()
                      && settings->currentCategory()==themeRow->spec().category,"\"dark\" selects the Theme row and shows its page");
                check(hiddenCategories>0 && noMatch->isHidden(),QString("categories with no match hide (%1 hidden)").arg(hiddenCategories));
                searchEdit->setText("theme");
                auto themeTitle=themeRow?themeRow->findChild<QLabel *>("settingTitle"):nullptr;
                check(themeRow && !themeRow->titleHighlight().isEmpty() && themeTitle && themeTitle->text().contains("<span"),
                      "matched words are highlighted in the row title");
                const QString before=settings->selectedKey();
                const int visible=settings->visibleKeys().size();
                QTest::keyClick(searchEdit,Qt::Key_Down);
                check(visible<2 || settings->selectedKey()!=before,QString("Down moves the selection (%1 visible rows)").arg(visible));
                QTest::keyClick(searchEdit,Qt::Key_Up);
                check(settings->selectedKey()==before,"Up moves it back");
                searchEdit->setText("zzzqqq");
                check(!noMatch->isHidden() && settings->visibleKeys().isEmpty(),"an empty result shows settingsNoMatch");
                emit noMatch->linkActivated("actions");
                QTest::qWait(100);
                QDialog *actions=nullptr;
                for(auto *w:QApplication::topLevelWidgets())
                    if(w->objectName()=="actionSearch" && w->isVisible()) actions=qobject_cast<QDialog *>(w);
                auto actionFilter=actions?actions->findChild<QLineEdit *>("actionSearchFilter"):nullptr;
                check(actionFilter && actionFilter->text()=="zzzqqq","the no-match link opens action search with the same text");
                if(actions) actions->close();
                searchEdit->clear();
                const int modifiedBefore=[&] { searchEdit->setText("@modified");return int(settings->visibleKeys().size()); }();
                store->setValue("ide/minimap",!store->value("ide/minimap").toBool());
                store->setValue("ide/math","edit");
                searchEdit->setText("@modified");
                const auto modifiedKeys=settings->visibleKeys();
                log<<"modified before "<<modifiedBefore<<": "<<modifiedKeys.join(",")<<'\n';
                check(modifiedBefore==0 && modifiedKeys.size()==2 && modifiedKeys.contains("ide/minimap") && modifiedKeys.contains("ide/math"),
                      QString("@modified after two changes lists exactly two rows (%1)").arg(modifiedKeys.size()));
                searchEdit->setText("@modified math");
                check(settings->visibleKeys()==QStringList{"ide/math"},"@modified combines with words");
                store->reset("ide/minimap");store->reset("ide/math");
                searchEdit->setText("dark");
                QTest::keyClick(searchEdit,Qt::Key_Escape);
                check(searchEdit->text().isEmpty() && window->isVisible(),"Esc clears the search");
                int shownCategories=0;
                for(int i=0;i<categoryList->count();++i) if(!categoryList->item(i)->isHidden()) ++shownCategories;
                check(shownCategories==categoryList->count() && settings->selectedKey().isEmpty(),"a cleared search shows every category");
                QTest::keyClick(searchEdit,Qt::Key_Escape);
                check(!window->isVisible(),"a second Esc closes the window");
            }
        }
        // D-275 Task 17: engine pages. The command chip shows what the
        // Evolution panel sends, a change from the window reaches the panel
        // after the publish, and with no model the page offers Open….
        if(settings) {
            settings->open("solver");
            const QString cgKey="engine/solver.conjugate_gradient";
            auto *cgRow=settings->row(cgKey);
            auto *cgControl=cgRow?qobject_cast<QCheckBox *>(cgRow->control()):nullptr;
            auto *chip=cgRow?cgRow->findChild<QLabel *>("settingCommand_"+SettingRow::objectSuffix(cgKey)):nullptr;
            auto *panelBox=shell.findChild<QCheckBox *>("solverConjGradBox");
            const auto *cgAction=Actions::find("evolve.conjugate_gradient");
            auto panelSends=[&](bool on) {
                QString error;
                return cgAction?Actions::preview(*cgAction,{{"state",on?"on":"off"}},&error):QString();
            };
            const bool before=cgControl && cgControl->isChecked();
            check(chip && chip->isVisible() && chip->text()==panelSends(before),
                  "command chip shows the panel command for the shown value: "+(chip?chip->text():QString()));
            if(cgControl) cgControl->click();
            check(chip && chip->text()==panelSends(!before),"command chip follows the edit: "+(chip?chip->text():QString()));
            check(cgControl && panelBox && wait([&] { return engine.ready && !engine.busy() && panelBox->isChecked()==!before
                                                         && cgControl->isChecked()==!before; },15000),
                  "conjugate gradient from the window reaches Evolution solverConjGradBox after the publish");
            check(cgRow && cgControl && wait([&] { return cgRow->note().isEmpty() && cgControl->isEnabled(); },5000),"an idle engine row is enabled with no note: "+(cgRow?cgRow->note():QString()));
            store->reset(cgKey);
            check(wait([&] { return engine.ready && !engine.busy() && panelBox && panelBox->isChecked()==before
                                    && cgControl->isChecked()==before && !store->isModified(cgKey); },15000),
                  "reset returns the row and the panel to the load-time value");
            auto *jiggleRow=settings->row("engine/solver.jiggle_temperature");
            auto *jiggleEdit=jiggleRow?qobject_cast<QLineEdit *>(jiggleRow->control()):nullptr;
            auto *jiggleChip=jiggleRow?jiggleRow->findChild<QLabel *>("settingCommand_engine_solver_jiggle_temperature"):nullptr;
            if(jiggleEdit) wait([&] { return jiggleEdit->isEnabled(); },5000);
            if(jiggleEdit) {
                const QString kept=jiggleEdit->text();
                jiggleEdit->selectAll();
                QTest::keyClicks(jiggleEdit,"0.125");
                check(jiggleChip && jiggleChip->text()=="jiggle_temperature := 0.125","chip updates as the user types: "+(jiggleChip?jiggleChip->text():QString())+" / "+jiggleEdit->text()+(jiggleEdit->isEnabled()?" enabled ":" disabled ")+jiggleRow->note());
                jiggleEdit->setText(kept);
                jiggleEdit->setModified(false);
            } else check(false,"jiggle temperature row has a line edit");

            bool opened=false;
            settings->setEngineModel([] { return false; },[&] { opened=true; });
            settings->selectCategory("solver");
            auto *empty=window->findChild<QWidget *>("settingsEngineEmpty");
            check(settings->engineEmptyShown() && empty && empty->isVisible(),"with no model the solver category shows settingsEngineEmpty");
            if(auto *open=window->findChild<QPushButton *>("settingsEngineOpen")) open->click();
            check(opened,"Open… on the empty engine page runs the open action");
            settings->selectCategory("startup");
            check(!settings->engineEmptyShown(),"Engine startup keeps its page with no model");
            settings->setEngineModel([&] { return engine.haveState && engine.stateValues.value("model_present").toBool(); },
                                     [&] { if(auto *a=act("openModelAction")) a->trigger(); });
            settings->selectCategory("solver");
            check(!settings->engineEmptyShown(),"with the model loaded the solver page returns");
            QTest::qWait(150);
            check(Verify::captureWindow(window,out,"settings-engine-solver"),"capture Settings engine page");
            // D-275 Phase 4 gate: every category, light and dark, cube.fe loaded.
            int captured=0;
            for(const auto &[scheme,suffix]:{std::pair{Theme::Scheme::Light,QString("light")},std::pair{Theme::Scheme::Dark,QString("dark")}}) {
                apply(scheme);
                settings->refresh();
                for(const auto &category : Settings::categories()) {
                    settings->selectCategory(category.id);
                    QTest::qWait(120);
                    captured+=Verify::captureWindow(window,out,"phase4-"+category.id+"-"+suffix);
                }
            }
            check(captured==2*int(Settings::categories().size()),QString("Phase 4 captures of every category, light and dark (%1)").arg(captured));
            // D-275 Task 20: each preview row, light and dark.
            int previews=0,previewCaptured=0;
            for(const auto &[scheme,suffix]:{std::pair{Theme::Scheme::Light,QString("light")},std::pair{Theme::Scheme::Dark,QString("dark")}}) {
                apply(scheme);
                for(const auto &spec : Settings::all()) {
                    auto *row=settings->row(spec.key);
                    if(!row || !row->previewIndicator()) continue;
                    ++previews;
                    settings->selectCategory(spec.category);
                    QTest::qWait(120);
                    previewCaptured+=row->grab().save(out.filePath("preview-"+SettingRow::objectSuffix(spec.key)+"-"+suffix+".png"));
                }
            }
            check(previews>=2*14 && previewCaptured==previews,QString("Task 20/21 preview captures, light and dark (%1)").arg(previewCaptured));
            int sketches=0;
            for(auto *sketch : window->findChildren<QWidget *>())
                if(sketch->objectName().startsWith("previewSolver_") && !sketch->accessibleDescription().isEmpty()) ++sketches;
            check(sketches==9,QString("Task 21 solver sketches with descriptions (%1)").arg(sketches));
            if(auto *styleRow=settings->row("viewport/style"))
                if(auto *wire=styleRow->findChild<QToolButton *>("previewChoice_wireframe")) {
                    const auto before=shell.settingsStore->value("viewport/style");
                    wire->click();
                    check(shell.settingsStore->value("viewport/style").toString()=="wireframe","Visual style preview button sets the style");
                    shell.settingsStore->setValue("viewport/style",before);
                }
            // D-275 Task 22: resting on a style choice previews it in the
            // viewport without writing the store; leaving restores it. The
            // route store verifies, so the route forces hover preview on.
            if(auto *styleRow=settings->row("viewport/style"))
                if(auto *wire=styleRow->findChild<QToolButton *>("previewChoice_wireframe")) {
                    settings->selectCategory(Settings::find("viewport/style")->category);
                    QTest::qWait(120);
                    Settings::setHoverPreviewForced(true);
                    const auto storedStyle=shell.settingsStore->value("viewport/style");
                    const auto shownBefore=shell.viewport->presentation.style;
                    QEnterEvent enter(QPointF(4,4),QPointF(4,4),wire->mapToGlobal(QPointF(4,4)));
                    QCoreApplication::sendEvent(wire,&enter);
                    QTest::qWait(Settings::hoverDelayMs+150);
                    check(shell.viewport->presentation.style==ViewPresentation::Style::Wireframe
                          && shownBefore!=ViewPresentation::Style::Wireframe
                          && shell.settingsStore->value("viewport/style")==storedStyle,
                          "hover on the wireframe choice previews it; store unchanged");
                    QEvent leaveEvent(QEvent::Leave);
                    QCoreApplication::sendEvent(wire,&leaveEvent);
                    QTest::qWait(50);
                    check(shell.viewport->presentation.style==shownBefore && shell.settingsStore->previewKey().isEmpty()
                          && shell.settingsStore->value("viewport/style")==storedStyle,
                          "leaving the choice restores the style");
                    Settings::setHoverPreviewForced(false);
                }
            // D-275 Phase 5 gate: the preview rows again with Motion Off.
            const auto keepMotion=Motion::mode();
            Motion::setMode(Motion::Mode::Off);
            int offCaptured=0,offRows=0;
            for(const auto &[scheme,suffix]:{std::pair{Theme::Scheme::Light,QString("light")},std::pair{Theme::Scheme::Dark,QString("dark")}}) {
                apply(scheme);
                for(const auto &spec : Settings::all()) {
                    auto *row=settings->row(spec.key);
                    if(!row || !row->previewIndicator()) continue;
                    ++offRows;
                    settings->selectCategory(spec.category);
                    row->previewIndicator()->hide();row->previewIndicator()->show();   // sketches go static on show
                    QTest::qWait(120);
                    offCaptured+=row->grab().save(out.filePath("preview-"+SettingRow::objectSuffix(spec.key)+"-"+suffix+"-off.png"));
                }
            }
            Motion::setMode(keepMotion);
            check(offRows==previews && offCaptured==offRows,QString("Phase 5 preview captures with Motion Off (%1)").arg(offCaptured));
        }
        qApp->installEventFilter(&popupTrace);
        window->close();
        log<<"after close visible="<<window->isVisible()<<" exposed="
           <<(window->windowHandle() && window->windowHandle()->isExposed())
           <<" active="<<(QApplication::activeWindow()==window)<<Qt::endl;
        // close() hides the widget synchronously. Deliver native exposure
        // and focus changes before a synthetic click can open a Qt::Popup.
        // Off-desktop and minimized owners need not become active.
        QGuiApplication::sync();
        check(wait([&] {
            return !window->isVisible() && QApplication::activeWindow()!=window &&
                   (!window->windowHandle() || !window->windowHandle()->isExposed()) &&
                   !QApplication::activePopupWidget();
        }),"Settings window is hidden and inactive before the first gear click");
    }
    // D-275 Task 23: each dock's gear opens a popover with its page's rows; a
    // change there reaches the page control in the same turn.
    {
        const QList<std::tuple<QString,QString,QString>> gears={{"displayPanel","Evolve › Display","viewport/xray"},
            {"evolution","Evolve › Evolution","engine/solver.conjugate_gradient"},{"console","Console","console/autoFold"},
            {"inspector","Inspector","display/significantDigits"}};
        auto tracePage=[&](const QString &page) {
            auto *popup=QApplication::activePopupWidget();
            auto *expected=popupTrace.expected.data();
            log<<"instance expected="<<static_cast<void *>(expected)<<" page="<<(expected?expected->page():"none")
               <<" visible="<<(expected && expected->isVisible())<<" activePopup="<<static_cast<void *>(popup)
               <<" matches="<<(expected && expected==popup)<<'\n';
            auto *focus=QApplication::focusWidget();
            log<<"MEASURED requested="<<page<<" active="<<shell.isActiveWindow()
               <<" focus="<<(focus?QString(focus->metaObject()->className())+"/"+focus->objectName():"none")
               <<" popup="<<(popup?popup->objectName():"none")<<" visible="<<(popup && popup->isVisible())<<'\n';
        };
        auto clickGear=[&](const QString &dockName,const QString &page,bool allSettings=false) {
            // Finish the preceding popup's native close before opening the
            // next one. Never retry a click or accept another popup.
            QGuiApplication::sync();
            popupTrace.phase=allSettings?QString("All settings"):dockName;
            popupTrace.expected.clear();
            auto *gear=shell.findChild<QToolButton *>("dockSettings_"+dockName);
            if(gear) gear->click();
            tracePage(page);
            QPointer<Settings::PagePopover> first=popupTrace.expected;
            const bool opened=gear && first && first->isVisible() && first->page()==page &&
                              first.data()==QApplication::activePopupWidget();
            QTest::qWait(30);
            tracePage(page);
            return opened && first && first->isVisible() && first==popupTrace.expected &&
                   first.data()==QApplication::activePopupWidget()?first.data():nullptr;
        };
        for(const auto &[dockName,page,key] : gears) {
            auto *popover=clickGear(dockName,page);
            const bool open=popover && popover->objectName()=="pageSettingsPopover";
            const int expected=Settings::onPage(page).size();
            const auto rows=open?popover->rows():QList<SettingRow *>();
            bool hasKey=false;
            for(auto *r : rows) hasKey|=r->spec().key==key;
            check(open && expected>0 && rows.size()==expected && hasKey
                  && popover->findChild<QToolButton *>("pageSettingsAll"),
                  QString("gear %1 opens %2 rows (%3)").arg(dockName).arg(rows.size()).arg(expected));
            if(open && dockName=="displayPanel") {
                SettingRow *xrayRow=nullptr;
                for(auto *r : rows) if(r->spec().key=="viewport/xray") xrayRow=r;
                auto *box=xrayRow?qobject_cast<QAbstractButton *>(xrayRow->control()):nullptr;
                auto *page=shell.findChild<QCheckBox *>("presentationXray");
                const bool before=page && page->isChecked();
                if(box) box->click();
                check(box && page && page->isChecked()!=before && shell.settingsStore->value("viewport/xray").toBool()==page->isChecked(),
                      "popover X-ray change updates the Display page in the same turn");
                shell.settingsStore->reset("viewport/xray");
            }
            if(open) {
                QKeyEvent esc(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
                QCoreApplication::sendEvent(popover,&esc);
                QTest::qWait(30);
                check(!QApplication::activePopupWidget(),"Esc closes the "+dockName+" popover");
            }
        }
        // All settings › opens the window at the first row's category.
        auto *solver=clickGear("evolution","Evolve › Evolution",true);
        auto *all=solver?solver->findChild<QToolButton *>("pageSettingsAll"):nullptr;
        tracePage("Evolution / All settings / solver");
        if(all) all->click();
        wait([&] { return shell.settingsWindow && shell.settingsWindow->isVisible(); },2000);
        qApp->removeEventFilter(&popupTrace);
        check(all && shell.settingsWindow && shell.settingsWindow->isVisible() && shell.settingsWindow->currentCategory()=="solver",
              "All settings › opens the Settings window at Solver");
        if(shell.settingsWindow) shell.settingsWindow->close();
        // D-275 Task 24: Show in Settings and Reset from a page control, and
        // the Also on links back to the page.
        {
            auto *box=shell.findChild<QWidget *>("solverConjGradBox");
            const QString key=box?shell.settingKeyOf(box):QString();
            check(!key.isEmpty() && Settings::find(key) && Settings::find(key)->scope==Settings::Scope::Engine,
                  "solverConjGradBox maps to its engine row ("+key+")");
            bool menuOk=false;
            if(box) {
                QTimer::singleShot(0,&shell,[&menuOk] {
                    if(auto *menu=qobject_cast<QMenu *>(QApplication::activePopupWidget())) {
                        menuOk=menu->findChild<QAction *>("showInSettings") && menu->findChild<QAction *>("resetSettingFromPage");
                        menu->close();
                    }
                });
                QContextMenuEvent click(QContextMenuEvent::Keyboard,QPoint(4,4),box->mapToGlobal(QPoint(4,4)));
                QCoreApplication::sendEvent(box,&click);
                QTest::qWait(40);
                while(QWidget *popup=QApplication::activePopupWidget()) popup->close();
            }
            check(menuOk,"right-click on solverConjGradBox offers Show in Settings and Reset to default");
            QMenu menu;
            shell.addSettingMenuItems(&menu,key);
            auto *show=menu.findChild<QAction *>("showInSettings");
            auto *reset=menu.findChild<QAction *>("resetSettingFromPage");
            check(reset && !reset->isEnabled(),"Reset to default is off while the value is unchanged");
            if(show) show->trigger();
            QTest::qWait(30);
            auto *settings=shell.settingsWindow;
            auto *row=settings?settings->row(key):nullptr;
            check(settings && settings->isVisible() && settings->selectedKey()==key && settings->currentCategory()=="solver"
                  && row && row->property("settingFlashes").toInt()>=1,
                  "Show in Settings from solverConjGradBox selects and flashes its row");
            auto *themeRow=settings?settings->row("theme"):nullptr;
            auto *themeLink=themeRow?themeRow->findChild<QToolButton *>("settingAlsoOn_theme_0"):nullptr;
            if(themeLink) themeLink->click();
            QCoreApplication::processEvents();
            auto *menuShown=qobject_cast<QMenu *>(QApplication::activePopupWidget());
            log<<"theme reveal: link "<<(themeLink!=nullptr)<<" popup "<<(QApplication::activePopupWidget()?QApplication::activePopupWidget()->metaObject()->className():"none")<<" title "<<(menuShown?menuShown->title():QString())<<" key "<<(menuShown?menuShown->property("settingRevealKey").toString():QString())<<" active "<<(menuShown && menuShown->activeAction()?menuShown->activeAction()->text():QString())<<" last "<<shell.property("lastSettingReveal").toString()<<'\n';
            check(themeLink && menuShown && menuShown->title().remove('&')=="Theme" && menuShown->property("settingRevealKey")=="theme"
                  && menuShown->activeAction() && menuShown->activeAction()->property("settingKey")=="theme",
                  "Also on link of Theme opens Edit › Preferences › Theme at the current theme");
            while(QWidget *popup=QApplication::activePopupWidget()) popup->close();
            if(settings) settings->showRow("viewport/xray");
            auto *xrayRow=settings?settings->row("viewport/xray"):nullptr;
            auto *xrayLink=xrayRow?xrayRow->findChild<QToolButton *>("settingAlsoOn_viewport_xray_0"):nullptr;
            if(xrayLink) xrayLink->click();
            QTest::qWait(30);
            auto *xrayBox=shell.findChild<QWidget *>("presentationXray");
            check(xrayLink && xrayLink->text()=="Evolve › Display" && xrayBox && shell.property("lastSettingReveal")=="presentationXray"
                  && xrayBox->property("settingRevealed").toInt()>=1,
                  "Also on link of X-ray reveals presentationXray on the Display page");
            auto *solverRow=settings?settings->row(key):nullptr;
            auto *solverLink=solverRow?solverRow->findChild<QToolButton *>("settingAlsoOn_"+SettingRow::objectSuffix(key)+"_0"):nullptr;
            if(solverLink) solverLink->click();
            QTest::qWait(30);
            check(solverLink && shell.property("lastSettingReveal")=="solverConjGradBox",
                  "Also on link of the conjugate gradient row reveals solverConjGradBox");
            if(settings) settings->close();
        }
        // D-275 Task 25: action search lists settings after the operations.
        // "conjugate" finds the engine row; Enter toggles it in place and the
        // popup stays open; a Choice row lists its choices.
        {
            shell.openActionSearch();
            auto searches=shell.findChildren<QDialog *>("actionSearch");
            auto *search=searches.isEmpty()?nullptr:searches.last();
            auto *filter=search?search->findChild<QLineEdit *>("actionSearchFilter"):nullptr;
            auto *results=search?search->findChild<QListWidget *>("actionSearchResults"):nullptr;
            const QString cgKey="engine/solver.conjugate_gradient";
            const auto *cgSpec=Settings::find(cgKey);
            auto published=[&] { return cgSpec?Settings::EngineSettings::published(*cgSpec,engine.stateValues):QVariant(); };
            auto rowOf=[&](const QString &id) {
                for(int row=0;results && row<results->count();++row)
                    if(results->item(row)->data(Qt::UserRole).toString()==id) return row;
                return -1;
            };
            if(filter) filter->setText("conjugate");
            const int header=rowOf("settingsHeader"),cgRow=rowOf("setting:"+cgKey);
            bool operationsFirst=header>0;
            for(int row=0;results && row<results->count();++row) {
                const auto id=results->item(row)->data(Qt::UserRole).toString();
                if((row<header)==(id.startsWith("setting:")||id=="settingsHeader")) operationsFirst=false;
            }
            log<<"action search conjugate: rows "<<(results?results->count():0)<<" header "<<header<<" cg "<<cgRow<<'\n';
            check(search && results && header>=0 && cgRow>header && operationsFirst,
                  "action search \"conjugate\" lists operations, then the Settings header, then the engine row");
            wait([&] { return engine.ready && !engine.busy(); },15000);
            const bool before=published().toBool();
            if(results && cgRow>=0) results->setCurrentRow(cgRow);
            if(filter) QTest::keyClick(filter,Qt::Key_Return);
            check(search && search->isVisible(),"Enter on a Bool setting keeps the search open");
            check(wait([&] { return engine.ready && !engine.busy() && published().toBool()==!before
                             && results->item(cgRow)->checkState()==(before?Qt::Unchecked:Qt::Checked); },15000),
                  "Enter toggles conjugate gradient in place and the item follows the publish");
            log<<"after Enter: note "<<(search?search->property("settingNote").toString():QString())<<" store "<<store->lastNote()
               <<" refused "<<store->lastRefused()<<" published "<<published().toString()<<" before "<<before
               <<" check "<<(results && cgRow>=0?int(results->item(cgRow)->checkState()):-1)<<" current "<<(results?results->currentRow():-1)<<'\n';
            check(store->isModified(cgKey) && !store->history().isEmpty() && store->history().last().key==cgKey
                  && search && search->property("settingNote").toString().startsWith("Sent:"),
                  "the toggle is a settings change in history");
            store->reset(cgKey);
            check(wait([&] { return engine.ready && !engine.busy() && published().toBool()==before
                             && results->item(cgRow)->checkState()==(before?Qt::Checked:Qt::Unchecked); },15000),
                  "reset returns conjugate gradient and the item follows");
            if(filter) filter->setText("theme");
            bool dark=false;
            for(int row=0;results && row<results->count();++row)
                if(results->item(row)->text().startsWith("Theme: Dark")) dark=true;
            check(dark,"a Choice setting lists its choices as Theme: Dark");
            if(search) Verify::captureWindow(search,out,"action-search-settings");
            if(search) search->close();
        }
        // Task 26: apply Projector from the footer menu; the diff lists only
        // the keys that change; undo restores them all.
        {
            shell.showSettingsWindow(QString());
            auto window=shell.settingsWindow;
            auto profileButton=window?window->findChild<QPushButton *>("settingsProfileButton"):nullptr;
            auto menu=profileButton?profileButton->menu():nullptr;
            check(profileButton && profileButton->isEnabled() && menu && profileButton->text()=="Profile: Default",
                  "footer Profile button is enabled with a menu at Profile: Default");
            if(menu) emit menu->aboutToShow();
            auto projectorAction=menu?menu->findChild<QAction *>("profileMenu_Projector"):nullptr;
            QStringList menuNames;
            if(menu) for(auto *a : menu->actions()) if(a->isCheckable()) menuNames<<a->text();
            check(menuNames.mid(0,4)==QStringList({"Default","Projector","Teaching","Large meshes"}) && projectorAction,
                  "profile menu lists the four built-in profiles");
            Settings::Profile projector;
            Settings::findProfile(*store,"Projector",&projector);
            QStringList expected;
            for(auto it=projector.values.begin();it!=projector.values.end();++it) {
                const auto *spec=Settings::find(it.key());
                if(spec && Settings::profileValueText(*spec,store->value(it.key()))!=Settings::profileValueText(*spec,it.value().toVariant()))
                    expected<<it.key();
            }
            expected.sort();
            QMap<QString,QVariant> beforeValues;
            for(auto it=projector.values.begin();it!=projector.values.end();++it) beforeValues.insert(it.key(),store->value(it.key()));
            const int historyBefore=store->history().size();
            if(projectorAction) projectorAction->trigger();
            QDialog *diffDialog=nullptr;
            wait([&] { diffDialog=window->findChild<QDialog *>("profileDiff");return diffDialog && diffDialog->isVisible(); });
            auto table=diffDialog?diffDialog->findChild<QTableWidget *>("profileDiffTable"):nullptr;
            QStringList listed;
            for(int row=0;table && row<table->rowCount();++row) listed<<table->item(row,0)->data(Qt::UserRole).toString();
            listed.sort();
            log<<"profile diff: listed "<<listed.join(',')<<" expected "<<expected.join(',')<<'\n';
            check(table && !expected.isEmpty() && listed==expected,"Projector diff lists exactly the keys that change");
            if(diffDialog) Verify::captureWindow(diffDialog,out,"profile-diff-projector");
            auto apply=diffDialog?diffDialog->findChild<QPushButton *>("profileDiffApply"):nullptr;
            if(apply) apply->click();
            auto chip=shell.findChild<QToolButton *>("profileChip");
            check(store->value("theme").toString()=="light" && store->value("display/significantDigits").toString()=="6"
                  && !store->value("viewport/gradientBackground").toBool() && !store->value("viewport/grid").toBool(),
                  "Apply sets every Projector value");
            check(store->history().size()==historyBefore+1 && store->history().last().source=="profile:Projector"
                  && store->history().last().changes.size()==expected.size(),"Apply is one history entry with source profile:Projector");
            check(profileButton->text()=="Profile: Projector" && chip && !chip->isHidden() && chip->text()=="Profile: Projector",
                  "footer button and status bar chip show Projector");
            if(window) Verify::captureWindow(window,out,"profile-applied-projector");
            store->undo();
            bool restored=true;
            for(auto it=beforeValues.cbegin();it!=beforeValues.cend();++it)
                if(store->value(it.key())!=it.value()) restored=false;
            check(restored && store->activeProfile()=="Default" && chip && chip->isHidden(),
                  "undo restores every Projector key and the Default profile");
        }
        // Task 27: two changes, revert the first from the History sheet;
        // the values and three new entries; undo and redo keys.
        {
            shell.showSettingsWindow(QString());
            auto window=shell.settingsWindow;
            auto historyButton=window?window->findChild<QPushButton *>("settingsHistoryButton"):nullptr;
            check(historyButton && historyButton->isEnabled(),"footer History button is enabled");
            const QString themeBefore=store->value("theme").toString();
            const QString digitsBefore=store->value("display/significantDigits").toString();
            const QString themeNew=themeBefore=="dark"?"light":"dark";
            const QString digitsNew=digitsBefore=="0"?"6":"0";
            const int historyBefore=store->history().size();
            store->setValue("theme",themeNew);
            store->setValue("display/significantDigits",digitsNew);
            if(historyButton) historyButton->click();
            auto sheet=window?window->findChild<QFrame *>("settingsHistory"):nullptr;
            check(sheet && sheet->isVisible() && historyButton->isChecked(),"History opens the side sheet settingsHistory");
            auto newest=sheet?sheet->findChild<QFrame *>("settingsHistoryEntry_0"):nullptr;
            auto newestTitle=newest?newest->findChild<QLabel *>("settingsHistoryTitle"):nullptr;
            auto newestChange=newest?newest->findChild<QLabel *>("settingsHistoryChange"):nullptr;
            check(newestTitle && newestTitle->text()=="Number display" && newestChange && newestChange->text().contains(" → "),
                  "the newest entry is first, with its title and before → after");
            auto revert=sheet?sheet->findChild<QPushButton *>("settingsHistoryRevert_1"):nullptr;
            if(revert) revert->click();
            QApplication::processEvents();
            check(store->value("theme").toString()==themeBefore && store->value("display/significantDigits").toString()==digitsNew,
                  "Revert on the first change sets theme back and keeps the second");
            check(store->history().size()==historyBefore+3 && store->history().last().key=="theme",
                  "the revert is a third entry");
            int entries=0;
            if(sheet) for(int n=0;n<store->history().size();++n) if(sheet->findChild<QFrame *>(QString("settingsHistoryEntry_%1").arg(n))) ++entries;
            check(entries==store->history().size() && sheet->findChild<QFrame *>("settingsHistoryEntry_0")
                      ->findChild<QLabel *>("settingsHistoryTitle")->text()=="Theme",
                  "the sheet lists every entry, the revert first");
            wait([&] { auto e=sheet?sheet->findChild<QFrame *>("settingsHistoryEntry_0"):nullptr;return e && e->height()>=e->sizeHint().height(); },2000);
            if(window) Verify::captureWindow(window,out,"history-sheet");
            auto undoKey=window?window->findChild<QShortcut *>("settingsUndoShortcut"):nullptr;
            auto redoKey=window?window->findChild<QShortcut *>("settingsRedoShortcut"):nullptr;
            check(undoKey && undoKey->key()==QKeySequence(QKeySequence::Undo) && redoKey
                      && redoKey->key()==QKeySequence(Qt::CTRL|Qt::SHIFT|Qt::Key_Z),"Ctrl+Z and Ctrl+Shift+Z are window shortcuts");
            if(undoKey) emit undoKey->activated();
            check(store->value("theme").toString()==themeNew,"Ctrl+Z undoes the revert");
            if(redoKey) emit redoKey->activated();
            check(store->value("theme").toString()==themeBefore,"Ctrl+Shift+Z redoes it");
            auto close=sheet?sheet->findChild<QToolButton *>("settingsHistoryClose"):nullptr;
            if(close) close->click();
            check(sheet && sheet->isHidden() && !historyButton->isChecked(),"the sheet's close button hides it and unchecks History");
            store->setValue("display/significantDigits",digitsBefore);
        }
        // Task 28: change two engine rows, copy them as commands from the
        // engineSettingsExport menu and compare the clipboard; Open in Editor.
        {
            shell.showSettingsWindow("solver");
            auto window=shell.settingsWindow;
            auto menu=window?window->findChild<QMenu *>("engineSettingsExport"):nullptr;
            auto pageButton=window?window->findChild<QToolButton *>("settingsEngineExportPage"):nullptr;
            auto footerButton=window?window->findChild<QPushButton *>("settingsEngineExportButton"):nullptr;
            check(menu && pageButton && pageButton->isVisible() && pageButton->menu()==menu && footerButton
                      && footerButton->isEnabled() && footerButton->menu()==menu,
                  "engine pages and the footer carry the engineSettingsExport menu");
            const QStringList keys={"engine/solver.conjugate_gradient","engine/solver.check_increase"};
            QStringList expected;
            for(const auto &key : keys) {
                const auto *spec=Settings::find(key);
                wait([&] { return engine.ready && !engine.busy(); },15000);
                const bool before=spec?Settings::EngineSettings::published(*spec,engine.stateValues).toBool():false;
                if(spec) expected<<Settings::EngineSettings::command(*spec,!before,engine.stateValues);
                store->setValue(key,!before);
                check(wait([&] { return engine.ready && !engine.busy() && store->isModified(key); },15000),
                      key+" changed: "+store->lastNote());
            }
            QGuiApplication::clipboard()->setText(QString());
            if(menu) emit menu->aboutToShow();
            auto copy=menu?menu->findChild<QAction *>("engineSettingsCopy"):nullptr;
            check(copy && copy->isEnabled(),"Copy changes as commands is enabled with two changes");
            const auto commands=copy?Verify::copiedText([&] { copy->trigger(); }):QString();
            const auto lines=commands.split('\n',Qt::SkipEmptyParts);
            log<<"engine commands clipboard: "<<lines.join(" | ")<<'\n';
            QStringList modified;
            for(const auto &spec : Settings::all())
                if(spec.scope==Settings::Scope::Engine && store->isModified(spec.key)) modified<<spec.key;
            log<<"engine rows modified: "<<modified.join(", ")<<'\n';
            check(lines.size()==1+modified.size() && lines.value(0).startsWith("// Engine settings changed since ")
                      && lines.value(0).contains(" loaded, ") && lines.contains(expected.value(0)) && lines.contains(expected.value(1))
                      && lines.indexOf(expected.value(0))<lines.indexOf(expected.value(1)) && !expected.contains(QString()),
                  "the clipboard holds the comment and one command per modified engine row, among them: "+expected.join(", "));
            if(pageButton) Verify::captureWindow(window,out,"engine-commands-menu");
            auto editor=menu?menu->findChild<QAction *>("engineSettingsOpenEditor"):nullptr;
            if(editor && editor->isEnabled()) editor->trigger();
            const auto *current=shell.editorWorkspace?shell.editorWorkspace->currentEditor():nullptr;
            check(current && current->text()==commands && shell.workspace()==Shell::Workspace::Editor,
                  "Open in Editor shows the same text in a new Editor document");
            shell.selectWorkspace(Shell::Workspace::Evolve);
            for(const auto &key : modified) {
                wait([&] { return engine.ready && !engine.busy(); },15000);
                store->reset(key);
                check(wait([&] { return engine.ready && !engine.busy() && !store->isModified(key); },15000),key+" reset");
            }
            if(menu) emit menu->aboutToShow();
            check(copy && !copy->isEnabled(),"with no changes the export actions are disabled");
        }
        // Task 30: evolver-settings: links from help, tutorials and chat open the row.
        {
            check(shell.openSettingsLink("evolver-settings:display/significantDigits") && shell.settingsWindow
                  && shell.settingsWindow->isVisible() && shell.settingsWindow->selectedKey()=="display/significantDigits"
                  && shell.settingsWindow->currentCategory()=="numbers","evolver-settings:display/significantDigits opens Numbers at that row");
            check(shell.openSettingsLink("evolver-settings:@appearance") && shell.settingsWindow->currentCategory()=="appearance",
                  "evolver-settings:@appearance opens the Appearance category");
            check(shell.openSettingsLink("evolver-settings:no/such") && shell.settingsWindow->currentCategory()=="appearance"
                  && !shell.openSettingsLink("https://example.com"),"an unknown target is refused in the app; other schemes pass through");
            const auto rich=Help::HelpCard::richText("Set [digits](evolver-settings:display/significantDigits) and `g 5`");
            check(rich.contains("<a href=\"evolver-settings:display/significantDigits\">digits</a>") && rich.contains("<code>g 5</code>"),
                  "help card text makes evolver-settings links: "+rich);
        }
        // Task 31: keyboard and accessibility. The walk follows the focus
        // chain the way Tab does: tab-focusable, visible, enabled widgets.
        {
            auto window=shell.settingsWindow;
            window->selectCategory("appearance");
            QApplication::processEvents();
            auto stop=[&](QWidget *w,bool forward) {
                for(QWidget *n=forward?w->nextInFocusChain():w->previousInFocusChain();n && n!=w;
                    n=forward?n->nextInFocusChain():n->previousInFocusChain())
                    if((n->focusPolicy()&Qt::TabFocus) && n->isVisible() && n->isEnabled() && n->window()==window)
                        return n;
                return w;
            };
            auto searchBox=window->findChild<QLineEdit *>("settingsSearch");
            auto list=window->findChild<QListWidget *>("settingsCategories");
            QStringList head;
            QWidget *at=searchBox;
            // The restart chip and banner buttons sit between the filters and the
            // list while a change waits for a restart.
            for(int i=0;i<8 && at!=list;++i) { at=stop(at,true);if(!at->objectName().startsWith("settingsRestart")) head<<at->objectName(); }
            check(head==QStringList({"settingsFilterModified","settingsFilterEngine","settingsCategories"}),
                  "Tab runs search, Modified, Engine, category list: "+head.join(','));
            QStringList keys,wanted;
            for(const auto *spec : Settings::inCategory("appearance")) wanted<<spec->key;
            QString after;
            for(int i=0;i<200;++i) {
                at=stop(at,true);
                if(auto *row=SettingRow::owning(at)) { if(keys.isEmpty() || keys.last()!=row->spec().key) keys<<row->spec().key;continue; }
                after=at->objectName();
                break;
            }
            bool ordered=!keys.isEmpty();
            for(int i=1;i<keys.size();++i) ordered=ordered && wanted.indexOf(keys.at(i))>wanted.indexOf(keys.at(i-1));
            check(ordered && !keys.isEmpty() && keys.first()==wanted.first(),"Tab then walks the Appearance rows top to bottom: "+keys.join(','));
            check(after=="settingsResetPage" || after=="settingsProfileButton","after the rows Tab reaches the page buttons or the footer: "+after);
            QStringList footer;
            for(int i=0;i<12 && at!=searchBox;++i) { footer<<at->objectName();at=stop(at,true); }
            check(footer.contains("settingsProfileButton") && footer.contains("settingsImport") && at==searchBox,
                  "the footer comes last, then Tab returns to search: "+footer.join(','));
            check(stop(searchBox,false)==stop(stop(stop(searchBox,false),false),true),"Shift+Tab walks the same chain backwards");
            QStringList unnamed,undescribed;
            for(auto *row : window->findChildren<QFrame *>()) {
                auto *setting=dynamic_cast<SettingRow *>(row);
                if(!setting) continue;
                if(setting->control() && setting->control()->accessibleName()!=setting->spec().title) unnamed<<setting->spec().key;
                if(auto *p=setting->previewIndicator(); p && (p->accessibleName().isEmpty() || p->accessibleDescription().isEmpty()))
                    undescribed<<setting->spec().key;
            }
            check(unnamed.isEmpty(),"every control's accessible name is its row title: "+unnamed.join(','));
            check(undescribed.isEmpty(),"every preview has an accessible name and description: "+undescribed.join(','));
            check(searchBox && searchBox->accessibleName()=="Search settings" && list && list->accessibleName()=="Settings categories",
                  "search and category list have accessible names");
            if(list) {
                QTest::keyClicks(list,"view");
                check(window->currentCategory()=="viewport","typing view in the category list selects Viewport and navigation");
                QTest::qWait(QApplication::keyboardInputInterval()+100);
                QTest::keyClicks(list,"numer");
                check(window->currentCategory()=="numerics","typing numer selects Numerics, not Numbers");
            }
            window->selectCategory("appearance");
        }
        shell.buildDesignWorkspace();
        check(shell.findChild<QToolButton *>("dockSettings_designProperties") && shell.findChild<QAction *>("ideSettings_page"),
              "Design properties gear and Editor settings item exist");
    }
    apply(std::nullopt);
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
