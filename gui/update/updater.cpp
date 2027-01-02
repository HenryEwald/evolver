#include "updater.h"
#include "apply.h"
#include "system.h"
#include "../appsettings.h"
#include "../boot/bootscene.h"
#include "../motion.h"
#include <QApplication>
#include <QCloseEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLockFile>
#include <QMouseEvent>
#include <QOpenGLContext>
#include <QOpenGLWidget>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QStackedLayout>
#include <QStyleFactory>
#include <QDir>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>
#include <atomic>
#include <thread>
#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#endif

namespace Update {
namespace {
struct Job {
    enum Kind { None, Apply, Restore, Recover, Pack } kind = None;
    QString install, from, out, cad, report;
    QString pictures;             // a folder for the loading picture every 250 ms (tests)
    qint64 wait = 0;
    bool relaunch = false, placed = false;
    QPoint at;
};

const QStringList captions = {"Preparing the update", "Updating the program", "Checking the result", "Done"};

// The loading screen's hourglass, with the real progress on its bar. Where
// OpenGL does not work, the widget below it is shown instead.
class Picture : public QOpenGLWidget {
public:
    std::function<void()> failed;
    bool animated = true;
    Boot::Frame frame;
    double target = 0;

    explicit Picture(QWidget *parent) : QOpenGLWidget(parent)
    {
        frame.step = 0;
        frame.pose.f1 = 1;
        connect(&timer, &QTimer::timeout, this, [this] { advance(); });
        timer.start(16);
    }
    ~Picture() override
    {
        makeCurrent();
        scene.reset();
        doneCurrent();
    }
    void phase(int step, double bar)
    {
        if (step != frame.step) { frame.step = step; shown = now; }
        target = bar;
    }

protected:
    void initializeGL() override
    {
        scene = std::make_unique<Boot::Scene>();
        scene->names = captions;
        if (scene->initialize()) return;
        scene.reset();
        QMetaObject::invokeMethod(this, [this] { if (failed) failed(); }, Qt::QueuedConnection);
    }
    void paintGL() override
    {
        if (!scene) return;
        scene->fixedScale = 0.85 * devicePixelRatio();
        scene->draw(frame, {int(std::lround(width() * devicePixelRatio())), int(std::lround(height() * devicePixelRatio()))},
                    defaultFramebufferObject());
    }

private:
    std::unique_ptr<Boot::Scene> scene;
    QTimer timer;
    QElapsedTimer clock;
    double now = 0, shown = 0;
    void advance()
    {
        const double step = clock.isValid() ? std::min(clock.nsecsElapsed() / 1e9, Boot::LongestFrame) : 0;
        clock.start();
        now += step;
        if (animated) frame.pose = Boot::poseAt(now);
        frame.captionMix = animated ? Boot::clamp((now - shown) / 0.3) : 1;
        frame.bar = animated ? frame.bar + (target - frame.bar) * std::min(1.0, step * 10) : target;
        update();
    }
};

class Window : public QWidget {
public:
    Job job;
    int code = 1;

