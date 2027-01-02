#include "updatepanel.h"
#include "updates.h"
#include "../shell.h"
#include "../theme.h"
#include "../tutorial/cardstyle.h"
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QProgressBar>
#include <QPushButton>
#include <QTextBrowser>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace Update {
namespace {
QString megabytes(qint64 bytes) { return QLocale().toString(bytes / 1e6, 'f', 1) + " MB"; }

QLabel *heading(const QString &text)
{
    auto label = new QLabel(text);
    auto font = label->font();
    font.setPointSizeF(font.pointSizeF() + 4);
    font.setBold(true);
    label->setFont(font);
    label->setWordWrap(true);
    return label;
}

// Release notes are written on GitHub: text and web links only.
class Notes : public QTextBrowser {
public:
    Notes()
    {
        setOpenLinks(false);
        connect(this, &QTextBrowser::anchorClicked, this, [](const QUrl &url) { if (url.scheme() == "https") QDesktopServices::openUrl(url); });
    }
    QVariant loadResource(int, const QUrl &) override { return {}; }
    void show(const QString &markdown) { document()->setMarkdown(markdown, QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub) | QTextDocument::MarkdownNoHTML); }
};
} // namespace

UpdatePanel::UpdatePanel(Updates &owner, QWidget *parent) : QDialog(parent), updates(owner)
{
    setObjectName("updatePanel");
    setWindowTitle("Update Surface Evolver");
    resize(560, 460);
    icon = new QLabel;
    title = heading({});
    title->setObjectName("updateTitle");
    versions = new QLabel;
    versions->setObjectName("updateVersions");
    versions->setStyleSheet(Tutorial::CardStyle::mutedStyle());
    auto texts = new QVBoxLayout;
    texts->setSpacing(2);
    texts->addWidget(title);
    texts->addWidget(versions);
    auto header = new QHBoxLayout;
    header->setSpacing(14);
    header->addWidget(icon, 0, Qt::AlignTop);
    header->addLayout(texts, 1);

    bar = new QProgressBar;
    bar->setObjectName("updateProgress");
    bar->setTextVisible(false);
    status = new QLabel;
    status->setObjectName("updateStatus");
    status->setWordWrap(true);
    status->setTextFormat(Qt::PlainText);
    notes = new Notes;
    notes->setObjectName("updateNotes");

    const auto button = [this](const char *name, const QString &text, const QString &role, const QString &image, auto run) {
        auto b = new QPushButton(text);
        b->setObjectName(name);
        b->setAutoDefault(false);
        Theme::setRole(b, role, image);
        connect(b, &QPushButton::clicked, this, run);
        return b;
    };
    skip = button("updateSkip", "Skip this version", "command", {}, [this] { updates.skip(); hide(); });
    page = button("updatePage", "Open release page", "command", {}, [this] { QDesktopServices::openUrl(updates.release().page); });
    later = button("updateLater", "Later", "command", {}, [this] { hide(); });
    close = button("updateOnClose", "Update when I close", "command", {}, [this] {
        const bool on = !updates.onClose();
        updates.setOnClose(on);
        if (on) hide();
    });
    primary = button("updatePrimary", {}, "primary", {}, [this] { act(); });
    primary->setDefault(true);
    auto row = new QHBoxLayout;
    row->addWidget(skip);
    row->addWidget(page);
    row->addStretch();
    row->addWidget(later);
    row->addWidget(close);
    row->addWidget(primary);

    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 20);
    layout->setSpacing(14);
    layout->addLayout(header);
    layout->addWidget(bar);
    layout->addWidget(status);
    layout->addWidget(notes, 1);
    layout->addStretch();
    layout->addLayout(row);

    connect(&updates, &Updates::changed, this, [this] { refresh(); });
    // A running solve or another window can end at any time.
    auto poll = new QTimer(this);
    connect(poll, &QTimer::timeout, this, [this] { if (isVisible() && updates.state() == Updates::Ready) refresh(); });
    poll->start(1000);
    refresh();
}

void UpdatePanel::act()
{
    switch (updates.state()) {
    case Updates::Available: case Updates::DownloadFailed: updates.download(); break;
    case Updates::Downloading: case Updates::Unpacking: updates.cancelDownload(); break;
    case Updates::Ready: updates.restartAndUpdate(); break;
    default: updates.check(true);
    }
}

