#include "learn/learnwindow.h"
#include "actions.h"
#include "appsettings.h"
#include "help/controlhelp.h"
#include "help/controllocator.h"
#include "learn/learndetail.h"
#include "learn/learnpages.h"
#include "learn/learnresults.h"
#include "learn/link.h"
#include "learn/progress.h"
#include "responsive.h"
#include "theme.h"

#include <QAction>
#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QScrollArea>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace Learn {

namespace {
constexpr int pageRole = Qt::UserRole;
const QString geometryKey = QStringLiteral("learn/geometry");
}

LearnWindow::LearnWindow(QWidget *parent) : QDialog(parent)
{
    setObjectName("learnWindow");
    setWindowTitle("Learn");
    setWindowIcon(Theme::icon("graduation-cap"));
    setModal(false);
    setMinimumSize(760, 520);
    resize(1080, 720);

    auto root = new QVBoxLayout(this);
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(8);
    search_ = new QLineEdit;
    search_->setObjectName("learnSearch");
    search_->setAccessibleName("Search tutorials and help");
    search_->setPlaceholderText("What do you want to do?");
    search_->setClearButtonEnabled(true);
    Theme::themed(search_->addAction(QIcon(), QLineEdit::LeadingPosition), "search");
    root->addWidget(search_);

    auto body = new QHBoxLayout;
    body->setSpacing(8);
    rail_ = new QListWidget;
    rail_->setObjectName("learnRail");
    rail_->setAccessibleName("Learn pages");
    rail_->setIconSize(QSize(18, 18));
    rail_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    pages_ = new QStackedWidget;
    pages_->setObjectName("learnPages");
    const auto choose = [this](const QString &id) {
        if (const Entry *entry = bundled().find(id)) showEntry(*entry);
    };
    for (const auto &page : pages()) {
        auto item = new QListWidgetItem(page.title);
        item->setData(pageRole, page.id);
        item->setData(Qt::AccessibleTextRole, page.title);
        rail_->addItem(item);

        auto w = new QWidget;
        auto column = new QVBoxLayout(w);
        column->setContentsMargins(8, 2, 8, 8);
        auto title = new QLabel(page.title);
        QFont f = title->font();
        f.setBold(true);
        f.setPointSizeF(f.pointSizeF() * 1.45);
        title->setFont(f);
        column->addWidget(title);
        auto note = new QLabel(page.note);
        note->setWordWrap(true);
        column->addWidget(note);
        const auto scrolled = [column](QWidget *contents) {
            auto scroll = new QScrollArea;
            scroll->setObjectName(contents->objectName() + "Scroll");
            Responsive::makeVerticalScroll(scroll);
            scroll->setFocusPolicy(Qt::NoFocus);   // its cards take the focus, and it follows them
            scroll->setWidget(contents);
            column->addWidget(scroll, 1);
        };
        if (page.id == "home") {
            home_ = new HomePage;
            home_->chosen = choose;
            home_->resume = [this](const QString &id) {
                if (const Entry *entry = bundled().find(id); entry && startLesson) startLesson(*entry, true);
            };
            home_->showPage = [this](const QString &to) { showPage(to); };
            scrolled(home_);
        } else if (page.id == "topics") {
            topics_ = new TopicsPage(bundled());
            topics_->chosen = choose;
            scrolled(topics_);
        } else if (page.id == "fix") {
            fix_ = new FixPage(bundled());
            fix_->chosen = choose;
            scrolled(fix_);
        } else if (page.id == "mine") {
            mine_ = new MinePage;
            mine_->chosen = [this](const Entry &entry) { showEntry(entry); };
            scrolled(mine_);
        } else {   // Tools and Problems
            auto catalog = new CatalogPage(page.id == "tools" ? "tool" : "problem");
            catalog->chosen = choose;
            catalog->findControl = [this] { search_->setFocus(); };
            catalogs_ << catalog;
            column->addWidget(catalog, 1);
        }
        pages_->addWidget(w);
    }
    connect(rail_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0) return;
        pages_->setCurrentIndex(row);
        search_->clear();
        showId({});
    });
    // The page already chosen: back to it from the details or the results.
    connect(rail_, &QListWidget::itemClicked, this, [this] {
        search_->clear();
        if (details_) showId({});
    });
    results_ = new SearchResults;
    results_->chosen = [this](const Match &match) { openResult(match); };
    results_->hide();
    search_->installEventFilter(this);
    connect(search_, &QLineEdit::textChanged, this, [this] {
        if (searching()) results_->setText(search_->text());
        showId({});
    });
    detail_ = new DetailPane;
    detail_->start = [this](const Entry &entry, bool resume) { if (startLesson) startLesson(entry, resume); };
    detail_->chosen = choose;
    detail_->back = [this] { closeDetail(); };
    detail_->hide();
    guide_ = new GuidePane;
    guide_->showWhere = [this](const QString &id) {
        if (const auto *control = Help::find(id); control && showWhere) showWhere(*control);
    };
    guide_->related = [this](const QString &id) { if (const auto *control = Help::find(id)) showGuide(*control); };
    guide_->openManual = [this](const QString &url) { openUrl(QUrl(url)); };
    guide_->chosen = choose;
    guide_->back = detail_->back;
    guide_->hide();
    side_ = detail_;
    rail_->setCurrentRow(0);
    connect(&progress(), &Progress::changed, this, [this] { if (isVisible()) refreshPages(); });
    body->addWidget(rail_);
    body->addWidget(pages_, 1);
    body->addWidget(results_, 1);
    body->addWidget(detail_);
    body->addWidget(guide_);
    root->addLayout(body, 1);

    placed_ = restoreGeometry(appSettings().value(geometryKey).toByteArray());
    fitRail();
    recolour();
}

