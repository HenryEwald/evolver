// Editor workspace (D-238): see editorworkspace.h. Task 8 builds the layout
// of plan section 5.1 with its object names; panels whose card comes later
// show a one-line placeholder and their ribbon buttons are disabled with the
// card that delivers them.
#include "../motionwidgets.h"
#include "../motion.h"
#include <QScopedValueRollback>
#include "../appsettings.h"
#include "../atomicwrite.h"
#include "ide/editorworkspace.h"
#include <algorithm>
#include <QCheckBox>
#include "ide/feeditor.h"
#include "ide/breadcrumbbar.h"
#include "ide/popupstyle.h"
#include "ide/fetopology.h"
#include "ide/feindex.h"
#include "ide/outlinepanel.h"
#include "ide/completionpopup.h"
#include "ide/fehover.h"
#include "ide/structurehelp.h"
#include "ide/hovercard.h"
#include "ide/referencespanel.h"
#include "ide/peekview.h"
#include "ide/gotobox.h"
#include "ide/findbar.h"
#include "ide/searchpanel.h"
#include "ide/renamepreview.h"
#include "ide/felint.h"
#include "ide/problemspanel.h"
#include "ide/feformat.h"
#include "ide/minimap.h"
#include "ide/previewmodel.h"
#include "ide/largefile.h"
#include "authoring/programdocument.h"
#include "authoring/validation.h"
#include "actions.h"
#include "responsive.h"
#include "refreshprobe.h"
#include <QScopeGuard>

#include <QAction>
#include <QActionGroup>
#include <QSet>
#include <QApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFileDialog>
#include <QFileSystemModel>
#include <QSortFilterProxyModel>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include "manualbrowser.h"
#include <QKeyEvent>
#include <QMouseEvent>
#include <QUrl>
#include <QMenu>
#include <QStandardPaths>
#include <QLabel>
#include <QLineEdit>
#include "workspacebar.h"
#include <QListWidget>
#include <QMessageBox>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QSplitter>
#include <QCursor>
#include <QStackedWidget>
#include <QTabBar>
#include <QTabWidget>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>
#include <QRegularExpression>
#include <QWidgetAction>
#include "ribbonmodel.h"
#include "../testwritepolicy.h"
#include "../settings/settingsstore.h"
#include "../settings/settingbinding.h"
#include <QStyleFactory>
#include <QStyleOptionToolButton>
#include <memory>

#include <tuple>

namespace Ide {
namespace {
struct RibbonItem { const char *id, *title, *icon; int task; };
struct RibbonGroupDef { const char *name; QVector<RibbonItem> items; };

const QVector<RibbonGroupDef> &ribbonGroups()
{
    static const QVector<RibbonGroupDef> groups{
        {"File",{{"new","New","ev-document",0},{"open","Open","folder-open",0},{"save","Save","save",0},
                 {"save_all","Save all","ev-save",0}}},
        {"Edit",{{"undo","Undo","ev-undo",0},{"redo","Redo","ev-redo",0},{"format","Format","layout-dashboard",0},
                 {"renumber","Renumber","refresh-cw",0},{"comment","Comment","pen-line",0}}},
        {"Navigate",{{"find","Find","search",0},{"replace","Replace","copy",0},{"symbol","Symbol","focus",0},
                     {"element","Element","box",0},{"back","Back","rotate-ccw",0},{"forward","Fwd","rotate-cw",0}}},
        {"Insert",{{"snippet","Snippet","ev-library",0},{"constraint","Constraint","ev-constraint",0},
                   {"quantity","Quantity","ev-parameter",0},{"elements","Elements","ev-mesh",0}}},
        {"Run",{{"validate","Validate","ev-checks",0},{"apply","Apply","ev-apply",0},{"run_procedure","Run proc","play",0},
                {"run_selection","Run sel.","step-forward",0},{"stop","Stop","ev-stop",0}}},
        {"View",{{"split","Split","grid-2x2",0},{"minimap","Minimap","layers",0},{"math","Math","ev-preview",0},{"settings","Settings","settings-2",0}}},  // FIX-014: opens ideSettingsMenu
    };
    return groups;
}

// IDE-9: a large file opens with each element section folded at its header.
void foldElementSections(FeEditor *e)
{
    // Fold levels come from styling. D-261: the same pass records the line
    // states and section starts, so the headers need no second lex.
    e->SendScintilla(QsciScintillaBase::SCI_COLOURISE,0L,-1L);
    for(const int line:e->styler()->elementSectionLines())
        if(e->SendScintilla(QsciScintillaBase::SCI_GETFOLDEXPANDED,(unsigned long)line))
            e->SendScintilla(QsciScintillaBase::SCI_TOGGLEFOLD,(unsigned long)line);
}

QLabel *placeholder(const QString &name,const QString &text)
{
    auto label=new QLabel(text); label->setObjectName(name);
    label->setAlignment(Qt::AlignCenter); label->setWordWrap(true); label->setEnabled(false);
    label->setMargin(12);
    return label;
}

// Critique F9: folders that tools generate (critical-fill-<id> run output)
// stay out of the Project tree unless asked for, so the user's files lead.
class GeneratedFolderFilter : public QSortFilterProxyModel {
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;
    bool showGenerated=false;
    // critical-fill-<id> and regime-map-<id>: run folders that searches write.
    static bool generated(const QString &name) { return name.startsWith(QLatin1String("critical-fill-")) || name.startsWith(QLatin1String("regime-map-")); }
protected:
    bool filterAcceptsRow(int row,const QModelIndex &parent) const override
    {
        if(showGenerated) return true;
        auto *files=static_cast<QFileSystemModel *>(sourceModel());
        const QModelIndex index=files->index(row,0,parent);
        return !(files->isDir(index) && generated(files->fileName(index)));
    }
};

QLabel *panelHeader(const QString &text)
{
    // Critique F12 / DESIGN.md Case Rule: pane names in Title case. (The
    // ribbon's group captions stay uppercase, the CAD-ribbon exception.)
    auto label=new QLabel(text);
    label->setProperty("paneHeader",true);
    label->setStyleSheet("QLabel { font-weight: 600; padding: 6px 10px 2px 10px; }");
    return label;
}

// Bookmarks of one file (Task 18). The path is percent-encoded so it stays
// one QSettings key instead of a group per folder.
QString bookmarkKey(const QString &path)
{
    return QStringLiteral("ide/bookmarks/")+QString::fromLatin1(QUrl::toPercentEncoding(QFileInfo(path).absoluteFilePath()));
}

// D-242 Task 6: the QSettings value of the math view mode.
QString mathKeyOf(const QString &key)
{
    return key==u"preview" || key==u"edit"?key:QStringLiteral("off");
}
FeEditor::MathMode mathModeOf(const QString &key)
{
    return key==u"edit"?FeEditor::MathMode::Edit:key==u"preview"?FeEditor::MathMode::Preview:FeEditor::MathMode::Off;
}
// D-242 Task 9: Ctrl+Alt+M toggles the math view. Windows reports AltGr as
// Ctrl+Alt, so AltGr+M (µ on a German layout) carries printable text other
// than the letter itself and stays a key to type.
bool isMathToggleKey(const QKeyEvent *e)
{
    const auto m=e->modifiers()&(Qt::ControlModifier|Qt::ShiftModifier|Qt::AltModifier);
    if(e->key()!=Qt::Key_M || m!=(Qt::ControlModifier|Qt::AltModifier)) return false;
    const QString t=e->text();
    return t.isEmpty() || !t.at(0).isPrint() || t.compare(u"m",Qt::CaseInsensitive)==0;
}

QString regionName(Region r)
{
    switch(r) {
    case Region::Header: return QStringLiteral("header");
    case Region::Vertices: return QStringLiteral("vertices");
    case Region::Edges: return QStringLiteral("edges");
    case Region::Faces: return QStringLiteral("faces");
    case Region::Bodies: return QStringLiteral("bodies");
    case Region::Read: return QStringLiteral("read");
    case Region::Script: return QStringLiteral("script");
    }
    return {};
}
}

EditorWorkspace::EditorWorkspace(QWidget *parent) : QWidget(parent), scheme(Theme::current())
{
    setObjectName("ideWorkspace");
    hoverTimer=new QTimer(this); hoverTimer->setSingleShot(true); hoverTimer->setInterval(450);
    connect(hoverTimer,&QTimer::timeout,this,[this] { if(hoverEditor) showHoverAt(hoverEditor,hoverPoint); });
    hoverHideTimer=new QTimer(this); hoverHideTimer->setSingleShot(true); hoverHideTimer->setInterval(300);
    connect(hoverHideTimer,&QTimer::timeout,this,[this] { for(auto &d:docs) d.hover->hide(); });
    // Built-in snippets, then the user's (plan 5.6).
    snippets=loadSnippets(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)+"/snippets");
    // D-242 Task 6; Task 9: a verification route starts Off (no store).
    // Without a stored choice the math view is on, rendered with raw text at
    // the caret, which never changes what is typed.
    if(const auto s=mathStore()) {
        mathKey=mathKeyOf(s->value("ide/math","preview").toString());
        const QString last=mathKeyOf(s->value("ide/math_last","edit").toString());
        if(last!=u"off") mathLast=last;
    } else mathKey=QStringLiteral("off");
    buildRibbon();
    auto outer=new QVBoxLayout(this); outer->setContentsMargins(0,0,0,0); outer->setSpacing(0);
    auto row=new QHBoxLayout; row->setContentsMargins(0,0,0,0); row->setSpacing(0);
    // Activity bar.
    auto activity=new QWidget; activity->setObjectName("ideActivity");
    auto bar=new QVBoxLayout(activity); bar->setContentsMargins(4,8,4,8); bar->setSpacing(10);
    const QList<QPair<QString,QString>> acts{{"Files","ev-folder"},{"Search","search"},{"Outline","list-tree"},
                                             {"Bookmarks","pin"},{"Settings","settings-2"}};
    for(const auto &[name,icon]:acts) {
        auto b=new QToolButton; b->setObjectName("ideActivity_"+name); b->setToolTip(name);
        // D-244 stage 6: 16 px, as every selector; the ribbon's actions are 22.
        Theme::themed(b,icon); b->setIconSize(QSize(16,16)); b->setAutoRaise(true);
        b->setCheckable(name=="Files" || name=="Outline" || name=="Bookmarks");
        b->setAccessibleName(name);
        b->setChecked(name=="Files"); b->setProperty("ideCurrent",name=="Files"); bar->addWidget(b);
        activityButtons.insert(name,b);
        // The click sets no check state itself; activate() keeps one pane checked.
        connect(b,&QToolButton::clicked,this,[this,name] { activate(name); });
    }
    bar->addStretch();
    row->addWidget(activity);
    auto split=new QSplitter(Qt::Horizontal); split->setObjectName("ideSplit"); mainSplit=split;
    split->addWidget(buildSide()); split->addWidget(buildCentre()); split->addWidget(buildRight());
    split->setStretchFactor(0,0); split->setStretchFactor(1,1); split->setStretchFactor(2,0);
    split->setSizes({262,1000,330});
    const auto saved=appSettings().value("ide/layout").toByteArray();
    if(!saved.isEmpty()) split->restoreState(saved);
    connect(split,&QSplitter::splitterMoved,this,[split] { appSettings().setValue("ide/layout",split->saveState()); });
    row->addWidget(split,1);
    outer->addLayout(row,1);
    outer->addWidget(buildStatus());
    connect(qApp,&QApplication::applicationStateChanged,this,[this](Qt::ApplicationState s) {
        if(s==Qt::ApplicationActive && isVisible()) checkDisk();
    });
    // Task 19: Go to anything floats over the top of the workspace.
    gotoBox=new GoToBox(this);
    gotoBox->sources=[this](bool project) { return goToSources(project); };
    gotoBox->chosen=[this](const GoToCandidate &c) { goToChosen(c); };
    renamer=new RenamePreview(this);              // Task 21
    finder->applyTheme(scheme==Theme::Scheme::Dark); projectSearch->applyTheme(scheme==Theme::Scheme::Dark);
    crumbBar->setDark(scheme==Theme::Scheme::Dark);
    refreshStatus();
}

EditorWorkspace::~EditorWorkspace()
{
    if(projectWorker) projectWorker->requestInterruption();
    for(const auto &t:indexThreads) if(t) t->requestInterruption();
}

void EditorWorkspace::buildRibbon()
{
    ribbonWidget=new QWidget; ribbonWidget->setObjectName("ribbonPage_Editor");
    // The ribbon never sets the window width. When the row is too narrow
    // the groups fold, last first, into one menu button each (QA-004), as
    // the Design ribbon's groups do (Ribbon::collapse).
    ribbonWidget->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    ribbonWidget->installEventFilter(this);
    auto row=new QHBoxLayout(ribbonWidget); row->setContentsMargins(2,2,2,2); row->setSpacing(0);
    for(const auto &group:ribbonGroups()) {
        auto box=new QWidget; box->setObjectName(QString("ribbonGroup_Editor_")+group.name);
        auto column=new QVBoxLayout(box); column->setContentsMargins(2,0,2,0); column->setSpacing(0);
        auto buttons=new QHBoxLayout; buttons->setSpacing(1);
        for(const auto &item:group.items) {
            auto b=new QToolButton; const QString id=QString("editor.")+item.id;
            QString name=id; name.replace('.','_'); b->setObjectName("ribbon_"+name);
            b->setText(item.title); Theme::themed(b,item.icon); b->setIconSize(QSize(22,22));
            b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon); b->setAutoRaise(true);
            b->setStyleSheet("QToolButton { font-size: 11px; padding: 1px 2px; }"); b->ensurePolished();
            // Checkpoint F: tight enough that all six groups fit a 1280 px (logical) window.
            b->setMinimumWidth(qMax(34,QFontMetrics(b->font()).horizontalAdvance(b->text())+6));
            if(item.task) { b->setEnabled(false); b->setToolTip(QString("%1 arrives in Task %2").arg(item.title).arg(item.task)); }
            else b->setToolTip(item.title);
            connect(b,&QToolButton::clicked,this,[this,id] { ribbonAction(id); });
            if(id=="editor.split" || id=="editor.minimap") b->setCheckable(true);      // Task 32
            if(id=="editor.math") {             // D-242 Task 6: the math view mode drop-down
                mathMenu=new QMenu(b); mathMenu->setObjectName("ideMathMode");
                connect(mathMenu,&QMenu::aboutToShow,this,[this] { mathMenu->setStyleSheet(menuStyleSheet(scheme==Theme::Scheme::Dark)); });
                auto group=new QActionGroup(mathMenu);
                const std::pair<const char *,const char *> modes[]{{"off","Off"},{"preview","Rendered, raw at caret"},{"edit","Rendered editing"}};
                for(const auto &[key,title]:modes) {
                    QAction *a=mathMenu->addAction(title); a->setObjectName(QString("ideMathMode_")+key);
                    a->setData(QString(key)); a->setCheckable(true); a->setChecked(mathKey==key); group->addAction(a);
                    const QString k=key;
                    connect(a,&QAction::triggered,this,[this,k] { setMathMode(k); });
                }
                b->setMenu(mathMenu); b->setPopupMode(QToolButton::InstantPopup); b->setToolTip("Math view");
                // The menu arrow sits in its own strip on the right, as on the
                // folded groups below; by default it is painted over "Math".
                QStyleOptionToolButton option; option.initFrom(b); option.features=QStyleOptionToolButton::HasMenu;
                const std::unique_ptr<QStyle> metrics(QStyleFactory::create("Fusion"));
                const int indicator=metrics->pixelMetric(QStyle::PM_MenuButtonIndicator,&option,b);
                b->setStyleSheet(QString("QToolButton { font-size: 11px; padding: 1px 2px; padding-right: %1px; }"
                    "QToolButton::menu-indicator { subcontrol-origin: padding; subcontrol-position: right center; width: %2px; height: %2px; }")
                    .arg(indicator+4).arg(indicator));
                b->ensurePolished();
                b->setMinimumWidth(QFontMetrics(b->font()).horizontalAdvance(b->text())+indicator+12);
            }
            ribbonButtons.insert(id,b); buttons->addWidget(b);
        }
        column->addLayout(buttons);
        auto label=new QLabel(QString(group.name).toUpper()); label->setAlignment(Qt::AlignHCenter);
        label->setStyleSheet("QLabel { font-size: 10px; font-weight: 600; }"); label->setEnabled(false);
        column->addWidget(label);
        row->addWidget(box);
        auto folded=new QToolButton; folded->setObjectName(QString("ribbonCollapsed_Editor_")+group.name);
        folded->setText(group.name); folded->setToolTip(group.name); folded->setAutoRaise(true);
        folded->setIconSize(QSize(22,22)); folded->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        folded->setPopupMode(QToolButton::InstantPopup);
        {   // Reserve room for the menu arrow, as Ribbon's folded groups do;
            // otherwise the arrow is painted over the label.
            QStyleOptionToolButton option; option.initFrom(folded); option.features=QStyleOptionToolButton::HasMenu;
            const std::unique_ptr<QStyle> metrics(QStyleFactory::create("Fusion"));
            const int indicator=metrics->pixelMetric(QStyle::PM_MenuButtonIndicator,&option,folded);
            folded->setStyleSheet(QString("QToolButton { font-size: 11px; padding: 1px 2px; padding-right: %1px; }"
                "QToolButton::menu-indicator { subcontrol-origin: padding; subcontrol-position: right center; width: %2px; height: %2px; }")
                .arg(indicator+6).arg(indicator));
        }
        if(!group.items.isEmpty()) Theme::themed(folded,group.items.first().icon);
        auto menu=new QMenu(folded);
        for(const auto &item:group.items) {
            const QString id=QString("editor.")+item.id;
            auto a=menu->addAction(item.title); Theme::themed(a,item.icon);
            if(auto submenu=ribbonButtons.value(id)->menu()) a->setMenu(submenu);
            else connect(a,&QAction::triggered,this,[this,id] { ribbonAction(id); });
        }
        // The menu copies each button's state when it opens.
        connect(menu,&QMenu::aboutToShow,this,[this,menu,group] {
            for(int i=0;i<group.items.size() && i<menu->actions().size();++i) {
                auto b=ribbonButtons.value(QString("editor.")+group.items[i].id); auto a=menu->actions()[i];
                if(!b) continue;
                a->setEnabled(b->isEnabled()); a->setCheckable(b->isCheckable()); a->setChecked(b->isChecked());
                a->setToolTip(b->toolTip());
            }
        });
        folded->setMenu(menu); folded->hide();
        row->addWidget(folded);
        ribbonViews.append({box,folded,label});
        if(&group!=&ribbonGroups().last()) {
            auto line=new QFrame; line->setFrameShape(QFrame::VLine); line->setFrameShadow(QFrame::Plain);
            line->setEnabled(false); row->addWidget(line);
        }
    }
    row->addStretch();
}

QWidget *EditorWorkspace::buildSide()
{
    auto side=new QSplitter(Qt::Vertical); side->setObjectName("ideSide"); sideSplit=side;
    auto project=new QWidget; auto pl=new QVBoxLayout(project); pl->setContentsMargins(0,0,0,0); pl->setSpacing(0);
    pl->addWidget(panelHeader("Project"));
    projectModel=new QFileSystemModel(this);
    projectModel->setNameFilters({"*.fe","*.cmd","*.txt"}); projectModel->setNameFilterDisables(false);
    auto filter=new GeneratedFolderFilter(this); filter->setSourceModel(projectModel); projectFilter=filter;
    filter->setRecursiveFilteringEnabled(false);
    projectTree=new QTreeView; projectTree->setObjectName("ideProjectTree"); projectTree->setModel(filter);
    projectTree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(projectTree,&QWidget::customContextMenuRequested,this,[this,filter](const QPoint &at) {
        QMenu menu(projectTree);
        auto show=menu.addAction("Show generated run folders");
        show->setObjectName("ideProjectShowGenerated");
        show->setCheckable(true); show->setChecked(filter->showGenerated);
        connect(show,&QAction::toggled,this,[this,filter](bool on) {
            filter->showGenerated=on; filter->invalidate();
            projectTree->setRootIndex(filter->mapFromSource(projectModel->index(projectModel->rootPath())));
        });
        menu.exec(projectTree->viewport()->mapToGlobal(at));
    });
    for(int c=1;c<4;++c) projectTree->hideColumn(c);
    projectTree->header()->hide(); projectTree->setFrameShape(QFrame::NoFrame);
    connect(projectTree,&QTreeView::activated,this,[this](const QModelIndex &index) {
        const QString path=projectModel->filePath(projectFilter->mapToSource(index));
        if(QFileInfo(path).isFile()) { QString why; if(!openChosenFile(path,&why) && statusMessage) statusMessage(why); }
    });
    pl->addWidget(projectTree);
    side->addWidget(project);
    auto outlineBox=new QWidget; auto ol=new QVBoxLayout(outlineBox); ol->setContentsMargins(0,0,0,0); ol->setSpacing(0);
    ol->addWidget(panelHeader("Outline"));
    outline=new OutlinePanel;
    outline->activatedAt=[this](int line,int column) { moveCaret(line,column); };
    ol->addWidget(outline);
    side->addWidget(outlineBox);
    auto marks=new QWidget; auto ml=new QVBoxLayout(marks); ml->setContentsMargins(0,0,0,0); ml->setSpacing(0);
    ml->addWidget(panelHeader("Bookmarks"));
    bookmarks=new QListWidget; bookmarks->setObjectName("ideBookmarks"); bookmarks->setFrameShape(QFrame::NoFrame);
    connect(bookmarks,&QListWidget::itemActivated,this,[this](QListWidgetItem *item) {
        jumpTo(item->data(Qt::UserRole).toString(),item->data(Qt::UserRole+1).toInt(),0);
    });
    // F2 in the list toggles (removes) the selected bookmark (plan 5.2).
    auto remove=new QAction(bookmarks); remove->setShortcut(Qt::Key_F2); remove->setShortcutContext(Qt::WidgetShortcut);
    connect(remove,&QAction::triggered,this,[this] {
        auto *item=bookmarks->currentItem(); if(!item) return;
        const int i=indexOfPath(item->data(Qt::UserRole).toString());
        if(i>=0) toggleBookmark(docs[i].editor,item->data(Qt::UserRole+1).toInt());
    });
    bookmarks->addAction(remove);
    ml->addWidget(bookmarks);
    side->addWidget(marks);
    // QA-021: the three lists scroll, so a short window may give each less
    // than a scroll area's default minimum (68 px at 125%).
    for(QAbstractItemView *view : {static_cast<QAbstractItemView *>(projectTree),static_cast<QAbstractItemView *>(outline),static_cast<QAbstractItemView *>(bookmarks)})
        if(view) view->setMinimumHeight(48);
    side->setSizes({220,420,120});
    setProjectRoot(QDir::currentPath());
    return side;
}

