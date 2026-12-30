// D-297 Task 48: sharing, importing and deleting tutorials (see share.h).
#include "learn/share.h"

#include "atomicwrite.h"
#include "learn/learncard.h"
#include "learn/learnwindow.h"
#include "learn/levelbadge.h"
#include "learn/library.h"
#include "learn/maker.h"
#include "learn/package.h"
#include "shell.h"
#include "testwritepolicy.h"
#include "theme.h"
#include "tutorial/player.h"

#include <QApplication>
#include <QDialog>
#include <QDir>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QMimeData>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <memory>

namespace Learn {

namespace {

constexpr int Width = 480;

// A shared file's own words are in these labels, so none of them is rich text.
QLabel *line(const QString &text, const QString &name = {}, bool muted = false)
{
    auto label = new QLabel(text);
    label->setObjectName(name);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    if (muted) label->setProperty("mutedNote", true);
    return label;
}

QString size(qint64 bytes) { return QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat); }
QString counted(qsizetype n, const QString &what) { return QString("%1 %2%3").arg(n).arg(what, n == 1 ? "" : "s"); }

QString titleOf(const Draft &draft)
{
    const QString title = draft.lesson().value("title").toString().simplified();
    return title.isEmpty() ? QString("Untitled") : title;
}

struct Sheet {
    QDialog *dialog;
    QVBoxLayout *column;
};

Sheet newSheet(QWidget *parent, const QString &name, const QString &title)
{
    auto dialog = new QDialog(parent);
    dialog->setObjectName(name);
    dialog->setWindowTitle(title);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setMinimumWidth(Width);
    auto column = new QVBoxLayout(dialog);
    column->setContentsMargins(16, 14, 16, 14);
    column->setSpacing(10);
    return {dialog, column};
}

// Title, summary, level, steps and minutes, then each file with its size.
void describe(const Sheet &s, const Draft &draft)
{
    auto title = line(titleOf(draft), "tutorialSheetTitle");
    title->setStyleSheet("font-weight: bold;");
    s.column->addWidget(title);
    const auto lesson = draft.lesson();
    if (const QString summary = lesson.value("summary").toString().trimmed(); !summary.isEmpty())
        s.column->addWidget(line(summary.left(400), "tutorialSheetSummary"));
    auto row = new QHBoxLayout;
    row->setSpacing(10);
    if (const QString level = lesson.value("level").toString(); levelNumber(level)) row->addWidget(new LevelBadge(level));
    QStringList facts{counted(draft.stepCount(), "step")};
    if (const int minutes = lesson.value("minutes").toInt(); minutes > 0) facts << QString("%1 min").arg(minutes);
    row->addWidget(line(facts.join(", "), "tutorialSheetFacts"), 1);
    s.column->addLayout(row);

    const auto files = usedFiles(draft);
    s.column->addWidget(line(files.isEmpty() ? QString("It has no files.") : "It has " + counted(files.size(), "file") + ":", {}, true));
    if (files.isEmpty()) return;
    auto list = new QListWidget;
    list->setObjectName("tutorialSheetFiles");
    list->setAccessibleName("Files");
    Theme::frameFocus(list);
    list->setSelectionMode(QAbstractItemView::NoSelection);
    for (auto it = files.cbegin(); it != files.cend(); ++it) list->addItem(it.key() + "   " + size(it->size()));
    const int rows = int(qBound(qsizetype(1), qsizetype(files.size()), qsizetype(7)));
    list->setFixedHeight(rows * qMax(list->sizeHintForRow(0), list->fontMetrics().height() + 4) + 2 * list->frameWidth() + 6);
    s.column->addWidget(list);
}

void warn(const Sheet &s, const QString &intro, const QStringList &reasons)
{
    if (reasons.isEmpty()) return;
    auto row = new QHBoxLayout;
    row->setSpacing(8);
    auto sign = new QToolButton;   // for its icon, which follows the theme
    sign->setAutoRaise(true);
    sign->setFocusPolicy(Qt::NoFocus);
    sign->setAttribute(Qt::WA_TransparentForMouseEvents);
    sign->setAccessibleName("Warning");
    Theme::themed(sign, "triangle-alert");
    row->addWidget(sign, 0, Qt::AlignTop);
    QStringList shown = reasons.mid(0, 8);
    if (reasons.size() > shown.size()) shown << QString("and %1 more").arg(reasons.size() - shown.size());
    for (auto &r : shown) r = r.simplified().left(300);
    row->addWidget(line(intro + "\n" + shown.join('\n'), "tutorialSheetWarnings"), 1);
    s.column->addLayout(row);
}

QPushButton *button(QHBoxLayout *row, const QString &name, const QString &text, const QString &role, const QString &icon = {})
{
    auto b = new EnterButton(text);
    b->setObjectName(name);
    Theme::setRole(b, role, icon);
    row->addWidget(b);
    return b;
}

QString sharedFile(const QMimeData *mime)
{
    if (!mime || !mime->hasUrls() || mime->urls().size() != 1 || !mime->urls().first().isLocalFile()) return {};
    const QString path = mime->urls().first().toLocalFile();
    return Share::isShared(path) && QFileInfo(path).isFile() ? path : QString();
}

} // namespace

