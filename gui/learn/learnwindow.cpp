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
#include "manualbrowser.h"
#include <QDir>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QScrollArea>
#include <QPainter>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

namespace Learn {

namespace {
constexpr int pageRole = Qt::UserRole, countRole = Qt::UserRole + 1, captionRole = Qt::UserRole + 2;
const QString geometryKey = QStringLiteral("learn/geometry");

// A page's icon, name and count. The chosen one has a soft fill and an accent
// bar, so the bar and not the colour alone marks it.
class RailRow : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    static constexpr int Row = 28, Caption = 24;

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &index) const override
    {
        return QSize(20, Row + (index.data(captionRole).toString().isEmpty() ? 0 : Caption));
    }
    void paint(QPainter *g, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const auto &t = Theme::tokens(Theme::current());
        const QRect row = option.rect.adjusted(0, option.rect.height() - Row, 0, 0);
        const bool compact = index.data().toString().isEmpty(), on = option.state & QStyle::State_Selected;
        const int size = option.decorationSize.width();
        g->save();
        g->setFont(option.font);
        if (const QString caption = index.data(captionRole).toString(); !caption.isEmpty()) {
            g->setPen(t.mutedText);
            g->drawText(option.rect.adjusted(9, 0, 0, -Row), Qt::AlignVCenter | Qt::AlignLeft, caption);
        }
        if (on) {
            g->fillRect(row, Theme::selectedFill(Theme::current()));
            g->fillRect(QRect(row.topLeft(), QSize(3, row.height())), t.accent);
        } else if (option.state & QStyle::State_MouseOver) g->fillRect(row, t.raised);
        const QRect icon(compact ? row.center().x() - size / 2 : row.x() + 11, row.y() + (Row - size) / 2, size, size);
        index.data(Qt::DecorationRole).value<QIcon>().paint(g, icon);
        const QRect text = row.adjusted(11 + size + 8, 0, -9, 0);
        g->setPen(t.text);
        g->drawText(text, Qt::AlignVCenter | Qt::AlignLeft, index.data().toString());
        if (const int count = index.data(countRole).toInt(); count && !compact) {
            g->setPen(on ? t.text : t.mutedText);
            g->drawText(text, Qt::AlignVCenter | Qt::AlignRight, QString::number(count));
        }
        if (on && option.state & QStyle::State_HasFocus) {
            g->setPen(t.accent);
            g->drawRect(row.adjusted(0, 0, -1, -1));
        }
        g->restore();
    }
};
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
    search_->setPlaceholderText(QString::fromUtf8("What do you want to do? Try “hessian” or “contact angle”"));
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
    rail_->setFrameShape(QFrame::NoFrame);
    rail_->setMouseTracking(true);
    rail_->setItemDelegate(new RailRow(rail_));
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
        note->setProperty("mutedNote", true);
        column->addWidget(note);
        const auto scrolled = [column](auto *contents) {
            auto scroll = new QScrollArea;
            scroll->setObjectName(contents->objectName() + "Scroll");
            Responsive::makeVerticalScroll(scroll);
            scroll->setFocusPolicy(Qt::NoFocus);   // its cards take the focus, and it follows them
            scroll->setWidget(contents);
            column->addWidget(scroll, 1);
            return contents;
        };
        // A page is built when it is first shown; together they would delay the
        // first opening. The shell connects My tutorials before that.
        std::function<void()> build;
        if (page.id == "home") build = [this, choose, scrolled] {
            home_ = scrolled(new HomePage);
            home_->chosen = choose;
            home_->resume = [this](const QString &id) {
                if (const Entry *entry = bundled().find(id); entry && startLesson) startLesson(*entry, true, {});
            };
            home_->showPage = [this](const QString &to) { showPage(to); };
            home_->refresh();
        };
        else if (page.id == "topics") build = [this, choose, scrolled] {
            topics_ = scrolled(new TopicsPage(bundled()));
            topics_->chosen = choose;
            topics_->refresh();
        };
        else if (page.id == "fix") build = [this, choose, scrolled] {
            fix_ = scrolled(new FixPage(bundled()));
            fix_->chosen = choose;
            fix_->refresh();
        };
        else if (page.id == "mine") {
            mine_ = scrolled(new MinePage);
            mine_->chosen = [this](const Entry &entry) { showEntry(entry); };
        } else build = [this, choose, column, id = page.id] {   // Tools and Problems
            auto catalog = new CatalogPage(id == "tools" ? "tool" : "problem");
            catalog->chosen = choose;
            catalog->findControl = [this] { search_->setFocus(); };
            catalogs_ << catalog;
            column->addWidget(catalog, 1);
            catalog->refresh();
        };
        builders_ << build;
        pages_->addWidget(w);
    }
    connect(rail_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0) return;
        buildPage(row);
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
    detail_->start = [this](const Entry &entry, bool resume, const QString &runsOn) { if (startLesson) startLesson(entry, resume, runsOn); };
    detail_->copy = [this](const Entry &entry) { if (copyLesson) copyLesson(entry); };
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
    if (rail_->currentRow() < 0) rail_->setCurrentRow(0);   // the first opening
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
        ActionSpec spec;
        spec.manualFile = match.id.section('#', 0, 0);
        spec.manualAnchor = match.id.section('#', 1);
        openUrl(QUrl(Actions::manualUrl(spec, results_->manual().directory())));
    }
}