QWidget *EditorWorkspace::buildCentre()
{
    auto centre=new QSplitter(Qt::Vertical); centre->setObjectName("ideCentre");
    auto editors=new QWidget; auto el=new QVBoxLayout(editors); el->setContentsMargins(0,0,0,0); el->setSpacing(0);
    tabs=new QTabBar; tabs->setObjectName("ideTabs"); tabs->setDocumentMode(true); tabs->setTabsClosable(true);
    tabs->setMovable(false); tabs->setExpanding(false);
    // D-244 stage 5: the tab row also carries the live-model relation, Open
    // live source and Apply and open Evolve, so it adds no height.
    auto tabRow=new QWidget; tabRow->setObjectName("ideTabRow");
    auto tl=new QHBoxLayout(tabRow); tl->setContentsMargins(0,0,4,0); tl->setSpacing(6);
    tl->addWidget(tabs,1);
    liveRelation=new ElidedLabel; liveRelation->setObjectName("ideLiveRelation"); liveRelation->setProperty("mutedText",true);
    tl->addWidget(liveRelation,0);
    openLiveButton=new QToolButton; openLiveButton->setObjectName("ideOpenLiveSource"); openLiveButton->setText("Open live source");
    openLiveButton->setAccessibleName("Open live source"); Theme::setRole(openLiveButton,"command","file-text"); openLiveButton->hide();
    openLiveButton->setToolTip("Open the live model's source file, or show it if it is already open");
    connect(openLiveButton,&QToolButton::clicked,this,[this] {
        QString why;
        if(!openLiveSource(&why) && statusMessage) statusMessage("Open live source: "+why);
    });
    tl->addWidget(openLiveButton);
    applyOpenButton=new QToolButton; applyOpenButton->setObjectName("ideApplyOpenEvolve"); applyOpenButton->setText("Apply and open Evolve");
    applyOpenButton->setAccessibleName("Apply and open Evolve"); Theme::setRole(applyOpenButton,"primary","play"); applyOpenButton->hide();
    connect(applyOpenButton,&QToolButton::clicked,this,[this] {
        QString why;
        if(applyAndOpen && !applyAndOpen(&why) && !why.isEmpty() && statusMessage) statusMessage("Apply and open Evolve: "+why);
    });
    tl->addWidget(applyOpenButton);
    liveTimer=new QTimer(this); liveTimer->setSingleShot(true); liveTimer->setInterval(150);
    connect(liveTimer,&QTimer::timeout,this,[this] { refreshLiveRelation(); });
    el->addWidget(tabRow);
    crumbBar=new BreadcrumbBar;
    crumbBar->jump=[this](int line,int column) { moveCaret(line,column); };
    crumbBar->fileChosen=[this](int index) { setCurrent(index); };
    el->addWidget(crumbBar);
    finder=new FindBar;                         // Task 20: above the editor
    el->addWidget(finder);
    pages=new QStackedWidget; pages->setObjectName("ideEditors");
    pages->addWidget(placeholder("ideEmpty","Open a datafile (.fe) or script (.cmd), or start a new one."));
    // Task 32: the editors, the minimap (62 px, plan 5.1) and the split view.
    auto editorRow=new QSplitter(Qt::Horizontal); editorRow->setObjectName("ideEditorSplit"); editorRow->setChildrenCollapsible(false);
    auto mainView=new QWidget; auto ml=new QHBoxLayout(mainView); ml->setContentsMargins(0,0,0,0); ml->setSpacing(0);
    ml->addWidget(pages,1);
    minimap=new Minimap; ml->addWidget(minimap);
    { const bool shown=appSettings().value("ide/minimap",true).toBool(); minimapWanted=shown; minimap->setVisible(false);   // QA-027: shown with a document
      if(auto b=ribbonButtons.value("editor.minimap")) b->setChecked(shown); }
    editorRow->addWidget(mainView);
    splitHost=new QWidget; splitHost->setObjectName("ideSplitHost"); auto sl=new QHBoxLayout(splitHost); sl->setContentsMargins(0,0,0,0);
    editorRow->addWidget(splitHost); splitHost->hide();
    el->addWidget(editorRow,1);
    centre->addWidget(editors);
    bottom=new QTabWidget; bottom->setObjectName("ideBottom"); bottom->setDocumentMode(true);
    problems=new ProblemsPanel;                 // Task 24
    problems->activated=[this](const Problem &p) {
        if(p.range.line>=0) { if(!jumpTo(pathAt(currentIndex()),p.range.line,p.range.column)) moveCaret(p.range.line,p.range.column); }
        else if(!p.fixes.isEmpty() && p.fixes[0].second.isEmpty()) bottom->setCurrentWidget(engineText);
    };
    problems->fixRequested=[this](const Problem &p,int fix) { applyFix(currentIndex(),p,fix); };
    problems->fixGuide=[this](const QString &message) { return fixGuide?fixGuide(message):std::function<void()>(); };
    bottom->addTab(problems,"Problems");
    references=new ReferencesPanel;
    references->activatedAt=[this](const QString &path,int line,int column) { jumpTo(path,line,column); };
    bottom->addTab(references,"References");
    engineText=new EngineOutputView;
    bottom->addTab(engineText,"Engine output");
    projectSearch=new SearchPanel;
    projectSearch->files=[this](const QString &filter,SearchManifest *covered) { return searchFiles(filter,covered); };
    projectSearch->activatedAt=[this](const QString &path,int line,int column) { jumpTo(path,line,column); };
    projectSearch->replaceAll=[this](const QVector<FileMatches> &m,const SearchManifest &covered) { replaceInProject(m,&covered); };
    bottom->addTab(projectSearch,"Search");
    // Task 27: the Console tab borrows Shell's console (transcript and input)
    // while the Editor is shown; it is the same widget, not a copy.
    consolePage=new QWidget; consolePage->setObjectName("ideConsole");
    { auto l=new QVBoxLayout(consolePage); l->setContentsMargins(0,0,0,0);
      // Task 28: at the Debug prompt, the prompt replies the Program dock sent.
      debugBar=new QWidget; debugBar->setObjectName("ideDebugBar");
      auto row=new QHBoxLayout(debugBar); row->setContentsMargins(8,3,8,3);
      auto where=new QLabel; where->setObjectName("ideDebugWhere"); row->addWidget(where,1);
      for(const auto &b:{std::make_tuple("ideDebugContinue","Continue (q)","debug.continue"),
                         std::make_tuple("ideDebugStep","Step (n)","debug.step"),
                         std::make_tuple("ideDebugAbort","Abort command","debug.abort"),
                         std::make_tuple("ideDebugWhereami","Where am I","debug.whereami")}) {
          auto button=new QToolButton; button->setObjectName(std::get<0>(b)); button->setText(std::get<1>(b));
          const QString id=std::get<2>(b);
          Theme::setRole(button,"command");
          connect(button,&QToolButton::clicked,this,[this,id] { if(runActionId) runActionId(id); });
          row->addWidget(button);
      }
      debugBar->hide();
      l->addWidget(debugBar);
      l->addWidget(placeholder("ideConsoleEmpty","The session console shows here while the Editor is open.")); }
    // Critique F11: the same session console as Evolve's Console dock.
    bottom->addTab(consolePage,"Evolve console");
    bottom->setTabToolTip(bottom->indexOf(consolePage),"The Evolve Console session, shown here while the Editor is open");
    centre->addWidget(bottom);
    // QA-021: the panel lists scroll, so a short window may give them less
    // than a scroll area's default minimum (68 px at 125%).
    for(auto area : bottom->findChildren<QAbstractScrollArea *>()) area->setMinimumHeight(48);
    centre->setStretchFactor(0,1); centre->setSizes({760,196});
    connect(tabs,&QTabBar::currentChanged,this,[this](int index) { changeDocument(index); });
    connect(tabs,&QTabBar::tabCloseRequested,this,[this](int index) { closeDocument(index); });
    return centre;
}

// A new document is unrolled from the top; another tab's slides in from its side.
void EditorWorkspace::changeDocument(int index)
{
    const int from=std::exchange(shownDocument,index);
    auto row=findChild<QWidget *>("ideEditorSplit");
    const auto show=[this,index] { showDocument(index); settlePage(); };
    if(!row || !row->isVisible() || Motion::crossfadeOverlay(window())) { show(); return; }
    const QRect area(row->mapTo(this,QPoint()),row->size());
    // A new file also changes the tab row, so its picture covers both.
    auto whole=findChild<QWidget *>("ideTabRow")->parentWidget();
    if(opening) Motion::unroll(this,show,QRect(whole->mapTo(this,QPoint()),whole->size()));
    else Motion::crossfade(this,show,Motion::Standard,false,QPoint(index>from?-Motion::SlideDistance:Motion::SlideDistance,0),area);
}

void EditorWorkspace::settlePage()
{
    if(liveTimer && liveTimer->isActive()) { liveTimer->stop(); refreshLiveRelation(); }
    presentSession(false);
}

void EditorWorkspace::showDocument(int index)
{
        pages->setCurrentIndex(index<0?0:index+1); minimap->setEditor(editorAt(index));
        minimap->setVisible(index>=0 && minimapWanted); attachSplit(); showIndex(index); refreshProblems(index); refreshStatus(); checkDisk();
        caretKey=index>=0?elementKeyAt(index,docs[index].editor->caretLine()):QString();
        refreshInspector();
        if(!finder->isHidden()) { finder->setEditor(editorAt(index)); finder->refresh(); }
}

QWidget *EditorWorkspace::buildRight()
{
    auto right=new QSplitter(Qt::Vertical); right->setObjectName("ideRight");
    // D-312: the model of the text itself, before any command, drawn by
    // Shell's preview view under a caption that says whether it is current.
    previewPage=new QWidget; previewPage->setObjectName("idePreview");
    {
        auto l=new QVBoxLayout(previewPage); l->setContentsMargins(0,0,0,0); l->setSpacing(0);
        auto header=new QHBoxLayout;
        header->setContentsMargins(0,0,10,0);
        header->addWidget(panelHeader("Model preview"),1);
        vertexNumbers=new QCheckBox("Vertex numbers");
        vertexNumbers->setObjectName("idePreviewVertexNumbers");
        vertexNumbers->setToolTip("Show the text's vertex numbers on the preview");
        vertexNumbers->setChecked(true);
        header->addWidget(vertexNumbers);
        l->addLayout(header);
        connect(vertexNumbers,&QCheckBox::toggled,this,[this] { if(caretElement) caretElement(); });
        previewLabel=new QLabel; previewLabel->setObjectName("idePreviewCaption");
        previewLabel->setContentsMargins(10,2,10,4); l->addWidget(previewLabel);
        l->addWidget(placeholder("idePreviewEmpty","The model this text describes appears here."),1);
    }
    right->addWidget(previewPage);
    // The inspector: the caret's element from the text, and the session's
    // word on it through the binding. Its buttons are text edits (IDE-7).
    inspectorPage=new QWidget; inspectorPage->setObjectName("ideInspector");
    {
        auto l=new QVBoxLayout(inspectorPage); l->setContentsMargins(0,0,0,0); l->setSpacing(0);
        l->addWidget(panelHeader("Inspector"));
        inspectorText=new QLabel; inspectorText->setObjectName("ideInspectorText");
        inspectorText->setWordWrap(true); inspectorText->setTextFormat(Qt::RichText);
        inspectorText->setAlignment(Qt::AlignLeft|Qt::AlignTop); inspectorText->setContentsMargins(10,6,10,6);
        inspectorText->setTextInteractionFlags(Qt::TextSelectableByMouse);
        l->addWidget(inspectorText);
        // A wrapping row (D-253): the icon-led buttons do not widen the side panel.
        auto row=new FlowLayout(nullptr,6); row->setContentsMargins(10,4,10,4);
        reverseButton=new QToolButton; reverseButton->setObjectName("ideInspectorReverse"); reverseButton->setText("Reverse orientation");
        exploreButton=new QToolButton; exploreButton->setObjectName("ideInspectorExplore"); exploreButton->setText("Select in Explore");
        Theme::setRole(reverseButton,"command","repeat"); Theme::setRole(exploreButton,"command","mouse-pointer-click");
        row->addWidget(reverseButton); row->addWidget(exploreButton);
        l->addLayout(row);
        auto note=new QLabel("Changes made here are edits of the text. They land in the editor's Undo stack, like typing.");
        // Critique F18: muted text token (4.5:1 or better), not disabled text.
        note->setWordWrap(true); note->setProperty("mutedNote",true); note->setContentsMargins(10,4,10,6);
        l->addWidget(note);
        l->addStretch(1);
        connect(reverseButton,&QToolButton::clicked,this,[this] {
            const int i=currentIndex();
            if(i<0 || !docs[i].index || !caretKey.startsWith(u"face:")) return;
            const int label=caretKey.section(u':',1).toInt();
            for(int r=0;r<docs[i].index->rows.size();++r) {
                const auto &row=docs[i].index->rows[r];
                if(row.type!=SymbolKind::Face || row.label!=label) continue;
                const auto edits=reverseLoopFix(docs[i].editor->text(),*docs[i].index,r);
                if(!edits.isEmpty() && docs[i].editor->applyTextEdits(edits) && statusMessage)
                    statusMessage(QString("Reversed face %1 (one Undo step)").arg(label));
                return;
            }
        });
        connect(exploreButton,&QToolButton::clicked,this,[this] { if(selectInExplore && !caretKey.isEmpty()) selectInExplore(caretKey); });
    }
    right->addWidget(inspectorPage);
    right->setSizes({300,500});
    return right;
}

QWidget *EditorWorkspace::buildStatus()
{
    auto bar=new QWidget; bar->setObjectName("ideStatus");
    auto l=new QHBoxLayout(bar); l->setContentsMargins(10,2,10,2); l->setSpacing(18);
    const QStringList left{"ideStatusProblems","ideStatusPosition","ideStatusContext","ideStatusPreview","ideStatusSession"};
    const QStringList right{"ideStatusIndent","ideStatusEncoding","ideStatusNewline","ideStatusLanguage"};
    for(const auto &n:left) { auto lab=new QLabel; lab->setObjectName(n); status.insert(n,lab); l->addWidget(lab); }
    l->addStretch();
    for(const auto &n:right) { auto lab=new QLabel; lab->setObjectName(n); status.insert(n,lab); l->addWidget(lab); }
    return bar;
}

void EditorWorkspace::setProjectRoot(const QString &folder)
{
    const auto index=projectModel->setRootPath(folder);
    if(projectIndex.current.root!=projectModel->rootPath()) {
        if(projectWorker) projectWorker->requestInterruption();
        projectIndex.begin(projectModel->rootPath(),{});
    }
    projectTree->setRootIndex(projectFilter->mapFromSource(index));
}

void EditorWorkspace::rememberRecent(const QString &path)
{
    QStringList recent=appSettings().value("ide/recent").toStringList();
    recent.removeAll(path); recent.prepend(path); while(recent.size()>12) recent.removeLast();
    appSettings().setValue("ide/recent",recent);
}

bool EditorWorkspace::confirm(const QString &question)
{
    if(askYesNo) return askYesNo(question);
    return QMessageBox::question(this,"Editor",question,QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes;
}

int EditorWorkspace::indexOfPath(const QString &path) const
{
    if(path.isEmpty()) return -1;
    const QFileInfo info(path);
    const QString canonical=info.canonicalFilePath();
    if(canonical.isEmpty()) return -1;
    for(int i=0;i<docs.size();++i)
        if(!docs[i].untitled && QFileInfo(docs[i].state.path).canonicalFilePath()==canonical) return i;
    return -1;
}

bool EditorWorkspace::openChosenFile(const QString &path,QString *why)
{
    REFRESH_PROBE("EditorWorkspace::openChosenFile");
    // The window shows what a shared tutorial holds; it is no text to edit.
    if(openModelFile && QFileInfo(path).suffix().compare("evtutorial",Qt::CaseInsensitive)==0) {
        openModelFile(path,why);
        return true;
    }
    if(!openFile(path,why)) return false;
    if(openModelFile && QFileInfo(path).suffix().compare("fe",Qt::CaseInsensitive)==0) {
        // Keep the source available for repairs if the engine cannot load it.
        QString loadProblem;
        if(!openModelFile(path,&loadProblem) && statusMessage) statusMessage(loadProblem);
    }
    return true;
}

bool EditorWorkspace::openFile(const QString &path,QString *why)
{
    REFRESH_PROBE("EditorWorkspace::openFile");
    const int existing=indexOfPath(path);
    if(existing>=0) { setCurrent(existing); return true; }
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)) { if(why) *why="Cannot open "+path+": "+file.errorString(); return false; }
    Doc doc; doc.state=DocumentState::fromBytes(file.readAll(),QFileInfo(path).absoluteFilePath());
    doc.state.diskStamp=QFileInfo(path).lastModified();
    doc.editor=new FeEditor(QFileInfo(path).suffix().compare("cmd",Qt::CaseInsensitive)==0);
    doc.editor->setText(doc.state.text());
    doc.editor->setSavedText(doc.state.text());
    doc.editor->setModified(false);
    doc.editor->SendScintilla(QsciScintillaBase::SCI_EMPTYUNDOBUFFER);
    rememberRecent(doc.state.path);
    setProjectRoot(QFileInfo(path).absolutePath());
    adopt(doc);
    return true;
}

void EditorWorkspace::newDocument(const QString &text,bool script,const QString &title)
{
    Doc doc; doc.untitled=true;
    doc.title=title.isEmpty()?QString("untitled-%1.%2").arg(++untitledCount).arg(script?"cmd":"fe"):title;
    doc.state=DocumentState::fromBytes(text.toUtf8()); doc.state.savedSha256.clear();
    doc.editor=new FeEditor(script); doc.editor->setText(doc.state.text()); doc.editor->setSavedText(QString());
    adopt(doc);
}

void EditorWorkspace::adopt(Doc doc)
{
    FeEditor *editor=doc.editor;
    // Let an open source tab fit the short Editor layout with its lower panels.
    editor->setMinimumHeight(48);
    editor->setMathMode(mathModeOf(mathKey));     // D-242 Task 6
    docs.append(doc);
    pages->addWidget(editor);
    const int index=tabs->addTab(QString());
    refreshTitle(index);
    connect(editor,&QsciScintilla::modificationChanged,this,[this,editor](bool) {
        for(int i=0;i<docs.size();++i) if(docs[i].editor==editor) refreshTitle(i);
    });
    connect(editor,&QsciScintilla::cursorPositionChanged,this,[this](int,int) { refreshStatus(); });
    // The start of a selection can change while the caret stays.
    connect(editor,&QsciScintilla::selectionChanged,this,[this,editor] {
        const int i=indexOfEditor(editor);
        if(i>=0 && i==currentIndex() && selectionLine(i)!=runLine) refreshRunButtons();
    });
    // Task 29: the caret's element drives the inspector, the preview highlight
    // and the closed-loop hint.
    connect(editor,&QsciScintilla::cursorPositionChanged,this,[this,editor](int line,int) {
        const int i=indexOfEditor(editor); if(i<0 || i!=currentIndex()) return;
        const QString key=elementKeyAt(i,line);
        refreshSessionHints(i);
        if(key==caretKey) {
            if(caretElement) caretElement();  // constraint and boundary declarations have no element row
            return;
        }
        caretKey=key; refreshInspector();
    });
    // Task 12: the index runs 250 ms after the last edit (plan section 3).
    auto timer=new QTimer(editor); timer->setSingleShot(true); timer->setInterval(250);
    connect(timer,&QTimer::timeout,this,[this,editor] { runIndex(editor); });
    docs.last().indexTimer=timer;
    attachWritingHelp(int(docs.size())-1);
    // Task 18: Ctrl+click goes to the definition; the marker column toggles a
    // bookmark (Ctrl there is the breakpoint of Task 28).
    editor->definitionRequested=[this,editor](int line,int column) { goToDefinition(editor,line,column); };
    editor->formatRequested=[this,editor](bool selection) { formatDocument(indexOfEditor(editor),selection); };
    editor->symbolMarginClicked=[this,editor](int line,Qt::KeyboardModifiers mods) {
        // Task 27: ▶ opens the Run menu (card J); elsewhere the column toggles a bookmark.
        if(!(mods & Qt::ControlModifier) && editor->hasRunMark(line)) { openRunMenu(indexOfEditor(editor),line); return; }
        if(!(mods & Qt::ControlModifier)) toggleBookmark(editor,line);
        else toggleBreakpoint(indexOfEditor(editor),line);                    // Task 28: Ctrl+click
    };
    if(!docs.last().untitled) {
        QVector<Bookmark> saved;
        for(const auto &v:appSettings().value(bookmarkKey(docs.last().state.path)).toList()) {
            const auto m=v.toMap(); saved.append({m.value("line").toInt(),m.value("text").toString()});
        }
        restoreBookmarks(index,saved);
    }
    // The manual index loads once, after the first open, not on the first keystroke.
    // FIX-151: one file per event-loop turn, so building the workspace does
    // not hold the GUI for the whole manual (about 100 ms).
    if(!manualStarted) QTimer::singleShot(0,this,[this] { manualIndexStep(); });
    // Task 24: the preview engine checks 1200 ms after the last edit, except
    // in large-file mode (IDE-9).
    auto preview=new QTimer(editor); preview->setSingleShot(true); preview->setInterval(1200);
    connect(preview,&QTimer::timeout,this,[this,editor] { const int i=indexOfEditor(editor); if(i>=0) startPreview(i,false); });
    docs.last().previewTimer=preview;
    connect(editor,&QsciScintilla::textChanged,this,[this,editor,timer,preview] {
        const int i=indexOfEditor(editor); if(i<0) return;
        auto &d=docs[i];
        ++d.state.revision;
        if(!largeFile(i)) timer->start();
        if(!largeFile(i)) preview->start();
        // Engine rows name lines of the text they checked: they leave with the first edit.
        if(d.previewResult.ran && d.previewRevision+1==d.state.revision) refreshProblems(i);
        else if(i==currentIndex()) refreshStatus();
        if(i==currentIndex()) refreshInspector();
    });
    // IDE-9: a large file is not indexed until asked; its element sections start folded.
    if(!largeFile(index)) runIndex(editor);
    else foldElementSections(editor);
    if(!largeFile(index)) preview->start();
    { const QScopedValueRollback<bool> fresh(opening,true); tabs->setCurrentIndex(index); }
    editor->setFocus();
}

void EditorWorkspace::refreshTitle(int index)
{
    if(index<0 || index>=docs.size()) return;
    const auto &d=docs[index];
    const QString name=d.untitled?d.title:QFileInfo(d.state.path).fileName();
    const bool dirty=d.untitled?d.editor->length()>0 && d.editor->isModified():d.editor->isModified();
    tabs->setTabText(index,name+(dirty?QStringLiteral(" ●"):QString()));
    tabs->setTabToolTip(index,d.untitled?d.title:d.state.path);
}

int EditorWorkspace::currentIndex() const { return tabs?tabs->currentIndex():-1; }
FeEditor *EditorWorkspace::editorAt(int index) const { return index>=0 && index<docs.size()?docs[index].editor:nullptr; }
FeEditor *EditorWorkspace::currentEditor() const { return editorAt(currentIndex()); }
QString EditorWorkspace::pathAt(int index) const { return index>=0 && index<docs.size() && !docs[index].untitled?docs[index].state.path:QString(); }
DocumentState *EditorWorkspace::stateAt(int index) { return index>=0 && index<docs.size()?&docs[index].state:nullptr; }
void EditorWorkspace::setCurrent(int index) { if(index>=0 && index<docs.size()) tabs->setCurrentIndex(index); }

