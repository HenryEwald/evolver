#include "actions.h"
#include "appsettings.h"
#include "manualbrowser.h"
#include "verify_workspacecommon.h"
#include <QDir>
#include <QComboBox>
#include <QLabel>
#include <QFile>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QTextBrowser>
#include <QTextDocumentFragment>
#include <QTreeWidget>

int verifyManualBrowser(Shell &shell,Engine &,const QString &directory)
{
    QDir().mkpath(directory);
    QFile out(directory+"/checks.txt");
    if(!out.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&out);
    bool ok=true;
    auto check=[&](bool pass,const QString &what) {
        log<<(pass?"PASS ":"FAIL ")<<what<<"\n";
        ok=ok && pass;
    };
    auto action=shell.findChild<QAction *>("manualLibraryAction");
    if(action) action->trigger();
    QApplication::processEvents();
    auto window=shell.findChild<QDialog *>("manualLibrary");
    check(window && window->isVisible(),"Help opens internal reader");
    if(!window) return 1;
    auto page=window->findChild<QTextBrowser *>();
    auto query=window->findChild<QLineEdit *>("manualSearch");
    if(!page || !query) return 1;
    check(page->toPlainText().contains("From a mesh"),"field guide rendered");
    auto illustration=[&](const QString &file) {
        const auto image=page->document()->resource(QTextDocument::ImageResource,page->source().resolved(QUrl(file)));
        return !image.toByteArray().isEmpty() || !image.value<QImage>().isNull() || !image.value<QPixmap>().isNull();
    };
    window->grab().save(directory+"/home.png");
    page->anchorClicked(QUrl("physics.htm#quantity-pair"));
    auto select=window->findChild<QPushButton *>("manualSelect");
    auto recent=window->findChild<QComboBox *>("manualRecent");
    if(!select || !recent) return 1;
    check(page->find("print footprint.value") && select->isEnabled(),"formatted example available");
    select->click();
    check(page->textCursor().selection().toPlainText()=="print footprint.value\nprint total_area\nprint total_energy",
          "select just one command block for copying");
    page->anchorClicked(QUrl("#wall-work"));
    QApplication::processEvents();
    check(illustration("mound-wetting.png") && illustration("mound-gravity.png"),"both drop diagrams available locally");
    check(recent->itemText(0).endsWith("Contact angle"),"heading labels exclude inline image markers");
    window->grab().save(directory+"/wetting.png");
    check(!select->isEnabled() && recent->itemData(1).toUrl().fragment()=="quantity-pair",
          "article text outside examples and previous section remembered");
    recent->activated(1);
    check(page->source().fragment()=="quantity-pair" && recent->count()==3,"recent topic reopens without duplicates");
    window->grab().save(directory+"/quantities.png");
    auto outline=window->findChild<QComboBox *>("manualOutline");
    auto preview=window->findChild<QLabel *>("manualPreview");
    if(!outline || !preview) return 1;
    query->setText("tetrahedron");
    check(preview->isVisible() && preview->text().contains("tetrahedron",Qt::CaseInsensitive),"search previews selected topic");
    query->returnPressed();
    query->clear();
    check(!preview->isVisible() && page->source().fileName()=="construction.htm","open construction and clear preview");
    check(illustration("corner-walk.png") && illustration("learn-home.png") && illustration("learn-refine.png"),
          "construction diagram and Learn screenshots available locally");
    window->grab().save(directory+"/construction.png");
    auto jump=[&](const QString &anchor) {
        const int row=outline->findData(anchor);
        if(row<0 || !outline->isVisible()) return false;
        outline->activated(row);
        QApplication::processEvents();
        return page->source().fragment()==anchor && page->verticalScrollBar()->value()>0;
    };
    check(jump("signed-volume"),"outline jumps to heading id");
    window->grab().save(directory+"/orientation.png");
    page->anchorClicked(QUrl("elements.htm"));
    check(jump("facets"),"outline jumps to legacy named anchor");
    page->backward();
    page->backward();
    check(page->source().fileName()=="construction.htm" && outline->currentData()=="signed-volume","back restores outline");
    page->anchorClicked(QUrl("#practice"));
    QApplication::processEvents();
    window->grab().save(directory+"/practice.png");
    page->anchorClicked(QUrl("labs.htm#cube-lab"));
    QApplication::processEvents();
    check(page->toPlainText().contains("5.11249"),"relative link to worked example");
    check(illustration("cubebare.gif"),"local illustration");
    window->grab().save(directory+"/cube.png");
    auto field=window->findChild<QLineEdit *>("manualFind");
    if(!field) return 1;
    field->setText("sphere");
    field->returnPressed();
    check(page->textCursor().selectedText()=="sphere","find on page");
    const auto size=page->font().pointSizeF();
    for(auto b:window->findChildren<QPushButton *>()) if(b->text()=="A+") b->click();
    check(page->font().pointSizeF()>size,"zoom increases type size");
    query->setText("g");
    query->returnPressed();
    check(page->source().fragment()=="g","lowercase search preserves command case");
    const int lower=page->verticalScrollBar()->value();
    page->anchorClicked(QUrl("#G"));
    check(lower>0 && page->verticalScrollBar()->value()<lower,"g and G scroll to different sections");
    page->backward();
    check(page->source().fragment()=="g","back restores anchor");
    page->forward();
    check(page->source().fragment()=="G","forward restores anchor");
    const auto prior=page->source();
    page->anchorClicked(QUrl("https://example.org/"));
    page->anchorClicked(QUrl("../README.md"));
    check(page->source()==prior,"external and non-manual links stay closed");
    page->anchorClicked(QUrl("http://www.susqu.edu/brakke/evolver/evolver.htm"));
    check(page->source().isLocalFile() && page->source().fileName()=="evolver.htm","legacy masthead opens bundled page");
    query->setText("rings-lab");
    query->returnPressed();
    check(page->source().fragment()=="rings-lab" && page->verticalScrollBar()->value()>0,"search jumps to experiment");
    for(auto b:window->findChildren<QPushButton *>()) if(b->text()=="Bookmark") b->click();
    check(appSettings().value("manual/bookmarks").toStringList().contains("labs.htm#rings-lab"),"portable bookmark");
    query->clear();
    ActionSpec guide;
    guide.manualFile="../gui/user-guide.html";
    guide.manualAnchor="editor";
    check(ManualBrowser::open(QUrl(Actions::manualUrl(guide,Actions::documentationRoot())))
        && page->source().fileName()=="user-guide.html" && page->verticalScrollBar()->value()>0,"desktop guide section");
    auto tree=window->findChild<QTreeWidget *>();
    const auto links=tree->findItems("labs.htm#rings-lab",Qt::MatchExactly|Qt::MatchRecursive);
    if(!links.isEmpty()) tree->itemClicked(links.first(),0);
    check(page->source().fragment()=="rings-lab","saved section reopens from sidebar");
    page->anchorClicked(QUrl("flux.htm#wall-section"));
    check(illustration("wall-sections.png") && page->toPlainText().contains("gravity"),"wall sections available offline");
    page->anchorClicked(QUrl("modes.htm#two-pushes"));
    QApplication::processEvents();
    check(outline->currentData()=="two-pushes" && illustration("neck-profile.png")
          && page->toPlainText().contains("7.10498376"),"Learn saddle and both perturbations");
    window->grab().save(directory+"/modes.png");
    page->anchorClicked(QUrl("bending.htm#sphere-test"));
    check(page->find("quantity bend info_only") && select->isEnabled(),"bending declarations available for copying");
    select->click();
    check(page->textCursor().selection().toPlainText().endsWith("star_perp_sq_mean_curvature global"),
          "both methods selected without solver steps");
    page->anchorClicked(QUrl("onset.htm#release-volume"));
    check(page->find("unset body target") && select->isEnabled(),"volume release is selectable text");
    check(jump("pressure-turn") && illustration("pressure-turn.png")
          && page->toPlainText().contains("0.048033"),"pressure continuation and sign change");
    window->grab().save(directory+"/onset.png");
    check(jump("drop-limit"),"Learn hanging drop comparison");
    window->close();
    ActionForm form(*Actions::find("session.logfile"),&shell,&shell);
    form.setModal(true);
    form.move(shell.pos());
    form.show();
    QApplication::processEvents();
    if(auto button=form.findChild<QPushButton *>("manualButton")) button->click();
    auto child=form.findChild<QTextBrowser *>();
    check(child && child->isVisible() && child->source().fragment()==Actions::find("session.logfile")->manualAnchor,
          "modal form opens usable child reader");
    return ok?0:1;
}