void LearnWindow::openUrl(const QUrl &url)
{
    if (openManual) openManual(url);
    else ManualBrowser::open(url);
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

void LearnWindow::buildPage(int row)
{
    const auto build = std::exchange(builders_[row], nullptr);
    if (!build) return;
    build();
    // Qt puts the new controls at the end of the window; Tab goes to them from the rail.
    QList<QWidget *> controls;
    for (auto w = rail_->nextInFocusChain(); w != rail_; w = w->nextInFocusChain())
        if (w->focusPolicy() & Qt::TabFocus && !w->focusProxy() && pages_->widget(row)->isAncestorOf(w)) controls << w;
    QWidget *last = rail_;
    for (auto w : std::as_const(controls)) {
        setTabOrder(last, w);
        last = w;
    }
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
    // Those not built yet refresh when they are.
    if (home_) home_->refresh();
    for (auto page : std::as_const(catalogs_)) page->refresh();
    if (topics_) topics_->refresh();
    if (fix_) fix_->refresh();
    mine_->refresh();
    countRail();
    if (!details_) return;
    if (side_ == guide_) return guide_->refresh();
    if (detail_->entry().origin == Origin::Bundled) return detail_->refresh();
    // The user's own file may have changed or gone.
    for (const auto &own : mine_->entries())
        if (own.id == id_) return detail_->setEntry(own);
    showId({});
}

void LearnWindow::countRail()
{
    for (int i = 0; i < rail_->count(); ++i) {
        const QString &page = pages()[i].id;
        rail_->item(i)->setData(countRole, page == "home" ? 0 : page == "mine" ? int(mine_->entries().size()) : countOn(page));
    }
}

void LearnWindow::fitRail()
{
    compact_ = width() < CompactBelow;
    for (int i = 0; i < rail_->count(); ++i) {
        rail_->item(i)->setText(compact_ ? QString() : pages()[i].title);
        rail_->item(i)->setData(captionRole, !compact_ && pages()[i].id == "mine" ? QString("Yours") : QString());
        rail_->item(i)->setToolTip(compact_ ? pages()[i].title : QString());
    }
    rail_->setFixedWidth(compact_ ? 44 : 188);
}

void LearnWindow::recolour()
{
    setWindowIcon(Theme::icon("graduation-cap"));
    for (int i = 0; i < rail_->count(); ++i) rail_->item(i)->setIcon(Theme::icon(pages()[i].icon));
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