bool EditorWorkspace::saveAs(int index,const QString &path,QString *why)
{
    if(index<0 || index>=docs.size()) return false;
    if(TestWritePolicy::writeRefused(path,why)) return false;
    FeEditor *const editor=docs[index].editor;
    // A dialog runs an event loop: find the document again after each one.
    auto relocate=[&]()->bool { index=indexOfEditor(editor); return index>=0; };
    auto refuse=[&](const QString &text) {
        if(why) *why="Not saved: "+text;
        if(statusMessage) statusMessage("Not saved: "+text);
        return false;
    };
    const QString name=docs[index].untitled?docs[index].title:QFileInfo(path).fileName();
    // F1 (FIX-081): one file, one tab. Saving onto a file another tab holds
    // would silently fork its contents.
    const int holder=indexOfPath(path);
    if(holder>=0 && holder!=index) return refuse(name+" is open in another Editor tab; save or close that tab first");
    const QString text=docs[index].editor->text();
    // F3 (FIX-085): bytes the file's encoding cannot hold are never written.
    // The user may convert to UTF-8 deliberately; otherwise the save is
    // refused and the buffer, its Undo and the file on disk stay as they are.
    QString failure;
    QByteArray bytes=docs[index].state.toBytes(text,&failure);
    const bool convert=!failure.isEmpty();
    if(convert) {
        if(!confirm(name+": "+failure+". Convert the file to UTF-8 and save it?")) {
            if(why) *why="Not saved: "+failure+"; convert to UTF-8 or remove the character";
            if(statusMessage) statusMessage("Not saved: "+name+": "+failure);
            return false;
        }
        if(!relocate()) return refuse(name+" was closed");
        DocumentState converted=docs[index].state; converted.convertTo(DocumentState::Encoding::Utf8);
        bytes=converted.toBytes(text,&failure);
        if(!failure.isEmpty()) return refuse(failure);
    }
    // F1 (FIX-081): saving onto the document's own file requires the bytes on
    // disk to be the version this document last read or wrote. Another
    // writer's version is replaced only by explicit choice, checked again
    // after the question, and kept beside the file. A rename after this
    // check is still possible (no filesystem lock); that window is short.
    QString external;            // backup path of a replaced external version
    const bool own=!docs[index].untitled &&
        (indexOfPath(path)==index || QFileInfo(path).absoluteFilePath()==docs[index].state.path);
    if(own) {
        bool exists=false; QByteArray seen; QString readError;
        auto readDisk=[&] {
            QFile disk(path); exists=disk.exists(); seen.clear(); readError.clear();
            if(!exists) return;
            if(!disk.open(QIODevice::ReadOnly)) { readError=disk.errorString(); return; }
            seen=disk.readAll();
        };
        readDisk();
        if(!readError.isEmpty()) return refuse(name+" cannot be read to check for other changes: "+readError);
        const QByteArray expected=docs[index].state.savedSha256;
        const bool changed=exists?DocumentState::sha256(seen)!=expected:!expected.isEmpty();
        if(changed) {
            const QString what=exists?" changed on disk after the Editor last read or saved it":
                                      " was deleted or moved after the Editor last read or saved it";
            if(!confirm(name+what+". Replace the file on disk with the Editor's text?"+
                        (exists?" The other version is kept beside it as a .external copy.":QString()))) {
                if(why) *why="Not saved: "+name+what+"; reload it, or use Save As to keep both";
                if(statusMessage) statusMessage("Not saved: "+name+what);
                return false;
            }
            if(!relocate()) return refuse(name+" was closed");
            const bool existed=exists; const QByteArray reviewed=seen;
            readDisk();
            if(!readError.isEmpty() || exists!=existed || seen!=reviewed)
                return refuse(name+" changed again while the Editor asked; nothing was written");
            if(exists) {
                external=AtomicWrite::externalCopyPath(path);
                QString problem;
                if(TestWritePolicy::writeRefused(external,&problem) || !AtomicWrite::replace(external,seen,&problem))
                    return refuse("the other version could not be kept ("+problem+"); nothing was written");
            }
        }
    }
    QString problem;
    if(!AtomicWrite::replace(path,bytes,&problem)) return refuse(problem);
    auto &d=docs[index];
    if(convert) { d.state.convertTo(DocumentState::Encoding::Utf8); d.shaRevision=~quint64(0); }
    d.state.path=QFileInfo(path).absoluteFilePath(); d.untitled=false;
    d.state.markSaved(text); d.state.diskStamp=QFileInfo(path).lastModified();
    d.editor->setModified(false); d.editor->setSavedText(text);
    rememberRecent(d.state.path); refreshTitle(index); refreshStatus();
    saveBookmarks(index); refreshBookmarkList();
    if(statusMessage) statusMessage("Saved "+QFileInfo(path).fileName()+
                                    (external.isEmpty()?QString():"; the other version is in "+QFileInfo(external).fileName()));
    if(!largeFile(index)) startPreview(index,false);      // Task 24: on save
    return true;
}

bool EditorWorkspace::save(int index,QString *why)
{
    if(index<0 || index>=docs.size()) return false;
    if(docs[index].untitled) { if(why) *why="choose a file name with Save as"; return false; }
    return saveAs(index,docs[index].state.path,why);
}

bool EditorWorkspace::saveAll(QString *why)
{
    bool ok=true;
    for(int i=0;i<docs.size();++i) if(docs[i].editor->isModified() && !docs[i].untitled) ok=save(i,why) && ok;
    return ok;
}

QStringList EditorWorkspace::unsavedNames() const
{
    QStringList out;
    for(const auto &d:docs) if(d.editor->isModified() && (d.editor->length()>0 || !d.untitled))
        out<<(d.untitled?d.title:QFileInfo(d.state.path).fileName());
    return out;
}

bool EditorWorkspace::confirmClose(int index)
{
    if(index<0 || index>=docs.size()) return false;
    const auto &d=docs[index];
    auto *editor=d.editor;
    if(!editor->isModified() || (!editor->length() && d.untitled)) return true;
    const bool untitled=d.untitled;
    const QString name=untitled?d.title:QFileInfo(d.state.path).fileName();
    const auto revision=d.state.revision;
    const auto question="Save changes to "+name+"?";
    auto choice=askYesNo ? (askYesNo(question)?QMessageBox::Discard:QMessageBox::Cancel)
                         : QMessageBox::question(this,"Unsaved changes",question,
                               QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,QMessageBox::Save);
    if(editorAt(index)!=editor || docs[index].state.revision!=revision) return false;
    if(choice!=QMessageBox::Save) return choice==QMessageBox::Discard;
    QString why;
    if(untitled) {
        const auto path=QFileDialog::getSaveFileName(this,"Save source",name,
            "Evolver files (*.fe *.cmd);;All files (*)");
        if(path.isEmpty() || editorAt(index)!=editor || !saveAs(index,path,&why)) return false;
    } else if(!save(index,&why)) return false;
    return editorAt(index)==editor && !editor->isModified();
}

bool EditorWorkspace::closeDocument(int index)
{
    if(!confirmClose(index)) return false;
    auto &d=docs[index];
    saveBookmarks(index);
    delete d.preview.data();                    // stops its engine
    FeEditor *editor=d.editor;
    docs.removeAt(index);
    tabs->removeTab(index);
    pages->removeWidget(editor); editor->deleteLater();
    pages->setCurrentIndex(tabs->currentIndex()<0?0:tabs->currentIndex()+1);
    refreshStatus(); refreshBookmarkList();
    return true;
}

bool EditorWorkspace::confirmCloseAll()
{
    for(int i=0;i<docs.size();++i) if(!confirmClose(i)) return false;
    return true;
}

void EditorWorkspace::checkDisk()
{
    int index=currentIndex();
    if(index<0 || docs[index].untitled) return;
    FeEditor *const editor=docs[index].editor;
    const QString path=docs[index].state.path;
    const QFileInfo info(path);
    if(!info.exists() || info.lastModified()==docs[index].state.diskStamp) return;
    QFile file(path); if(!file.open(QIODevice::ReadOnly)) return;
    QByteArray bytes=file.readAll(); file.close();
    // A declined reload leaves savedSha256 at the version the Editor read, so
    // a later Save still sees the conflict (F1); only the prompt is not repeated.
    docs[index].state.diskStamp=info.lastModified();
    if(DocumentState::sha256(bytes)==docs[index].state.savedSha256) return;
    if(!confirm(info.fileName()+" changed on disk. Reload it?"+
                (editor->isModified()?" Your unsaved changes in the Editor will be lost.":""))) return;
    // The question ran an event loop: the tab may be gone, the file newer.
    index=indexOfEditor(editor);
    if(index<0 || docs[index].state.path!=path) return;
    QFile again(path); if(!again.open(QIODevice::ReadOnly)) return;
    bytes=again.readAll();
    const QDateTime stamp=QFileInfo(path).lastModified();
    auto &d=docs[index];
    // Bookmarks find their line text again in the new text (Task 18).
    const QVector<Bookmark> marks=currentBookmarks(index);
    // The revision keeps counting: an index of the old text must never match the new one (IDE-3).
    const quint64 revision=d.state.revision;
    d.state=DocumentState::fromBytes(bytes,path); d.state.diskStamp=stamp; d.state.revision=revision+1;
    d.editor->setText(d.state.text()); d.editor->setSavedText(d.state.text()); d.editor->setModified(false);
    restoreBookmarks(index,marks); saveBookmarks(index);
    refreshTitle(index);
}

void EditorWorkspace::applyTheme(Theme::Scheme s)
{
    scheme=s;
    for(auto &d:docs) d.editor->applyTheme(s);
    minimap->setScheme(s); if(splitView) splitView->applyTheme(s);
    finder->applyTheme(s==Theme::Scheme::Dark); projectSearch->applyTheme(s==Theme::Scheme::Dark);
    problems->applyTheme(s); engineText->applyTheme(s); crumbBar->setDark(s==Theme::Scheme::Dark);
    showIndex(currentIndex());
}

void EditorWorkspace::refreshStatus()
{
    REFRESH_PROBE("EditorWorkspace::refreshStatus");
    if(liveTimer) liveTimer->start();   // D-244 stage 5: the live-model relation, coalesced
    const int index=currentIndex();
    auto set=[&](const QString &name,const QString &text) { if(auto l=status.value(name)) l->setText(text); };
    if(index<0) {
        for(auto l:std::as_const(status)) l->clear();
        crumbBar->setPath({},-1,{},{}); outline->clearOutline();
        set("ideStatusSession","No document");
        refreshRunButtons();
        return;
    }
    const auto &d=docs[index];
    int line=0,col=0; d.editor->getCursorPosition(&line,&col);
    const auto lexed=d.editor->styler()->lexedLine(line);
    const Region region=lexed.sectionLine?lexed.end.region:d.editor->styler()->stateBefore(line).region;
    const QString name=d.untitled?d.title:QFileInfo(d.state.path).fileName();
    set("ideStatusProblems",countsText(countProblems(problemsAt(index))));
    set("ideStatusPosition",QString("Ln %1, Col %2").arg(line+1).arg(col+1));
    set("ideStatusContext",regionName(region));
    // Task 24: "checking", "accepted 0.4 s" or "rejected line N" for the
    // current text; an outcome of older text is not shown.
    QString preview=QStringLiteral("Preview: not run");
    if(d.preview) preview=QStringLiteral("Preview: checking");
    else if(d.previewResult.ran && d.previewRevision==d.state.revision) {
        const int at=rejectedLine(d.previewResult);
        preview=d.previewResult.accepted?QString("Preview: accepted %1 s").arg(d.previewResult.seconds,0,'f',1):
                at>0?QString("Preview: rejected line %1").arg(at):QStringLiteral("Preview: rejected");
        // Task 26 (R-1): the engine warns, without refusing, about an unknown
        // token in an element row; an accepted file says so.
        int warnings=0; for(const auto &m:d.previewResult.messages) if(m.severity==u"warning") ++warnings;
        if(d.previewResult.accepted && warnings)
            preview+=QString::fromUtf8(" · %1 %2").arg(warnings).arg(warnings==1?"warning":"warnings");
    } else if(d.previewTimer && d.previewTimer->isActive()) preview=QStringLiteral("Preview: waiting");
    else if(largeFile(index)) preview=QStringLiteral("Preview: large file, Validate to check");
    set("ideStatusPreview",preview);
    // Task 27 (IDE-6): "mound.fe applied, rev N", and "text differs" once the
    // text or the session has moved on.
    {
        const SessionView s=sessionNow();
        QString session=QStringLiteral("Session: not applied");
        if(d.pending.applying()) session=QStringLiteral("Session: applying");
        else if(d.pending.read) session=QStringLiteral("Session: reading script");
        else if(!d.state.appliedSha256.isEmpty()) {
            session=QString("%1 %2, rev %3").arg(name,d.editor->styler()->isScript()?"read":"applied").arg(s.revision);
            if(!inSync(index)) session+=QString::fromUtf8(" · text differs");
        }
        set("ideStatusSession",session);
    }
    set("ideStatusIndent","Spaces: 4");
    set("ideStatusEncoding",d.state.encodingName());
    set("ideStatusNewline",d.state.newlineName());
    set("ideStatusLanguage",QString(d.editor->styler()->isScript()?"Evolver script":"Evolver datafile")+
                            (largeFile(index)?QString::fromUtf8(" · large file"):QString()));
    refreshRunButtons();
    refreshCrumbs();
    if(d.index) outline->selectLine(line);
}

int EditorWorkspace::indexOfEditor(const FeEditor *editor) const
{
    for(int i=0;i<docs.size();++i) if(docs[i].editor==editor) return i;
    return -1;
}

const FeIndex *EditorWorkspace::indexAt(int index) const
{
    if(index<0 || index>=docs.size() || !docs[index].index) return nullptr;
    return docs[index].index->revision==docs[index].state.revision?docs[index].index.get():nullptr;
}

std::shared_ptr<const FeIndex> EditorWorkspace::indexOfBytes(const QString &path,const QByteArray &sha) const
{
    const int index=indexOfPath(path);
    if(index<0 || sha.isEmpty() || !indexAt(index)) return nullptr;
    const auto &d=docs[index];
    // A script is indexed with script rules; binding reads datafile rules.
    if(d.editor->styler()->isScript() || textSha(index)!=sha) return nullptr;
    return d.index;
}

// D-261: what the Editor shows from one index, built on the index worker
// from that revision's index and text, so arrival only applies it.
struct IndexView {
    quint64 revision=0;                         // of the index and text it was built from
    QHash<int,QVector<SemanticSpan>> spans;     // parameters, macro uses and procedure names, by line
    QVector<InlayHint> foldHints;               // section summaries (legend 7)
    QVector<OutlineNode> outline;
};

namespace {
IndexView makeIndexView(const FeIndex &ix,const QString &text,bool large)
{
    IndexView v;
    v.revision=ix.revision;
    auto styleFor=[](SymbolKind k) {
        switch(k) {
        case SymbolKind::Parameter: return Style::Parameter;
        case SymbolKind::Macro: return Style::MacroUse;
        case SymbolKind::Procedure: case SymbolKind::Function: return Style::Procedure;
        default: return Style::Default;
        }
    };
    // IDE-9: a large file keeps lexer highlighting only and has no fold summaries.
    if(!large) {
        for(const auto &r:ix.references) {
            if(r.role!=u"use" || r.symbol<0) continue;
            const Style s=styleFor(ix.symbols[r.symbol].kind);
            if(s!=Style::Default) v.spans[r.range.line].append({r.range.column,r.range.endColumn-r.range.column,s});
        }
        for(const auto &sym:ix.symbols) {
            if(sym.kind==SymbolKind::Macro) continue;
            const Style s=styleFor(sym.kind);
            if(s!=Style::Default) v.spans[sym.selection.line].append({sym.selection.column,sym.selection.endColumn-sym.selection.column,s});
        }
        for(int s=0;s<ix.symbols.size();++s) if(ix.symbols[s].kind==SymbolKind::Section)
            v.foldHints.append({ix.symbols[s].selection.line,foldSummary(ix,s),InlayHint::Kind::Fold});
    }
    v.outline=buildOutline(ix,text);
    return v;
}
}

bool EditorWorkspace::indexPending(const QString &path,const QByteArray &sha) const
{
    const int index=indexOfPath(path);
    if(index<0 || sha.isEmpty() || indexAt(index) || !docs[index].indexRunning) return false;
    return !docs[index].editor->styler()->isScript() && textSha(index)==sha;
}

void EditorWorkspace::reindexNow(int index)
{
    if(index<0 || index>=docs.size()) return;
    docs[index].indexTimer->stop();
    runIndex(docs[index].editor);
}

// IDE-3b: FeIndex::build runs on a worker thread; the result comes back to
// the GUI thread and is dropped when the text has changed since.
// D-261: one build at a time per document. A request while one runs is
// queued once and starts, with the text as it is then, when that build ends;
// a result for an older revision is dropped on arrival as before. The index
// and lint are posted first, so the binding can share the index as early as
// before; the view (spans, fold summaries, outline) follows from the same
// worker and ends the build.
void EditorWorkspace::runIndex(FeEditor *editor)
{
    const int index=indexOfEditor(editor);
    if(index<0) return;
    if(docs[index].indexRunning) { RefreshProbe::add("runIndex queued"); docs[index].indexQueued=true; return; }
    RefreshProbe::add("runIndex started");
    docs[index].indexRunning=true;
    const QString text=editor->text(), path=docs[index].state.path;
    const bool script=editor->styler()->isScript();
    const bool large=largeFile(index);
    const quint64 revision=docs[index].state.revision;
    QPointer<FeEditor> target(editor);
    // The QThread object lives on the GUI thread until deleteLater. Queue
    // both deliveries on it so neither worker ever dereferences a closed tab
    // or workspace. Deliver the binding before building the retained view.
    QPointer<EditorWorkspace> owner(this);
    QThread *thread=QThread::create([owner,target,text,path,script,large,revision] {
        auto *job=QThread::currentThread();
        auto ix=std::make_shared<const FeIndex>(FeIndex::build(text,path,script,revision));
        if(job->isInterruptionRequested()) return;
        auto issues=std::make_shared<const QVector<LintIssue>>(lint(text,*ix));
        QMetaObject::invokeMethod(job,[owner,target,ix,issues] {
            if(owner && target) owner->indexReady(target,ix,issues);
        },Qt::QueuedConnection);
        if(job->isInterruptionRequested()) return;
        auto view=std::make_shared<const IndexView>(makeIndexView(*ix,text,large));
        QMetaObject::invokeMethod(job,[owner,target,view] {
            if(owner && target) owner->viewReady(target,view);
        },Qt::QueuedConnection);
    });
    connect(editor,&QObject::destroyed,thread,[thread] { thread->requestInterruption(); });
    connect(thread,&QThread::finished,thread,&QObject::deleteLater);
    indexThreads.removeAll(nullptr);
    indexThreads.append(thread);
    thread->start();
}

void EditorWorkspace::indexReady(FeEditor *editor,std::shared_ptr<const FeIndex> ix,std::shared_ptr<const QVector<LintIssue>> issues)
{
    const int index=indexOfEditor(editor);
    REFRESH_PROBE("EditorWorkspace::indexReady");
    if(index<0 || ix->revision!=docs[index].state.revision) return;
    docs[index].index=std::move(ix);
    docs[index].lint=std::move(issues);
    buildPreviewModel(index);
    if(indexSettled) indexSettled();
    showIndex(index);
    refreshProblems(index);
    if(index==currentIndex()) refreshStatus();
    refreshBookmarkList();                      // marker lines follow edits
}

void EditorWorkspace::viewReady(FeEditor *editor,std::shared_ptr<const IndexView> view)
{
    const int index=indexOfEditor(editor);
    REFRESH_PROBE("EditorWorkspace::viewReady");
    if(index<0) return;
    auto &d=docs[index];
    d.indexRunning=false;
    if(d.indexQueued) { d.indexQueued=false; runIndex(editor); }
    if(indexSettled) QTimer::singleShot(0,this,[this] { if(indexSettled) indexSettled(); });
    if(view->revision!=d.state.revision || !d.index || d.index->revision!=view->revision) return;
    d.view=std::move(view);
    applyView(index);
}

// D-261: the view of the current index only. Until it arrives, the previous
// spans, summaries and outline stay as they were (as before an index arrives).
void EditorWorkspace::applyView(int index)
{
    if(index<0 || index>=docs.size()) return;
    const auto &d=docs[index];
    if(!d.index || !d.view || d.view->revision!=d.index->revision) return;
    REFRESH_PROBE("EditorWorkspace::applyView");
    const IndexView &view=*d.view;
    const auto spans=largeFile(index)?QHash<int,QVector<SemanticSpan>>():view.spans;   // IDE-9: lexer highlighting only
    if(splitView && splitView->SendScintilla(QsciScintillaBase::SCI_GETDOCPOINTER)==d.editor->SendScintilla(QsciScintillaBase::SCI_GETDOCPOINTER))
        splitView->styler()->setSemantic(spans);
    RefreshProbe::add("applyView lines restyled",d.editor->styler()->applySemantic(spans));
    // Fold summaries (legend 7), drawn only while a section is folded.
    QVector<InlayHint> hints;
    for(const auto &h:d.editor->hints()) if(h.kind!=InlayHint::Kind::Fold) hints.append(h);
    if(!largeFile(index)) hints+=view.foldHints;
    d.editor->setHints(hints);
    if(index==currentIndex()) {
        outline->setOutline(view.outline,scheme);
        outline->selectLine(d.editor->caretLine());
    }
}

void EditorWorkspace::showIndex(int index)
{
    REFRESH_PROBE("EditorWorkspace::showIndex");
    if(index<0 || index>=docs.size()) { outline->clearOutline(); return; }
    const auto &d=docs[index];
    if(!d.index) { if(index==currentIndex()) outline->clearOutline(); return; }
    applyView(index);
    d.editor->setRunLines(runLines(index));       // Task 27: ▶ on each read procedure (card J)
    refreshSessionHints(index);                   // Task 29
    if(index==currentIndex()) {
        const QString key=elementKeyAt(index,d.editor->caretLine());
        caretKey=key;
        refreshInspector();
    }
    if(index==currentIndex() && !(d.view && d.view->revision==d.index->revision))
        outline->selectLine(d.editor->caretLine());
}

void EditorWorkspace::refreshCrumbs()
{
    const int index=currentIndex();
    if(index<0) return;
    const auto &d=docs[index];
    QStringList files;
    for(const auto &doc:docs) files<<(doc.untitled?doc.title:QFileInfo(doc.state.path).fileName());
    int line=0,col=0; d.editor->getCursorPosition(&line,&col);
    if(!d.index) { crumbBar->setPath(files,index,{},{}); return; }
    crumbBar->setPath(files,index,breadcrumbPath(*d.index,line,col),shapeText(d.index->shape));
}

void EditorWorkspace::moveCaret(int line,int column)
{
    FeEditor *editor=currentEditor();
    if(!editor || line<0) return;
    editor->setCursorPosition(line,column);
    editor->ensureLineVisible(line);
    editor->setFocus();
}

CompletionPopup *EditorWorkspace::completionPopup(int index) const
{
    return index>=0 && index<docs.size()?docs[index].popup:nullptr;
}

StructureHelp *EditorWorkspace::structureHelp(int index) const
{
    return index>=0 && index<docs.size()?docs[index].structure:nullptr;
}