    Window(const Job &wanted, QLockFile &updater) : job(wanted), lock(updater)
    {
        setObjectName("updateWindow");
        setWindowTitle(job.kind == Job::Restore ? "Restoring Surface Evolver" : "Updating Surface Evolver");
        setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
        setFixedSize(460, 400);
        setStyleSheet("QWidget#updateWindow,QWidget#page{background:#1b202a;} QLabel{color:#eef1f6;} QLabel#detail{color:#b9c2d3;}"
                      "QProgressBar{background:#323a4a;border:none;border-radius:3px;max-height:6px;}"
                      "QProgressBar::chunk{background:#4c9aff;border-radius:3px;}"
                      "QPushButton{color:#eef1f6;background:#323a4a;border:1px solid #465067;border-radius:8px;padding:7px 16px;}"
                      "QPushButton:hover{background:#3d475b;} QPushButton:focus{border-color:#4c9aff;}"
                      "QPushButton:default{background:#2f6fd0;border-color:#4c9aff;}");
        stack = new QStackedLayout(this);
        stack->setContentsMargins(0, 0, 0, 0);
        picture = new Picture(this);
        picture->animated = Motion::mode() == Motion::Mode::Full;
        picture->failed = [this] { pictureWorks = false; if (stack->currentWidget() == picture) stack->setCurrentWidget(plain); };
        stack->addWidget(picture);

        plain = page();
        plainText = label(plain, captions[0], 13);
        plainBar = new QProgressBar;
        plainBar->setRange(0, 1000);
        plainBar->setTextVisible(false);
        plain->layout()->addWidget(plainBar);
        static_cast<QVBoxLayout *>(plain->layout())->addStretch();
        stack->addWidget(plain);

        message = page();
        heading = label(message, {}, 15);
        detail = label(message, {}, 10);
        detail->setObjectName("detail");
        detail->setTextInteractionFlags(Qt::TextSelectableByMouse);
        static_cast<QVBoxLayout *>(message->layout())->addStretch();
        buttons = new QHBoxLayout;
        buttons->addStretch();
        static_cast<QVBoxLayout *>(message->layout())->addLayout(buttons);
        stack->addWidget(message);

        if (job.placed) move(job.at);
        else if (const auto *screen = QGuiApplication::primaryScreen()) move(screen->availableGeometry().center() - rect().center());
        if (job.placed) setAttribute(Qt::WA_ShowWithoutActivating);
#ifdef Q_OS_WIN
        const int round = 2;                    // DWMWCP_ROUND; Windows 10 ignores it
        DwmSetWindowAttribute(reinterpret_cast<HWND>(winId()), 33, &round, sizeof round);
#endif
        // The application's own window must be gone before its files can move.
        QTimer::singleShot(0, this, [this] { begin(); });
    }
    ~Window() override { if (worker.joinable()) worker.join(); }

protected:
    void closeEvent(QCloseEvent *event) override { busy ? event->ignore() : event->accept(); }
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && windowHandle()) windowHandle()->startSystemMove();
    }

private:
    QLockFile &lock;
    QStackedLayout *stack;
    Picture *picture;
    QWidget *plain, *message;
    QLabel *plainText, *heading, *detail;
    QProgressBar *plainBar;
    QHBoxLayout *buttons;
    std::thread worker;
    std::atomic<int> phase{0};
    std::atomic<double> part{0};
    bool busy = false, pictureWorks = true;
    QElapsedTimer started;

    QWidget *page()
    {
        auto w = new QWidget(this);
        w->setObjectName("page");
        auto layout = new QVBoxLayout(w);
        layout->setContentsMargins(32, 32, 32, 24);
        layout->setSpacing(14);
        return w;
    }
    QLabel *label(QWidget *on, const QString &text, double points)
    {
        auto l = new QLabel(text);
        auto font = l->font();
        font.setPointSizeF(points);
        if (points > 12) font.setBold(true);
        l->setFont(font);
        l->setTextFormat(Qt::PlainText);
        l->setWordWrap(true);
        on->layout()->addWidget(l);
        return l;
    }
    void display(int step, double inPart)
    {
        // The copies are most of the work; the renames take a moment.
        static const double from[] = {0, 0.7, 0.85, 1}, to[] = {0.7, 0.85, 1, 1};
        const double bar = from[step] + (to[step] - from[step]) * inPart;
        picture->phase(step, bar);
        plainText->setText(captions[step]);
        plainBar->setValue(int(bar * 1000));
    }
    void working() { stack->setCurrentWidget(pictureWorks ? static_cast<QWidget *>(picture) : plain); }
    void ask(const QString &title, const QString &text, const QList<QPair<QString, std::function<void()>>> &choices)
    {
        heading->setText(title);
        detail->setText(text);
        while (buttons->count() > 1) { auto item = buttons->takeAt(1); delete item->widget(); delete item; }
        for (const auto &choice : choices) {
            auto button = new QPushButton(choice.first);
            button->setDefault(&choice == &choices.constLast());
            connect(button, &QPushButton::clicked, this, choice.second, Qt::QueuedConnection);
            buttons->addWidget(button);
        }
        stack->setCurrentWidget(message);
    }
    void finish(int result, const QString &report)
    {
        code = result;
        if (!job.report.isEmpty()) {
            QFile file(job.report);
            if (file.open(QIODevice::WriteOnly)) file.write(report.toUtf8() + '\n');
        }
        // The program refuses to start while an updater holds the lock.
        lock.unlock();
        if (job.relaunch) startNormally(QDir(job.install).filePath("evolver-gui.exe"));
        busy = false;
        QCoreApplication::exit(code);
    }
    // A test has no one to press a button.
    bool unattended() const { return !job.report.isEmpty(); }