LearnWindow::~LearnWindow()
{
    // Closing the application destroys an open window without a hide event here.
    if (isVisible()) saveGeometryNow();
}

QString LearnWindow::currentPage() const
{
    const auto item = rail_->currentItem();
    return item ? item->data(pageRole).toString() : QString();
}

void LearnWindow::open(const QString &page, const QString &id)
{
    // Esc gives focus back to where it was. Without an active window (a
    // window shown but not activated) the main window still knows its own.
    QWidget *focus = QApplication::focusWidget();
    if (!focus && parentWidget()) focus = parentWidget()->focusWidget();
    if (focus && focus->window() != this) returnFocus_ = focus;

    if (!isVisible()) refreshPages();   // progress may have changed since it was hidden
    QString wanted = page;
    if (page.isEmpty() && !id.isEmpty()) {
        wanted = pageOf(id);
        for (const auto &own : mine_->entries()) if (own.id == id) wanted = "mine";
    }
    if (!page.isEmpty() || !id.isEmpty()) search_->clear();
    else if (!isVisible() && searching()) results_->setText(search_->text());   // an agent may have come or gone
    showPage(wanted);
    if (!id.isEmpty() || !wanted.isEmpty()) showId(id);

    if (!isVisible() && !placed_) {
        // A move before the first show keeps QDialog from placing the window itself.
        if (auto *owner = parentWidget()) move(owner->frameGeometry().center() - QPoint(width() / 2, height() / 2));
        placed_ = true;
    }
    if (isMinimized()) showNormal();
    show();
    raise();
    activateWindow();
    if (details_) side_->mainButton()->setFocus();
    else {
        search_->setFocus();
        search_->selectAll();   // typing asks something new
    }
}

bool LearnWindow::searching() const { return !search_->text().trimmed().isEmpty(); }

void LearnWindow::openResult(const Match &match)
{
    if (match.kind == Match::Tutorial) {
        if (const Entry *entry = bundled().find(match.id)) showEntry(*entry);
    } else if (match.kind == Match::Control) {
        if (const auto *control = Help::find(match.id)) showGuide(*control);
    } else {
        QUrl url = QUrl::fromLocalFile(QDir(results_->manual().directory()).filePath(match.id.section('#', 0, 0)));
        url.setFragment(match.id.section('#', 1));
        openUrl(url);
    }
}

void LearnWindow::openUrl(const QUrl &url)
{
    if (openManual) openManual(url);
    else QDesktopServices::openUrl(url);
}

bool LearnWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == search_ && event->type() == QEvent::KeyPress && searching()) {
        const auto key = static_cast<QKeyEvent *>(event);
        if (!(key->modifiers() & ~Qt::KeypadModifier) && results_->isVisible() && results_->handleKey(key->key())) return true;
    }
    return QDialog::eventFilter(watched, event);
}

void LearnWindow::keyPressEvent(QKeyEvent *event)
{
    // The first Esc ends the search, the next one closes the window.
    if (event->matches(QKeySequence::Cancel) && !search_->text().isEmpty()) {
        search_->clear();
        search_->setFocus();
        return;
    }
    QDialog::keyPressEvent(event);
}

void LearnWindow::showPage(const QString &page)
{
    for (int i = 0; i < pages().size(); ++i)
        if (pages()[i].id == page) rail_->setCurrentRow(i);
}

void LearnWindow::showId(const QString &id)
{
    if (const Entry *e = bundled().find(id)) return showEntry(*e);
    for (const auto &own : mine_->entries())
        if (own.id == id) return showEntry(Entry(own));
    if (const auto *control = Help::find(id)) return showGuide(*control);
    id_ = id;
    details_ = false;
    fitDetail();
}