// Task 14 (plan 5.4-5.6): completion, structure help and snippets of one editor.
void EditorWorkspace::attachWritingHelp(int index)
{
    Doc &d=docs[index];
    FeEditor *editor=d.editor;
    d.popup=new CompletionPopup(editor->viewport());
    d.popup->accepted=[this,editor](const CompletionItem &item) { acceptCompletion(editor,item); };
    d.popup->documentation=[this](const CompletionItem &item) { return completionDoc(item); };
    d.structure=new StructureHelp(editor->viewport());
    d.popup->installEventFilter(this);          // the structure help steps aside while the popup is open
    d.hover=new HoverCard(editor->viewport());
    d.hover->pointerInside=[this](bool inside) { if(inside) hoverHideTimer->stop(); else hoverHideTimer->start(); };
    editor->viewport()->setMouseTracking(true);
    editor->viewport()->installEventFilter(this);
    editor->keyFilter=[this,editor](QKeyEvent *e) {
        const int i=indexOfEditor(editor); if(i<0) return false;
        if(docs[i].popup->handleKey(e)) return true;
        if(e->key()==Qt::Key_F1 && e->modifiers()==Qt::NoModifier) { openManualAtCaret(); return true; }
        {   // Task 24 (plan 5.2): Ctrl+Shift+V validates, Ctrl+. offers the quick fixes.
            const auto m=e->modifiers()&(Qt::ControlModifier|Qt::ShiftModifier|Qt::AltModifier);
            if(e->key()==Qt::Key_V && m==(Qt::ControlModifier|Qt::ShiftModifier)) { validateNow(i); return true; }
            if(e->key()==Qt::Key_Period && m==Qt::ControlModifier) { quickFixAtCaret(); return true; }
            if(e->key()==Qt::Key_F && m==(Qt::ShiftModifier|Qt::AltModifier)) { formatDocument(i,false); return true; }   // Task 25
            // Task 27 (plan 5.2): F5 Apply (Run script for a .cmd), Ctrl+F5 the procedure at the caret, Ctrl+Enter the selection.
            if(e->key()==Qt::Key_F5 && m==Qt::NoModifier) { if(editor->styler()->isScript()) runScript(i); else applyDocument(i); return true; }
            if(e->key()==Qt::Key_F5 && m==Qt::ControlModifier) { runProcedure(i,procedureAt(i,editor->caretLine())); return true; }
            if((e->key()==Qt::Key_Return || e->key()==Qt::Key_Enter) && m==Qt::ControlModifier) { runSelection(i); return true; }
            if(e->key()==Qt::Key_F9 && m==Qt::NoModifier) { toggleBreakpoint(i,editor->caretLine()); return true; }   // Task 28
        }
        {   // Task 18 (plan 5.2): F12, Shift+F12, Alt+F12, Alt+Left/Right, Ctrl+F2.
            const auto m=e->modifiers()&(Qt::ControlModifier|Qt::ShiftModifier|Qt::AltModifier);
            int line=0,column=0; editor->getCursorPosition(&line,&column);
            if(e->key()==Qt::Key_F12 && m==Qt::NoModifier) { goToDefinition(editor,line,column); return true; }
            if(e->key()==Qt::Key_F12 && m==Qt::ShiftModifier) { findReferences(editor,line,column); return true; }
            if(e->key()==Qt::Key_F12 && m==Qt::AltModifier) { peekDefinition(editor,line,column); return true; }
            if(e->key()==Qt::Key_Left && m==Qt::AltModifier) { goBack(); return true; }
            if(e->key()==Qt::Key_Right && m==Qt::AltModifier) { goForward(); return true; }
            if(e->key()==Qt::Key_F2 && m==Qt::ControlModifier) { toggleBookmark(editor,line); return true; }
            if(isMathToggleKey(e)) { ribbonAction("editor.math_toggle"); return true; }   // D-242 Task 6
            // Task 19: Ctrl+P, Ctrl+Shift+O, Ctrl+T, Ctrl+G (QScintilla's Ctrl+T transpose is rebound, plan 5.2).
            if(e->key()==Qt::Key_P && m==Qt::ControlModifier) { openGoTo(QString()); return true; }
            if(e->key()==Qt::Key_O && m==(Qt::ControlModifier|Qt::ShiftModifier)) { openGoTo(QStringLiteral("@")); return true; }
            if(e->key()==Qt::Key_T && m==Qt::ControlModifier) { openGoTo(QStringLiteral("@"),true); return true; }
            if(e->key()==Qt::Key_G && m==Qt::ControlModifier) { openGoTo(QStringLiteral(":")); return true; }
            // Task 20: find and replace.
            if(e->key()==Qt::Key_F2 && m==Qt::NoModifier) { renameAtCaret(); return true; }   // Task 21
            if(e->key()==Qt::Key_F && m==Qt::ControlModifier) { openFind(false); return true; }
            if(e->key()==Qt::Key_H && m==Qt::ControlModifier) { openFind(true); return true; }
            if(e->key()==Qt::Key_F && m==(Qt::ControlModifier|Qt::ShiftModifier)) { openProjectSearch(false); return true; }
            if(e->key()==Qt::Key_H && m==(Qt::ControlModifier|Qt::ShiftModifier)) { openProjectSearch(true); return true; }
            if(e->key()==Qt::Key_F3 && (m==Qt::NoModifier || m==Qt::ShiftModifier)) {
                if(finder->findEdit()->text().isEmpty()) { openFind(false); return true; }
                finder->setEditor(editor);
                if(!finder->next(m==Qt::ShiftModifier?-1:1) && finder->isHidden() && statusMessage)
                    statusMessage("No match for "+finder->findEdit()->text());   // FIX-236: no bar shows it
                return true;
            }
        }
        if(e->key()==Qt::Key_Escape && docs[i].hover->isVisible()) { docs[i].hover->hide(); return true; }
        const auto mods=e->modifiers()&(Qt::ControlModifier|Qt::ShiftModifier|Qt::AltModifier);
        if(e->key()==Qt::Key_Space && mods==Qt::ControlModifier) { triggerCompletion(editor,true); return true; }
        if(e->key()==Qt::Key_Space && mods==(Qt::ControlModifier|Qt::ShiftModifier)) { refreshStructure(editor,true); return true; }
        if(e->key()==Qt::Key_Escape && docs[i].structure->isVisible() && !editor->snippetActive()) {
            const FeIndex empty;
            docs[i].structureDismissed=blockShape(docs[i].index?*docs[i].index:empty,editor->text(),editor->caretLine()).headerLine;
            docs[i].structure->hide(); return true;
        }
        return false;
    };
    // Opens after 2 identifier characters, or after a space where a keyword
    // or a reference is expected; refilters while open (plan 5.4).
    connect(editor,&QsciScintillaBase::SCN_CHARADDED,this,[this,editor](int ch) {
        const int i=indexOfEditor(editor); if(i<0) return;
        const QChar c(ch);
        if(docs[i].popup->isVisible() || c.isLetterOrNumber() || c==u'_' || c==u' ' || c==u'"') triggerCompletion(editor,false);
    });
    connect(editor,&QsciScintilla::cursorPositionChanged,this,[this,editor](int line,int column) {
        const int i=indexOfEditor(editor); if(i<0) return;
        const auto &ctx=docs[i].completion;
        if(docs[i].popup->isVisible()) {
            const int last=line;
            int l=0,c=0; editor->getCursorPosition(&l,&c); Q_UNUSED(column);
            if(l!=last || c<ctx.replaceBegin || c>qMax(ctx.replaceEnd,ctx.replaceBegin+int(ctx.prefix.size())+1)) docs[i].popup->hide();
        }
        refreshStructure(editor,false);
    });
}

QStringList EditorWorkspace::fileCandidates(int index) const
{
    QStringList dirs;
    if(index>=0 && index<docs.size() && !docs[index].untitled) dirs<<QFileInfo(docs[index].state.path).absolutePath();
    else dirs<<QDir::currentPath();
    for(const auto &p:qEnvironmentVariable("EVOLVERPATH").split(QDir::listSeparator(),Qt::SkipEmptyParts)) dirs<<p;
    QStringList out;
    for(const auto &dir:dirs) for(const auto &name:QDir(dir).entryList({"*.fe","*.cmd"},QDir::Files,QDir::Name))
        if(!out.contains(name)) out<<name;
    return out;
}

QString EditorWorkspace::completionDoc(const CompletionItem &item) const
{
    QString html="<b>"+item.label.toHtmlEscaped()+"</b>";
    if(!item.detail.isEmpty()) html+=" &mdash; "+item.detail.toHtmlEscaped();
    // The manual excerpt of a keyword, when the index is loaded (Task 15).
    if(manualLoaded && !item.snippet && (item.kindTag==u"kw" || item.kindTag==u"attr" || item.kindTag==u"method"))
        if(const Topic *t=manual.find(item.label)) {
            QString text=t->text; if(text.startsWith(t->title,Qt::CaseInsensitive)) text=text.mid(t->title.size()).trimmed();
            html+="<br>"+(text.size()>220?text.left(219)+QChar(0x2026):text).toHtmlEscaped();
            if(item.manualAnchor.isEmpty()) html+="<br><span style='color:#4c9be8'>"+(t->file+u'#'+t->anchor).toHtmlEscaped()+" &#8599;</span>";
        }
    if(!item.manualAnchor.isEmpty())
        html+="<br><span style='color:#4c9be8'>"+QString(item.manualAnchor).remove("doc/").toHtmlEscaped()+" &#8599;</span>";
    return html;
}

void EditorWorkspace::triggerCompletion(FeEditor *editor,bool explicitly)
{
    REFRESH_PROBE("EditorWorkspace::triggerCompletion");
    const int i=indexOfEditor(editor); if(i<0) return;
    manualIndex();                              // documentation pane excerpts
    Doc &d=docs[i];
    const QString text=editor->text();
    std::shared_ptr<const FeIndex> ix=d.index;
    if(!ix) RefreshProbe::add("triggerCompletion builds FeIndex on GUI thread");
    if(!ix) ix=std::make_shared<const FeIndex>(FeIndex::build(text,d.state.path,editor->styler()->isScript(),d.state.revision));
    int line=0,column=0; editor->getCursorPosition(&line,&column);
    const CompletionContext ctx=detectContext(text,*ix,line,column);
    const QString &x=ctx.expecting;
    const bool afterSpace=column>0 && editor->lineText(line).mid(column-1,1)==u" ";
    const bool spaceSlot=x==u"keyword" || x.startsWith(u"ref:") || x.startsWith(u"number:") || x==u"method" ||
                         x==u"name:quantity";
    const bool open=explicitly || d.popup->isVisible() || ctx.prefix.size()>=2 || (afterSpace && spaceSlot) || x==u"file";
    if(!open || (ctx.prefix.isEmpty() && afterSpace && !spaceSlot && !explicitly)) { d.popup->hide(); return; }
    QVector<CompletionItem> items=x.isEmpty()?QVector<CompletionItem>():
        complete(ctx,*ix,engineSymbols?engineSymbols():QJsonArray(),x==u"file"?fileCandidates(i):QStringList());
    // Snippets of this context whose prefix matches what is typed (plan 5.6).
    QString snippetContext=ctx.contextName;
    if(snippetContext.endsWith(u"_block") || snippetContext.endsWith(u"_decl")) snippetContext=QStringLiteral("header");
    if(snippetContext==u"script") snippetContext=QStringLiteral("read");
    static const QHash<QString,QString> sections{{"vertex_attr","vertices"},{"edge_attr","edges"},
                                                  {"face_attr","faces"},{"body_attr","bodies"}};
    snippetContext=sections.value(snippetContext,snippetContext);
    if(x!=u"file" && (!ctx.prefix.isEmpty() || explicitly)) {
        int at=0; while(at<items.size() && items[at].rank<=1) ++at;
        for(const auto &s:snippets) {
            if(s.context!=snippetContext || !s.prefix.startsWith(ctx.prefix,Qt::CaseInsensitive)) continue;
            CompletionItem item{s.prefix,"snippet:"+s.id,QStringLiteral("snip"),s.title,QString(),1,true};
            items.insert(at++,item);
        }
    }
    d.completion=ctx;
    if(items.isEmpty()) { d.popup->hide(); return; }
    const long pos=editor->SendScintilla(QsciScintillaBase::SCI_GETCURRENTPOS);
    const int px=int(editor->SendScintilla(QsciScintillaBase::SCI_POINTXFROMPOSITION,0UL,pos));
    const int py=int(editor->SendScintilla(QsciScintillaBase::SCI_POINTYFROMPOSITION,0UL,pos));
    const int lineHeight=int(editor->SendScintilla(QsciScintillaBase::SCI_TEXTHEIGHT,0UL));
    const QString element=x.startsWith(u"attribute:")?x.mid(10):x.startsWith(u"ref:")?x.mid(4):QString();
    d.popup->showItems(items,element,QPoint(qMax(0,px-24),py+lineHeight+2),scheme==Theme::Scheme::Dark);
}

void EditorWorkspace::acceptCompletion(FeEditor *editor,const CompletionItem &item)
{
    const int i=indexOfEditor(editor); if(i<0) return;
    const auto ctx=docs[i].completion;
    int line=0,column=0; editor->getCursorPosition(&line,&column);
    if(item.snippet) {
        const QString id=item.insertText.mid(8);
        const QString lead=editor->lineText(line).left(ctx.replaceBegin);
        const FeIndex empty;
        for(const auto &s:snippets) if(s.id==id) {
            // Later lines take the caret line's indentation.
            const auto env=snippetEnv(docs[i].index?*docs[i].index:empty,lead.trimmed().isEmpty()?lead:QString());
            editor->insertSnippet(expandSnippet(s,env),line,ctx.replaceBegin,qMax(ctx.replaceEnd,column));
            refreshStructure(editor,false);
            return;
        }
        return;
    }
    editor->replaceAtCarets(qMax(0,column-ctx.replaceBegin),qMax(0,ctx.replaceEnd-column),item.insertText);
}

void EditorWorkspace::refreshStructure(FeEditor *editor,bool explicitly)
{
    const int i=indexOfEditor(editor); if(i<0) return;
    Doc &d=docs[i];
    if(editor->styler()->isScript()) { d.structure->hide(); return; }
    // One popup at a time: completion and the snippet walk cover the same block.
    if(!explicitly && (d.popup->isVisible() || editor->snippetActive())) { d.structure->hide(); return; }
    const FeIndex empty;
    const int line=editor->caretLine();
    const auto shape=blockShape(d.index?*d.index:empty,editor->text(),line);
    if(!shape.valid) { d.structure->hide(); d.structureDismissed=-1; return; }
    if(!explicitly && shape.headerLine==d.structureDismissed) return;
    if(explicitly) d.structureDismissed=-1;
    const long pos=editor->SendScintilla(QsciScintillaBase::SCI_POSITIONFROMLINE,long(line));
    const int py=int(editor->SendScintilla(QsciScintillaBase::SCI_POINTYFROMPOSITION,0UL,pos));
    const int px=int(editor->SendScintilla(QsciScintillaBase::SCI_POINTXFROMPOSITION,0UL,pos));
    const int lineHeight=int(editor->SendScintilla(QsciScintillaBase::SCI_TEXTHEIGHT,0UL));
    d.structure->showShape(shape,QPoint(px+40,py+lineHeight*2),scheme==Theme::Scheme::Dark);
}

void EditorWorkspace::insertSnippetById(const QString &id)
{
    FeEditor *editor=currentEditor(); if(!editor) return;
    const int i=currentIndex();
    for(const auto &s:snippets) if(s.id==id) {
        int line=0,column=0; editor->getCursorPosition(&line,&column);
        const QString current=editor->lineText(line);
        if(!current.trimmed().isEmpty()) {
            editor->insertAt(QStringLiteral("\n"),line,int(current.size()));
            ++line; column=0;
        } else column=int(current.size());
        const FeIndex empty;
        editor->insertSnippet(expandSnippet(s,snippetEnv(docs[i].index?*docs[i].index:empty,QString())),line,0,column);
        editor->setFocus();
        return;
    }
}

HoverCard *EditorWorkspace::hoverCard(int index) const
{
    return index>=0 && index<docs.size()?docs[index].hover:nullptr;
}

const ManualIndex &EditorWorkspace::manualIndex()
{
    // The same doc/*.htm the help command and install.cpp use (plan 5.5).
    if(!manualStarted) { manual=ManualIndex::begin(Actions::documentationRoot()); manualStarted=true; }
    if(!manualLoaded) { while(!manual.loadNext()) {} manualLoaded=true; }
    return manual;
}

void EditorWorkspace::manualIndexStep()
{
    if(manualLoaded) return;
    if(!manualStarted) { manual=ManualIndex::begin(Actions::documentationRoot()); manualStarted=true; }
    if(manual.loadNext()) manualLoaded=true;
    else QTimer::singleShot(0,this,[this] { manualIndexStep(); });
}

// Plan 5.3: a card opens after the pointer rests 450 ms on a token, stays
// while the pointer is on it and closes 300 ms after the pointer leaves.
void EditorWorkspace::relayoutRibbon()
{
    const bool compact=Responsive::shortWindow(window(),window()->height());
    QVector<int> expanded,folded;
    for(const auto &v:ribbonViews) {
        v.caption->setVisible(!compact);
        expanded << v.expanded->sizeHint().width();
        folded << v.folded->sizeHint().width();
    }
    const QMargins m=ribbonWidget->contentsMargins();
    const int lines=int(ribbonViews.size()-1)*3;   // the 1 px separators and their spacing
    const QVector<bool> fold=Ribbon::collapse(expanded,folded,ribbonWidget->width()-m.left()-m.right()-4-lines);
    for(int i=0;i<ribbonViews.size();++i) {
        ribbonViews[i].expanded->setVisible(!fold[i]);
        ribbonViews[i].folded->setVisible(fold[i]);
    }
}

void EditorWorkspace::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    relayoutRibbon();
}

bool EditorWorkspace::eventFilter(QObject *watched,QEvent *event)
{
    if(watched==ribbonWidget && event->type()==QEvent::Resize) relayoutRibbon();
    if(event->type()==QEvent::MouseMove || event->type()==QEvent::Leave) {
        for(const auto &d:docs) {
            if(watched!=d.editor->viewport()) continue;
            if(event->type()==QEvent::Leave) { hoverTimer->stop(); if(d.hover->isVisible()) hoverHideTimer->start(); break; }
            const QPoint p=static_cast<QMouseEvent *>(event)->position().toPoint();
            if(d.hover->isVisible() && !d.hover->geometry().contains(p)) hoverHideTimer->start();
            hoverEditor=d.editor; hoverPoint=p;
            if(!(static_cast<QMouseEvent *>(event)->buttons())) hoverTimer->start();
            break;
        }
    }
    if(event->type()==QEvent::Show || event->type()==QEvent::Hide)
        for(const auto &d:docs) if(watched==d.popup) {
            if(event->type()==QEvent::Show) d.structure->hide();
            else { FeEditor *editor=d.editor; QTimer::singleShot(0,this,[this,editor] { if(indexOfEditor(editor)>=0) refreshStructure(editor,false); }); }
            break;
        }
    return QWidget::eventFilter(watched,event);
}

void EditorWorkspace::showHoverAt(FeEditor *editor,QPoint point)
{
    const int i=indexOfEditor(editor); if(i<0) return;
    Doc &d=docs[i];
    const long pos=editor->SendScintilla(QsciScintillaBase::SCI_POSITIONFROMPOINTCLOSE,(unsigned long)point.x(),long(point.y()));
    if(pos<0) { return; }
    const int line=int(editor->SendScintilla(QsciScintillaBase::SCI_LINEFROMPOSITION,(unsigned long)pos));
    const long start=editor->SendScintilla(QsciScintillaBase::SCI_POSITIONFROMLINE,(unsigned long)line);
    const int column=int(QString::fromUtf8(editor->text(line).toUtf8().left(int(pos-start))).size());
    const QString text=editor->text();
    std::shared_ptr<const FeIndex> ix=d.index;
    if(!ix) ix=std::make_shared<const FeIndex>(FeIndex::build(text,d.state.path,editor->styler()->isScript(),d.state.revision));
    // Session values wait for Task 29: the card shows none until then (IDE-6).
    const auto record=hoverAt(*ix,text,line,column,&manualIndex(),false,QString());
    if(!record.valid) { d.hover->hide(); return; }
    hoverHideTimer->stop();
    const int lineHeight=int(editor->SendScintilla(QsciScintillaBase::SCI_TEXTHEIGHT,0UL));
    const long tokenPos=editor->SendScintilla(QsciScintillaBase::SCI_POSITIONFROMLINE,(unsigned long)record.range.line)+
                        editor->text(record.range.line).left(record.range.column).toUtf8().size();
    const int x=int(editor->SendScintilla(QsciScintillaBase::SCI_POINTXFROMPOSITION,0UL,tokenPos));
    const int y=int(editor->SendScintilla(QsciScintillaBase::SCI_POINTYFROMPOSITION,0UL,tokenPos));
    d.hover->showRecord(record,QPoint(qMax(0,x-8),y+lineHeight+2),scheme==Theme::Scheme::Dark);
}

bool EditorWorkspace::openManualAtCaret()
{
    FeEditor *editor=currentEditor(); if(!editor) return false;
    int line=0,column=0; editor->getCursorPosition(&line,&column);
    const QString word=keywordAt(editor->text(),editor->styler()->isScript(),line,column);
    const Topic *t=word.isEmpty()?nullptr:manualIndex().find(word);
    if(!t) { if(statusMessage) statusMessage(word.isEmpty()?"No keyword at the caret":"No manual topic for "+word); return false; }
    QUrl url=QUrl::fromLocalFile(QDir(manualIndex().directory()).filePath(t->file));
    url.setFragment(t->anchor);
    if(openManual) openManual(url); else ManualBrowser::open(url);
    return true;
}

void EditorWorkspace::ribbonAction(const QString &id)
{
    FeEditor *editor=currentEditor();
    QString why;
    if(id=="editor.new") newDocument();
    else if(id=="editor.open") {
        const QString path=QFileDialog::getOpenFileName(this,"Open in Editor",QString(),"Evolver files (*.fe *.cmd);;Shared tutorials (*.evtutorial);;All files (*)");
        if(!path.isEmpty() && !openChosenFile(path,&why) && statusMessage) statusMessage(why);
    } else if(id=="editor.save" && editor) {
        if(!save(currentIndex(),&why) && statusMessage) statusMessage(why);
    } else if(id=="editor.save_all") { if(!saveAll(&why) && statusMessage) statusMessage(why); }
    else if(id=="editor.undo" && editor) editor->undo();
    else if(id=="editor.redo" && editor) editor->redo();
    else if(id=="editor.comment" && editor) editor->toggleLineComment();
    else if(id=="editor.renumber") renumberSectionAtCaret();
    else if(id=="editor.validate") validateNow(currentIndex());
    // Task 27: Apply (Run script for a .cmd), the procedure at the caret, the selection, Stop.
    else if(id=="editor.apply") { const int i=currentIndex(); if(i>=0) { if(docs[i].editor->styler()->isScript()) runScript(i); else applyDocument(i); } }
    else if(id=="editor.run_procedure") { const int i=currentIndex(); if(i>=0) runProcedure(i,procedureAt(i,docs[i].editor->caretLine())); }
    else if(id=="editor.run_selection") runSelection(currentIndex());
    else if(id=="editor.stop") { if(stopRun) stopRun(); }
    else if(id=="editor.format" && editor) formatDocument(currentIndex(),editor->hasSelectedText());
    else if(id=="editor.find") openFind(false);
    else if(id=="editor.replace") openFind(true);
    else if(id=="editor.split") setSplit(!splitShown());              // Task 32
    else if(id=="editor.minimap") setMinimapShown(!minimapWanted);
    else if(id=="editor.settings") openSettingsMenu(ribbonButtons.value("editor.settings"));     // FIX-014
    // D-242 Task 6: Ctrl+Alt+M turns the math view off, or back on in the last mode.
    else if(id=="editor.math_toggle") {
        const auto s=mathStore();
        const QString last=s?mathKeyOf(s->value("ide/math_last","edit").toString()):mathLast;
        setMathMode(mathKey!=u"off"?QStringLiteral("off"):last==u"off"?QStringLiteral("edit"):last);
    }
    else if(id=="editor.math_preview") setMathMode(QStringLiteral("preview"));
    else if(id=="editor.math_edit") setMathMode(QStringLiteral("edit"));
    else if(id=="editor.symbol") openGoTo(QStringLiteral("@"));
    else if(id=="editor.element") openGoTo(QString());
    else if(id=="editor.back") goBack();
    else if(id=="editor.forward") goForward();
    else if(id=="editor.constraint") insertSnippetById(QStringLiteral("constraint"));
    else if(id=="editor.snippet" || id=="editor.quantity" || id=="editor.elements") {
        // Insert menus: every snippet, the quantity family, or the element rows.
        QMenu menu; menu.setStyleSheet(menuStyleSheet(scheme==Theme::Scheme::Dark));
        for(const auto &s:snippets) {
            const bool row=s.context==u"vertices" || s.context==u"edges" || s.context==u"faces" || s.context==u"bodies";
            if(id=="editor.quantity" && !s.id.startsWith(u"quantity_")) continue;
            if(id=="editor.elements" && !row) continue;
            const QString sid=s.id;
            menu.addAction(s.title,this,[this,sid] { insertSnippetById(sid); });
        }
        if(auto b=ribbonButtons.value(id)) menu.exec(b->mapToGlobal(QPoint(0,b->height())));
    }
}

