// D-297 Task 12: the main window's side of Learn: the menu item, the button,
// evolver-learn: links and the one window.
#include "actions.h"
#include "assist/chatpanel.h"
#include "automation.h"
#include "learn/index.h"
#include "learn/learnpages.h"
#include "learn/learnresults.h"
#include "learn/learnwindow.h"
#include "learn/link.h"
#include "shell.h"
#include "theme.h"
#include "tutorial/player.h"
#include "help/controlhelp.h"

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
        learnWindow->startLesson = [this](const Learn::Entry &entry, bool resume, const QString &runsOn) {
            const QString path = entry.path;   // closing may drop the page's entry
            learnWindow->hide();   // it would cover the coach card
            // When the start is refused, the first panel stays, with the reason.
            std::optional<Tutorial::RunOn> on;
            if (!runsOn.isEmpty()) on = runsOn == "own" ? Tutorial::RunOn::Own : Tutorial::RunOn::Practice;
            if (openTutorial(path)) tutorial->start(resume, 0, on);
        };
        learnWindow->showWhere = [this](const Help::Entry &control) {
            const auto &running = tutorial->session();
            const QString left = tutorial->active() && !tutorial->guiding() && running.state() != Tutorial::Session::State::Finished
                                     ? running.lesson().title : QString();
            learnWindow->hide();   // it would cover the control
            tutorial->showWhere(control);
            if (!left.isEmpty()) statusBar()->showMessage("Closed the tutorial \"" + left + "\". Learn can resume it.", 8000);
        };
        auto mine = learnWindow->mine();
        mine->folder = [this] { return tutorial ? tutorial->practiceRoot + "/library" : QString(); };
        mine->agentAttached = [this] { return automation && !automation->client().isEmpty(); };
        mine->askAgent = [this] {
            learnWindow->hide();   // it would cover the Agent dock
            Assist::askAgentAbout(*this, QString());
        };
        auto results = learnWindow->results();
        results->agentAttached = mine->agentAttached;
        results->askAgent = [this](const QString &text) {
            learnWindow->hide();
            Assist::askAgentAbout(*this, QString(), text);
        };
        results->loadManual(Actions::documentationRoot());
    }
    learnWindow->open(page, id);
}

std::function<void()> Shell::fixGuide(const QString &source, const QString &text)
{
    const auto *found = Learn::fixFor(fixGuides ? *fixGuides : Learn::bundled(), source, text);
    if (!found) return {};
    return [this, entry = *found] {
        showLearn("fix");
        learnWindow->showEntry(entry);
    };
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