void LearnWindow::showEntry(const Entry &entry)
{
    const Entry shown = entry;   // the page may drop its own while this runs
    detail_->setEntry(shown);
    showSide(detail_, shown.id);
}

void LearnWindow::showGuide(const Help::Entry &control)
{
    auto guide = quickGuide(control, bundled());
    // The catalog's text names the panel; a control that is built knows its exact place.
    if (const auto at = Help::locate(parentWidget(), {}, control.id); at.widget && at.where.contains(" > ")) guide.place = at.where;
    ActionSpec spec;
    spec.manualFile = guide.manual.section('#', 0, 0);
    spec.manualAnchor = guide.manual.section('#', 1);
    guide_->setGuide(guide, guide.manual.isEmpty() ? QString() : Actions::manualUrl(spec, Actions::documentationRoot()));
    showSide(guide_, control.id);
}

void LearnWindow::showSide(SidePane *pane, const QString &id)
{
    if (auto *focus = focusWidget(); focus && pages_->isAncestorOf(focus)) chosenFrom_ = focus;
    side_ = pane;
    id_ = id;
    details_ = true;
    fitDetail();
    pane->mainButton()->setFocus();
}

void LearnWindow::closeDetail()
{
    showId({});
    if (searching()) search_->setFocus();
    else if (chosenFrom_ && chosenFrom_->isVisible()) chosenFrom_->setFocus();
    else rail_->setFocus();
}

void LearnWindow::fitDetail()
{
    const bool beside = width() >= DetailBeside;
    side_->setMinimumWidth(beside ? DetailWidth : 0);
    side_->setMaximumWidth(beside ? DetailWidth : QWIDGETSIZE_MAX);
    const int row = qMax(0, rail_->currentRow());
    side_->setBack(beside ? QString("Close") : searching() ? QString("Back to results") : "Back to " + pages()[row].title);
    // The one to show first, so the row is never empty.
    if (details_) side_->show();
    const bool page = beside || !details_;
    (searching() ? static_cast<QWidget *>(pages_) : results_)->hide();
    (searching() ? static_cast<QWidget *>(results_) : pages_)->setVisible(page);
    if (!details_) side_->hide();
    (side_ == guide_ ? static_cast<QWidget *>(detail_) : guide_)->hide();
}

void LearnWindow::refreshPages()
{
    home_->refresh();
    for (auto page : std::as_const(catalogs_)) page->refresh();
    topics_->refresh();
    fix_->refresh();
    mine_->refresh();
    if (!details_) return;
    if (side_ == guide_) return guide_->refresh();
    if (detail_->entry().origin == Origin::Bundled) return detail_->refresh();
    // The user's own file may have changed or gone.
    for (const auto &own : mine_->entries())
        if (own.id == id_) return detail_->setEntry(own);
    showId({});
}

void LearnWindow::fitRail()
{
    compact_ = width() < CompactBelow;
    for (int i = 0; i < rail_->count(); ++i) {
        rail_->item(i)->setText(compact_ ? QString() : pages()[i].title);
        rail_->item(i)->setToolTip(compact_ ? pages()[i].title : QString());
    }
    rail_->setFixedWidth(compact_ ? 44 : 188);
}

void LearnWindow::recolour()
{
    setWindowIcon(Theme::icon("graduation-cap"));
    const QColor selected = Theme::readableOn(palette().color(QPalette::Highlight));
    for (int i = 0; i < rail_->count(); ++i) {
        QIcon icon = Theme::icon(pages()[i].icon);
        const QIcon on = Theme::icon(pages()[i].icon, selected);
        for (int scale : {1, 2, 3}) icon.addPixmap(on.pixmap(rail_->iconSize() * scale, 1.0), QIcon::Selected);
        rail_->item(i)->setIcon(icon);
    }
}

void LearnWindow::changeEvent(QEvent *event)
{
    QDialog::changeEvent(event);
    if (event->type() == QEvent::PaletteChange && rail_) recolour();
}

void LearnWindow::resizeEvent(QResizeEvent *event)
{
    QDialog::resizeEvent(event);
    if ((width() < CompactBelow) != compact_) fitRail();
    fitDetail();
}

void LearnWindow::saveGeometryNow()
{
    auto settings = appSettings();
    settings.setValue(geometryKey, saveGeometry());
}

void LearnWindow::hideEvent(QHideEvent *event)
{
    // A spontaneous hide is the system's (minimize), not a close.
    if (!event->spontaneous()) {
        saveGeometryNow();
        if (auto w = returnFocus_.data(); w && w->isVisible()) {
            w->window()->activateWindow();
            w->setFocus();
        }
        returnFocus_.clear();
    }
    QDialog::hideEvent(event);
}

} // namespace Learn