// Task 18 (plan 5.2, 5.3 and section 6 item 2): definitions, references,
// peek, Back and Forward, bookmarks.
Location EditorWorkspace::here() const
{
    const int i=currentIndex();
    if(i<0) return {};
    int line=0,column=0; docs[i].editor->getCursorPosition(&line,&column);
    return {docs[i].untitled?docs[i].title:docs[i].state.path,line,column};
}

std::shared_ptr<const FeIndex> EditorWorkspace::indexOrBuild(int index) const
{
    const auto &d=docs[index];
    if(d.index && d.index->revision==d.state.revision) return d.index;
    return std::make_shared<const FeIndex>(FeIndex::build(d.editor->text(),d.state.path,d.editor->styler()->isScript(),d.state.revision));
}

// The file's own folder first, then EVOLVERPATH, as the engine looks for
// `read` and `#include` files (src/utility.c path search).
QString EditorWorkspace::resolveInclude(int index,const QString &spelling) const
{
    if(QFileInfo(spelling).isAbsolute()) return QFileInfo(spelling).isFile()?spelling:QString();
    QStringList dirs;
    if(!docs[index].untitled) dirs<<QFileInfo(docs[index].state.path).absolutePath();
    dirs<<QDir::currentPath();
    for(const auto &p:qEnvironmentVariable("EVOLVERPATH").split(QDir::listSeparator(),Qt::SkipEmptyParts)) dirs<<p;
    for(const auto &dir:dirs) { const QString path=QDir(dir).filePath(spelling); if(QFileInfo(path).isFile()) return path; }
    return {};
}

bool EditorWorkspace::jumpTo(const QString &path,int line,int column)
{
    const Location from=here();
    int target=-1;
    for(int i=0;i<docs.size();++i)
        if((docs[i].untitled && docs[i].title==path) || (!docs[i].untitled && indexOfPath(path)==i)) target=i;
    if(target<0) {
        QString why;
        if(!openFile(path,&why)) { if(statusMessage) statusMessage(why); return false; }
        target=indexOfPath(path);
    }
    if(target<0) return false;
    setCurrent(target);
    FeEditor *editor=docs[target].editor;
    line=qBound(0,line,qMax(0,editor->lines()-1));
    editor->setCursorPosition(line,column);
    editor->ensureLineVisible(line);
    editor->setFocus();
    history.record(from,here(),true);       // a navigation command always pushes
    return true;
}

bool EditorWorkspace::goToDefinition(FeEditor *editor,int line,int column)
{
    const int i=indexOfEditor(editor); if(i<0) return false;
    const QString include=includeAt(editor->lineText(line),column);
    if(!include.isEmpty()) {
        const QString path=resolveInclude(i,include);
        if(path.isEmpty()) { if(statusMessage) statusMessage("Cannot find "+include+" beside the file or on EVOLVERPATH"); return false; }
        return jumpTo(path,0,0);
    }
    const auto ix=indexOrBuild(i);
    const int s=ix->symbolAt(line,column);
    if(s<0 || ix->symbols[s].kind==SymbolKind::Section) { if(statusMessage) statusMessage("No definition at the caret"); return false; }
    const Range &r=ix->symbols[s].selection;
    return jumpTo(docs[i].untitled?docs[i].title:docs[i].state.path,r.line,r.column);
}

bool EditorWorkspace::findReferences(FeEditor *editor,int line,int column)
{
    const int i=indexOfEditor(editor); if(i<0) return false;
    const auto ix=indexOrBuild(i);
    const auto result=referencesFor(*ix,ix->symbolAt(line,column));
    if(!result.valid) { if(statusMessage) statusMessage("No symbol or element label at the caret"); return false; }
    references->setResult(result,docs[i].untitled?docs[i].title:docs[i].state.path,
                          [editor](int l) { return editor->lineText(l); });
    bottom->setCurrentWidget(references);
    return true;
}

PeekView *EditorWorkspace::peekView(int index) const
{
    return index>=0 && index<docs.size()?docs[index].peek:nullptr;
}

bool EditorWorkspace::peekDefinition(FeEditor *editor,int line,int column)
{
    const int i=indexOfEditor(editor); if(i<0) return false;
    const auto ix=indexOrBuild(i);
    const int s=ix->symbolAt(line,column);
    if(s<0 || ix->symbols[s].kind==SymbolKind::Section) { if(statusMessage) statusMessage("No definition at the caret"); return false; }
    Doc &d=docs[i];
    if(!d.peek) {
        d.peek=new PeekView(editor->viewport(),editor->styler()->isScript());
        d.peek->goTo=[this,editor](int target) {
            const int k=indexOfEditor(editor); if(k<0) return;
            jumpTo(docs[k].untitled?docs[k].title:docs[k].state.path,target,0);
        };
    }
    const int target=ix->symbols[s].selection.line;
    const long pos=editor->SendScintilla(QsciScintillaBase::SCI_POSITIONFROMLINE,(unsigned long)line);
    const int y=int(editor->SendScintilla(QsciScintillaBase::SCI_POINTYFROMPOSITION,0UL,pos));
    const int lineHeight=int(editor->SendScintilla(QsciScintillaBase::SCI_TEXTHEIGHT,0UL));
    const QString name=d.untitled?d.title:QFileInfo(d.state.path).fileName();
    d.peek->showAt(QString("%1:%2  %3").arg(name).arg(target+1).arg(ix->symbols[s].name),editor->text(),target,
                   y+lineHeight,scheme==Theme::Scheme::Dark);
    return true;
}

bool EditorWorkspace::goBack()
{
    if(!history.canBack()) return false;
    const Location to=history.back(here());
    LocationStack keep=history;                 // a step back is not itself a jump
    const bool ok=jumpTo(to.path,to.line,to.column);
    history=keep;
    return ok;
}

bool EditorWorkspace::goForward()
{
    if(!history.canForward()) return false;
    const Location to=history.forward(here());
    LocationStack keep=history;
    const bool ok=jumpTo(to.path,to.line,to.column);
    history=keep;
    return ok;
}

void EditorWorkspace::toggleBookmark(FeEditor *editor,int line)
{
    const int i=indexOfEditor(editor); if(i<0 || line<0) return;
    editor->setBookmark(line,!editor->hasBookmark(line));
    saveBookmarks(i);
    refreshBookmarkList();
}

QVector<Bookmark> EditorWorkspace::currentBookmarks(int index) const
{
    QVector<Bookmark> out;
    if(index<0 || index>=docs.size()) return out;
    for(int line:docs[index].editor->bookmarkLines()) out.append({line,docs[index].editor->lineText(line)});
    return out;
}

void EditorWorkspace::saveBookmarks(int index)
{
    if(index<0 || index>=docs.size() || docs[index].untitled) return;
    QVariantList list;
    for(const auto &b:currentBookmarks(index)) list.append(QVariantMap{{"line",b.line},{"text",b.text}});
    auto settings=appSettings();
    if(list.isEmpty()) settings.remove(bookmarkKey(docs[index].state.path));
    else settings.setValue(bookmarkKey(docs[index].state.path),list);
}

void EditorWorkspace::restoreBookmarks(int index,const QVector<Bookmark> &marks)
{
    if(index<0 || index>=docs.size()) return;
    FeEditor *editor=docs[index].editor;
    QStringList lines; for(int l=0;l<editor->lines();++l) lines<<editor->lineText(l);
    for(const auto &b:marks) { const int line=reanchorBookmark(b,lines); if(line>=0) editor->setBookmark(line,true); }
    refreshBookmarkList();
}

void EditorWorkspace::refreshBookmarkList()
{
    if(!bookmarks) return;
    const int row=bookmarks->currentRow();
    bookmarks->clear();
    for(const auto &d:docs) {
        const QString path=d.untitled?d.title:d.state.path;
        const QString name=d.untitled?d.title:QFileInfo(d.state.path).fileName();
        for(int line:d.editor->bookmarkLines()) {
            auto item=new QListWidgetItem(QString("%1:%2  %3").arg(name).arg(line+1).arg(d.editor->lineText(line).trimmed()));
            item->setData(Qt::UserRole,path); item->setData(Qt::UserRole+1,line);
            bookmarks->addItem(item);
        }
    }
    if(row>=0 && row<bookmarks->count()) bookmarks->setCurrentRow(row);
}

// Task 19 (plan 5.2, card H): Go to anything.
namespace {
struct EditorCommand { const char *id, *title, *key; };
// ">" lists the workspace's own commands (their ActionSpec rows move to the
// registry in Task 35), then the registry's titles.
const QVector<EditorCommand> &editorCommands()
{
    static const QVector<EditorCommand> list{
        {"editor.new","New document","Ctrl+N"},{"editor.open","Open file","Ctrl+O"},{"editor.save","Save","Ctrl+S"},
        {"editor.save_all","Save all","Ctrl+Shift+S"},{"editor.comment","Toggle line comment","Ctrl+/"},
        {"editor.definition","Go to definition","F12"},{"editor.references","Find references","Shift+F12"},
        {"editor.peek","Peek definition","Alt+F12"},{"editor.back","Back","Alt+Left"},{"editor.forward","Forward","Alt+Right"},
        {"editor.rename","Rename symbol or renumber element","F2"},{"editor.renumber","Renumber the section 1 to N",""},
        {"editor.find","Find in file","Ctrl+F"},{"editor.replace","Replace in file","Ctrl+H"},
        {"editor.project_search","Search the project","Ctrl+Shift+F"},
        {"editor.bookmark","Toggle bookmark","Ctrl+F2"},
        {"editor.math_toggle","Toggle math view","Ctrl+Alt+M"},{"editor.math_preview","Math view: rendered, raw at caret",""},
        {"editor.math_edit","Math view: rendered editing",""},{"editor.symbol","Go to symbol in file","Ctrl+Shift+O"},
        {"editor.project_symbol","Go to symbol in project","Ctrl+T"},{"editor.line","Go to line","Ctrl+G"},
        {"editor.manual","Manual page for the keyword at the caret","F1"},{"editor.snippet","Insert snippet",""},
        {"editor.constraint","Insert constraint",""},{"editor.quantity","Insert quantity",""},{"editor.elements","Insert element rows",""},
    };
    return list;
}

}

void EditorWorkspace::openGoTo(const QString &prefix,bool projectScope)
{
    if(projectScope) refreshProjectIndex();
    gotoBox->open(prefix,projectScope,scheme==Theme::Scheme::Dark);
}

GoToSources EditorWorkspace::goToSources(bool projectScope)
{
    GoToSources src;
    const QString root=projectModel->rootPath();
    const auto files=ProjectIndex::paths(root);
    for(const auto &path:files) {
        GoToCandidate c; c.kind=QStringLiteral("file"); c.label=QFileInfo(path).fileName(); c.path=path; c.line=0;
        c.detail=QDir(root).relativeFilePath(path);
        src.files<<c;
    }
    const int current=currentIndex();
    QSet<QString> open;
    for(int i=0;i<docs.size();++i) {
        const QString path=docs[i].untitled?docs[i].title:docs[i].state.path;
        open.insert(QFileInfo(path).absoluteFilePath().toCaseFolded());
        if(docs[i].untitled) { GoToCandidate c; c.kind=QStringLiteral("file"); c.label=c.path=docs[i].title; c.line=0; src.files<<c; }
        if(i!=current && !projectScope) continue;
        const auto ix=indexOrBuild(i);
        src.symbols<<symbolCandidates(*ix,path);
        if(i==current) {
            QStringList lines; for(int l=0;l<docs[i].editor->lines();++l) lines<<docs[i].editor->lineText(l);
            src.elements=elementCandidates(*ix,path,lines);
            src.currentPath=path; src.lineCount=docs[i].editor->lines();
        }
    }
    if(projectScope && projectIndex.current.root==root)
        for(const auto &path:files)
            if(!open.contains(path.toCaseFolded()) && projectIndex.entries.contains(path) &&
               ProjectIndex::stamp(path)==projectIndex.current.files.value(path))
                src.symbols<<projectIndex.entries.value(path);
    for(const auto &c:editorCommands()) {
        GoToCandidate g; g.kind=QStringLiteral("command"); g.label=QString::fromUtf8(c.title); g.detail=QString::fromUtf8(c.key);
        g.command=QString::fromUtf8(c.id); src.commands<<g;
    }
    if(actionTitles) for(const auto &[id,title]:actionTitles()) {
        GoToCandidate g; g.kind=QStringLiteral("action"); g.label=title; g.detail=id; g.command="action:"+id; src.commands<<g;
    }
    for(const auto &t:manualIndex().all()) {
        GoToCandidate g; g.kind=QStringLiteral("topic"); g.label=t.title.isEmpty()?t.anchor:t.title;
        g.detail=t.file+u'#'+t.anchor; g.command="manual:"+t.file+u'#'+t.anchor; src.topics<<g;
    }
    return src;
}

// Ctrl+T: an FeIndex of every .fe and .cmd under the project root, built on a
// worker and cached by file stamp (Task 19).
static ProjectIndex::Sources projectSources(const QString &root)
{
    ProjectIndex::Sources sources;
    for(const auto &path:ProjectIndex::paths(root)) {
        const auto stamp=ProjectIndex::stamp(path);
        if(stamp.first.isValid()) sources.insert(path,stamp);
    }
    return sources;
}

void EditorWorkspace::refreshProjectIndex()
{
    const QString root=projectModel->rootPath();
    if(!projectIndex.begin(root,projectSources(root))) return;
    if(projectWorker) projectWorker->requestInterruption();
    if(!projectIndex.pending) return;
    const auto scan=projectIndex.current;
    QStringList missing;
    for(const auto &path:scan.files.keys())
        if(!projectIndex.entries.contains(path)) missing<<path;
    auto built=std::make_shared<ProjectIndex::Results>();
    auto thread=QThread::create([missing,built] {
        for(const auto &path:missing) {
            if(QThread::currentThread()->isInterruptionRequested()) break;
            QFile f(path); if(!f.open(QIODevice::ReadOnly)) continue;
            const auto bytes=f.readAll();
            if(f.error()!=QFile::NoError || QThread::currentThread()->isInterruptionRequested()) continue;
            const QString text=DocumentState::fromBytes(bytes,path).text();
            const auto ix=FeIndex::build(text,path,path.endsWith(".cmd",Qt::CaseInsensitive),0);
            built->insert(path,symbolCandidates(ix,path));
        }
    });
    projectWorker=thread;
    connect(thread,&QThread::finished,this,[this,scan,built] {
        if(scan.generation!=projectIndex.current.generation) return;
        if(projectIndex.finish(scan,*built,projectSources(projectModel->rootPath())) &&
           gotoBox->isVisible() && gotoBox->projectScope()) gotoBox->reload();
    },Qt::QueuedConnection);
    connect(thread,&QThread::finished,thread,&QObject::deleteLater);
    thread->start();
}

void EditorWorkspace::goToChosen(const GoToCandidate &c)
{
    if(c.command.startsWith(u"action:")) { if(runAction) runAction(c.command.mid(7)); return; }
    if(c.command.startsWith(u"manual:")) {
        const QString target=c.command.mid(7);
        QUrl url=QUrl::fromLocalFile(QDir(manualIndex().directory()).filePath(target.section(u'#',0,0)));
        url.setFragment(target.section(u'#',1));
        if(openManual) openManual(url); else ManualBrowser::open(url);
        return;
    }
    if(!c.command.isEmpty()) {
        FeEditor *editor=currentEditor();
        int line=0,column=0; if(editor) editor->getCursorPosition(&line,&column);
        const QString &id=c.command;
        if(id=="editor.definition" && editor) goToDefinition(editor,line,column);
        else if(id=="editor.references" && editor) findReferences(editor,line,column);
        else if(id=="editor.peek" && editor) peekDefinition(editor,line,column);
        else if(id=="editor.bookmark" && editor) toggleBookmark(editor,line);
        else if(id.startsWith(u"editor.math_")) ribbonAction(id);      // D-242 Task 6
        else if(id=="editor.project_symbol") openGoTo(QStringLiteral("@"),true);
        else if(id=="editor.line") openGoTo(QStringLiteral(":"));
        else if(id=="editor.manual") openManualAtCaret();
        else if(id=="editor.rename") renameAtCaret();
        else if(id=="editor.project_search") openProjectSearch(false);
        else ribbonAction(id);
        return;
    }
    if(!c.path.isEmpty()) jumpTo(c.path,qMax(0,c.line),c.column);
}

// Task 20 (plan 5.2, card G): find and replace.
void EditorWorkspace::openFind(bool replace)
{
    FeEditor *editor=currentEditor(); if(!editor) return;
    finder->open(editor,replace);
}

void EditorWorkspace::openProjectSearch(bool replace)
{
    bottom->setCurrentWidget(projectSearch);
    // Card G needs room for its results: the bottom panel grows to 320 px.
    if(auto *split=qobject_cast<QSplitter *>(bottom->parentWidget())) {
        const auto sizes=split->sizes();
        if(sizes.size()==2 && sizes[1]<320) split->setSizes({qMax(200,sizes[0]+sizes[1]-320),320});
    }
    if(FeEditor *editor=currentEditor(); editor && editor->hasSelectedText() && !editor->selectedText().contains(u'\n'))
        projectSearch->queryEdit()->setText(editor->selectedText());
    projectSearch->focusQuery(replace);
}

void EditorWorkspace::revealPanel(const QString &object)
{
    if(object=="ideProjectTree") activate("Files",false);
    if(object=="ideBottom") {
        if(bottom->isHidden()) Motion::reshape(this,[this] { bottom->show(); });
        bottom->setCurrentWidget(problems);
        if(auto *split=qobject_cast<QSplitter *>(bottom->parentWidget())) {
            auto sizes=split->sizes();
            if(sizes.size()==2 && sizes.last()<100)
                split->setSizes({qMax(120,split->height()-180),180});
        }
    }
}

// FIX-014: the activity bar's and the ribbon's Settings buttons open this menu.
void EditorWorkspace::openSettingsMenu(QWidget *anchor)
{
    if(!settingsMenu) {
        settingsMenu=new QMenu(this); settingsMenu->setObjectName("ideSettingsMenu");
        auto minimapAction=settingsMenu->addAction("Minimap"); minimapAction->setObjectName("ideSettings_minimap");
        minimapAction->setCheckable(true);
        // D-275 Task 11: bound to ide/minimap; applySetting shows or hides the minimap.
        if(settingsStore) Settings::bind(minimapAction,"ide/minimap",*settingsStore);
        else connect(minimapAction,&QAction::triggered,this,[this](bool on) { setMinimapShown(on); });
        auto splitAction=settingsMenu->addAction("Split view"); splitAction->setObjectName("ideSettings_split");
        splitAction->setCheckable(true);
        connect(splitAction,&QAction::triggered,this,[this](bool on) { setSplit(on); });
        if(mathMenu) { auto m=settingsMenu->addMenu(mathMenu); m->setText("Math view"); }
        settingsMenu->addSeparator();
        // D-275 Task 23: the Editor has no dock title, so its gear is this item.
        auto pageSettingsAction=settingsMenu->addAction("All editor settings…"); pageSettingsAction->setObjectName("ideSettings_page");
        connect(pageSettingsAction,&QAction::triggered,this,[this] {
            if(openPageSettings) openPageSettings(ribbonButtons.value("editor.settings"));
        });
        auto appearance=settingsMenu->addAction("Appearance…"); appearance->setObjectName("ideSettings_appearance");
        connect(appearance,&QAction::triggered,this,[this] { if(openAppearance) openAppearance(); });
        connect(settingsMenu,&QMenu::aboutToShow,this,[this,minimapAction,splitAction,appearance] {
            settingsMenu->setStyleSheet(menuStyleSheet(scheme==Theme::Scheme::Dark));
            if(!settingsStore) minimapAction->setChecked(minimapWanted);
            splitAction->setChecked(splitShown()); splitAction->setEnabled(currentIndex()>=0);
            appearance->setVisible(bool(openAppearance));
        });
    }
    const QPoint at=anchor && anchor->isVisible()?anchor->mapToGlobal(QPoint(anchor->width(),0)):QCursor::pos();
    if(showMenu) showMenu(at,settingsMenu); else settingsMenu->exec(at);
}

void EditorWorkspace::activate(const QString &name,bool toggle)
{
    QToolButton *button=activityButtons.value(name);
    if(name==u"Search") { openProjectSearch(false); return; }
    if(name==u"Settings") { openSettingsMenu(button); return; }
    const QStringList panes{"Files","Outline","Bookmarks"};
    const int pane=panes.indexOf(name);
    if(pane<0 || !sideSplit) return;
    const bool current=toggle && button && sideSplit->isVisible() && activityButtons.value(name)->property("ideCurrent").toBool();
    for(const QString &p:panes) if(auto b=activityButtons.value(p)) { b->setChecked(p==name); b->setProperty("ideCurrent",p==name); }
    if(current) {                               // a second click hides the side panel
        Motion::reshape(this,[this] { sideSplit->hide(); }); button->setChecked(false); button->setProperty("ideCurrent",false);
        return;
    }
    const auto open=[this] {
        sideSplit->show();
        if(!mainSplit) return;
        auto sizes=mainSplit->sizes();
        if(sizes.size()==3 && sizes[0]<120) { const int give=262-sizes[0]; sizes[0]=262; sizes[1]=qMax(200,sizes[1]-give); mainSplit->setSizes(sizes); }
    };
    if(sideSplit->isHidden()) Motion::reshape(this,open); else open();
    auto sizes=sideSplit->sizes();
    if(sizes.size()==3 && sizes[pane]<80) {     // the pane was dragged shut: give it room from the largest
        int from=0; for(int i=1;i<3;++i) if(i!=pane && sizes[i]>sizes[from]) from=i;
        if(from==pane) from=(pane+1)%3;
        const int give=qMin(160,qMax(0,sizes[from]-48)); sizes[from]-=give; sizes[pane]+=give; sideSplit->setSizes(sizes);
    }
    if(name==u"Outline" && largeFile(currentIndex())) refreshOutline(currentIndex());   // IDE-9
    QWidget *focus=pane==0?static_cast<QWidget *>(projectTree):pane==1?static_cast<QWidget *>(outline):static_cast<QWidget *>(bookmarks);
    if(focus) focus->setFocus(Qt::OtherFocusReason);
}