    void begin()
    {
        working();
        busy = true;
        started.start();
        if (!job.pictures.isEmpty()) {
            auto shots = new QTimer(this);
            connect(shots, &QTimer::timeout, this, [this] {
                picture->grabFramebuffer().save(QDir(job.pictures).filePath(QString("%1.png").arg(started.elapsed(), 5, 10, QChar('0'))));
            });
            shots->start(250);
        }
        auto poll = new QTimer(this);
        connect(poll, &QTimer::timeout, this, [this, poll] {
            if (waitForExit(job.wait, 0)) {
                // The engine of the closed window may need a moment to end.
                if (started.elapsed() < 5000 && !holders(job.install).isEmpty()) return;
                poll->deleteLater();
                checkHolders();
            } else if (started.elapsed() > 60000) {
                poll->deleteLater();
                busy = false;
                ask("Surface Evolver is still open", "Close its window, then try again. Nothing has been changed.",
                    {{"Cancel", [this] { job.relaunch = false; finish(1, "unchanged still open"); }}, {"Try again", [this] { begin(); }}});
            }
        });
        poll->start(100);
    }
    void checkHolders()
    {
        QStringList names;
        for (const auto &holder : holders(job.install)) names << holder.text();
        if (names.isEmpty()) return run();
        busy = false;
        const auto cancel = [this, names] { finish(1, "unchanged " + names.join("; ")); };
        if (unattended()) return cancel();
        ask("Close these to continue", names.join('\n') + "\n\nNothing has been changed.", {{"Cancel", cancel}, {"Try again", [this] { begin(); }}});
    }
    void run()
    {
        auto outcome = std::make_shared<Result>();
        auto version = std::make_shared<QString>();
        auto poll = new QTimer(this);
        connect(poll, &QTimer::timeout, this, [this] { display(phase, part); });
        poll->start(30);
        worker = std::thread([this, outcome, version, poll] {
            Plan plan;
            recover(job.install, nullptr);
            const bool planned = job.kind == Job::Restore
                ? makeRestorePlan(job.install, &plan, &outcome->error)
                : makePlan(job.install, QCoreApplication::applicationDirPath(), job.from, QCoreApplication::applicationVersion(), &plan, &outcome->error);
            *version = plan.to;
            if (planned) *outcome = apply(job.install, plan, [this](Phase p, double x) { phase = int(p); part = x; });
            QMetaObject::invokeMethod(this, [this, outcome, version, poll] {
                worker.join();
                delete poll;
                ended(*outcome, *version);
            }, Qt::QueuedConnection);
        });
    }
    void ended(const Result &result, const QString &version)
    {
        if (result.state == Result::Done) {
            registerVersion(job.install, version);
            display(3, 1);
            // Long enough to read the last word, however quick the work was.
            QTimer::singleShot(unattended() ? 50 : 900, this, [this, version, result] {
                finish(0, "done " + version + (result.kept.isEmpty() ? QString() : " kept " + result.kept.join("; ")));
            });
            return;
        }
        const bool damaged = result.state == Result::Damaged;
        const QString report = (damaged ? "damaged " : result.state == Result::RolledBack ? "rolled back " : "unchanged ") + result.error;
        busy = false;
        if (unattended()) return finish(1, report);
        if (damaged) {
            ask("The installation needs repair", result.error + "\n\nRun the Surface Evolver setup program again. Your models and settings are not affected.",
                {{"Close", [this, report] { job.relaunch = false; finish(1, report); }}});
            return;
        }
        ask(job.kind == Job::Restore ? "The previous version was not restored" : "The update was not installed",
            result.error + "\n\nYour installed version is complete and unchanged.",
            {{job.relaunch ? "Open Surface Evolver" : "Close", [this, report] { finish(1, report); }}, {"Try again", [this] { begin(); }}});
    }
};