void UpdatePanel::refresh()
{
    const auto state = updates.state();
    const auto &release = updates.release();
    const bool offered = !release.tag.isEmpty() && state != Updates::Checking && state != Updates::UpToDate && state != Updates::CheckFailed;
    const bool moving = state == Updates::Downloading || state == Updates::Unpacking;
    const bool can = updates.installable() && !release.url.isEmpty();
    QString head, text, action, image = "download";
    bool enabled = true;
    switch (state) {
    case Updates::Idle: head = "Updates"; action = "Check now"; break;
    case Updates::Checking: head = "Looking for a new version..."; action = "Check now"; enabled = false; break;
    case Updates::UpToDate: head = "Surface Evolver is up to date"; action = "Check again"; image = "check"; break;
    case Updates::CheckFailed: head = "Could not look for updates"; text = updates.error(); action = "Try again"; image = "triangle-alert"; break;
    case Updates::Available:
        head = "Version " + release.version() + " is available";
        action = "Download";
        if (!updates.installable()) text = "This copy was not installed by the setup program, so it cannot update itself. The release page has the download.";
        else if (!can) text = updates.error() + " The release page has the setup program.";
        else text = "The download runs while you work. Nothing is installed until you say so.";
        break;
    case Updates::Downloading:
        head = "Downloading version " + release.version();
        text = updates.waitingForOther() ? QString("Another Surface Evolver window is downloading it.")
                                        : megabytes(updates.received()) + " of " + megabytes(release.size) + ". You can keep working and close this window.";
        action = "Stop";
        break;
    case Updates::Unpacking: head = "Preparing version " + release.version(); text = "Checking and unpacking the download."; action = "Stop"; break;
    case Updates::DownloadFailed: head = "Version " + release.version() + " was not downloaded"; text = updates.error(); action = "Try again"; image = "triangle-alert"; break;
    case Updates::Ready: {
        head = "Version " + release.version() + " is ready to install";
        action = "Restart and update";
        const auto names = updates.blockers();
        if (updates.engineBusy()) { text = "The engine is working. You can update when it is done, or let the update wait until you close Surface Evolver."; enabled = false; }
        else if (!names.isEmpty()) { text = "Close these first:\n" + names.join('\n'); enabled = false; }
        else if (updates.onClose()) text = "It will be installed when you close Surface Evolver.";
        else text = "Surface Evolver closes, updates itself and opens again with your files. You are asked about unsaved work first.";
    }
    }
    title->setText(head);
    Theme::themed(icon, image, 28);
    versions->setText("Installed: " + updates.place().version + (offered && release.size > 0 ? "   \u00b7   Download: " + megabytes(release.size) : QString()));
    status->setText(text);
    status->setVisible(!text.isEmpty());
    bar->setVisible(moving || state == Updates::Checking);
    bar->setRange(0, state == Updates::Checking || updates.waitingForOther() ? 0 : 1000);
    bar->setValue(int(updates.progress() * 1000));
    if (const auto wanted = offered ? release.notes : QString(); wanted != shownNotes) {
        shownNotes = wanted;
        static_cast<Notes *>(notes)->show(wanted);
    }
    notes->setVisible(!shownNotes.isEmpty());
    primary->setText(action);
    primary->setEnabled(enabled);
    primary->setVisible(state != Updates::Available || can);
    close->setVisible(state == Updates::Ready);
    close->setText(updates.onClose() ? "Do not update when I close" : "Update when I close");
    skip->setVisible(offered && !moving);
    page->setVisible(offered && !moving && (state == Updates::DownloadFailed || (state == Updates::Available && !can)));
    later->setText(offered && !moving ? "Later" : "Close");
}

QToolButton *updateButton(Updates &updates)
{
    auto button = new QToolButton;
    button->setObjectName("updateChip");
    button->setAutoRaise(true);
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    Theme::themed(button, "download");
    const auto refresh = [button, &updates] {
        const auto state = updates.state();
        const bool ready = state == Updates::Ready;
        button->setVisible(ready || state == Updates::Available || state == Updates::DownloadFailed);
        button->setText(ready ? "Update ready" : "Update available");
        button->setToolTip("Version " + updates.release().version() + (ready ? " is downloaded and ready to install" : " of Surface Evolver is available"));
    };
    QObject::connect(&updates, &Updates::changed, button, refresh);
    QObject::connect(button, &QToolButton::clicked, &updates, [&updates] { updates.showPanel(); });
    button->hide();
    return button;
}

void showWhatsNew(QWidget *parent, const QString &version, const QString &text)
{
    auto dialog = new QDialog(parent);
    dialog->setObjectName("whatsNew");
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("What's new");
    dialog->resize(520, 420);
    auto title = heading("Updated to version " + version);
    auto notes = new Notes;
    notes->setObjectName("whatsNewNotes");
    notes->show(text.isEmpty() ? QString("This release has no notes.") : text);
    auto done = new QPushButton("Continue");
    done->setObjectName("whatsNewClose");
    done->setDefault(true);
    Theme::setRole(done, "primary");
    QObject::connect(done, &QPushButton::clicked, dialog, &QDialog::close);
    auto layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(24, 24, 24, 20);
    layout->setSpacing(14);
    layout->addWidget(title);
    layout->addWidget(notes, 1);
    layout->addWidget(done, 0, Qt::AlignRight);
    dialog->show();
}

} // namespace Update
