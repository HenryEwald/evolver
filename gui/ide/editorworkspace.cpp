// Editor workspace (D-238): see editorworkspace.h. Task 8 builds the layout
// of plan section 5.1 with its object names; panels whose card comes later
// show a one-line placeholder and their ribbon buttons are disabled with the
// card that delivers them.
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileDialog>
#include <QFileSystemModel>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QSaveFile>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

namespace Ide {
namespace {
struct RibbonItem { const char *id, *title, *icon; int task; };
struct RibbonGroupDef { const char *name; QVector<RibbonItem> items; };

const QVector<RibbonGroupDef> &ribbonGroups()
{
    static const QVector<RibbonGroupDef> groups{
        {"File",{{"new","New","ev-document",0},{"open","Open","folder-open",0},{"save","Save","save",0},
                 {"save_all","Save all","ev-save",0}}},
        {"Edit",{{"undo","Undo","ev-undo",0},{"redo","Redo","ev-redo",0},{"format","Format","layout-dashboard",25},
                 {"renumber","Renumber","refresh-cw",21},{"comment","Comment","pen-line",0}}},
        {"Navigate",{{"find","Find","search",20},{"replace","Replace","copy",20},{"symbol","Symbol","focus",19},
                     {"element","Element","box",19},{"back","Back","rotate-ccw",18},{"forward","Fwd","rotate-cw",18}}},
        {"Insert",{{"snippet","Snippet","ev-library",14},{"constraint","Constraint","ev-constraint",14},
                   {"quantity","Quantity","ev-parameter",14},{"elements","Elements","ev-mesh",14}}},
        {"Run",{{"validate","Validate","ev-checks",24},{"apply","Apply","ev-apply",27},{"run_procedure","Run proc","play",27},
                {"run_selection","Run sel.","step-forward",27},{"stop","Stop","ev-stop",27}}},
        {"View",{{"split","Split","grid-2x2",32},{"minimap","Minimap","layers",32},{"hints","Hints","info",12},
                 {"settings","Settings","settings-2",32}}},
    };
    return groups;
}

QLabel *placeholder(const QString &name,const QString &text)
{
    auto label=new QLabel(text); label->setObjectName(name);
    label->setAlignment(Qt::AlignCenter); label->setWordWrap(true); label->setEnabled(false);
    label->setMargin(12);
    return label;
}

QLabel *panelHeader(const QString &text)
{
    auto label=new QLabel(text.toUpper());
    label->setStyleSheet("QLabel { font-size: 10.5px; font-weight: 600; letter-spacing: 1px; padding: 6px 10px 2px 10px; }");
    return label;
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

EditorWorkspace::EditorWorkspace(QWidget *parent) : QWidget(parent)
{
    setObjectName("ideWorkspace");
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
        Theme::themed(b,icon); b->setIconSize(QSize(20,20)); b->setAutoRaise(true); b->setCheckable(name=="Files");
        b->setChecked(name=="Files"); bar->addWidget(b);
    }
    bar->addStretch();
    row->addWidget(activity);
    auto split=new QSplitter(Qt::Horizontal); split->setObjectName("ideSplit");
    split->addWidget(buildSide()); split->addWidget(buildCentre()); split->addWidget(buildRight());
    split->setStretchFactor(0,0); split->setStretchFactor(1,1); split->setStretchFactor(2,0);
    split->setSizes({262,1000,330});
    const auto saved=QSettings().value("ide/layout").toByteArray();
    if(!saved.isEmpty()) split->restoreState(saved);
    connect(split,&QSplitter::splitterMoved,this,[split] { QSettings().setValue("ide/layout",split->saveState()); });
    row->addWidget(split,1);
    outer->addLayout(row,1);
    outer->addWidget(buildStatus());
    connect(qApp,&QApplication::applicationStateChanged,this,[this](Qt::ApplicationState s) {
        if(s==Qt::ApplicationActive && isVisible()) checkDisk();
    });
    refreshStatus();
}

EditorWorkspace::~EditorWorkspace()=default;

void EditorWorkspace::buildRibbon()
{
    ribbonWidget=new QWidget; ribbonWidget->setObjectName("ribbonPage_Editor");
    // The ribbon never sets the window width: narrow windows clip its right end.
    ribbonWidget->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    auto row=new QHBoxLayout(ribbonWidget); row->setContentsMargins(6,2,6,2); row->setSpacing(0);
    for(const auto &group:ribbonGroups()) {
        auto box=new QWidget; box->setObjectName(QString("ribbonGroup_Editor_")+group.name);
        auto column=new QVBoxLayout(box); column->setContentsMargins(4,0,4,0); column->setSpacing(0);
        auto buttons=new QHBoxLayout; buttons->setSpacing(2);
        for(const auto &item:group.items) {
            auto b=new QToolButton; const QString id=QString("editor.")+item.id;
            QString name=id; name.replace('.','_'); b->setObjectName("ribbon_"+name);
            b->setText(item.title); Theme::themed(b,item.icon); b->setIconSize(QSize(20,20));
            b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon); b->setAutoRaise(true);
            b->setStyleSheet("QToolButton { font-size: 11px; padding: 1px 2px; }"); b->ensurePolished();
            b->setMinimumWidth(qMax(40,QFontMetrics(b->font()).horizontalAdvance(b->text())+10));
            if(item.task) { b->setEnabled(false); b->setToolTip(QString("%1 arrives in Task %2").arg(item.title).arg(item.task)); }
            else b->setToolTip(item.title);
            connect(b,&QToolButton::clicked,this,[this,id] { ribbonAction(id); });
            ribbonButtons.insert(id,b); buttons->addWidget(b);
        }
        column->addLayout(buttons);
        auto label=new QLabel(QString(group.name).toUpper()); label->setAlignment(Qt::AlignHCenter);
        label->setStyleSheet("QLabel { font-size: 10px; font-weight: 600; }"); label->setEnabled(false);
        column->addWidget(label);
        row->addWidget(box);
        if(&group!=&ribbonGroups().last()) {
            auto line=new QFrame; line->setFrameShape(QFrame::VLine); line->setFrameShadow(QFrame::Plain);
            line->setEnabled(false); row->addWidget(line);
        }
    }
    row->addStretch();
}

QWidget *EditorWorkspace::buildSide()
{
    auto side=new QSplitter(Qt::Vertical); side->setObjectName("ideSide");
    auto project=new QWidget; auto pl=new QVBoxLayout(project); pl->setContentsMargins(0,0,0,0); pl->setSpacing(0);
    pl->addWidget(panelHeader("Project"));
    projectModel=new QFileSystemModel(this);
    projectModel->setNameFilters({"*.fe","*.cmd","*.txt"}); projectModel->setNameFilterDisables(false);
    projectTree=new QTreeView; projectTree->setObjectName("ideProjectTree"); projectTree->setModel(projectModel);
    for(int c=1;c<4;++c) projectTree->hideColumn(c);
    projectTree->header()->hide(); projectTree->setFrameShape(QFrame::NoFrame);
    connect(projectTree,&QTreeView::activated,this,[this](const QModelIndex &index) {
        const QString path=projectModel->filePath(index);
        if(QFileInfo(path).isFile()) { QString why; if(!openFile(path,&why) && statusMessage) statusMessage(why); }
    });
    pl->addWidget(projectTree);
    side->addWidget(project);
    auto outlineBox=new QWidget; auto ol=new QVBoxLayout(outlineBox); ol->setContentsMargins(0,0,0,0); ol->setSpacing(0);
    ol->addWidget(panelHeader("Outline"));
    outline=new QTreeView; outline->setObjectName("ideOutline"); outline->setHeaderHidden(true);
    outline->setFrameShape(QFrame::NoFrame);
    ol->addWidget(outline);
    ol->addWidget(placeholder("ideOutlinePlaceholder","The datafile outline arrives in Task 12."));
    side->addWidget(outlineBox);
    auto marks=new QWidget; auto ml=new QVBoxLayout(marks); ml->setContentsMargins(0,0,0,0); ml->setSpacing(0);
    ml->addWidget(panelHeader("Bookmarks"));
    bookmarks=new QListWidget; bookmarks->setObjectName("ideBookmarks"); bookmarks->setFrameShape(QFrame::NoFrame);
    ml->addWidget(bookmarks);
    side->addWidget(marks);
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
    el->addWidget(tabs);
    breadcrumbs=new QWidget; breadcrumbs->setObjectName("ideBreadcrumbs");
    auto bl=new QHBoxLayout(breadcrumbs); bl->setContentsMargins(10,3,10,3);
    crumbText=new QLabel; crumbText->setObjectName("ideBreadcrumbText");
    crumbShape=new QLabel; crumbShape->setObjectName("ideBreadcrumbShape"); crumbShape->setEnabled(false);
    bl->addWidget(crumbText); bl->addStretch(); bl->addWidget(crumbShape);
    el->addWidget(breadcrumbs);
    pages=new QStackedWidget; pages->setObjectName("ideEditors");
    pages->addWidget(placeholder("ideEmpty","Open a datafile (.fe) or script (.cmd), or start a new one."));
    el->addWidget(pages,1);
    centre->addWidget(editors);
    bottom=new QTabWidget; bottom->setObjectName("ideBottom"); bottom->setDocumentMode(true);
    bottom->addTab(placeholder("ideProblems","Problems arrive in Tasks 23 and 24."),"Problems");
    bottom->addTab(placeholder("ideReferences","References arrive in Task 18."),"References");
    bottom->addTab(placeholder("ideEngineOutput","Preview engine output arrives in Task 24."),"Engine output");
    bottom->addTab(placeholder("ideSearch","Project search arrives in Task 20."),"Search");
    bottom->addTab(placeholder("ideConsole","The session console arrives in Task 27."),"Console");
    centre->addWidget(bottom);
    centre->setStretchFactor(0,1); centre->setSizes({760,196});
    connect(tabs,&QTabBar::currentChanged,this,[this](int index) {
        pages->setCurrentIndex(index<0?0:index+1); refreshStatus(); checkDisk();
    });
    connect(tabs,&QTabBar::tabCloseRequested,this,[this](int index) { closeDocument(index); });
    return centre;
}

QWidget *EditorWorkspace::buildRight()
{
    auto right=new QSplitter(Qt::Vertical); right->setObjectName("ideRight");
    right->addWidget(placeholder("idePreview","The model preview arrives in Task 29."));
    right->addWidget(placeholder("ideInspector","The element inspector arrives in Task 29."));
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
    projectTree->setRootIndex(index);
}

void EditorWorkspace::rememberRecent(const QString &path)
{
    QStringList recent=QSettings().value("ide/recent").toStringList();
    recent.removeAll(path); recent.prepend(path); while(recent.size()>12) recent.removeLast();
    QSettings().setValue("ide/recent",recent);
}

bool EditorWorkspace::confirm(const QString &question)
{
    if(askYesNo) return askYesNo(question);
    return QMessageBox::question(this,"Editor",question,QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes;
}

int EditorWorkspace::indexOfPath(const QString &path) const
{
    const QString canonical=QFileInfo(path).canonicalFilePath();
    for(int i=0;i<docs.size();++i)
        if(!docs[i].untitled && QFileInfo(docs[i].state.path).canonicalFilePath()==canonical) return i;
    return -1;
}

bool EditorWorkspace::openFile(const QString &path,QString *why)
{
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
    docs.append(doc);
    pages->addWidget(editor);
    const int index=tabs->addTab(QString());
    refreshTitle(index);
    connect(editor,&QsciScintilla::modificationChanged,this,[this,editor](bool) {
        for(int i=0;i<docs.size();++i) if(docs[i].editor==editor) refreshTitle(i);
    });
    connect(editor,&QsciScintilla::cursorPositionChanged,this,[this](int,int) { refreshStatus(); });
    connect(editor,&QsciScintilla::textChanged,this,[this,editor] {
        for(auto &d:docs) if(d.editor==editor) ++d.state.revision;
    });
    tabs->setCurrentIndex(index);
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
    auto &d=docs[index];
    const QString text=d.editor->text();
    const QByteArray bytes=d.state.toBytes(text);
    QSaveFile file(path);
    if(!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit()) {
        if(why) *why="Not saved: "+file.errorString(); return false;
    }
    d.state.path=QFileInfo(path).absoluteFilePath(); d.untitled=false;
    d.state.markSaved(text); d.state.diskStamp=QFileInfo(path).lastModified();
    d.editor->setModified(false); d.editor->setSavedText(text);
    rememberRecent(d.state.path); refreshTitle(index); refreshStatus();
    if(statusMessage) statusMessage("Saved "+QFileInfo(path).fileName());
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

bool EditorWorkspace::closeDocument(int index)
{
    if(index<0 || index>=docs.size()) return false;
    auto &d=docs[index];
    if(d.editor->isModified() && (d.editor->length()>0 || !d.untitled)) {
        const QString name=d.untitled?d.title:QFileInfo(d.state.path).fileName();
        if(!confirm(name+" has changes that are not saved. Close it and discard them?")) return false;
    }
    FeEditor *editor=d.editor;
    docs.removeAt(index);
    tabs->removeTab(index);
    pages->removeWidget(editor); editor->deleteLater();
    pages->setCurrentIndex(tabs->currentIndex()<0?0:tabs->currentIndex()+1);
    refreshStatus();
    return true;
}

bool EditorWorkspace::confirmCloseAll()
{
    const auto names=unsavedNames();
    return names.isEmpty() || confirm("These Editor documents have changes that are not saved: "+names.join(", ")+
                                      ". Discard them?");
}

void EditorWorkspace::checkDisk()
{
    const int index=currentIndex();
    if(index<0 || docs[index].untitled) return;
    auto &d=docs[index];
    const QFileInfo info(d.state.path);
    if(!info.exists() || info.lastModified()==d.state.diskStamp) return;
    QFile file(d.state.path); if(!file.open(QIODevice::ReadOnly)) return;
    const QByteArray bytes=file.readAll();
    d.state.diskStamp=info.lastModified();
    if(DocumentState::sha256(bytes)==d.state.savedSha256) return;
    if(!confirm(info.fileName()+" changed on disk. Reload it?"+
                (d.editor->isModified()?" Your unsaved changes in the Editor will be lost.":""))) return;
    const QString path=d.state.path;
    d.state=DocumentState::fromBytes(bytes,path); d.state.diskStamp=info.lastModified();
    d.editor->setText(d.state.text()); d.editor->setSavedText(d.state.text()); d.editor->setModified(false);
    refreshTitle(index);
}

void EditorWorkspace::applyTheme(Theme::Scheme scheme)
{
    for(auto &d:docs) d.editor->applyTheme(scheme);
}

void EditorWorkspace::refreshStatus()
{
    const int index=currentIndex();
    auto set=[&](const QString &name,const QString &text) { if(auto l=status.value(name)) l->setText(text); };
    if(index<0) {
        for(auto l:std::as_const(status)) l->clear();
        crumbText->setText({}); crumbShape->setText({});
        set("ideStatusSession","No document");
        return;
    }
    const auto &d=docs[index];
    int line=0,col=0; d.editor->getCursorPosition(&line,&col);
    const auto lexed=d.editor->styler()->lexedLine(line);
    const Region region=lexed.sectionLine?lexed.end.region:d.editor->styler()->stateBefore(line).region;
    const QString name=d.untitled?d.title:QFileInfo(d.state.path).fileName();
    set("ideStatusProblems",QString::fromUtf8("✖ 0  ⚠ 0  ⓘ 0"));
    set("ideStatusPosition",QString("Ln %1, Col %2").arg(line+1).arg(col+1));
    set("ideStatusContext",regionName(region));
    set("ideStatusPreview","Preview: not run");
    set("ideStatusSession","Session: not applied");
    set("ideStatusIndent","Spaces: 4");
    set("ideStatusEncoding",d.state.encodingName());
    set("ideStatusNewline",d.state.newlineName());
    set("ideStatusLanguage",d.editor->styler()->isScript()?"Evolver script":"Evolver datafile");
    // file › section › element (Task 12 adds the token and the sibling menus).
    static const QHash<Region,QString> singular{{Region::Vertices,"vertex"},{Region::Edges,"edge"},
                                                {Region::Faces,"face"},{Region::Bodies,"body"}};
    const QString sep=QString::fromUtf8("  ›  ");
    crumbText->setText(name+sep+regionName(region)+
                       (lexed.rowStart?sep+singular.value(region)+" "+QString::number(lexed.label):QString()));
}

void EditorWorkspace::ribbonAction(const QString &id)
{
    FeEditor *editor=currentEditor();
    QString why;
    if(id=="editor.new") newDocument();
    else if(id=="editor.open") {
        const QString path=QFileDialog::getOpenFileName(this,"Open in Editor",QString(),"Evolver files (*.fe *.cmd);;All files (*)");
        if(!path.isEmpty() && !openFile(path,&why) && statusMessage) statusMessage(why);
    } else if(id=="editor.save" && editor) {
        if(!save(currentIndex(),&why) && statusMessage) statusMessage(why);
    } else if(id=="editor.save_all") { if(!saveAll(&why) && statusMessage) statusMessage(why); }
    else if(id=="editor.undo" && editor) editor->undo();
    else if(id=="editor.redo" && editor) editor->redo();
    else if(id=="editor.comment" && editor) editor->toggleLineComment();
}

}
