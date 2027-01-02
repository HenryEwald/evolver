#include "manualbrowser.h"
#include "actions.h"
#include "appsettings.h"
#include "ide/manualindex.h"

#include <QApplication>
#include <QAction>
#include <QComboBox>
#include <QTextBlock>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollBar>
#include <QShortcut>
#include <QSplitter>
#include <QTextBrowser>
#include <QTreeWidget>

namespace {
const QString homePage="portfolio.htm";
const QString guidePage=Ide::ManualIndex::GuideFile;

// Only bundled pages and their illustrations. Apply the same boundary to
// embedded resources, which never emit anchorClicked.
class Reader : public QTextBrowser {
public:
    const QString root=QFileInfo(Actions::documentationRoot()).canonicalFilePath();
    const QString guide=[this] {
        ActionSpec spec;
        spec.manualFile=guidePage;
        return QFileInfo(Actions::manualPath(spec,root)).canonicalFilePath();
    }();

    QUrl address(const QString &key) const {
        const auto file=key.section('#',0,0);
        auto url=QUrl::fromLocalFile(file==guidePage?guide:QDir(root).filePath(file));
        if(key.contains('#')) url.setFragment(key.section('#',1));
        return url;
    }

    QString path(const QUrl &url,bool image=false) const {
        if(!url.isLocalFile() || !url.host().isEmpty() || root.isEmpty()) return {};
        const QFileInfo f(url.toLocalFile());
        const QString file=f.canonicalFilePath();
        if(file.isEmpty() || !f.isFile()) return {};
        const auto ext=f.suffix().toLower();
        const auto dir=QFileInfo(file).absolutePath();
        if(image) {
            if(dir!=root && (guide.isEmpty() || dir!=QFileInfo(guide).absolutePath()+"/user-guide-images")) return {};
            if(ext=="gif" || ext=="png" || ext=="jpg" || ext=="jpeg") return file;
        } else if(file==guide || (dir==root && (ext=="htm" || ext=="html"))) return file;
        return {};
    }

    QVariant loadResource(int type,const QUrl &url) override {
        const bool image=type==QTextDocument::ImageResource;
        if(!image && type!=QTextDocument::HtmlResource) return {};
        QFile file(path(url,image));
        if(file.fileName().isEmpty() || !file.open(QIODevice::ReadOnly)) return {};
        const auto data=file.readAll();
        if(image) return data;
        auto html=data.isValidUtf8()?QString::fromUtf8(data):QString::fromLatin1(data);
        // Windows checkouts and packages carry CRLF pages. Qt would read each line end in <pre> as two.
        html.replace("\r\n","\n");
        // In a package the guide and doc/ are siblings.
        if(file.fileName()==guide && QFileInfo(guide).absolutePath()==QFileInfo(root).absolutePath())
            html.replace("href=\"../doc/","href=\"doc/");
        // Keep adjacent empty legacy anchors distinct (e.g. go and g).
        html.replace("></a>",">&#8203;</a>",Qt::CaseInsensitive);
        return html;
    }
};

class Library : public QDialog {
    Reader *page=new Reader;
    QTreeWidget *tree=new QTreeWidget;
    QLineEdit *query=new QLineEdit;
    QLineEdit *findText=new QLineEdit;
    QLabel *location=new QLabel;
    QLabel *preview=new QLabel;
    QComboBox *outline=new QComboBox;
    QComboBox *recent=new QComboBox;
    QString outlinedFile;
    QPushButton *save=nullptr;
    QStringList saved=appSettings().value("manual/bookmarks").toStringList();
    Ide::ManualIndex index;
    QString current;

