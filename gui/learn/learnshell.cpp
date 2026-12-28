// D-297 Task 12: the main window's side of Learn: the menu item, the button,
// evolver-learn: links and the one window.
#include "learn/learnwindow.h"
#include "learn/link.h"
#include "shell.h"
#include "theme.h"

#include <QAction>
#include <QMenu>
#include <QStatusBar>
#include <QToolButton>

void Shell::buildLearn(QMenu *help)
{
    auto open = help->addAction("&Learn");
    open->setObjectName("learnOpen");
    open->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_G));
    open->setShortcutContext(Qt::ApplicationShortcut);
    open->setToolTip("Tutorials and help for every tool");
    Theme::themed(open, "graduation-cap");
    connect(open, &QAction::triggered, this, [this] { showLearn(); });
}

QToolButton *Shell::createLearnButton()
{
    auto button = new QToolButton;
    button->setObjectName("learnButton");
    button->setAutoRaise(true);
    button->setText("Learn");
    button->setAccessibleName("Learn (Ctrl+Alt+G)");
    button->setToolTip("Tutorials and help for every tool (Ctrl+Alt+G)");
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    Theme::themed(button, "graduation-cap");
    connect(button, &QToolButton::clicked, this, [this] { showLearn(); });
    return button;
}

void Shell::showLearn(const QString &page, const QString &id)
{
    if (!learnWindow) {
        learnWindow = new Learn::LearnWindow(this);
        learnWindow->openLesson = [this](const QString &lesson) {
            const auto *entry = Learn::bundled().find(lesson);
            if (!entry) return;
            learnWindow->hide();   // it would cover the coach card
            openTutorial(entry->path);
        };
    }
    learnWindow->open(page, id);
}

bool Shell::openLearnLink(const QString &url)
{
    if (!url.startsWith("evolver-learn:", Qt::CaseInsensitive)) return false;
    const auto link = Learn::parseLink(url);
    // The scheme is ours alone: an unknown target never reaches the desktop.
    if (link.valid()) showLearn(link.page, link.id());
    else statusBar()->showMessage("Nothing in Learn matches " + url, 4000);
    return true;
}