Share &Share::of(Shell &shell)
{
    if (auto found = shell.findChild<QObject *>("learnShare", Qt::FindDirectChildrenOnly)) return *static_cast<Share *>(found);
    return *new Share(shell);
}

Share::Share(Shell &shell) : QObject(&shell), shell_(shell)
{
    setObjectName("learnShare");
    // Before the views' own filters: a tutorial can be dropped on any of them.
    shell.setAcceptDrops(true);
    qApp->installEventFilter(this);
}

bool Share::isShared(const QString &path) { return !QFileInfo(path).suffix().compare("evtutorial", Qt::CaseInsensitive); }

bool Share::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() != QEvent::DragEnter && event->type() != QEvent::DragMove && event->type() != QEvent::Drop) return false;
    auto widget = qobject_cast<QWidget *>(watched);
    if (!widget || (widget->window() != &shell_ && widget->window() != shell_.learnWindow)) return false;
    auto drop = static_cast<QDropEvent *>(event);
    const QString path = sharedFile(drop->mimeData());
    if (path.isEmpty() || !(drop->possibleActions() & Qt::CopyAction)) return false;
    if (sheet_ || QApplication::activeModalWidget()) return false;
    drop->setDropAction(Qt::CopyAction);
    drop->accept();
    // In a later turn: the program the file comes from waits for the drop to end.
    if (event->type() == QEvent::Drop) QTimer::singleShot(0, this, [this, path] { import(path); });
    return true;
}

QWidget *Share::over() const
{
    return shell_.learnWindow && shell_.learnWindow->isVisible() ? static_cast<QWidget *>(shell_.learnWindow) : &shell_;
}

void Share::show(QDialog *sheet)
{
    if (sheet_) sheet_->close();
    sheet_ = sheet;
    sheet->open();
}

void Share::refused(const QString &title, const QString &intro, const QStringList &reasons)
{
    const auto s = newSheet(over(), "tutorialRefused", title);
    warn(s, intro, reasons);
    auto row = new QHBoxLayout;
    row->addStretch();
    auto close = button(row, "tutorialSheetCancel", "Close", "command");
    connect(close, &QPushButton::clicked, s.dialog, &QDialog::reject);
    s.column->addLayout(row);
    show(s.dialog);
}

// ---- Share -------------------------------------------------------------------

void Share::share(const Entry &entry)
{
    Draft draft;
    QString why;
    if (!draft.fromLesson(entry.path, &why)) return refused("Share tutorial", "The tutorial could not be read:", {why});
    share(draft);
}