    void updateOutline(const QUrl &url) {
        if(outlinedFile!=url.toLocalFile()) {
            outlinedFile=url.toLocalFile();
            outline->clear();
            // Legacy pages put empty named anchors immediately before headings.
            // Follow only destinations the rendered document actually retained.
            QString anchor;
            for(auto block=page->document()->begin();block.isValid();block=block.next()) {
                const int level=block.blockFormat().headingLevel();
                // An illustration immediately after a heading can share its text block.
                const auto title=block.text().remove(QChar(0x200b)).remove(QChar::ObjectReplacementCharacter).simplified();
                if(level || title.isEmpty()) {
                    for(auto it=block.begin();!it.atEnd();++it) {
                        const auto names=it.fragment().charFormat().anchorNames();
                        if(!names.isEmpty()) anchor=names.last();
                    }
                    if(level && !title.isEmpty() && !anchor.isEmpty())
                        outline->addItem(title,anchor);
                }
                if(!title.isEmpty()) anchor.clear();
            }
            outline->setVisible(outline->count()>0);
        }
        outline->setCurrentIndex(outline->findData(url.fragment()));
    }

    void populate() {
        preview->hide();
        tree->clear();
        auto group=[this](const QString &title) {
            auto item=new QTreeWidgetItem(tree,{title});
            auto font=item->font(0);
            font.setBold(true);
            item->setFont(0,font);
            item->setExpanded(true);
            return item;
        };
        auto link=[](QTreeWidgetItem *section,const QString &title,const QString &key) {
            auto item=new QTreeWidgetItem(section,{title});
            item->setData(0,Qt::UserRole,key);
            item->setToolTip(0,key);
        };
        auto q=query->text().trimmed();
        if(!q.isEmpty()) {
            if(!index.size() && !page->root.isEmpty()) index=Ide::ManualIndex::loadWithGuide(page->root);
            auto results=group("Topics");
            // The shared keyword index folds case. Single-letter commands
            // have different meanings in each case, so check the page itself.
            bool letter=false;
            if(q.size()==1 && q.front().isLetter()) {
                QFile file(page->path(page->address("single.htm")));
                letter=file.open(QIODevice::ReadOnly) && file.readAll().contains("name=\""+q.toUtf8()+"\"");
                if(letter) link(results,q+"   /   single","single.htm#"+q);
            }
            for(int rank=0;rank<3;++rank) for(const auto &t:index.all()) {
                const int match=t.anchor==q?0:
                    t.anchor.contains(q,Qt::CaseInsensitive) || t.title.contains(q,Qt::CaseInsensitive)?1:
                    t.text.contains(q,Qt::CaseInsensitive)?2:3;
                if(match!=rank || (letter && t.file=="single.htm" && t.anchor==q)) continue;
                link(results,t.anchor+"   /   "+QFileInfo(t.file).baseName(),t.file+"#"+t.anchor);
                results->child(results->childCount()-1)->setToolTip(0,t.text.left(240));
            }
            results->setText(0,QString("%1 topics").arg(results->childCount()));
            if(results->childCount()) tree->setCurrentItem(results->child(0));
            return;
        }
        if(!saved.isEmpty()) {
            auto bookmarks=group("Bookmarks");
            for(const auto &s:saved) link(bookmarks,s.section('/',-1),s);
        }
        auto start=group("Learn by doing");
        link(start,"Field guide",homePage);
        link(start,"Cube  /  Relax & refine","labs.htm#cube-lab");
        link(start,"Rings  /  Stability","labs.htm#rings-lab");
        link(start,"Newton  /  Accuracy","labs.htm#newton-lab");
        link(start,"Tutorial collection","tutorial.htm");
        link(start,"Desktop user guide",guidePage);
        auto model=group("Build a model");
        link(model,"Build a tetrahedron","construction.htm#tetrahedron");
        link(model,"Check orientation","construction.htm#signed-volume");
        link(model,"Planes & rings","construction.htm#sliding-plane");
        link(model,"Measure a footprint","construction.htm#footprint");
        link(model,"Reporting or energy?","physics.htm#quantity-pair");
        link(model,"Wetting & gravity","physics.htm#wall-work");
        link(model,"Datafile structure","datafile.htm");
        link(model,"Vertices, edges & facets","elements.htm");
        link(model,"Constraints","constrnt.htm");
        link(model,"Energies","energies.htm");
        link(model,"Named quantities","quants.htm");
        auto solve=group("Evolve & inspect");
        link(solve,"Iteration & step size","iterate.htm");
        link(solve,"Mesh operations","labs.htm#mesh-tools");
        link(solve,"Curvature & stability","physics.htm#shape-check");
        link(solve,"Push a saddle both ways","modes.htm#two-pushes");
        link(solve,"Compare bending methods","bending.htm#sphere-test");
        link(solve,"Hessian & eigenmodes","eigentut.htm");
        link(solve,"Graphics","graphics.htm");
        auto tools=group("Command reference");
        link(tools,"Single letters","single.htm");
        link(tools,"Commands","commands.htm");
        link(tools,"Toggles","toggle.htm");
        link(tools,"Expressions","syntax.htm");
        link(tools,"Debugging","debugging.htm");
        auto all=group("All pages");
        all->setExpanded(false);
        if(!page->root.isEmpty()) for(const auto &file:QDir(page->root).entryList({"*.htm","*.html"},QDir::Files))
            link(all,file,file);
    }