// "fe/*.fe" is that folder of the project root; "*.fe" searches every folder
// under it. Open documents give their current text. FIX-095: `covered` names
// each file or limit the search left out.
QVector<SearchFile> EditorWorkspace::searchFiles(const QString &filter,SearchManifest *covered)
{
    SearchManifest local; SearchManifest &m=covered?*covered:local;
    const QStringList paths=searchPaths(projectModel->rootPath(),filter,kProjectSearchFileLimit,&m);
    QVector<SearchFile> out;
    for(const auto &path:paths) {
        const bool script=path.endsWith(".cmd",Qt::CaseInsensitive);
        const int open=indexOfPath(path);
        if(open>=0) { out.append({path,docs[open].editor->text(),script,true}); continue; }
        QFile f(path);
        if(!f.open(QIODevice::ReadOnly)) { m.complete=false; m.skipped<<path+": cannot read ("+f.errorString()+")"; continue; }
        out.append({path,DocumentState::fromBytes(f.readAll(),path).text(),script,false});
    }
    // Untitled documents are part of the project search too.
    for(const auto &d:docs) if(d.untitled) out.append({d.title,d.editor->text(),d.editor->styler()->isScript(),true});
    return out;
}

int EditorWorkspace::documentFor(const QString &pathOrTitle) const
{
    for(int i=0;i<docs.size();++i) if(docs[i].untitled && docs[i].title==pathOrTitle) return i;
    return indexOfPath(pathOrTitle);
}

namespace {
// F2: the status line for a project edit; `done` already holds the counts.
QString projectEditMessage(const ProjectEditReport &r,const QString &done,const QString &again)
{
    if(r.refused) return "Nothing changed: "+r.conflicts.join("; ")+". "+again;
    QString s=done;
    if(!r.failed.isEmpty()) s+="; not changed: "+r.failed.join("; ")+(r.changed.isEmpty()?QString():"; changed: "+r.changed.join(", "));
    return s;
}
}

ProjectEditReport EditorWorkspace::commitProjectEdits(const QVector<ProjectEdit> &edits)
{
    ProjectEditReport r;
    struct Staged { int edit=0, open=-1; QByteArray before, after; };
    QVector<Staged> staged; QSet<QString> targets;
    // Preflight: every file is checked against its preview before any changes.
    for(int k=0;k<edits.size();++k) {
        const ProjectEdit &e=edits[k];
        const int open=documentFor(e.path);
        QString target=open>=0?QString("open:%1").arg(open):QFileInfo(e.path).canonicalFilePath();
        if(target.isEmpty()) target=QDir::cleanPath(QFileInfo(e.path).absoluteFilePath());
        if(targets.contains(target.toCaseFolded())) { r.conflicts<<e.path+": the same file is listed twice"; continue; }
        targets.insert(target.toCaseFolded());
        if(e.edits.isEmpty()) continue;
        if(open>=0) {
            const QString text=docs[open].editor->text();
            bool fits=false; applyEdits(text,e.edits,&fits);
            if(textDigest(text)!=e.digest) r.conflicts<<e.path+": changed since the preview";
            else if(!fits) r.conflicts<<e.path+": the edits do not fit its text";
            else if(docs[open].editor->isReadOnly()) r.conflicts<<e.path+": the document is read-only now";
            else staged.append({k,open,{},{}});
            continue;
        }
        QFile in(e.path);
        if(!in.open(QIODevice::ReadOnly)) { r.conflicts<<e.path+": cannot read ("+in.errorString()+")"; continue; }
        const QByteArray bytes=in.readAll(); in.close();
        const DocumentState state=DocumentState::fromBytes(bytes,e.path);
        if(textDigest(state.text())!=e.digest) { r.conflicts<<e.path+": changed since the preview"; continue; }
        bool fits=false; const QString text=applyEdits(state.text(),e.edits,&fits);
        if(!fits) { r.conflicts<<e.path+": the edits do not fit its text"; continue; }
        QString unstorable; const QByteArray after=state.toBytes(text,&unstorable);
        if(!unstorable.isEmpty()) { r.conflicts<<e.path+": "+unstorable; continue; }
        QString refusal;
        if(TestWritePolicy::writeRefused(e.path,&refusal)) { r.conflicts<<refusal; continue; }
        if(!QFileInfo(e.path).isWritable()) { r.conflicts<<e.path+": the file is read-only"; continue; }
        staged.append({k,-1,bytes,after});
    }
    if(!r.conflicts.isEmpty()) { r.refused=true; return r; }
    // Commit: one undoable edit per open document; each closed file is read
    // again just before it is replaced (F1) and written atomically.
    for(const Staged &s:staged) {
        const ProjectEdit &e=edits[s.edit];
        if(s.open>=0) {
            if(docs[s.open].editor->applyTextEdits(e.edits)) { ++r.files; r.edits+=int(e.edits.size()); r.changed<<e.path; }
            else r.failed<<e.path+": the editor refused the edits";
            continue;
        }
        QFile again(e.path);
        if(!again.open(QIODevice::ReadOnly) || again.readAll()!=s.before) { r.failed<<e.path+": changed on disk during the edit; not written"; continue; }
        again.close();
        QString problem;
        const bool written=projectWriter?AtomicWrite::replace(e.path,s.after,&problem,projectWriter):AtomicWrite::replace(e.path,s.after,&problem);
        if(!written) { r.failed<<problem; continue; }
        ++r.files; r.edits+=int(e.edits.size()); r.changed<<e.path;
    }
    return r;
}

int EditorWorkspace::replaceInProject(const QVector<FileMatches> &matches,const SearchManifest *covered)
{
    if(covered && !covered->complete) {
        if(statusMessage) statusMessage("Replace all needs a search of every file; nothing changed: "+covered->skipped.join("; "));
        return 0;
    }
    int total=0, open=0;
    for(const auto &f:matches) { total+=int(f.matches.size()); if(documentFor(f.path)>=0) ++open; }
    if(!total) return 0;
    if(!confirm(QString("Replace %1 matches in %2 files? %3 open files change as edits you can undo; %4 closed files are written to disk now.")
                    .arg(total).arg(matches.size()).arg(open).arg(matches.size()-open))) return 0;
    QVector<ProjectEdit> edits;
    for(const auto &f:matches) edits.append({f.path,f.digest,replaceEdits(f.matches)});
    const ProjectEditReport r=commitProjectEdits(edits);
    if(statusMessage) statusMessage(projectEditMessage(r,QString("Replaced %1 matches in %2 files").arg(r.edits).arg(r.files),
                                                       "The preview is refreshed; review it and press Replace all again."));
    projectSearch->runSearch();
    return r.edits;
}

// Task 21 (IDE-7, plan section 6 items 2 and 10): rename and renumber, with
// the preview first.
bool EditorWorkspace::renameAtCaret()
{
    const int i=currentIndex(); FeEditor *editor=currentEditor();
    if(i<0 || !editor) return false;
    const QString path=docs[i].untitled?docs[i].title:docs[i].state.path;
    const QString text=editor->text();
    const auto ix=indexOrBuild(i);
    int line=0,column=0; editor->getCursorPosition(&line,&column);
    const int s=ix->symbolAt(line,column);
    if(s<0 || ix->symbols[s].kind==SymbolKind::Section || ix->symbols[s].kind==SymbolKind::File) {
        if(statusMessage) statusMessage("No symbol or element label at the caret to rename");
        return false;
    }
    const Symbol sym=ix->symbols[s];
    const bool element=sym.kind==SymbolKind::Vertex || sym.kind==SymbolKind::Edge || sym.kind==SymbolKind::Face || sym.kind==SymbolKind::Body;
    if(element) {
        int label=-1; for(const auto &r:ix->rows) if(r.symbol==s) label=r.label;
        const SymbolKind type=sym.kind;
        renamer->planFor=[text,ix,type,label](const QString &name) {
            bool ok=false; const int to=name.trimmed().toInt(&ok);
            if(!ok) { RenamePlan p; p.refusal="a label is a positive integer"; return p; }
            return renumberElement(text,*ix,type,label,to);
        };
        renamer->textOf=[text](const QString &) { return text; };
        renamer->applied=[this,path,text](const RenamePlan &p) { applyRenamePlan(p,path,{{path,text}}); };
        const QString word=type==SymbolKind::Vertex?"vertex":type==SymbolKind::Edge?"edge":type==SymbolKind::Face?"face":"body";
        renamer->showPlan(QString("Renumber %1 %2 and every reference to it").arg(word).arg(label),QString::number(label),true);
        return true;
    }
    // The open documents, then the project's .cmd scripts that are not open.
    QHash<QString,QString> texts; QHash<QString,FeIndex> indexes;
    for(int k=0;k<docs.size();++k) {
        const QString p=docs[k].untitled?docs[k].title:docs[k].state.path;
        texts.insert(p,docs[k].editor->text()); indexes.insert(p,*indexOrBuild(k));
    }
    // FIX-095: a rename that could miss a script is refused, not applied in part.
    SearchManifest covered;
    const auto scripts=searchFiles("*.cmd",&covered);
    if(!covered.complete) {
        if(statusMessage) statusMessage("Rename needs every project script; not all were read: "+covered.skipped.join("; "));
        return false;
    }
    for(const auto &f:scripts) if(!f.open && !texts.contains(f.path)) {
        texts.insert(f.path,f.text); indexes.insert(f.path,FeIndex::build(f.text,f.path,true,0));
    }
    renamer->planFor=[texts,indexes,path,s](const QString &name) { return renameSymbol(texts,indexes,path,s,name.trimmed()); };
    renamer->applied=[this,path,texts](const RenamePlan &p) { applyRenamePlan(p,path,texts); };
    renamer->textOf=[texts,path](const QString &file) { return texts.value(file.isEmpty()?path:file); };
    renamer->showPlan(QString("Rename %1 where it is bound").arg(sym.name),sym.name,true);
    return true;
}

bool EditorWorkspace::renumberSectionAtCaret()
{
    const int i=currentIndex(); FeEditor *editor=currentEditor();
    if(i<0 || !editor) return false;
    const auto lexed=editor->styler()->lexedLine(editor->caretLine());
    const Region region=lexed.sectionLine?lexed.end.region:editor->styler()->stateBefore(editor->caretLine()).region;
    const SymbolKind type=region==Region::Vertices?SymbolKind::Vertex:region==Region::Edges?SymbolKind::Edge:
                          region==Region::Faces?SymbolKind::Face:region==Region::Bodies?SymbolKind::Body:SymbolKind::Section;
    if(type==SymbolKind::Section) { if(statusMessage) statusMessage("Put the caret in an element section to renumber it"); return false; }
    const QString path=docs[i].untitled?docs[i].title:docs[i].state.path;
    const QString text=editor->text();
    const RenamePlan plan=renumberSection(text,*indexOrBuild(i),type);
    renamer->planFor=[plan](const QString &) { return plan; };
    renamer->textOf=[text](const QString &) { return text; };
    renamer->applied=[this,path,text](const RenamePlan &p) { applyRenamePlan(p,path,{{path,text}}); };
    renamer->showPlan(QString("Renumber the %1 section 1 to N in file order").arg(regionName(region)),QString(),false);
    return true;
}

bool EditorWorkspace::applyRenamePlan(const RenamePlan &plan,const QString &path,const QHash<QString,QString> &baseline)
{
    if(!plan.refusal.isEmpty() || plan.edits.isEmpty()) return false;
    QStringList order; QHash<QString,QVector<TextEdit>> byFile;
    for(int k=0;k<plan.edits.size();++k) {
        const QString f=plan.files.value(k).isEmpty()?path:plan.files.value(k);
        if(!byFile.contains(f)) order<<f;
        byFile[f].append(plan.edits[k]);
    }
    // F2: each file commits only while its text is the one the plan was made from.
    QVector<ProjectEdit> edits;
    for(const QString &f:order) edits.append({f,baseline.contains(f)?textDigest(baseline.value(f)):QByteArray(),byFile[f]});
    const ProjectEditReport r=commitProjectEdits(edits);
    if(statusMessage) statusMessage(projectEditMessage(r,QString("%1 edits in %2 files").arg(r.edits).arg(r.files),
                                                       "Press F2 again for a new preview."));
    return !r.refused && r.failed.isEmpty();
}

// Task 24 (plan 5.7, IDE-5): local checks, the preview engine and Problems.
bool EditorWorkspace::largeFile(int index) const
{
    if(index<0 || index>=docs.size()) return false;
    FeEditor *e=docs[index].editor;
    return isLargeFile(e->length(),e->lines());
}

void EditorWorkspace::validateNow(int index)
{
    if(largeFile(index)) refreshOutline(index);    // IDE-9: Validate also builds the index
    startPreview(index,true);
}

// Task 32 (plan 5.1): View › Split shows the current document in a second
// FeEditor beside the first. Both views share one Scintilla document
// (QsciScintilla::setDocument is SCI_SETDOCPOINTER with the reference
// counting), so an edit in either is the document's edit.
bool EditorWorkspace::splitShown() const { return splitHost && !splitHost->isHidden(); }

void EditorWorkspace::setSplit(bool on)
{
    if(on==splitShown()) { applySplit(on); return; }
    Motion::reshape(this,[this,on] { applySplit(on); });
}

void EditorWorkspace::applySplit(bool on)
{
    if(auto b=ribbonButtons.value("editor.split")) b->setChecked(on);
    if(!on) { splitHost->hide(); return; }
    splitHost->show();
    attachSplit();
    if(auto *row=qobject_cast<QSplitter *>(splitHost->parentWidget())) {
        const int total=row->width();
        row->setSizes({total/2,total-total/2});
    }
}

void EditorWorkspace::attachSplit()
{
    if(!splitShown()) return;
    FeEditor *main=currentEditor();
    if(!main) { splitHost->hide(); if(auto b=ribbonButtons.value("editor.split")) b->setChecked(false); return; }
    const bool script=main->styler()->isScript();
    if(!splitView || splitView->styler()->isScript()!=script) {
        delete splitView;
        splitView=new FeEditor(script); splitView->setObjectName("ideSplitEditor"); splitView->setSecondaryView(true);
        // D-242 Task 9: Ctrl+Alt+M also toggles the math view from the split view.
        splitView->keyFilter=[this](QKeyEvent *e) {
            if(!isMathToggleKey(e)) return false;
            ribbonAction(QStringLiteral("editor.math_toggle")); return true;
        };
        connect(splitView,&QsciScintilla::cursorPositionChanged,this,[this](int,int) {
            if(splitView->hasFocus() && caretElement) caretElement();
        });
        splitHost->layout()->addWidget(splitView);
        splitView->applyTheme(scheme);
    }
    splitView->setDocument(main->document());
    // D-242 Task 6: the math annotations live on the shared document, so the
    // split view carries the primary view's mode; Task 7: its layout cache is
    // rebuilt for the newly attached document without clearing annotations.
    splitView->setMathMode(mathModeOf(mathKey));
    splitView->refreshMathDocument();
    splitView->setProperty("path",main->property("path"));
}

void EditorWorkspace::setMinimapShown(bool on)
{
    // QA-027: with no document the minimap would be an empty strip beside
    // the empty-state text, so it shows only while a document is open.
    minimapWanted=on;
    if(const bool show=on && currentIndex()>=0; show==minimap->isHidden())
        Motion::reshape(this,[this,show] { minimap->setVisible(show); });
    // D-275 Task 11: through the store when attached; applySetting comes back
    // here with the same value, which the comparison stops.
    if(settingsStore) { if(settingsStore->value("ide/minimap").toBool()!=on) settingsStore->setValue("ide/minimap",on,"page"); }
    else appSettings().setValue("ide/minimap",on);
    if(auto b=ribbonButtons.value("editor.minimap")) b->setChecked(on);
}

void EditorWorkspace::attachSettings(SettingsStore *store)
{
    settingsStore=store;
    if(!store) return;
    store->sync("ide/minimap",minimapWanted);
    store->sync("ide/math",mathKey);
    if(mathMenu) for(QAction *a:mathMenu->actions()) a->setProperty("settingKey","ide/math");
}

// D-242 Task 9: the theme's store (gui/shell.cpp:915); none while a
// verification route runs (viewport.cpp's `--verify` test) unless the route
// names an INI file, so routes never touch the user's preference.
std::unique_ptr<QSettings> EditorWorkspace::mathStore() const
{
    if(!mathStoreFile.isEmpty()) return std::make_unique<QSettings>(mathStoreFile,QSettings::IniFormat);
    for(const QString &arg:QCoreApplication::arguments()) if(arg.startsWith(u"--verify")) return nullptr;
    return std::make_unique<QSettings>(QSettings::defaultFormat(),QSettings::UserScope,QStringLiteral("SurfaceEvolver"),QStringLiteral("evolver-gui"));
}

// D-242 Task 6: stored at once; a mode other than off is also the one
// Ctrl+Alt+M returns to (`ide/math_last`).
void EditorWorkspace::setMathMode(const QString &key)
{
    mathKey=mathKeyOf(key);
    if(mathKey!=u"off") mathLast=mathKey;
    if(const auto s=mathStore()) {
        s->setValue("ide/math",mathKey);
        if(mathKey!=u"off") s->setValue("ide/math_last",mathKey);
    }
    // D-275 Task 11: Shell's store follows; ide/math_last stays a private key.
    if(settingsStore && settingsStore->value("ide/math").toString()!=mathKey) settingsStore->setValue("ide/math",mathKey,"page");
    const FeEditor::MathMode mode=mathModeOf(mathKey);
    for(const auto &d:docs) d.editor->setMathMode(mode);
    if(splitView) splitView->setMathMode(mode);
    if(mathMenu) for(QAction *a:mathMenu->actions()) a->setChecked(a->data().toString()==mathKey);
}

// IDE-9: in large-file mode the index runs only on request: Validate and the
// Outline button.
void EditorWorkspace::refreshOutline(int index)
{
    if(index<0 || index>=docs.size()) return;
    docs[index].indexTimer->stop();
    runIndex(docs[index].editor);
}

bool EditorWorkspace::previewRunning(int index) const
{
    return index>=0 && index<docs.size() && docs[index].preview;
}

PreviewOutcome EditorWorkspace::previewOutcome(int index) const
{
    if(index<0 || index>=docs.size()) return {};
    const auto &d=docs[index];
    return d.previewResult.ran && d.previewRevision==d.state.revision?d.previewResult:PreviewOutcome{};
}

// One DisposableValidation per document at a time; a newer revision deletes
// the running one, which stops its engine. The bytes are the document's own
// (IDE-8), checked in the document's folder so relative #include files
// resolve. The read section is not run (FIX-156).
void EditorWorkspace::startPreview(int index,bool forced)
{
    if(index<0 || index>=docs.size()) return;
    auto &d=docs[index];
    d.previewTimer->stop();
    if(largeFile(index) && !forced) { if(index==currentIndex()) refreshStatus(); return; }
    delete d.preview.data();
    const QString exe=engineExecutable?engineExecutable():QString();
    const QString folder=d.untitled?QDir::currentPath():QFileInfo(d.state.path).absolutePath();
    // F3: no preview of substitute bytes; Problems names the character instead.
    QString unstorable;
    const QByteArray bytes=d.state.toBytes(d.editor->text(),&unstorable);
    if(!unstorable.isEmpty()) {
        PreviewOutcome o; o.ran=true; o.failure="not run, because "+unstorable;
        d.preview=nullptr; d.previewRevision=d.state.revision; d.previewResult=o;
        refreshProblems(index); if(index==currentIndex()) refreshStatus();
        return;
    }
    auto *v=new Authoring::DisposableValidation(this);
    d.preview=v; d.previewRevision=d.state.revision; d.previewResult={}; d.previewClock.start();
    FeEditor *editor=d.editor; const quint64 revision=d.state.revision;
    QPointer<QObject> token(v);
    v->collectModel=!d.editor->styler()->isScript();      // D-312: the preview draws what was accepted
    v->completed=[this,token,editor,revision](const Authoring::ValidationResult &r) {
        PreviewOutcome o; o.ran=true; o.accepted=r.accepted; o.failure=r.failure;
        for(const auto &m:r.engineDiagnostics) o.messages.append({m.severity,m.code,m.message,m.line});
        const QByteArray out=r.stdoutBytes, err=r.stderrBytes;
        const auto model=r.model;
        // Not inside the validation's own call stack: it is deleted here.
        QTimer::singleShot(0,this,[this,token,editor,revision,o,out,err,model] {
            if(!token) return;                      // cancelled by a newer revision
            const int i=indexOfEditor(editor);
            if(i<0 || docs[i].preview!=token) { token->deleteLater(); return; }
            PreviewOutcome done=o; done.seconds=docs[i].previewClock.elapsed()/1000.0;
            token->deleteLater(); docs[i].preview=nullptr;
            if(done.accepted && model.complete && revision==docs[i].state.revision) {
                docs[i].collected=std::make_shared<const Authoring::ValidationResult::Model>(model);
                docs[i].collectedRevision=revision;
                buildPreviewModel(i);
            }
            previewFinished(editor,revision,done,out,err);
        });
    };
    if(index==currentIndex()) refreshInspector();
    if(index==currentIndex()) refreshStatus();
    v->startDatafile(bytes,exe,folder);
}

void EditorWorkspace::previewFinished(FeEditor *editor,quint64 revision,const PreviewOutcome &outcome,
                                      const QByteArray &out,const QByteArray &err)
{
    const int index=indexOfEditor(editor);
    if(index<0) return;
    auto &d=docs[index];
    // IDE-3: an outcome of older text is dropped.
    if(revision!=d.state.revision) { if(index==currentIndex()) refreshStatus(); return; }
    d.previewResult=outcome; d.previewRevision=revision; d.previewOut=out; d.previewErr=err;
    refreshProblems(index);
    if(index==currentIndex()) refreshInspector();          // the preview and its caption
}

// D-312: the collected elements and the index of the same revision, whichever
// comes last, make the preview's model. The last valid one stays until then.
void EditorWorkspace::buildPreviewModel(int index)
{
    auto &d=docs[index];
    if(!d.collected || !d.index || d.index->revision!=d.collectedRevision ||
       d.collectedRevision!=d.state.revision) return;
    const auto collected=std::exchange(d.collected,nullptr);
    if(!d.modelSerial) d.modelSerial=++modelSerials;
    d.model=PreviewModel::build(d.collectedRevision,d.index,d.editor->text(),collected->geometry,
                                collected->manifest,collected->encoding,collected->pages);
    if(index==currentIndex()) refreshInspector();
}

std::shared_ptr<const PreviewModel> EditorWorkspace::previewModel(int index) const
{
    return index>=0 && index<docs.size()?docs[index].model:nullptr;
}

quint64 EditorWorkspace::previewSerial(int index) const
{
    return index>=0 && index<docs.size()?docs[index].modelSerial:0;
}

QVector<Problem> EditorWorkspace::problemsAt(int index) const
{
    return index>=0 && index<docs.size()?docs[index].merged:QVector<Problem>{};
}