bool parse(const QStringList &args, Job *job)
{
    static const QHash<QString, Job::Kind> kinds = {{"--apply-update", Job::Apply}, {"--restore-previous", Job::Restore},
                                                    {"--recover-update", Job::Recover}, {"--pack-update", Job::Pack}};
    for (int i = 1; i < args.size(); ++i) {
        const auto value = [&] { return i + 1 < args.size() ? args[++i] : QString(); };
        if (i == 1) {
            job->kind = kinds.value(args[i], Job::None);
            if (job->kind == Job::None) return false;
            job->install = QFileInfo(value()).absoluteFilePath();
            if (job->kind == Job::Pack) job->out = value();
        } else if (args[i] == "--from") job->from = value();
        else if (args[i] == "--wait") job->wait = value().toLongLong();
        else if (args[i] == "--relaunch") job->relaunch = true;
        else if (args[i] == "--cad") job->cad = value();
        else if (args[i] == "--report") job->report = value();
        else if (args[i] == "--pictures") job->pictures = value();
        else if (args[i] == "--window-at") {
            const auto xy = value().split(',');
            job->placed = xy.size() == 2;
            if (job->placed) job->at = QPoint(xy[0].toInt(), xy[1].toInt());
        }
    }
    return true;
}
} // namespace

int runUpdater(int argc, char **argv, const char *version)
{
    static const QList<QByteArray> known = {"--apply-update", "--restore-previous", "--recover-update", "--pack-update"};
    if (argc < 2 || !known.contains(argv[1])) return -1;
    Job job;
    const auto say = [](const QString &text) { fprintf(stderr, "%s\n", qPrintable(text)); };
    if (QByteArray(argv[1]) == "--pack-update" || QByteArray(argv[1]) == "--recover-update") {
        QCoreApplication app(argc, argv);
        QString error;
        if (!parse(app.arguments(), &job)) return 2;
        if (job.kind == Job::Pack) {
            if (job.out.isEmpty()) return 2;
            if (pack(job.install, job.cad, version, job.out, &error)) return 0;
            say(error);
            return 1;
        }
        // RunOnce: another window may have repaired it, or an update may be running.
        if (!updatable(job.install) && !unfinished(job.install)) return 0;
        waitForExit(job.wait, 30000);
        const auto lock = updaterLock();
        if (!lock->tryLock(0)) return 0;
        const bool failed = recover(job.install, &error) == Recovery::Failed;
        lock->unlock();
        if (job.relaunch) startNormally(QDir(job.install).filePath("evolver-gui.exe"));
        return failed ? 1 : 0;
    }
    QApplication app(argc, argv);
    app.setApplicationVersion(version);
    QApplication::setStyle(QStyleFactory::create("Fusion"));
    if (!parse(app.arguments(), &job)) return 2;
    if (job.placed) Motion::setMode(Motion::Mode::Full); else Motion::applyPreference();
    const auto lock = updaterLock();
    if (!lock->tryLock(0)) return 1;
    if (!updatable(job.install) && !unfinished(job.install)) return 2;
    Window window(job, *lock);
    window.show();
    app.exec();
    return window.code;
}

} // namespace Update