    void find(bool previous) {
        if(findText->text().isEmpty()) return;
        const auto flags=previous?QTextDocument::FindBackward:QTextDocument::FindFlags();
        if(page->find(findText->text(),flags)) { location->setText(current); return; }
        const auto old=page->textCursor();
        page->moveCursor(previous?QTextCursor::End:QTextCursor::Start);
        if(!page->find(findText->text(),flags)) {
            page->setTextCursor(old);
            location->setText("No match on this page");
        } else location->setText("Wrapped   /   "+current);
    }

public:
    explicit Library(QWidget *owner):QDialog(owner) {
        setObjectName("manualLibrary");
        setWindowTitle("Manual library  |  Surface Evolver");
        resize(1050,740);
        auto layout=new QVBoxLayout(this);
        auto bar=new QHBoxLayout;
        layout->addLayout(bar);
        auto button=[this,bar](const QString &name,auto fn) {
            auto b=new QPushButton(name);
            b->setAutoDefault(false);
            connect(b,&QPushButton::clicked,this,fn);
            bar->addWidget(b);
            return b;
        };
        auto back=button("Back",[this]{page->backward();});
        auto forward=button("Forward",[this]{page->forward();});
        back->setEnabled(false);
        forward->setEnabled(false);
        connect(page,&QTextBrowser::backwardAvailable,back,&QPushButton::setEnabled);
        connect(page,&QTextBrowser::forwardAvailable,forward,&QPushButton::setEnabled);
        button("Home",[this]{query->clear(); visit(page->address(homePage));});
        save=button("Bookmark",[this]{
            if(!saved.removeAll(current)) saved.prepend(current);
            appSettings().setValue("manual/bookmarks",saved);
            save->setChecked(saved.contains(current));
            populate();
        });
        save->setCheckable(true);
        save->setEnabled(false);
        bar->addStretch();
        findText->setObjectName("manualFind");
        findText->setPlaceholderText("Find on page   Ctrl+F");
        findText->setClearButtonEnabled(true);
        bar->addWidget(findText);
        connect(findText,&QLineEdit::returnPressed,this,[this]{find(false);});
        button("Previous",[this]{find(true);});
        button("Next",[this]{find(false);});
        button("A-",[this]{page->zoomOut();})->setAccessibleName("Zoom out");
        button("A+",[this]{page->zoomIn();})->setAccessibleName("Zoom in");
        new QShortcut(QKeySequence::FindNext,this,[this]{find(false);});
        new QShortcut(QKeySequence::FindPrevious,this,[this]{find(true);});
        new QShortcut(QKeySequence::ZoomIn,this,[this]{page->zoomIn();});
        new QShortcut(QKeySequence::ZoomOut,this,[this]{page->zoomOut();});
        new QShortcut(QKeySequence::Find,this,[this]{findText->setFocus();findText->selectAll();});
        new QShortcut(QKeySequence("Ctrl+K"),this,[this]{query->setFocus();query->selectAll();});
        auto split=new QSplitter;
        layout->addWidget(split,1);
        auto side=new QWidget;
        auto column=new QVBoxLayout(side);
        column->setContentsMargins(0,0,4,0);
        query->setObjectName("manualSearch");
        query->setPlaceholderText("Search topics   Ctrl+K");
        query->setClearButtonEnabled(true);
        column->addWidget(query);
        column->addWidget(tree);
        preview->setObjectName("manualPreview");
        preview->setTextFormat(Qt::PlainText);
        preview->setWordWrap(true);
        preview->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        column->addWidget(preview);
        connect(tree,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem *item){
            const auto text=item && item->parent()?item->toolTip(0):QString();
            preview->setText(text);
            preview->setVisible(!query->text().trimmed().isEmpty() && !text.isEmpty());
        });
        tree->setHeaderHidden(true);
        tree->setIndentation(14);
        tree->setAccessibleName("Manual topics");
        tree->setStyleSheet("QTreeWidget::item { padding: 5px 1px; }");
        connect(query,&QLineEdit::textChanged,this,[this]{populate();});
        auto choose=[this](QTreeWidgetItem *item) {
            if(!item) return;
            auto key=item->data(0,Qt::UserRole).toString();
            if(!key.isEmpty()) visit(page->address(key));
        };
        connect(tree,&QTreeWidget::itemClicked,this,choose);
        connect(tree,&QTreeWidget::itemActivated,this,choose);
        connect(query,&QLineEdit::returnPressed,this,[this,choose]{choose(tree->currentItem());});
        split->addWidget(side);
        auto article=new QWidget;
        auto reading=new QVBoxLayout(article);
        reading->setContentsMargins(0,0,0,0);
        outline->setObjectName("manualOutline");
        outline->setAccessibleName("On this page");
        outline->setPlaceholderText("On this page");
        outline->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        auto topics=new QHBoxLayout;
        reading->addLayout(topics);
        topics->addWidget(outline,2);
        recent->setObjectName("manualRecent");
        recent->setAccessibleName("Recently viewed topics");
        recent->setPlaceholderText("Recently viewed");
        recent->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        recent->setMinimumContentsLength(15);
        topics->addWidget(recent,1);
        connect(recent,&QComboBox::activated,this,[this](int row){
            const auto target=recent->itemData(row).toUrl();
            if(target.isValid()) visit(target);
            recent->setCurrentIndex(-1);
        });
        auto select=new QPushButton("Select example");
        select->setObjectName("manualSelect");
        select->setAutoDefault(false);
        select->setToolTip("Click inside a formatted example, then select it for Ctrl+C");
        select->setEnabled(false);
        topics->addWidget(select);
        connect(page,&QTextBrowser::cursorPositionChanged,this,[this,select]{
            select->setEnabled(page->textCursor().blockFormat().nonBreakableLines());
        });
        connect(select,&QPushButton::clicked,this,[this]{
            // Qt imports each line of a preformatted example as a separate block.
            auto first=page->textCursor().block(),last=first;
            if(!first.blockFormat().nonBreakableLines()) return;
            while(first.previous().isValid() && first.previous().blockFormat().nonBreakableLines())
                first=first.previous();
            while(last.next().isValid() && last.next().blockFormat().nonBreakableLines())
                last=last.next();
            QTextCursor cursor(first);
            cursor.setPosition(last.position()+last.length()-1,QTextCursor::KeepAnchor);
            page->setTextCursor(cursor);
            page->setFocus();
            location->setText("Example selected. Press Ctrl+C to copy.");
        });
        reading->addWidget(page,1);
        connect(outline,&QComboBox::activated,this,[this](int row){
            auto target=page->source();
            target.setFragment(outline->itemData(row).toString());
            visit(target);
        });
        split->addWidget(article);
        split->setSizes({265,760});
        split->setCollapsible(1,false);
        layout->addWidget(location);
        location->setTextFormat(Qt::PlainText);
        location->setTextInteractionFlags(Qt::TextSelectableByMouse);
        page->setOpenLinks(false);
        page->setStyleSheet("QTextBrowser { background:#fcfaf5; color:#203449; border:1px solid #bccaca; }");
        page->document()->setDocumentMargin(26);
        page->document()->setDefaultStyleSheet(
            "body { color:#203449; } h1 { color:#133e52; } h2,h3 { color:#08695f; } "
            "a { color:#006a83; } pre,code { background-color:#e4efee; color:#163b4d; }");
        connect(page,&QTextBrowser::anchorClicked,this,[this](const QUrl &url){visit(page->source().resolved(url));});
        connect(page,&QTextBrowser::sourceChanged,this,[this,select](const QUrl &url){
            // Same-page jumps can leave the previous example selected offscreen.
            const int y=page->verticalScrollBar()->value();
            page->setTextCursor(page->cursorForPosition(QPoint(0,0)));
            page->verticalScrollBar()->setValue(y);
            select->setEnabled(page->textCursor().blockFormat().nonBreakableLines());
            current=page->path(url)==page->guide?guidePage:url.fileName();
            if(url.hasFragment()) current+="#"+url.fragment();
            location->setText(current);
            updateOutline(url);
            const int old=recent->findData(url);
            if(old>=0) recent->removeItem(old);
            const auto label=outline->currentText();
            recent->insertItem(0,label.isEmpty()?current:label,url);
            recent->setItemData(0,current,Qt::ToolTipRole);
            if(recent->count()>12) recent->removeItem(12);
            recent->setCurrentIndex(-1);
            save->setEnabled(true);
            save->setChecked(saved.contains(current));
        });
        populate();
        if(owner) move(owner->mapToGlobal(QPoint(24,24)));
    }