void EditorWorkspace::refreshProblems(int index)
{
    if(index<0 || index>=docs.size()) return;
    auto &d=docs[index];
    const bool freshIndex=d.index && d.index->revision==d.state.revision;
    const QVector<LintIssue> none;
    d.merged=mergeProblems(d.editor->text(),d.lint?*d.lint:none,d.index?d.index->diagnostics:QVector<IndexDiagnostic>{},
                           previewOutcome(index),d.session);
    // Ranges of an older index would land on the wrong text; the squiggles
    // already placed move with the edits until the next index arrives.
    if(freshIndex || !d.lint) {
        QVector<DiagnosticMark> marks;
        // An engine row names a line, not a token: it marks the gutter only.
        for(const auto &p:d.merged) if(p.range.line>=0) marks.append({p.severity,p.range,p.source==SourceLocal});
        d.editor->setDiagnostics(marks);
        // Card D: a broken face loop says where it breaks after the row.
        QVector<InlayHint> hints;
        for(const auto &h:d.editor->hints()) if(h.kind!=InlayHint::Kind::Error) hints.append(h);
        static const QRegularExpression breaks(QStringLiteral("loop breaks at vertex \\d+"));
        for(const auto &p:d.merged) if(p.code==u"IDE-L05") {
            const auto m=breaks.match(p.message);
            if(m.hasMatch()) hints.append({p.range.line,m.captured(0),InlayHint::Kind::Error});
        }
        if(largeFile(index)) hints.clear();      // IDE-9: no inlay hints
        d.editor->setHints(hints);
    }
    if(index!=currentIndex()) return;
    const QString name=d.untitled?d.title:QFileInfo(d.state.path).fileName();
    problems->setProblems(name,d.merged);
    { QVector<QPair<int,int>> dots;              // Task 32: the minimap dots
      for(const auto &p:d.merged) if(p.range.line>=0) dots.append({p.range.line,p.severity});
      minimap->setProblems(dots); }
    bottom->setTabText(bottom->indexOf(problems),d.merged.isEmpty()?QStringLiteral("Problems"):QString("Problems %1").arg(d.merged.size()));
    if(d.previewResult.ran && d.previewRevision==d.state.revision) {
        const int at=rejectedLine(d.previewResult);
        const QString verdict=d.previewResult.accepted?QString("accepted %1 s").arg(d.previewResult.seconds,0,'f',1):
                              at>0?QString("rejected line %1").arg(at):QStringLiteral("rejected");
        engineText->setOutput(QString::fromUtf8("evolver-engine preview of %1 · %2 · read section was not run").arg(name,verdict),d.previewOut,d.previewErr);
    } else if(!d.previewResult.ran) engineText->setOutput({},{},{});
    refreshStatus();
}

bool EditorWorkspace::applyFix(int index,const Problem &problem,int fix)
{
    if(index<0 || index>=docs.size() || fix<0 || fix>=problem.fixes.size()) return false;
    if(problem.fixes[fix].second.isEmpty()) { bottom->setCurrentWidget(engineText); return true; }
    auto &d=docs[index];
    QVector<TextEdit> edits=problem.fixes[fix].second;
    // The edits name offsets of the text the checks read: on newer text the
    // same problem is found again and its fix taken from there (IDE-7).
    if(!d.index || d.index->revision!=d.state.revision) {
        const QString text=d.editor->text();
        const FeIndex ix=FeIndex::build(text,d.state.path,d.editor->styler()->isScript(),d.state.revision);
        edits.clear();
        for(const auto &i:lint(text,ix))
            if(i.code==problem.code && i.message==problem.message && fix<i.fixes.size()) { edits=i.fixes[fix].second; break; }
        if(edits.isEmpty()) { if(statusMessage) statusMessage("That problem is no longer in the text"); return false; }
    }
    if(!d.editor->applyTextEdits(edits)) return false;
    reindexNow(index);
    return true;
}

bool EditorWorkspace::quickFixAtCaret()
{
    const int index=currentIndex();
    if(index<0) return false;
    FeEditor *editor=docs[index].editor;
    int line=0,column=0; editor->getCursorPosition(&line,&column);
    QMenu menu; menu.setStyleSheet(menuStyleSheet(scheme==Theme::Scheme::Dark));
    for(const auto &p:docs[index].merged) {
        if(p.range.line<0 || line<p.range.line || line>p.range.endLine) continue;
        bool any=false; for(const auto &f:p.fixes) any=any || !f.second.isEmpty();
        const auto guide=fixGuide?fixGuide(p.message):std::function<void()>();
        if(!any && !guide) continue;
        // Card D: the problem's text above its fixes.
        auto *text=new QLabel(p.message); text->setWordWrap(true); text->setMaximumWidth(420); text->setMinimumWidth(320);
        text->setContentsMargins(10,6,10,6); text->setObjectName("ideQuickFixText");
        auto *head=new QWidgetAction(&menu); head->setDefaultWidget(text); head->setEnabled(false);
        menu.addAction(head);
        for(int f=0;f<p.fixes.size();++f) {
            if(p.fixes[f].second.isEmpty()) continue;
            const Problem copy=p;
            menu.addAction(QString::fromUtf8("💡 ")+p.fixes[f].first,this,[this,index,copy,f] { applyFix(index,copy,f); });
        }
        if(guide) menu.addAction("Fix guide",this,guide);
    }
    if(menu.isEmpty()) { if(statusMessage) statusMessage("No quick fix on this line"); return false; }
    const long pos=editor->SendScintilla(QsciScintillaBase::SCI_GETCURRENTPOS);
    const int px=int(editor->SendScintilla(QsciScintillaBase::SCI_POINTXFROMPOSITION,0UL,pos));
    const int py=int(editor->SendScintilla(QsciScintillaBase::SCI_POINTYFROMPOSITION,0UL,pos));
    const int lineHeight=int(editor->SendScintilla(QsciScintillaBase::SCI_TEXTHEIGHT,0UL));
    const QPoint at=editor->viewport()->mapToGlobal(QPoint(px,py+lineHeight));
    if(showMenu) showMenu(at,&menu); else menu.exec(at);
    return true;
}

void EditorWorkspace::sessionDiagnostic(const QString &severity,const QString &code,const QString &text,
                                        const QString &sourceFile,int line)
{
    // A runtime error inside a procedure or loop names the outer read line;
    // the message's "(source file F, line N)" suffix names where the failing
    // statement was read, as the Program dock mapped it. That place wins.
    QString detailFile; int detail=0;
    int index=-1;
    if(Authoring::ProgramDocument::sourceDetail(text,&detailFile,&detail) && detail>0 &&
       (index=indexOfPath(detailFile))>=0)
        line=detail;
    else if(!sourceFile.isEmpty())
        index=indexOfPath(sourceFile);
    if(index<0) return;
    auto &d=docs[index];
    d.session.append({severity,code,text,line});
    while(d.session.size()>200) d.session.removeFirst();
    refreshProblems(index);
}

void EditorWorkspace::clearSessionDiagnostics(const QString &path)
{
    const int index=indexOfPath(path);
    if(index<0 || docs[index].session.isEmpty()) return;
    docs[index].session.clear();
    refreshProblems(index);
}


// Task 25 (card F, IDE-7, IDE-8): format through text edits, one per
// changed line, applied as one undo step.
bool EditorWorkspace::formatDocument(int index,bool selection,QString *why)
{
    if(index<0 || index>=docs.size()) return false;
    auto &d=docs[index];
    const QString text=d.editor->text();
    const auto ix=indexOrBuild(index);
    int from=-1, to=-1;
    if(selection) {
        int l1=-1,c1=0,l2=-1,c2=0; d.editor->getSelection(&l1,&c1,&l2,&c2);
        if(l1<0) { l1=l2=d.editor->caretLine(); c2=1; }
        from=l1; to=(c2==0 && l2>l1)?l2-1:l2;
    }
    const FormatResult r=format(text,*ix,from,to);
    auto tell=[&](const QString &m) { if(why) *why=m; if(statusMessage) statusMessage(m); };
    if(!r.refusal.isEmpty()) { tell("Format refused: "+r.refusal); return false; }
    if(!r.changed) { tell("Already formatted"); return true; }
    const QStringList a=text.split(u'\n'), b=r.text.split(u'\n');
    if(a.size()!=b.size()) { tell("Format refused: the line count would change"); return false; }
    QVector<TextEdit> edits;
    qsizetype at=0;
    for(int i=0;i<a.size();++i) {
        if(a[i]!=b[i]) edits.append({at,at+a[i].size(),b[i]});
        at+=a[i].size()+1;
    }
    if(!d.editor->applyTextEdits(edits)) { tell("Format refused: the edits overlap"); return false; }
    tell(QString("Formatted %1 %2").arg(edits.size()).arg(edits.size()==1?"line":"lines"));
    return true;
}


// Task 27 (plan IDE-5, IDE-6, 5.8, card J): Apply and the runs. Everything
// that reaches the engine leaves through applyPath and runCommand, which
// Shell sends through its startup load and Shell::dispatch(text, "editor").
bool EditorWorkspace::inSync(int index) const
{
    if(index<0 || index>=docs.size()) return false;
    const auto &d=docs[index];
    const SessionView s=sessionNow();
    // DocumentState::inSync, with the cached hash of the current text.
    return s.engine && s.haveState && d.appliedEngine==s.engineId && !d.state.appliedSha256.isEmpty() &&
           s.generation==d.state.appliedGeneration && textSha(index)==d.state.appliedSha256;
}

// Every text change bumps state.revision (the textChanged handler in adopt,
// and checkDisk when it replaces the state), so one hash serves a revision.
QByteArray EditorWorkspace::textSha(int index) const
{
    const auto &d=docs[index];
    if(d.shaRevision!=d.state.revision) {
        // F3: text the encoding cannot store has no bytes, so it is never in sync.
        QString failure; const QByteArray bytes=d.state.toBytes(d.editor->text(),&failure);
        d.shaOfText=failure.isEmpty()?DocumentState::sha256(bytes):QByteArray();
        d.shaRevision=d.state.revision;
    }
    return d.shaOfText;
}

RunState EditorWorkspace::runStateAt(int index,int line) const
{
    RunState r;
    if(index<0 || index>=docs.size()) return r;
    const auto &d=docs[index];
    if(line<0) line=d.editor->caretLine();
    if(runStateMemo && runStateMemo->index==index && runStateMemo->line==line) return runStateMemo->state;
    const SessionView s=sessionNow();
    r.engine=s.engine;
    r.busy=s.engine && !s.canLoad;
    r.script=d.editor->styler()->isScript();
    r.untitled=d.untitled;
    r.dirty=d.untitled || textSha(index)!=d.state.savedSha256;
    r.inSync=inSync(index);
    r.inRead=!r.script && d.editor->styler()->stateBefore(line).region==Region::Read;
    return r;
}

int EditorWorkspace::selectionLine(int index) const
{
    if(index<0 || index>=docs.size()) return -1;
    const auto *editor=docs[index].editor;
    int line=-1,column=0,endLine=-1,endColumn=0;
    editor->getSelection(&line,&column,&endLine,&endColumn);
    if(line<0) return editor->caretLine();
    // Blank text in front of the first command does not count.
    while(line<endLine && editor->lineText(line).mid(column).trimmed().isEmpty()) { ++line; column=0; }
    return line;
}

RunAvailability EditorWorkspace::availability(int index,RunAction action,const QString &procedure,int line) const
{
    if(action==RunAction::RunSelection && line<0) line=selectionLine(index);
    RunAvailability a=runAvailability(action,runStateAt(index,line),procedure);
    // A run needs a model in the session: the file-name prompt has none.
    const SessionView s=sessionNow();
    if(a.enabled && action!=RunAction::Apply && !a.needsApply && s.engine && !s.canRun)
        a={false,{},QStringLiteral("no model is loaded; Apply first")};
    return a;
}

QString EditorWorkspace::procedureAt(int index,int line) const
{
    if(index<0 || index>=docs.size() || !docs[index].index) return {};
    const auto &d=docs[index];
    const bool script=d.editor->styler()->isScript();
    for(const auto &s:d.index->symbols) {
        if(s.kind!=SymbolKind::Procedure || s.selection.line!=line) continue;
        if(!script && d.editor->styler()->stateBefore(line).region!=Region::Read) continue;
        return s.name;
    }
    return {};
}

QVector<int> EditorWorkspace::runLines(int index) const
{
    QVector<int> out;
    if(index<0 || index>=docs.size() || !docs[index].index) return out;
    for(const auto &s:docs[index].index->symbols)
        if(s.kind==SymbolKind::Procedure && !procedureAt(index,s.selection.line).isEmpty()) out<<s.selection.line;
    return out;
}

bool EditorWorkspace::applyDocument(int index,QString *why,QByteArray *submittedSha,QString next)
{
    if(index<0 || index>=docs.size()) return false;
    auto &d=docs[index];
    auto refuse=[&](const QString &text) { if(why) *why=text; if(statusMessage) statusMessage("Apply: "+text); return false; };
    const RunAvailability a=availability(index,RunAction::Apply);
    if(!a.enabled) return refuse(a.reason);
    const QString name=QFileInfo(d.state.path).fileName();
    if(a.needsSave) {
        if(!confirm(name+" has unsaved changes. Save it, then load it into the simulation?")) return refuse("not saved");
        QString problem;
        if(!save(index,&problem)) return refuse(problem);
    }
    QFile file(d.state.path);
    if(!file.open(QIODevice::ReadOnly)) return refuse(file.errorString());
    const SessionView s=sessionNow();
    const auto sha=DocumentState::sha256(file.readAll());
    const auto path=d.state.path;
    const auto revision=d.state.revision;
    QString problem;
    if(!applyPath || !applyPath(path,&problem)) return refuse(problem.isEmpty()?QStringLiteral("not sent"):problem);
    const auto accepted=sessionNow();
    if(submittedSha) *submittedSha=sha;
    d.state.appliedSha256.clear();
    d.pending={0,accepted.engineId,s.generation,revision,accepted.loadRow,sha,path,next};
    refreshStatus();
    return true;
}

bool EditorWorkspace::runScript(int index,QString *why,QString next)
{
    if(index<0 || index>=docs.size()) return false;
    auto &d=docs[index];
    auto refuse=[&](const QString &text) { if(why) *why=text; if(statusMessage) statusMessage("Run script: "+text); return false; };
    const RunAvailability a=availability(index,RunAction::RunScript);
    if(!a.enabled) return refuse(a.reason);
    if(a.needsSave) {
        QString problem;
        if(!confirm(QFileInfo(d.state.path).fileName()+" has unsaved changes. Save it, then run it?")) return refuse("not saved");
        if(!save(index,&problem)) return refuse(problem);
    }
    QFile file(d.state.path);
    if(!file.open(QIODevice::ReadOnly)) return refuse(file.errorString());
    const QByteArray sha=DocumentState::sha256(file.readAll());
    const SessionView before=sessionNow();
    // The engine's own read command, with the path in forward slashes.
    const QString command=QString("read \"%1\"").arg(QDir::fromNativeSeparators(QFileInfo(d.state.path).absoluteFilePath()));
    const quint64 token=++nextRead;
    const auto path=d.state.path;
    const auto revision=d.state.revision;
    // Only this read's deferred terminal callback can release its successor.
    auto done=[this,token,editor=QPointer<FeEditor>(d.editor)](bool ok) {
        const int i=editor?indexOfEditor(editor):-1;
        if(i<0 || docs[i].pending.read!=token) return;
        if(ok) finishPending(i,sessionNow(),token);
        else {
            docs[i].pending={};
            refreshStatus();
            if(statusMessage) statusMessage("Script read did not complete; see the Console");
        }
    };
    if(!trackedCommand || !trackedCommand(command,done)) return refuse("the engine did not take the command");
    d.pending={token,before.engineId,before.generation,revision,-1,sha,path,next};
    d.state.appliedSha256.clear();
    refreshStatus();
    return true;
}

bool EditorWorkspace::runProcedure(int index,const QString &name,QString *why)
{
    if(index<0 || index>=docs.size() || name.isEmpty()) { if(why) *why="no procedure here"; return false; }
    auto &d=docs[index];
    const RunAvailability a=availability(index,RunAction::RunProcedure,name);
    if(!a.enabled) { if(why) *why=a.reason; if(statusMessage) statusMessage("Run "+name+": "+a.reason); return false; }
    if(!a.needsApply) {
        if(runCommand && runCommand(name)) return true;
        if(why) *why="the engine did not take the command";
        return false;
    }
    if(d.editor->styler()->isScript()) return runScript(index,why,name);
    return applyDocument(index,why,nullptr,name);
}

bool EditorWorkspace::runSelection(int index,QString *why)
{
    if(index<0 || index>=docs.size()) return false;
    auto &d=docs[index];
    const RunAvailability a=availability(index,RunAction::RunSelection);
    if(!a.enabled) { if(why) *why=a.reason; if(statusMessage) statusMessage("Run selection: "+a.reason); return false; }
    QString text=d.editor->selectedText();
    if(text.isEmpty()) text=d.editor->lineText(d.editor->caretLine());
    text.replace(QStringLiteral("\r\n"),QStringLiteral("\n"));
    while(text.endsWith(u'\n')) text.chop(1);
    if(text.trimmed().isEmpty()) { if(why) *why="nothing to run"; return false; }
    if(!runCommand || !runCommand(text)) { if(why) *why="the engine did not take the command"; return false; }
    if(a.label.contains("text differs") && statusMessage)
        statusMessage("Ran the selection; the session holds other text than this document (text differs)");
    return true;
}

// A fresh launch has no History row. Its new session owns the startup load.
void EditorWorkspace::finishPending(int index,const SessionView &s,quint64 read)
{
    auto &d=docs[index];
    const auto &p=d.pending;
    if(!p.session || p.read!=read) return;
    const bool current=s.engine && s.engineId==p.session && d.state.path==p.path &&
        d.state.revision==p.revision && (read || s.loadRow==p.loadRow);
    if(current && !read && (s.busy || (p.loadRow>=0 && (s.loadOutcome=="sent" || s.loadOutcome=="running")))) return;
    const auto work=p;
    d.pending={};
    const bool expected=read?s.generation==work.generation:
        (s.loadedSha==work.sha && QFileInfo(s.loadedPath)==QFileInfo(work.path) &&
         (work.loadRow<0 || (s.loadOutcome=="ok" && s.generation==s.loadGeneration &&
                             s.generation!=work.generation)));
    QFile disk(work.path);
    const bool loaded=current && expected && s.haveState && s.modelPresent && s.canRun &&
        textSha(index)==work.sha && disk.open(QIODevice::ReadOnly) &&
        DocumentState::sha256(disk.readAll())==work.sha;
    if(loaded) {
        d.state.appliedSha256=work.sha;
        d.state.appliedGeneration=s.generation;
        d.appliedEngine=s.engineId;
    }
    const QString name=QFileInfo(work.path).fileName();
    if(statusMessage) statusMessage(loaded?name+(read?" was read into the session":" applied"):
        name+" was not synchronized; see the Console");
    if(loaded && !work.next.isEmpty() && inSync(index) && runCommand) runCommand(work.next);
    refreshStatus();
}

void EditorWorkspace::setHandoff(bool pending,const QString &message)
{
    if(handoffPending==pending && handoffNote==message) return;
    handoffPending=pending; handoffNote=message;
    refreshLiveRelation();
}

QString EditorWorkspace::liveRelationText() const { return liveRelation?liveRelation->fullText():QString(); }

bool EditorWorkspace::openLiveSource(QString *why)
{
    const SessionView s=sessionNow();
    if(s.loadedPath.isEmpty()) { if(why) *why=QStringLiteral("the live model has no source file"); return false; }
    const QString live=QFileInfo(s.loadedPath).absoluteFilePath();
    // An open buffer for the file keeps its unsaved text; it is only shown.
    if(const int open=indexOfPath(live); open>=0) { setCurrent(open); return true; }
    const QFileInfo info(live);
    if(!info.exists()) { if(why) *why=QDir::toNativeSeparators(live)+" no longer exists"; return false; }
    if(!info.isReadable()) { if(why) *why=QDir::toNativeSeparators(live)+" cannot be read"; return false; }
    return openFile(live,why);
}

void EditorWorkspace::refreshLiveRelation()
{
    if(!liveRelation) return;
    REFRESH_PROBE("EditorWorkspace::refreshLiveRelation");
    const SessionView s=sessionNow();
    const int index=currentIndex();
    const QString live=s.loadedPath.isEmpty()?QString():QFileInfo(s.loadedPath).absoluteFilePath();
    const QString name=QFileInfo(live).fileName();
    const bool script=index>=0 && docs[index].editor->styler()->isScript();
    const bool same=index>=0 && !live.isEmpty() &&
        QFileInfo(docs[index].state.path).absoluteFilePath().compare(live,Qt::CaseInsensitive)==0;
    QString text,detail;
    bool offerOpen=false;
    if(!s.engine) text=QStringLiteral("No engine");
    else if(!s.modelPresent) text=QStringLiteral("No live model");
    else if(live.isEmpty()) text=QStringLiteral("The live model has no source file");
    else if(same) {
        const auto &d=docs[index];
        const QByteArray sha=textSha(index);
        const bool applied=!s.loadedSha.isEmpty() && sha==s.loadedSha;
        const bool unsaved=d.untitled || sha!=d.state.savedSha256;
        text=applied?QStringLiteral("Applied source"):unsaved?QStringLiteral("Unsaved, changed since apply"):QStringLiteral("Changed since apply");
        detail=applied?QStringLiteral("The live model was loaded from these bytes. Its geometry can differ from the source after evolution.")
                      :QStringLiteral("The live model was loaded from other bytes of this file; Apply loads this text.");
    } else {
        const QFileInfo info(live);
        const QString temp=QDir(QDir::tempPath()).absolutePath()+u'/';
        if(!info.exists()) {
            text=QStringLiteral("Live model %1: its source file no longer exists").arg(name);
            detail=QDir::toNativeSeparators(live);
        } else if(!info.isReadable()) {
            text=QStringLiteral("Live model %1: its source cannot be read").arg(name);
            detail=QDir::toNativeSeparators(live);
        } else {
            offerOpen=true;
            text=(index<0?QStringLiteral("Live model %1"):QStringLiteral("Different live model: %1")).arg(name);
            detail=QDir::toNativeSeparators(live);
            if(live.startsWith(temp,Qt::CaseInsensitive))
                detail+=QStringLiteral("\nA temporary file: save a copy to keep it.");
            if(indexOfPath(live)>=0)
                detail+=QStringLiteral("\nAlready open; Open live source shows it with its unsaved text.");
        }
    }
    // D-252 S15: the Editor tab row's state text fades between states.
    if(liveRelation->fullText()!=text) Motion::crossfade(liveRelation,[&] { liveRelation->setFullText(text,detail); });
    else liveRelation->setFullText(text,detail);
    openLiveButton->setVisible(offerOpen);
    const bool eligible=index>=0 && !script && bool(applyAndOpen);
    applyOpenButton->setVisible(eligible);
    if(eligible) {
        const RunAvailability a=availability(index,RunAction::Apply);
        applyOpenButton->setEnabled(!handoffPending && a.enabled);
        const QString label=handoffPending?QStringLiteral("Applying..."):QStringLiteral("Apply and open Evolve");
        if(applyOpenButton->text()!=label) applyOpenButton->setText(label);
        const QString tip=handoffPending||!handoffNote.isEmpty()?handoffNote:
            a.enabled?QStringLiteral("Apply this datafile, then show Evolve once the engine holds it"):a.reason;
        if(applyOpenButton->toolTip()!=tip) applyOpenButton->setToolTip(tip);
    }
}

void EditorWorkspace::sessionChanged()
{
    REFRESH_PROBE("EditorWorkspace::sessionChanged");
    // Transitions: a pending Apply finishes, and a queued
    // command goes out, whether or not the Editor is shown.
    const SessionView s=sessionNow();
    for(int i=0;i<docs.size();++i) finishPending(i,s);
    pumpCommands();
    presentSession(false);
}

QString EditorWorkspace::sessionInputs(const SessionView &s) const
{
    QString key=QString("%1%2%3%4%5%6|%7|%8|%9")
        .arg(s.engine).arg(s.canLoad).arg(s.canRun).arg(s.busy).arg(s.haveState).arg(s.modelPresent)
        .arg(s.engineId).arg(s.generation).arg(s.revision);
    key+="|"+s.loadedPath+"|"+QString::fromLatin1(s.loadedSha.toHex())+"|"+s.prompt;
    key+=QString("|%1|%2|%3|%4").arg(docs.size()).arg(currentIndex()).arg(handoffPending).arg(handoffNote);
    for(const auto &d:docs)
        key+=QString("|%1%2:%3:%4").arg(d.pending.applying()).arg(d.pending.read).arg(d.state.revision)
            .arg(QString::fromLatin1(d.state.appliedSha256.left(8).toHex()));
    return key;
}