void Share::share(const Draft &draft)
{
    QStringList problems, runs;
    const QByteArray bytes = Package::write(draft, &problems);
    Draft back;   // what the other person will get
    if (bytes.isEmpty() || !Package::read(bytes, &back, &problems, &runs))
        return refused("Share tutorial", "\"" + titleOf(draft) + "\" cannot be shared yet:", problems);
    const auto s = newSheet(over(), "tutorialShare", "Share tutorial");
    describe(s, back);
    s.column->addWidget(line("One file of " + size(bytes.size()) + ". Others open it with Import on My tutorials.", "tutorialSheetSize", true));
    warn(s, "These may say who you are or where your files are:", personalDetails(back, userNames()));
    warn(s, "The person who imports it is told of these:", runs);
    auto row = new QHBoxLayout;
    row->addStretch();
    auto save = button(row, "tutorialShareSave", "Save file...", "primary", "save");
    auto cancel = button(row, "tutorialSheetCancel", "Cancel", "command");
    connect(cancel, &QPushButton::clicked, s.dialog, &QDialog::reject);
    connect(save, &QPushButton::clicked, s.dialog, [this, dialog = s.dialog, bytes, title = titleOf(back), id = back.lesson().value("id").toString()] {
        const QString suggested = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/" + id + ".evtutorial";
        QString path = chooseTarget ? chooseTarget(suggested)
                                    : QFileDialog::getSaveFileName(dialog, "Share tutorial", suggested, "Shared tutorials (*.evtutorial)");
        if (path.isEmpty()) return;
        if (!isShared(path)) {
            path += ".evtutorial";
            if (QFileInfo::exists(path)   // the dialog has asked about the name without it
                && QMessageBox::question(dialog, "Share tutorial", QDir::toNativeSeparators(path) + " already exists.\n\nReplace it?",
                                         QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return;
        }
        QString why;
        if (TestWritePolicy::writeRefused(path, &why) || !AtomicWrite::replace(path, bytes, &why)) {
            QMessageBox box(QMessageBox::Warning, "Share tutorial", "The file was not saved.", QMessageBox::Close, dialog);
            box.setInformativeText(why);
            box.exec();
            return;
        }
        shell_.statusBar()->showMessage("Saved \"" + title + "\" as " + QDir::toNativeSeparators(path), 8000);
        dialog->accept();
    });
    s.column->addLayout(row);
    save->setDefault(true);
    show(s.dialog);
    save->setFocus();
}

// ---- Import ------------------------------------------------------------------

void Share::import()
{
    const QString path = chooseImport ? chooseImport()
                                      : QFileDialog::getOpenFileName(over(), "Import tutorial", {}, "Shared tutorials (*.evtutorial);;All files (*)");
    if (!path.isEmpty()) import(path);
}

void Share::import(const QString &path)
{
    const QString name = QFileInfo(path).fileName(), title = "Import tutorial", intro = "\"" + name + "\" cannot be imported:";
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return refused(title, intro, {file.errorString()});
    // One byte more than is allowed, so that read() refuses a larger file.
    const QByteArray bytes = file.read(Package::MaxBytes + 1);
    if (file.error() != QFileDevice::NoError) return refused(title, intro, {file.errorString()});
    auto draft = std::make_shared<Draft>();
    QStringList problems, runs;
    if (!Package::read(bytes, draft.get(), &problems, &runs)) return refused(title, intro, problems);

    const auto s = newSheet(over(), "tutorialImport", title);
    s.column->addWidget(line("From " + name, "tutorialSheetFrom", true));
    describe(s, *draft);
    warn(s, "Add this tutorial only if you trust who made it. When it is played, its files can do more than change the model:", runs);
    s.column->addWidget(line("It is added to My tutorials and does not start by itself."
                             + QString(runs.isEmpty() ? " Import tutorials only from people you trust." : ""), "tutorialSheetNote", true));
    auto row = new QHBoxLayout;
    row->addStretch();
    auto add = button(row, "tutorialImportAdd", runs.isEmpty() ? "Add" : "Add anyway", runs.isEmpty() ? "primary" : "caution", "plus");
    auto cancel = button(row, "tutorialSheetCancel", "Cancel", "command");
    connect(cancel, &QPushButton::clicked, s.dialog, &QDialog::reject);
    connect(add, &QPushButton::clicked, s.dialog, [this, dialog = s.dialog, draft, title, intro] {
        QString why;
        const bool ok = Library(shell_.tutorial->practiceRoot + "/library").add(draft.get(), &why);
        dialog->accept();
        if (!ok) return refused(title, intro, {why});
        shell_.showLearn("mine");
        shell_.learnWindow->refreshPages();
        shell_.statusBar()->showMessage("Added \"" + titleOf(*draft) + "\" to My tutorials.", 8000);
    });
    s.column->addLayout(row);
    auto first = runs.isEmpty() ? add : cancel;   // Enter never accepts a warning
    first->setDefault(true);
    show(s.dialog);
    first->setFocus();
}

// ---- Delete ------------------------------------------------------------------

void Share::remove(const Entry &entry)
{
    const QString id = entry.id, title = entry.title.trimmed().isEmpty() ? QString("Untitled") : entry.title.simplified();
    if (shell_.tutorial->active() && shell_.tutorial->session().lesson().id == id)
        return refused("Delete tutorial", "\"" + title + "\" cannot be deleted now:", {"It is running. Close it first."});
    const auto s = newSheet(over(), "tutorialDelete", "Delete tutorial");
    s.column->addWidget(line("Move \"" + title + "\" and its files to the recycle bin?", "tutorialSheetTitle"));
    auto row = new QHBoxLayout;
    row->addStretch();
    auto yes = button(row, "tutorialDeleteConfirm", "Delete", "caution", "trash-2");
    auto cancel = button(row, "tutorialSheetCancel", "Cancel", "command");
    connect(cancel, &QPushButton::clicked, s.dialog, &QDialog::reject);
    connect(yes, &QPushButton::clicked, s.dialog, [this, dialog = s.dialog, id, title] {
        Library library(shell_.tutorial->practiceRoot + "/library");
        if (trash) library.trash = trash;
        QString why;
        const bool ok = library.remove(id, &why);
        dialog->accept();
        if (!ok) return refused("Delete tutorial", "\"" + title + "\" was not deleted:", {why});
        if (shell_.makerDock) shell_.makerDock->removed(id);
        if (shell_.learnWindow) shell_.learnWindow->refreshPages();
        shell_.statusBar()->showMessage("Moved \"" + title + "\" to the recycle bin.", 8000);
    });
    s.column->addLayout(row);
    cancel->setDefault(true);
    show(s.dialog);
    cancel->setFocus();
}

} // namespace Learn