    bool visit(const QUrl &url) {
        auto target=url.isEmpty()?page->address(homePage):url;
        // Original manual mastheads link to the author's web copy.
        if(target.host()=="www.susqu.edu" &&
           (target.path()=="/facstaff/b/brakke/evolver/evolver.htm" ||
            target.path()=="/brakke/evolver/evolver.htm"))
            target=page->address("evolver.htm");
        if(page->path(target).isEmpty()) {
            location->setText("Unavailable in the offline manual. Choose a local topic.");
            return false;
        }
        page->setSource(target);
        location->setText(current);
        return true;
    }
};
}

bool ManualBrowser::open(const QUrl &url)
{
    // A modal form blocks its parent windows. Give it a child reader so
    // users can consult the manual without losing their form entries.
    static QPointer<Library> main;
    auto modal=QApplication::activeModalWidget();
    Library *window=main;
    if(modal) {
        window=nullptr;
        for(auto child:modal->children()) if(auto library=dynamic_cast<Library *>(child)) window=library;
        if(!window) window=new Library(modal);
    } else if(!window) {
        auto owner=QApplication::activeWindow();
        for(auto w:QApplication::topLevelWidgets())
            if(w->inherits("QMainWindow") && w->findChild<QAction *>("manualLibraryAction")) owner=w;
        main=window=new Library(owner);
    }
    const bool ok=window->visit(url);
    if(window->isMinimized()) window->showNormal();
    else window->show();
    window->raise();
    window->activateWindow();
    return ok;
}

void ManualBrowser::bind(QLabel *label)
{
    label->setOpenExternalLinks(false);
    QObject::connect(label,&QLabel::linkActivated,label,[](const QString &url){open(QUrl(url));});
}