void EditorWorkspace::presentSession(bool force)
{
    // A hidden Editor presents when it is shown again (showEvent).
    if(!isVisible()) { sessionStale=true; return; }
    const QString inputs=sessionInputs(sessionNow());
    if(!force && !sessionStale && inputs==sessionPresented) return;
    REFRESH_PROBE("EditorWorkspace::presentSession");
    sessionStale=false;
    sessionPresented=inputs;
    refreshLiveRelation();
    refreshBreakpoints();
    refreshSessionHints(currentIndex());
    refreshInspector();
    refreshStatus();
}

void EditorWorkspace::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if(sessionStale) presentSession(false);
}

void EditorWorkspace::refreshRunButtons()
{
    REFRESH_PROBE("EditorWorkspace::refreshRunButtons");
    const SessionView s=sessionNow();
    const int i=currentIndex();
    // D-260: Apply, Run procedure and Run selection read the same caret state.
    runStateMemo.reset();
    if(i>=0) {
        const int caret=docs[i].editor->caretLine();
        runStateMemo=RunStateMemo{i,caret,runStateAt(i,caret)};
    }
    const auto clearMemo=qScopeGuard([this] { runStateMemo.reset(); });
    // Ribbon buttons follow the 5.8 table for the current document.
    // D-260: a tool-tip write sends ToolTipChange and restyles the button
    // even when the text is the same, so write only what changed.
    auto enable=[&](const QString &id,const RunAvailability &a) {
        if(auto b=ribbonButtons.value(id)) {
            if(b->isEnabled()!=a.enabled) b->setEnabled(a.enabled);
            const QString tip=a.enabled?a.label:a.reason;
            if(b->toolTip()!=tip) b->setToolTip(tip);
        }
    };
    // QA-018: the buttons that act on the current document are disabled,
    // with the reason, while no document is open (ribbonAction returns
    // without an editor). Buttons of a later task stay as buildRibbon set them.
    static const QSet<QString> needDocument{
        "editor.save","editor.undo","editor.redo","editor.format","editor.renumber","editor.comment",
        "editor.find","editor.replace","editor.snippet","editor.constraint","editor.quantity",
        "editor.elements","editor.validate","editor.split"};
    for(const auto &group:ribbonGroups()) for(const auto &item:group.items) {
        const QString id=QString("editor.")+item.id;
        if(item.task || !needDocument.contains(id)) continue;
        enable(id,{i>=0,item.title,QStringLiteral("no document")});
    }
    enable("editor.save_all",{!docs.isEmpty(),QStringLiteral("Save all"),QStringLiteral("no document")});
    if(i>=0) {
        const bool script=docs[i].editor->styler()->isScript();
        enable("editor.apply",availability(i,script?RunAction::RunScript:RunAction::Apply));
        const QString proc=procedureAt(i,docs[i].editor->caretLine());
        RunAvailability rp=availability(i,RunAction::RunProcedure,proc);
        if(proc.isEmpty()) rp={false,{},QStringLiteral("put the caret on a procedure line")};
        enable("editor.run_procedure",rp);
        runLine=selectionLine(i);
        enable("editor.run_selection",availability(i,RunAction::RunSelection));
    } else for(const char *id:{"editor.apply","editor.run_procedure","editor.run_selection"})
        enable(id,{false,{},QStringLiteral("no document")});
    if(auto b=ribbonButtons.value("editor.stop")) {
        if(b->isEnabled()!=(s.engine && s.busy)) b->setEnabled(s.engine && s.busy);
        const QString tip=s.busy?QStringLiteral("Stop the running command"):QStringLiteral("nothing is running");
        if(b->toolTip()!=tip) b->setToolTip(tip);
    }
}

void EditorWorkspace::openRunMenu(int index,int line)
{
    const QString name=procedureAt(index,line);
    if(name.isEmpty()) return;
    FeEditor *editor=docs[index].editor;
    QMenu menu; menu.setStyleSheet(menuStyleSheet(scheme==Theme::Scheme::Dark)); menu.setToolTipsVisible(true);
    const RunAvailability now=availability(index,RunAction::RunProcedure,name,line);
    // Card J: run in the session (Ctrl+F5), or Apply first when the text differs.
    QAction *run=menu.addAction(QString::fromUtf8("▶  ")+(now.enabled?now.label:"Run "+name+" in session"),
                                this,[this,index,name] { runProcedure(index,name); });
    run->setShortcut(QKeySequence(Qt::CTRL|Qt::Key_F5));
    run->setEnabled(now.enabled);
    if(!now.enabled) run->setToolTip(now.reason);
    if(!now.needsApply && !editor->styler()->isScript()) {
        const RunAvailability apply=availability(index,RunAction::Apply);
        QAction *both=menu.addAction(QString::fromUtf8("▷  Apply file, then run ")+name,this,[this,index,name] {
            applyDocument(index,nullptr,nullptr,name); });
        both->setEnabled(apply.enabled);
        if(!apply.enabled) both->setToolTip(apply.reason);
    }
    const long start=editor->SendScintilla(QsciScintillaBase::SCI_POSITIONFROMLINE,long(line));
    const int px=int(editor->SendScintilla(QsciScintillaBase::SCI_POINTXFROMPOSITION,0UL,start));
    const int py=int(editor->SendScintilla(QsciScintillaBase::SCI_POINTYFROMPOSITION,0UL,start));
    const int lh=int(editor->SendScintilla(QsciScintillaBase::SCI_TEXTHEIGHT,0UL));
    const QPoint at=editor->viewport()->mapToGlobal(QPoint(qMax(0,px-8),py+lh));
    if(showMenu) showMenu(at,&menu); else menu.exec(at);
}

void EditorWorkspace::setConsoleWidget(QWidget *w)
{
    if(!w || borrowedConsole==w) return;
    if(auto empty=consolePage->findChild<QLabel *>("ideConsoleEmpty")) empty->hide();
    borrowedConsole=w;
    // QA-021: as the other panel lists, the transcript may shrink below a
    // scroll area's default minimum in a short window.
    for(auto area : w->findChildren<QAbstractScrollArea *>()) if(area->minimumHeight()==0) area->setMinimumHeight(48);
    consolePage->layout()->addWidget(w); w->show();
}

void EditorWorkspace::showConsole()
{
    if(bottom && consolePage) bottom->setCurrentWidget(consolePage);
}

QWidget *EditorWorkspace::takeConsoleWidget()
{
    QWidget *w=borrowedConsole; borrowedConsole=nullptr;
    if(w) consolePage->layout()->removeWidget(w);
    if(auto empty=consolePage->findChild<QLabel *>("ideConsoleEmpty")) empty->show();
    return w;
}


// Task 28 (plan 5.8, protocol 21ax): breakpoints are the engine's own
// `breakpoint <procedure> <line>`, sent through runCommand like any run.
bool EditorWorkspace::breakpointTarget(int index,int line,QString *procedure,int *fileLine,QString *why) const
{
    auto refuse=[&](const QString &text) { if(why) *why=text; return false; };
    if(index<0 || index>=docs.size() || !docs[index].index) return refuse("the document is not indexed yet");
    const auto &d=docs[index];
    const bool script=d.editor->styler()->isScript();
    if(!script && d.editor->styler()->stateBefore(line).region!=Region::Read)
        return refuse("a breakpoint goes on a line of a read procedure or a .cmd procedure");
    const Symbol *owner=nullptr;
    for(const auto &s:d.index->symbols)
        if(s.kind==SymbolKind::Procedure && line>=s.definition.line && line<=s.definition.endLine) owner=&s;
    if(!owner) return refuse("the line is not inside a procedure");
    // As the Program dock's breakpointTarget: a breakpoint names a line of
    // the file the engine read. Apply and Run script read this document's
    // saved bytes (in sync), so the editor line is that file's line, from 1.
    if(procedure) *procedure=owner->name;
    if(fileLine) *fileLine=line+1;
    return true;
}

bool EditorWorkspace::toggleBreakpoint(int index,int line,QString *why)
{
    auto refuse=[&](const QString &text) {
        if(why) *why=text;
        if(statusMessage) statusMessage("Breakpoint: "+text);
        return false;
    };
    if(index<0 || index>=docs.size()) return refuse("no document");
    const RunAvailability a=availability(index,RunAction::Breakpoint,{},line);
    if(!a.enabled) return refuse(a.reason);
    QString procedure; int fileLine=0; QString reason;
    if(!breakpointTarget(index,line,&procedure,&fileLine,&reason)) return refuse(reason);
    const SessionView s=sessionNow();
    bool exists=false;
    QVector<QPair<QString,int>> others;
    for(const auto &v:s.breakpoints) {
        const auto b=v.toObject();
        const QString p=b.value("procedure").toString();
        const int l=b.value("line").toString().toInt();
        if(p==procedure && l==fileLine) exists=true;
        else if(b.value("active").toBool()) others.append({p,l});
    }
    if(breakpointInFlight || !commandQueue.isEmpty()) return refuse("wait for the previous breakpoint change");
    if(exists && others.size()>=256) return refuse("too many breakpoints to restore safely");
    queueEditor=docs[index].editor;
    queueSession=s.engineId;
    queueGeneration=s.generation;
    queueRevision=docs[index].state.revision;
    if(!exists) {
        commandQueue<<QString("breakpoint %1 %2").arg(procedure).arg(fileLine);
        if(statusMessage) statusMessage(QString("Breakpoint on %1 line %2").arg(procedure).arg(fileLine)+(s.canRun?QString():" (sent when the engine is ready)"));
    } else {
        // unset_one_breakpoint is false (its syntax is not in the grammar,
        // 2333), so clearing one is `unset breakpoints` and then setting the
        // others again, as the Program dock's Unset all did.
        commandQueue<<QStringLiteral("unset breakpoints");
        for(const auto &o:others) commandQueue<<QString("breakpoint %1 %2").arg(o.first).arg(o.second);
        if(statusMessage) statusMessage(QString("Cleared %1 line %2 with unset breakpoints, then set the other %3 again: "
                                                "the engine cannot unset one breakpoint (2333)")
                                            .arg(procedure).arg(fileLine).arg(others.size()));
    }
    pumpCommands();
    return true;
}

void EditorWorkspace::pumpCommands()
{
    if(commandQueue.isEmpty() || breakpointInFlight) return;
    const auto s=sessionNow();
    const int i=queueEditor?indexOfEditor(queueEditor):-1;
    if(i<0 || !s.engine || s.engineId!=queueSession || s.generation!=queueGeneration ||
       docs[i].state.revision!=queueRevision || !inSync(i)) {
        commandQueue.clear();
        if(statusMessage) statusMessage("Breakpoint change stopped because its target changed");
        return;
    }
    if(!s.canRun) return;
    breakpointInFlight=true;
    auto done=[this](bool ok) {
        breakpointInFlight=false;
        if(!ok) {
            commandQueue.clear();
            if(statusMessage) statusMessage("Breakpoint change stopped; check the Console");
        }
        sessionChanged();
    };
    if(trackedCommand && trackedCommand(commandQueue.first(),done)) commandQueue.removeFirst();
    else done(false);
}

bool EditorWorkspace::atDebugPrompt() const
{
    return sessionNow().prompt.trimmed().startsWith(QStringLiteral("Debug"));
}

void EditorWorkspace::refreshBreakpoints()
{
    const SessionView s=sessionNow();
    for(int i=0;i<docs.size();++i) {
        QVector<QPair<int,bool>> marks;
        if(inSync(i) && docs[i].index) {
            QSet<QString> defined;
            for(const auto &sym:docs[i].index->symbols) if(sym.kind==SymbolKind::Procedure) defined.insert(sym.name);
            for(const auto &v:s.breakpoints) {
                const auto b=v.toObject();
                if(!defined.contains(b.value("procedure").toString())) continue;
                marks.append({b.value("line").toString().toInt()-1,b.value("active").toBool()});
            }
        }
        docs[i].editor->setBreakpoints(marks);
    }
    // At the Debug prompt the Console takes focus and the prompt buttons show.
    const bool debug=atDebugPrompt();
    if(debugBar) {
        const bool was=debugBar->isVisible();
        debugBar->setVisible(debug);
        if(auto label=debugBar->findChild<QLabel *>("ideDebugWhere")) label->setText(s.prompt.trimmed());
        if(auto where=debugBar->findChild<QToolButton *>("ideDebugWhereami")) {
            const QString reason=actionUnavailable?actionUnavailable(QStringLiteral("debug.whereami")):QString();
            where->setEnabled(reason.isEmpty()); where->setToolTip(reason.isEmpty()?QStringLiteral("Print the stack trace"):reason);
        }
        if(debug && !was) {
            bottom->setCurrentWidget(consolePage);
            if(borrowedConsole) if(auto input=borrowedConsole->findChild<QLineEdit *>()) input->setFocus();
        }
    }
}


// Task 29 (plan IDE-6, section 6 items 3, 5 and 8): session hints, the
// preview and the inspector. Elements are named by their datafile labels.
namespace {
QString keyWord(SymbolKind k)
{
    switch(k) {
    case SymbolKind::Vertex: return QStringLiteral("vertex");
    case SymbolKind::Edge: return QStringLiteral("edge");
    case SymbolKind::Face: return QStringLiteral("face");
    case SymbolKind::Body: return QStringLiteral("body");
    default: return {};
    }
}
QString signedText(int v) { return v<0?QString::fromUtf8("−%1").arg(-v):QString::number(v); }
}

QString EditorWorkspace::elementKeyAt(int index,int line) const
{
    if(index<0 || index>=docs.size() || !docs[index].index) return {};
    const auto &ix=*docs[index].index;
    auto it=std::upper_bound(ix.rows.cbegin(),ix.rows.cend(),line,
        [](int at,const ElementRow &row) { return at<row.line; });
    if(it!=ix.rows.cbegin()) {
        const auto &row=*--it;
        if(line<=ix.symbols[row.symbol].definition.endLine)
            return keyWord(row.type)+u':'+QString::number(row.label);
    }
    return {};
}

bool EditorWorkspace::moveCaretToElement(const QString &path,const QString &key)
{
    return moveCaretToKey(indexOfPath(path),key);
}

// An element row, or a declaration (D-312: "constraint:1", "macro:WALLT").
bool EditorWorkspace::moveCaretToKey(int index,const QString &key)
{
    if(index<0 || index>=docs.size() || !docs[index].index) return false;
    const auto ix=docs[index].index;
    const int symbol=symbolForKey(*ix,key);
    if(symbol<0) return false;
    const int line=ix->symbols[symbol].definition.line;
    setCurrent(index);
    docs[index].editor->setCursorPosition(line,0);
    docs[index].editor->ensureLineVisible(line);
    docs[index].editor->setFocus();
    return true;
}

void EditorWorkspace::setPreviewWidget(QWidget *w)
{
    if(!w || !previewPage) return;
    if(auto empty=previewPage->findChild<QLabel *>("idePreviewEmpty")) empty->hide();
    static_cast<QVBoxLayout *>(previewPage->layout())->addWidget(w,1);
}

bool EditorWorkspace::showPreviewVertexNumbers() const { return vertexNumbers->isChecked(); }

QString EditorWorkspace::previewElementKey() const
{
    const int i=currentIndex();
    if(i<0) return {};
    int line=0,column=0;
    auto *view=splitView && splitView->hasFocus()?splitView:docs[i].editor;
    view->getCursorPosition(&line,&column);
    const auto *index=indexAt(i);
    if(!index) {
        // A labelled row can be identified while the debounced index catches up.
        const auto lexed=docs[i].editor->styler()->lexedLine(line);
        if(!lexed.rowStart) return {};
        const QString label=QString::number(lexed.label);
        switch(lexed.end.region) {
        case Region::Vertices: return "vertex:"+label;
        case Region::Edges: return "edge:"+label;
        case Region::Faces: return "face:"+label;
        case Region::Bodies: return "body:"+label;
        default: return {};
        }
    }
    const QString row=elementKeyAt(i,line);
    if(!row.isEmpty()) return row;
    for(const auto &symbol:index->symbols) {
        if(line<symbol.definition.line || line>symbol.definition.endLine) continue;
        if(const QString key=previewKey(symbol); !key.isEmpty()) return key;
    }
    return {};
}

// D-312: whether the picture is the text as it stands. It never shows the
// session: that is Evolve's view.
QString EditorWorkspace::previewCaption() const
{
    const int i=currentIndex();
    if(i<0) return {};
    const auto &d=docs[i];
    if(d.editor->styler()->isScript()) return QStringLiteral("a script has no model of its own");
    if(d.model && d.model->revision==d.state.revision) return QString::fromUtf8("matches the text · not evolved");
    const QString last=d.model?QString::fromUtf8("last valid text · "):QString();
    if(!previewRunning(i)) {
        const auto outcome=previewOutcome(i);
        if(outcome.ran && !outcome.accepted) return last+QStringLiteral("rejected, see Problems");
        if(outcome.ran && !d.collected) return last+QStringLiteral("the engine published no picture");
        if(largeFile(i) && !outcome.ran) return last+QStringLiteral("Validate (Ctrl+Shift+V) updates the preview");
    }
    return last+QString::fromUtf8("checking the text…");
}

// Live hints (legend 6): published parameter values and body volume and
// pressure, only while in sync, verbatim. The closed-loop chain (card D) on
// the caret's face row is local and always shown.
void EditorWorkspace::refreshSessionHints(int index)
{
    if(index<0 || index>=docs.size()) return;
    auto &d=docs[index];
    QVector<InlayHint> hints;
    for(const auto &h:d.editor->hints())
        if(h.kind!=InlayHint::Kind::Live && !(h.kind==InlayHint::Kind::Plain && h.text.startsWith(QChar(0x27F3)))) hints.append(h);
    if(d.index && !largeFile(index)) {
        if(inSync(index)) {
            const SessionView s=sessionNow();
            QHash<QString,QString> values;
            for(const auto &v:s.parameters) {
                const auto p=v.toObject();
                values.insert(p.value("name").toString().toLower(),p.value("value").toString());
            }
            for(const auto &sym:d.index->symbols)
                if(sym.kind==SymbolKind::Parameter && values.contains(sym.name.toLower()))
                    hints.append({sym.selection.line,"session: "+values.value(sym.name.toLower()),InlayHint::Kind::Live});
            // Without -i the engine numbers bodies 1..N in file order.
            int ordinal=0;
            for(const auto &row:d.index->rows) {
                if(row.type!=SymbolKind::Body) continue;
                ++ordinal;
                for(const auto &v:s.bodies) {
                    const auto b=v.toObject();
                    if(b.value("ordinal").toString().toInt()!=ordinal) continue;
                    QString text="session volume "+b.value("volume").toString();
                    if(!b.value("pressure").toString().isEmpty()) text+=QString::fromUtf8(" · pressure ")+b.value("pressure").toString();
                    hints.append({row.line,text,InlayHint::Kind::Live});
                }
            }
        }
        const int line=d.editor->caretLine();
        for(int r=0;r<d.index->rows.size();++r) {
            const auto &row=d.index->rows[r];
            if(row.type!=SymbolKind::Face || row.line!=line) continue;
            const LoopResult loop=faceLoop(*d.index,r);
            if(loop.closed && !loop.vertices.isEmpty())
                hints.append({row.line,QString(QChar(0x27F3))+u' '+chainText(loop.vertices),InlayHint::Kind::Plain});
        }
    }
    d.editor->setHints(hints);
}

void EditorWorkspace::refreshInspector()
{
    if(previewLabel) previewLabel->setText(previewCaption());
    if(caretElement) caretElement();
    if(!inspectorText) return;
    const int i=currentIndex();
    reverseButton->setVisible(false); exploreButton->setEnabled(false);
    exploreButton->setToolTip("Put the caret on a vertex, edge, face or body row first");
    if(i<0 || !docs[i].index || caretKey.isEmpty()) {
        inspectorText->setText(QString("<span style='color:%1'>Put the caret on a vertex, edge, face or body row.</span>")
                               .arg(Theme::tokens(Theme::current()).mutedText.name()));
        return;
    }
    const auto &ix=*docs[i].index;
    const QString word=caretKey.section(u':',0,0);
    const int label=caretKey.section(u':',1).toInt();
    int rowIndex=-1;
    for(int r=0;r<ix.rows.size();++r) if(keyWord(ix.rows[r].type)==word && ix.rows[r].label==label) rowIndex=r;
    if(rowIndex<0) { inspectorText->clear(); return; }
    const auto &row=ix.rows[rowIndex];
    const bool dark=scheme==Theme::Scheme::Dark;
    const QString dim=dark?"#8a93a0":"#6b7380", ok=dark?"#62c07a":"#2e8b47", bad=dark?"#f0605a":"#c62828";
    QStringList rows;
    auto add=[&](const QString &caption,const QString &value) {
        rows<<QString("<tr><td style='color:%1;padding-right:12px'>%2</td><td>%3</td></tr>").arg(dim,caption,value);
    };
    auto usedBy=[&](SymbolKind owner) {
        QStringList out;
        for(const auto &r:ix.rows) {
            if(r.type!=owner) continue;
            for(int ref:r.refs) if(qAbs(ref)==label) out<<QString("%1 %2 as %3").arg(keyWord(owner)).arg(r.label).arg(ref<0?"−":"+");
        }
        return out.isEmpty()?QStringLiteral("none"):out.join(", ");
    };
    if(row.type==SymbolKind::Face) {
        QStringList chips; for(int ref:row.refs) chips<<signedText(ref);
        add("Edge loop",chips.join("  "));
        const LoopResult loop=faceLoop(ix,rowIndex);
        add("Vertices",chainText(loop.vertices)+(loop.closed?QString(" <span style='color:%1'>✓ closed</span>").arg(ok):
                                                 QString(" <span style='color:%1'>✗ %2</span>").arg(bad,loop.why.toHtmlEscaped())));
        add("Bodies",usedBy(SymbolKind::Body));
        reverseButton->setVisible(true);
    } else if(row.type==SymbolKind::Edge) {
        const auto ends=verticesOfEdge(ix,rowIndex);
        if(ends.size()==2) add("Ends",QString("%1 → %2").arg(ends[0]).arg(ends[1]));
        add("Faces",usedBy(SymbolKind::Face));
    } else if(row.type==SymbolKind::Vertex) {
        add("Row",docs[i].editor->lineText(row.line).trimmed().toHtmlEscaped());
        add("Edges",usedBy(SymbolKind::Edge));
    } else if(row.type==SymbolKind::Body) {
        QStringList faces; for(int ref:row.refs) faces<<signedText(ref);
        add("Faces",faces.join("  "));
        QString why;
        add("Closure",bodyCloses(ix,rowIndex,&why)?QString("<span style='color:%1'>✓ closed</span>").arg(ok):why.toHtmlEscaped());
    }
    add("Attributes",row.attributes.isEmpty()?QStringLiteral("none"):row.attributes.join(" ").toHtmlEscaped());
    const QString session=!inSync(i)?QStringLiteral("text differs from the session; Apply to bind"):
                          sessionDetail?sessionDetail(caretKey):QString();
    if(!session.isEmpty()) add("Session",session.toHtmlEscaped());
    exploreButton->setEnabled(inSync(i));
    exploreButton->setToolTip(inSync(i)?QString("Select this element in the Explore viewport"):
                              QString("The text differs from the session; Apply (F5) to bind it first"));
    QString title=word; title[0]=title[0].toUpper();
    inspectorText->setText(QString("<b>%1 %2</b> <span style='color:%3'>· line %4</span><table cellspacing='0' cellpadding='2' style='margin-top:6px'>%5</table>")
                               .arg(title).arg(label).arg(dim).arg(row.line+1).arg(rows.join(QString())));
}

}
