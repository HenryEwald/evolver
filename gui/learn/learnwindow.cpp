#include "learn/learnwindow.h"
#include "appsettings.h"
#include "help/controlhelp.h"
#include "learn/learndetail.h"
#include "learn/learnpages.h"
#include "learn/link.h"
#include "learn/progress.h"
#include "responsive.h"
#include "theme.h"

#include <QAction>
#include <QApplication>
#include <QHBoxLayout>
#include <QHideEvent>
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
        auto subject = new QLabel;
        subject->setWordWrap(true);
        subject->setTextFormat(Qt::PlainText);
        subject->hide();
        column->addWidget(subject);
        subject_.insert(page.id, subject);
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
        showId({});
    });
    // The page already chosen: back to it from a tutorial's details.
    connect(rail_, &QListWidget::itemClicked, this, [this] { if (details_) showId({}); });
    detail_ = new DetailPane;
    detail_->start = [this](const Entry &entry, bool resume) { if (startLesson) startLesson(entry, resume); };
    detail_->chosen = choose;
    detail_->back = [this] { closeDetail(); };
    detail_->hide();
    rail_->setCurrentRow(0);
    connect(&progress(), &Progress::changed, this, [this] { if (isVisible()) refreshPages(); });
    body->addWidget(rail_);
    body->addWidget(pages_, 1);
    body->addWidget(detail_);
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
    if (details_) detail_->mainButton()->setFocus();
    else search_->setFocus();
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
    id_ = id;
    details_ = false;
    fitDetail();
    QString text;
    if (const auto *h = Help::find(id)) text = h->title + "\n" + h->what;
    for (auto it = subject_.cbegin(); it != subject_.cend(); ++it) {
        const bool here = !text.isEmpty() && it.key() == currentPage();
        it.value()->setText(here ? text : QString());
        it.value()->setVisible(here);
    }
}

void LearnWindow::showEntry(const Entry &entry)
{
    const Entry shown = entry;   // the page may drop its own while this runs
    QWidget *focus = focusWidget();
    showId({});
    if (focus && pages_->isAncestorOf(focus)) chosenFrom_ = focus;
    id_ = shown.id;
    detail_->setEntry(shown);
    details_ = true;
    fitDetail();
    detail_->mainButton()->setFocus();
}

void LearnWindow::closeDetail()
{
    showId({});
    if (chosenFrom_ && chosenFrom_->isVisible()) chosenFrom_->setFocus();
    else rail_->setFocus();
}

void LearnWindow::fitDetail()
{
    const bool beside = width() >= DetailBeside;
    detail_->setMinimumWidth(beside ? DetailWidth : 0);
    detail_->setMaximumWidth(beside ? DetailWidth : QWIDGETSIZE_MAX);
    const int row = qMax(0, rail_->currentRow());
    detail_->setBack(beside ? QString("Close") : "Back to " + pages()[row].title);
    // The one to show first, so the row is never empty.
    if (details_) detail_->show();
    pages_->setVisible(beside || !details_);
    if (!details_) detail_->hide();
}

void LearnWindow::refreshPages()
{
    home_->refresh();
    for (auto page : std::as_const(catalogs_)) page->refresh();
    topics_->refresh();
    fix_->refresh();
    mine_->refresh();
    if (!details_) return;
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
