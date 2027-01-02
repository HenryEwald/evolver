#include "ide/editorworkspace.h"
#include "update/updater.h"
#include "update/updates.h"
#include "shell.h"
#include "appsettings.h"
#include "boot/bootsplash.h"
#include "verificationroutes.h"
#include <QMessageBox>
#include <QAbstractButton>
#include "verifycapture.h"
#include "about.h"
#include "constraintview.h"
#include "crashguard.h"
#include "reportlog.h"
#include "assist/chatqueue.h"
#include "engine.h"
#include "install.h"
#include "theme.h"
#include "motion.h"
#include "motionstyle.h"
#include "startup.h"
#include <QCryptographicHash>
#include <QSettings>
#include <QStyleHints>
#include <QDir>
#include <QUuid>
#include <QFileInfo>
#include <QFileDialog>
#include <QApplication>
#include <QFontDatabase>
#include <QIcon>
#include <QScopeGuard>
#include <QStyle>
#include <QSurfaceFormat>
#include <QTimer>
#include <QScreen>
#include <QDialog>
#include <QEvent>
#include <QLineEdit>
#include <QLabel>
#include <QFile>
#include <QStatusBar>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include "actions.h"
#include "tutorial/lesson.h"
#include "tutorial/player.h"
#include "testwritepolicy.h"
#include "verify_foreground.h"
#include "verify_inputguard.h"

static QString prepareTestProfile(const QString &path)
{
    if (path.isEmpty() || path.startsWith('-')) return {};
    const QFileInfo selected(path);
    const QDir dir(selected.absoluteFilePath());
    const QString marker = dir.filePath(".evolver-test-profile");
    if (dir.isRoot() || selected.isSymLink() || (selected.exists() && !selected.isDir()) ||
        QFileInfo::exists(dir.filePath(".git")) || QFileInfo::exists(dir.filePath("research.json")))
        return {};
    // A new profile starts empty. An existing one must have our marker.
    if (!QFileInfo(marker).isFile() &&
        !dir.entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot).isEmpty())
        return {};
    for (QDir parent = dir; parent.cdUp();)
        if (QFileInfo::exists(parent.filePath("research.json"))) return {};
    if (!QDir().mkpath(dir.absolutePath())) return {};
    for (const auto &name : {"workspace", "ledger", "local", "preferences", "checkpoints"}) {
        const auto child = dir.filePath(name);
        if (QFileInfo(child).isSymLink() || !QDir().mkpath(child)) return {};
    }
    if (QFileInfo(marker).isSymLink() || QFileInfo(dir.filePath("settings.ini")).isSymLink()) return {};
    if (!QFileInfo::exists(marker)) {
        QFile file(marker);
        if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return {};
    }
    return QFileInfo(dir.absolutePath()).canonicalFilePath();
}

// D-258 Task 2: --dump-help-seed FILE writes the action registry and the
// tutorial target catalog as JSON for scripts/help/seed-controls.py. It runs
// before any window is built and exits.
static int dumpHelpSeed(const QString &path)
{
    QJsonArray actions, targets;
    for (const ActionSpec &a : Actions::all())
        actions.append(QJsonObject{
            {"id", a.id}, {"title", a.title}, {"menu", a.menu}, {"summary", a.summary},
            {"letter", a.letter}, {"commandTemplate", a.commandTemplate},
            {"manualFile", a.manualFile}, {"manualAnchor", a.manualAnchor},
            {"ribbonTab", a.ribbonTab}, {"coverageRow", a.coverageRow}});
    for (const Tutorial::TargetInfo &t : Tutorial::targets())
        targets.append(QJsonObject{
            {"id", t.id}, {"workspace", t.workspace}, {"objectName", t.objectName},
            {"label", t.label}, {"description", t.description}, {"dock", t.dock}});
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return 2;
    f.write(QJsonDocument(QJsonObject{{"actions", actions}, {"targets", targets}})
                .toJson(QJsonDocument::Indented));
    return f.error() == QFile::NoError ? 0 : 2;
}

// Real-window verification still uses production controls. Qt centres modal
// dialogs on the desktop when their parent is outside its available screen.
// Place those dialogs before Show so the unattended routes stay off-desktop.
class VerificationWindows : public QObject
{
public:
    bool discardTestSurface=false;
    explicit VerificationWindows(QWidget &root,bool preserveForeground,bool offDesktop)
        : root(root),preserveForeground(preserveForeground),offDesktop(offDesktop) {}
protected:
    bool eventFilter(QObject *object, QEvent *event) override
    {
        // Existing routes replace their throwaway models repeatedly. The session
        // route drives all three choices itself.
        if(discardTestSurface && event->type()==QEvent::Show && object->objectName()=="saveSurfaceBeforeClose")
            if(auto *box=qobject_cast<QMessageBox *>(object))
                QTimer::singleShot(0,box->button(QMessageBox::Discard),&QAbstractButton::click);
        if (preserveForeground && event->type()==QEvent::Polish)
            if (auto *window=qobject_cast<QWidget *>(object); window && window->isWindow())
                window->setAttribute(Qt::WA_ShowWithoutActivating);
        if (offDesktop && (event->type() == QEvent::Show || event->type() == QEvent::Move))
            if (auto window = qobject_cast<QWidget *>(object))
                if (window->isWindow()) {
                    if (event->type() == QEvent::Show) window->setWindowOpacity(0.99);
                    if (window->pos().x() >= 0 || window->pos().y() >= 0)
                        window->move(&root == window ? QPoint(-4000, -4000) : root.pos() + QPoint(80, 80));
                }
        return QObject::eventFilter(object, event);
    }
private:
    QWidget &root;
    bool preserveForeground;
    bool offDesktop;
};

int verifyJiggle(Shell &,Engine &,const QString &,const QString &);
int verifyAutomation(Shell &,Engine &,const QString &);
int verifyAgentDock(Shell &,Engine &,const QString &);
int verifyCriticalFill(Shell &,Engine &,const QString &);
int verifyLimitSearch(Shell &,Engine &,const QString &);
int verifyChannelPhysics(Shell &,Engine &,const QString &);
int verifyChannelAuthoring(Shell &,Engine &,const QString &);
int verifyIdeEditor(Shell &,Engine &,const QString &);
int verifyIdeWriting(Shell &,Engine &,const QString &);
int verifyIdeNavigation(Shell &,Engine &,const QString &);
int verifyIdeDiagnostics(Shell &,Engine &,const QString &);
int verifyIdeSession(Shell &,Engine &,const QString &);
int verifyIdePreview(Shell &,Engine &,const QString &);
int verifyIdeBindingLatency(Shell &,Engine &,const QString &);
int verifyIdeMath(Shell &,Engine &,const QString &);
int verifyIdePortSelectors(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortTransformDefinitions(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortTolerances(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortViewTransforms(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortTorusDisplay(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortStrings(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortSpecial(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortSimplex(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortTargets(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortVariables(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortRuntimeCommands(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortPeriodic(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortReferences(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortQuantityMethods(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortQuantities(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortOutput(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortPhysicalSettings(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortMetricView(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortMacros(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortInternals(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortLexical(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortIntegrands(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortLegacyEnergies(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortGeometryCalls(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortFileCommands(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortEvolutionSettings(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortElementValues(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortElementOps(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortElementFlags(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortAttributes(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortArrays(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortAliases(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortDebugger(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortChrome(Shell &,Engine &,const QString &,const QString &);
int verifyIdePortDefinitions(Shell &,Engine &,const QString &,const QString &);
int verifyRegimeMap(Shell &,Engine &,const QString &);
int verifyResearchUi(Shell &,Engine &,const QString &);
int verifyAgentAttach(Shell &,Engine &,const QString &);
int verifyAccelerationUi(Shell &,Engine &,const QString &);
int verifyTopologyToggles(Shell &,Engine &,const QString &,const QString &);
int verifyMergeRebody(Shell &,Engine &,const QString &,const QString &);
int verifyDeleteDissolve(Shell &,Engine &,const QString &,const QString &);
int verifyTorusDuplicate(Shell &,Engine &,const QString &,const QString &);
int verifyModelOrder(Shell &,Engine &,const QString &,const QString &);
int verifyRuntimeAttributes(Shell &,Engine &,const QString &,const QString &);
int verifyElementCreation(Shell &,Engine &,const QString &,const QString &);
int verifyElementOrientation(Shell &,Engine &,const QString &,const QString &);
int verifyElementReports(Shell &,Engine &,const QString &,const QString &);
int verifyEnergyForce(Shell &,Engine &,const QString &,const QString &);
int verifyGeometryQueries(Shell &,Engine &,const QString &,const QString &);
int verifyInfoQueries(Shell &,Engine &,const QString &,const QString &);
int verifyQuantityTools(Shell &,Engine &,const QString &,const QString &);
int verifyCurvatureSettings(Shell &,Engine &,const QString &,const QString &);
int verifySecondOrder(Shell &,Engine &,const QString &,const QString &);
int verifyFlowModels(Shell &,Engine &,const QString &,const QString &);
int verifyNumericSettings(Shell &,Engine &,const QString &,const QString &);
int verifyOutputSettings(Shell &,Engine &,const QString &,const QString &);
int verifyMemoryDiagnostics(Shell &,Engine &,const QString &,const QString &);
int verifyPlatformToggles(Shell &,Engine &,const QString &,const QString &);
int verifyOptionalBuilds(Shell &,Engine &,const QString &,const QString &);
int verifyUsability(Shell &,Engine &,const QString &,const QString &);
int verifyLayout(Shell &,Engine &,const QString &,const QString &);
int verifyPackage(Shell &,Engine &,const QString &,const QString &);
int verifyQaInventory(Shell &,Engine &,const QString &,const QString &);
int verifyQaExplore(Shell &,Engine &,const QString &,const QString &);
int verifyUiSweep(Shell &,Engine &,const QString &,quint64,int);
int verifyQaForms(Shell &,Engine &,const QString &,const QString &);
int verifyQaPairwise(Shell &,Engine &,const QString &,const QString &);
int verifyTopologySettings(Shell &,Engine &,const QString &,const QString &);
int verifyOptimization(Shell &,Engine &,const QString &,const QString &);
int verifyGravity(Shell &,Engine &,const QString &,const QString &);
int verifyCameraCommands(Shell &,Engine &,const QString &,const QString &);
// D-244: the workspace redesign's control ledger and navigation/handoff route.
int verifyControlLedger(Shell &,Engine &,const QString &);
int verifyMotion(Shell &,Engine &,const QString &);
int verifyWorkspaceNavigation(Shell &,Engine &,const QString &);
int verifyVisualOverhaul(Shell &,Engine &,const QString &);
int verifyWorkspaceVisual(Shell &,Engine &,const QString &);   // D-244 stage 6
int verifyTutorial(Shell &,Engine &,const QString &);   // guided tutorials, milestone 2
int verifyTutorialExercise(Shell &,Engine &,const QString &);   // milestone 3: Editor exercises
int verifyTutorialTube(Shell &,Engine &,const QString &);   // milestone 4: the cross-workspace tube lesson
int verifyTutorialPractice(Shell &,Engine &,const QString &);   // milestone 5: practice activities and author tools
int verifyTutorialAuthor(Shell &,Engine &,const QString &);     // milestone 5: a second author's lesson, keyboard only
int verifyTutorialCoach(Shell &,Engine &,const QString &);      // D-251: the overlay coach card
int verifyControlHelp(Shell &,Engine &,const QString &);        // D-258 Task 8: the control help card
int verifyAgentOverlay(Shell &,Engine &,const QString &);       // D-258 Task 12: assist tools and the agent overlay
int verifyAgentChat(Shell &,Engine &,const QString &);          // D-258 Task 16: chat end to end and the session summary
int verifyEditorAssist(Shell &,Engine &,const QString &);       // D-258 Task 19: Explain selection and error, editor_propose
int verifyAgentDrive(Shell &,Engine &,const QString &);         // D-258 Task 22: plans driven through ui_act
int verifyTestMode(Shell &,const QString &,const QVariantMap &);
namespace Assist {
int verifyRealInput(Shell &,const QString &);
int verifyUiInventory(Shell &,const QString &);
int verifyUiCapture(Shell &,const QString &);
}
int verifyTutorialP5(Shell &,Engine &,const QString &);         // D-251: the Problem 5 lesson

int main(int argc, char **argv)
{
    // Desktop OpenGL is required for the native feasibility gate.
    QCoreApplication::setAttribute(Qt::AA_UseDesktopOpenGL);
    // D-314: this program is also its own updater.
    if (const int updated = Update::runUpdater(argc, argv, EVOLVER_RELEASE_VERSION); updated >= 0) return updated;
    bool verifying = false, testWindowGeometry=false, testUnattended=false;
    if (argc == 1 || QByteArray(argv[1]) == "--verify-boot-screen") Boot::Splash::warmUp();
    for (int i = 1; i < argc; ++i)
        if (QString::fromLocal8Bit(argv[i]).startsWith("--verify") ||
            QString::fromLocal8Bit(argv[i])=="--author-fluid-templates") verifying = true;
        else if (QString::fromLocal8Bit(argv[i])=="-qwindowgeometry") testWindowGeometry=true;
        else if (QString::fromLocal8Bit(argv[i])=="--test-unattended") testUnattended=true;
    // FIX-193: their captures are approved at 1440 x 900 pixels, not scaled by the display.
    for (int i = 1; i < argc; ++i)
        if (const QByteArray option(argv[i]); option=="--verify-stl-export" || option=="--verify-sequence")
            Verify::useUnitPixelRatio();
    // Set before QApplication so the verification pickers use Qt widgets and
    // their existing QTimer automation, rather than a native modal loop.
    if (verifying || testUnattended) QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QSurfaceFormat format;
    format.setVersion(2,1);
    format.setDepthBufferSize(24);
    format.setSamples(4);
    // D-147: a blocking swap on the GUI thread delayed state receipt and
    // capped orbit at the monitor refresh rate. Repaint remains event driven.
    format.setSwapInterval(0);
    QSurfaceFormat::setDefaultFormat(format);
    QApplication app(argc,argv);
    app.setApplicationVersion(QStringLiteral(EVOLVER_RELEASE_VERSION));
    const auto args = app.arguments();
    // D-314: a person's start undoes an update that was cut off.
    const bool personal = !verifying && !testUnattended && !args.contains("--test-mode") && !args.contains("--dump-help-seed");
    if (personal && !Update::mayStart()) return 0;
    // The window's place on the screen, which the loading screen takes first.
    const auto startGeometry = [](const QRect &available) {
        const QSize size(qMin(1280,available.width()-40),qMin(800,available.height()-60));
        return QRect(available.center()-QPoint(size.width()/2,size.height()/2),size);
    };
    // D-309: the loading screen comes before everything that takes time. Only
    // a person's start shows it, and the one route that tests it. With
    // --test-mode, --boot-screen rehearses a person's start in that profile.
    const bool bootRoute=args.contains("--verify-boot-screen");
    std::unique_ptr<Boot::Splash> splash;
    if (bootRoute || (!verifying && !testUnattended && !args.contains("--dump-help-seed") &&
                      (!args.contains("--test-mode") || args.contains("--boot-screen")))) {
        if (bootRoute) Motion::setMode(Motion::Mode::Full); else Motion::applyPreference();
        Boot::Splash::Options options;
        options.frame=startGeometry(QGuiApplication::primaryScreen()->availableGeometry());
        options.frame.setHeight(options.frame.height()+QApplication::style()->pixelMetric(QStyle::PM_TitleBarHeight));
        if (bootRoute) options.frame.moveTo(-4000,-4000);
        options.activate=!bootRoute;
        options.animated=Motion::mode()==Motion::Mode::Full;
        options.fadeMs=Motion::durationFor(Motion::mode(),Motion::Fast,false,Motion::scale());
        splash=Boot::Splash::open(options);
    }
    QString testProfilePath, verifyTestModeDir, verifyUiRealInputDir, verifyUiInventoryDir, verifyUiCaptureDir, verifyCrashCaptureDir, verifyHangCaptureDir;
    QVariantMap nativeBefore;
    bool testModeRequested = false;
    for (int i = 1; i < args.size(); ++i) {
        if (args[i] == "--test-mode") {
            if (testModeRequested || i + 1 >= args.size() || args[i + 1].startsWith('-')) {
                qCritical("--test-mode requires one dedicated profile directory");
                return 2;
            }
            testModeRequested = true;
            testProfilePath = args[++i];
        } else if (args[i] == "--verify-test-mode" && i + 1 < args.size()) {
            verifyTestModeDir = QFileInfo(args[++i]).absoluteFilePath();
        } else if (args[i] == "--verify-ui-real-input" && i + 1 < args.size()) {
            verifyUiRealInputDir = QFileInfo(args[++i]).absoluteFilePath();
        } else if (args[i] == "--verify-ui-inventory" && i + 1 < args.size()) {
            verifyUiInventoryDir = QFileInfo(args[++i]).absoluteFilePath();
        } else if (args[i] == "--verify-ui-capture" && i + 1 < args.size()) {
            verifyUiCaptureDir = QFileInfo(args[++i]).absoluteFilePath();
        } else if (args[i] == "--verify-crash-capture" && i + 1 < args.size()) {
            verifyCrashCaptureDir = QFileInfo(args[++i]).absoluteFilePath();
        } else if (args[i] == "--verify-hang-capture" && i + 1 < args.size()) {
            verifyHangCaptureDir = QFileInfo(args[++i]).absoluteFilePath();
        }
    }
    if (!verifyTestModeDir.isEmpty() && !testModeRequested) {
        testModeRequested = true;
        testProfilePath = QDir(verifyTestModeDir).filePath("profile");
    }
    if (!verifyUiRealInputDir.isEmpty() && !testModeRequested) {
        testModeRequested = true;
        testProfilePath = QDir(verifyUiRealInputDir).filePath("profile");
    }
    if (!verifyUiInventoryDir.isEmpty() && !testModeRequested) {
        testModeRequested = true;
        testProfilePath = QDir(verifyUiInventoryDir).filePath("profile");
    }
    if (!verifyUiCaptureDir.isEmpty() && !testModeRequested) {
        testModeRequested = true;
        testProfilePath = QDir(verifyUiCaptureDir).filePath("profile");
    }
    if (!verifyCrashCaptureDir.isEmpty() && !testModeRequested) {
        testModeRequested = true;
        testProfilePath = QDir(verifyCrashCaptureDir).filePath("profile");
    }
    if (!verifyHangCaptureDir.isEmpty() && !testModeRequested) {
        testModeRequested = true;
        testProfilePath = QDir(verifyHangCaptureDir).filePath("profile");
    }
    if (testUnattended && !testModeRequested) {
        qCritical("--test-unattended requires --test-mode DIR");
        return 2;
    }
    const QString testProfile = testModeRequested ? prepareTestProfile(testProfilePath) : QString();
    if (testModeRequested && testProfile.isEmpty()) {
        qCritical("--test-mode requires an empty directory or an existing test profile, outside user projects");
        return 2;
    }
    if (!verifyTestModeDir.isEmpty()) {
        QSettings native(QSettings::NativeFormat,QSettings::UserScope,"SurfaceEvolver","evolver-gui");
        for (const auto &key : native.allKeys()) nativeBefore.insert(key,native.value(key));
    }
    if (!testProfile.isEmpty()) {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        const auto preferences = QDir(testProfile).filePath("preferences");
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,preferences);
        QSettings::setPath(QSettings::IniFormat,QSettings::SystemScope,QDir(preferences).filePath("system"));
    }
    for (int i = 1; i + 1 < argc; ++i)
        if (QString::fromLocal8Bit(argv[i]) == "--dump-help-seed")
            return dumpHelpSeed(QString::fromLocal8Bit(argv[i + 1]));
    {
        // The window and taskbar icon; the executable's own icon is evolver.rc.
        QIcon icon;
        for(int size:{16,24,32,48,64,128,256})icon.addFile(QString(":/app/png/%1.png").arg(size),QSize(size,size));
        app.setWindowIcon(icon);
    }
    // Review R1: every verification route keeps its preferences in a private
    // store inside its evidence folder, so routes never read or change the
    // user's settings or each other's when run in parallel. Before this, only
    // an explicit list of routes did, and the rest shared the registry.
    // --verify-layout compares Reset layout with the startup layout, which a
    // user's saved layout would otherwise decide.
    QString routeEvidence;
    for (int i = 1; i + 1 < argc; ++i) {
        const auto option = QString::fromLocal8Bit(argv[i]);
        if (option == "--verify" || option.startsWith("--verify-")) {
            routeEvidence = QFileInfo(QString::fromLocal8Bit(argv[i + 1])).absoluteFilePath();
            break;
        }
    }
    if (testProfile.isEmpty() && !routeEvidence.isEmpty()) {
        const auto settings=QDir(routeEvidence).absoluteFilePath("settings");
        QDir().mkpath(settings); QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,settings);
        QSettings::setPath(QSettings::IniFormat,QSettings::SystemScope,QDir(settings).filePath("system"));
        // A development build otherwise finds the repository's
        // planning/gui/fix-ledger.md, so Report broken or issue_record in a
        // route would edit it. Routes that choose a ledger still override.
        appSettings()
            .setValue("automation/fixLedger",QDir(routeEvidence).filePath("app-data/fix-ledger.md"));
        // D-309: a plain start opens Evolve; this route tests the other choice.
        if(args.contains("--verify-design-start")) appSettings().setValue("startup/workspace","design");
    }
    auto themeSettings=appSettings();
    const auto scheme=verifying?QString("system"):themeSettings.value("theme","system").toString();
    Theme::setOverride(scheme=="dark"?std::optional<Theme::Scheme>(Theme::Scheme::Dark):
        scheme=="light"?std::optional<Theme::Scheme>(Theme::Scheme::Light):std::nullopt);
    // D-252 phase 4: a proxy over Fusion fades hover fills; Theme keeps it.
    app.setStyle(new MotionStyle);
#ifdef Q_OS_WIN
    if (QFontDatabase::hasFamily("Segoe UI")) {
        auto uiFont=app.font();
        uiFont.setFamily("Segoe UI");
        uiFont.setFeature(QFont::Tag("tnum"),1);
        app.setFont(uiFont);
    }
#endif
    app.setProperty("motionStyle", true);
    Theme::apply(app);
    // D-252: every verification route runs with interface motion Off, so no
    // pixel or timing assertion depends on an animation; --verify-motion
    // switches to Full inside its own route.
    if (verifying) Motion::lockForVerification(); else Motion::applyPreference();
    app.setProperty("interactiveStartup",!verifying && !testModeRequested && !testUnattended);
    Shell shell;
    // Every way out of main ends the splash before the window that owns it.
    const auto endSplash = qScopeGuard([&splash] { if (splash) splash->end(); });
    ReportLog::start(shell);
    if (personal) QTimer::singleShot(8000, &shell, [&shell] { Update::settled(shell); });
    // FIX-508: routes read a design right after an action; only design-preparation tests the short wait.
    if (verifying) shell.designWaitMs = 30000;
    // FIX-182, FIX-183: the Design scene, its icons and the Editor hold theme
    // colours, so a system theme change redraws them as the Theme setting does.
    QObject::connect(app.styleHints(),&QStyleHints::colorSchemeChanged,&shell,[&app,&shell]{
        Theme::apply(app);
        if(shell.browser)shell.renderDesign();
        if(shell.editorWorkspace)shell.editorWorkspace->applyTheme(Theme::current());
        shell.presentWorkflow();
    });
    const bool preserveForeground=!testProfile.isEmpty() || qEnvironmentVariableIsSet("EVOLVER_VERIFY_NO_FOCUS");
    VerificationWindows verificationWindows(shell,preserveForeground,verifying || testWindowGeometry);
    verificationWindows.discardTestSurface=verifying && !app.arguments().contains("--verify-session");
    if (verifying || testUnattended) app.installEventFilter(&verificationWindows);
    VerifyInput::ForegroundGuard foregroundGuard;
    if (verifying && preserveForeground) foregroundGuard.install();
    VerifyInput::Guard inputGuard;
    if (verifying) app.installNativeEventFilter(&inputGuard);
    const auto placed = startGeometry(shell.screen()->availableGeometry());
    shell.resize(placed.size());
    shell.move(placed.topLeft());
    // The shell's explicit move overrides Qt's command-line geometry. Real
    // verification windows must stay off the user's desktop, including popups.
    if (verifying) {
        shell.move(-4000, -4000);
        // Qt 6.8.3 qwindowswindow.cpp::setVisible fires full exposure for
        // native layered windows, which do not rely on desktop WM_PAINT.
        // Global compositor opacity leaves the hardware GL framebuffer intact.
        shell.setWindowOpacity(0.99);
        // The checkpoint store holds recovery.json, which every GUI process
        // shares. A route killed or still running elsewhere left it unclean,
        // so the next route opened the recovery panel instead of the default
        // docks (layout: "reset restores every dock"). Each verification run
        // keeps its own store in its evidence folder; a route that chooses
        // its store (--verify-checkpoints, ide-port routes) still overrides.
        // Review R1: so do the other application-data folders a route reaches
        // through production controls. Workflow's Start the tutorial copied
        // cube.fe into the user's tutorial practice folder; chat transcripts
        // and Study output went to the user's data folders too. Routes that
        // choose their own folders still override these.
        if (!routeEvidence.isEmpty()) {
            const QDir evidence(routeEvidence);
            shell.checkpointRoot = evidence.filePath("checkpoint-store");
            if (shell.tutorial) shell.tutorial->practiceRoot = evidence.filePath("app-data/tutorials");
            if (shell.chat) shell.chat->transcriptFolder = evidence.filePath("app-data/chat");
            shell.setProperty("limitSearchDirectory", evidence.filePath("app-data/limit-search"));
            shell.setProperty("criticalFillDirectory", evidence.filePath("app-data/critical-fill"));
            shell.setProperty("regimeMapDirectory", evidence.filePath("app-data/regime-map"));
            // FIX-073: History's saved states and its abandoned-session sweep
            // stay in the route's folder, never the user's temp store.
            shell.setProperty("historyStoreRoot", evidence.filePath("app-data/history"));
        }
    }
    if (!testProfile.isEmpty()) {
        const QDir profile(testProfile);
        shell.setProperty("testProfile",testProfile);
        TestWritePolicy::setProfile(testProfile);
        shell.setProperty("testUnattended",testUnattended);
        shell.setProperty("verifyCrashCapture",!verifyCrashCaptureDir.isEmpty());
        shell.setProperty("verifyHangCapture",!verifyHangCaptureDir.isEmpty());
        shell.setProperty("automationDiscoveryDirectory",profile.filePath("local/SurfaceEvolver/agents"));
        shell.checkpointRoot=profile.filePath("checkpoints");
        if (shell.tutorial) shell.tutorial->practiceRoot=profile.filePath("tutorials");
        shell.setProperty("historyStoreRoot",profile.filePath("history-states"));
        if (shell.chat) shell.chat->transcriptFolder=profile.filePath("workspace/chat");
        if (testWindowGeometry) shell.move(-4000,-4000);
        if (testUnattended && testWindowGeometry) shell.setWindowOpacity(0.99);
        new McpCrashGuard(testProfile,&shell);
        shell.setAttribute(Qt::WA_ShowWithoutActivating);
        shell.setWindowTitle(shell.windowTitle() + " [TEST MODE]");
        QObject::connect(&shell,&QWidget::windowTitleChanged,&shell,[&shell](const QString &title) {
            if (!title.endsWith(" [TEST MODE]")) shell.setWindowTitle(title + " [TEST MODE]");
        });
        auto *banner=new QLabel("TEST MODE",shell.statusBar());
        banner->setObjectName("testModeBanner");
        shell.statusBar()->addPermanentWidget(banner);
    }
    if (preserveForeground) shell.setAttribute(Qt::WA_ShowWithoutActivating);
    if (splash) splash->attach(&shell);
    shell.show();
    if (verifying && testProfile.isEmpty()) QTimer::singleShot(250, &shell, [&shell,preserveForeground] {
        if (!preserveForeground) {
            shell.activateWindow();
            shell.raise();
        }
        // Establish the Qt focus fixture even when Windows refuses foreground
        // activation of an entirely off-desktop unattended window.
        QApplication::setActiveWindow(&shell);
        shell.input->setFocus();
    });
    if (args.size() == 3 && args[1] == "--verify") {
        QTimer::singleShot(1000,&shell,[&] { app.exit(verifyShell(shell,args[2])); });
    } else {
        QString executable=QDir(QCoreApplication::applicationDirPath()).filePath("evolver-engine.exe");
        QString model,directory=QDir::currentPath(),verification,verifyCrash,verifyStartup,verifyStateDir,verifyGeometryDir,verifyViewportDir,verifyPresentationDir,verifyVisualStylesDir,verifyChromeDir,verifySketchDir,verifyNavigationDir,verifyFluidCoreDir,verifyWorkflowDir,verifyActionsDir,verifyEvolutionDir,verifyModelDir,verifyAnalysisDir,verifyDisplayDir,verifySourceDir,verifyFilesDir,verifyCheckpointsDir,verifyAuthoringDir,verifyExpressionsDir,verifyConstraintsDir,verifyQuantitiesDir,verifyModelsDir,verifyPeriodicDir,verifySimplexDir,verifyProgramsDir,verifyControlDir,verifyProceduresDir,verifyRoundtripDir,verifyIntegrationDir,verifyAcceptanceDir,verifyModelTextDir,verifyBindingDir,verifyLexicalDir,verifyAliasesDir,verifyMacrosDir,verifyInternalsDir,verifySpecialDir,verifyStringsDir,verifyReferencesDir,verifyIntegrandsDir,verifyElementValuesDir,verifyElementFlagsDir,verifyAttributesDir,verifyTolerancesDir,verifyEvolutionSettingsDir,verifyQuantityMethodsDir,verifyLegacyEnergiesDir,verifyPhysicalSettingsDir,verifyTorusDisplayDir,verifyViewTransformsDir,verifyMetricViewDir,verifySelectorsDir,verifyElementOpsDir,verifyVariablesDir,verifyArraysDir,verifyTargetsDir,verifyDefinitionsDir,verifyOutputDir,verifyFileCommandsDir,verifyStartupDir,verifySessionDir,verifySessionFilesDir,verifyExternalIODir,verifyRuntimeDir,verifyGeometryCallsDir,verifyTransformDefsDir;
        QString verifyJiggleDir,verifyResearchUiDir,verifyAgentAttachDir;
        QString verifyLimitSearchDir;
        QString verifyTankReferenceDir,verifyFluidGgDir,verifyConsoleDir,verifyAutomationDir,verifyAgentDir,verifyAccelerationUiDir,verifyCriticalFillDir,verifyChannelPhysicsDir,verifyChannelAuthoringDir,verifyRegimeMapDir,verifyIdeSpikeDir,verifyIdeEditorDir,verifyIdeWritingDir,verifyIdeNavigationDir,verifyIdeDiagnosticsDir,verifyIdeSessionDir,verifyIdeMathDir,verifyIdePreviewDir;
        QString verifyIdePortSelectorsDir;
        QString verifyCriticalPointDir;
        QString verifyIdePortTransformDefinitionsDir;
        QString verifyIdePortTolerancesDir;
        QString verifyIdePortViewTransformsDir;
        QString verifyIdePortTorusDisplayDir;
        QString verifyIdePortStringsDir;
        QString verifyIdePortSpecialDir;
        QString verifyIdePortSimplexDir;
        QString verifyIdePortTargetsDir;
        QString verifyIdePortVariablesDir;
        QString verifyIdePortRuntimeCommandsDir;
        QString verifyIdePortPeriodicDir;
        QString verifyIdePortReferencesDir;
        QString verifyIdePortQuantityMethodsDir;
        QString verifyIdePortQuantitiesDir;
        QString verifyIdePortOutputDir;
        QString verifyIdePortPhysicalSettingsDir;
        QString verifyIdePortMetricViewDir;
        QString verifyIdePortMacrosDir;
        QString verifyIdePortInternalsDir;
        QString verifyIdePortLexicalDir;
        QString verifyIdePortIntegrandsDir;
        QString verifyIdePortLegacyEnergiesDir;
        QString verifyIdePortGeometryCallsDir;
        QString verifyIdePortFileCommandsDir;
        QString verifyIdePortEvolutionSettingsDir;
        QString verifyIdePortElementValuesDir;
        QString verifyIdePortElementOpsDir;
        QString verifyIdePortElementFlagsDir;
        QString verifyIdePortAttributesDir;
        QString verifyIdePortArraysDir;
        QString verifyIdePortAliasesDir;
        QString verifyIdePortDebuggerDir;
        QString verifyIdePortChromeDir;
        QString verifyIdePortDefinitionsDir;
        QString verifyLiveGeometryDir;
        QString verifyIdeBindingLatencyDir;
        QString verifyConstraintSurfacesDir;
        VerificationRoutes routes;
        QStringList verifying;
        QString verifyEvolveStartDir;
        QString verifyEvolveDropDir;
        QString verifyDesignLayoutDir;
        QString verifyVisualFixesDir;
        QString verifyDesignDatafileDir;
        QString verifySketchToolsDir;
        QString verifyFluidSweepDir;
        QString verifyFluidVanesDir,verifyVaneProfilesDir;
        QString verifyDesignCommandsDir;
        QString verifyTankFamilyDir;
        QString verifyPlanarCavityDir;
        QString verifySteadySpinDir;
        QString verifyCadImportDir;
        QString verifyCadConvertDir;
        QString verifyCadSectionDir;
        QString verifyDesignBooleansDir;   // D-259 Task 20
        QString verifyCadBodyDir;   // D-259 Task 23
        QString verifyDesignModifyDir;   // D-259 Tasks 24-27
        QString verifyCadReimportDir;   // D-259 Task 28
        QString verifyDesignInteractionDir;
        QString verifyDesignSaveFollowDir;
        QString verifyMotionDir,verifyControlLedgerDir,verifyWorkspaceNavigationDir,verifyWorkspaceVisualDir,verifyVisualOverhaulDir,verifyTutorialDir,verifyTutorialExerciseDir,verifyTutorialTubeDir,verifyTutorialPracticeDir,verifyTutorialAuthorDir,verifyTutorialCoachDir,verifyControlHelpDir,verifyAgentOverlayDir,verifyAgentChatDir,verifyEditorAssistDir,verifyAgentDriveDir,verifyTutorialP5Dir;
        QString verifyDesignWorkspaceDir,verifyFluidPhysicsDir,verifyFluidWallsDir,verifyFluidMultiphaseDir,verifyFluidResultsDir,verifyFluidTemplatesDir,authorFluidTemplatesDir;
        QString verifyCurvatureSettingsDir;
        QString verifySecondOrderDir;
        QString verifyFlowModelsDir;
        QString verifyNumericSettingsDir;
        QString verifyOutputSettingsDir;
        QString verifyDebuggerDir;
        QString verifyMemoryDiagnosticsDir;
        QString verifyPlatformTogglesDir;
        QString verifyOptionalBuildsDir;
        QString verifyUsabilityDir;
        QString verifyLayoutDir;
        QString verifyPackageDir;
        QString verifyQaInventoryDir,verifyQaExploreDir,verifyQaFormsDir,verifyQaPairwiseDir;
        QString verifyUiSweepDir; quint64 uiSweepSeed=0; int uiSweepSteps=0;
        bool directoryGiven=false;
        QString verifyTopologySettingsDir;
        QString verifyTopologyTogglesDir;
        QString verifyTorusDuplicateDir;
        QString verifyModelOrderDir;
        QString verifyRuntimeAttributesDir;
        QString verifyElementCreationDir;
        QString verifyElementOrientationDir;
        QString verifyQuantityToolsDir;
        QString verifyElementReportsDir;
        QString verifyEnergyForceDir;
        QString verifyInfoQueriesDir,verifyGeometryQueriesDir;
        QString verifyMergeRebodyDir;
        QString verifyDeleteDissolveDir;
        QString verifyOptimizationDir;
        QString verifyGravityDir;
        QString verifyDisplayEntryDir,verifyDisplayTextDir,verifyDisplayBackendDir,verifyCameraCommandsDir;
        for(int i=1;i<args.size();i++) {
            if(args[i]=="--test-unattended" || args[i]=="--boot-screen") continue;
            // Explorer and Open with pass the filename as a single argument.
            if(i+1==args.size() && model.isEmpty() && !args[i].startsWith('-')) {
                const QFileInfo file(args[i]);
                const auto suffix=file.suffix().toLower();
                if(suffix=="fe" || suffix=="dmp") { model=file.absoluteFilePath(); break; }
            }
            if(i+1>=args.size()) return 2;
            const auto option=args[i],value=args[++i];
            if(option=="--engine") executable=QFileInfo(value).absoluteFilePath();
            else if(option=="--model") model=QFileInfo(value).absoluteFilePath();
            else if(option=="--directory") { directory=QFileInfo(value).absoluteFilePath(); directoryGiven=true; }
            else if(option=="--test-mode" || option=="--verify-test-mode" ||
                    option=="--verify-ui-real-input" || option=="--verify-ui-inventory" ||
                    option=="--verify-ui-capture" || option=="--verify-crash-capture" ||
                    option=="--verify-hang-capture") {}
            else if(option=="--verify-bridge") verification=value;
            else if(option=="--verify-tank-reference") verifyTankReferenceDir=value;
            else if(option=="--verify-live-geometry") verifyLiveGeometryDir=value;
            else if(option=="--verify-constraint-surfaces") verifyConstraintSurfacesDir=value;
            else if(option=="--verify-evolve-start") verifyEvolveStartDir=value;
            else if(option=="--verify-evolve-drop") verifyEvolveDropDir=value;
            else if(option=="--verify-state") verifyStateDir=value;
            // The phase-08 acceptance run asserts that the engine publishes no
            // geometry until a display is requested, so the shell's own
            // request (D-030) is off for it and the gate is unchanged.
            else if(option=="--verify-geometry") { verifyGeometryDir=value; shell.autoDisplay=false; }
            else if(option=="--verify-viewport") verifyViewportDir=value;
            else if(option=="--verify-visual-styles") verifyVisualStylesDir=value;
            else if(option=="--verify-sketch") verifySketchDir=value;
            else if (option == "--verify-sketch-tools") verifySketchToolsDir = value;
            else if (option == "--verify-design-commands") verifyDesignCommandsDir = value;
            else if (option == "--verify-tank-family") verifyTankFamilyDir = value;
            else if (option == "--verify-planar-cavity") verifyPlanarCavityDir = value;
            else if (option == "--verify-steady-spin") verifySteadySpinDir = value;
            else if (option == "--verify-cad-import") verifyCadImportDir = value;
            else if (option == "--verify-cad-convert") verifyCadConvertDir = value;
            else if (option == "--verify-cad-section") verifyCadSectionDir = value;
            else if (option == "--verify-design-booleans") verifyDesignBooleansDir = value;
            else if (option == "--verify-cad-body") verifyCadBodyDir = value;
            else if (option == "--verify-design-modify") verifyDesignModifyDir = value;
            else if (option == "--verify-cad-reimport") verifyCadReimportDir = value;
            else if (option == "--verify-design-interaction") verifyDesignInteractionDir = value;
            else if (option == "--verify-design-save-follow") verifyDesignSaveFollowDir = value;
            else if (option == "--verify-control-ledger") verifyControlLedgerDir = value;
            else if (option == "--verify-motion") verifyMotionDir = value;
            else if (option == "--verify-workspace-navigation") verifyWorkspaceNavigationDir = value;
            else if (option == "--verify-visual-overhaul") verifyVisualOverhaulDir = value;
            else if (option == "--verify-workspace-visual") verifyWorkspaceVisualDir = value;
            else if (option == "--verify-tutorial") verifyTutorialDir = value;
            else if (option == "--verify-tutorial-exercise") verifyTutorialExerciseDir = value;
            else if (option == "--verify-tutorial-tube") verifyTutorialTubeDir = value;
            else if (option == "--verify-tutorial-practice") verifyTutorialPracticeDir = value;
            else if (option == "--verify-tutorial-author") verifyTutorialAuthorDir = value;
            else if (option == "--verify-tutorial-coach") verifyTutorialCoachDir = value;
            else if (option == "--verify-control-help") verifyControlHelpDir = value;
            else if (option == "--verify-agent-overlay") verifyAgentOverlayDir = value;
            else if (option == "--verify-agent-chat") verifyAgentChatDir = value;
            else if (option == "--verify-editor-assist") verifyEditorAssistDir = value;
            else if (option == "--verify-agent-drive") verifyAgentDriveDir = value;
            else if (option == "--verify-tutorial-p5") verifyTutorialP5Dir = value;
            else if(option=="--verify-design-layout") verifyDesignLayoutDir=value;
            else if(option=="--verify-visual-fixes") verifyVisualFixesDir=value;
            else if(option=="--verify-design-datafile") verifyDesignDatafileDir=value;
            else if(option=="--verify-fluid-results") verifyFluidResultsDir=value;
            else if(option=="--verify-fluid-sweep") verifyFluidSweepDir=value;
            else if(option=="--verify-fluid-vanes") verifyFluidVanesDir=value;
            else if(option=="--verify-vane-profiles") verifyVaneProfilesDir=value;
            else if(option=="--verify-fluid-templates") verifyFluidTemplatesDir=value;
            else if(option=="--author-fluid-templates") authorFluidTemplatesDir=value;
            else if(option=="--verify-presentation") verifyPresentationDir=value;
            else if(option=="--verify-navigation") verifyNavigationDir=value;
            else if(option=="--verify-design-workspace") verifyDesignWorkspaceDir=value;
            else if(option=="--verify-fluid-physics") verifyFluidPhysicsDir=value;
            else if(option=="--verify-fluid-gg") verifyFluidGgDir=value;
            else if(option=="--verify-console") verifyConsoleDir=value;
            else if(option=="--verify-critical-fill") verifyCriticalFillDir=value;
            else if(option=="--verify-limit-search") verifyLimitSearchDir=value;
            else if(option=="--verify-channel-physics") verifyChannelPhysicsDir=value;
            else if(option=="--verify-channel-authoring") verifyChannelAuthoringDir=value;
            else if(option=="--verify-ide-editor") verifyIdeEditorDir=value;
            else if(option=="--verify-ide-writing") verifyIdeWritingDir=value;
            else if(option=="--verify-ide-navigation") verifyIdeNavigationDir=value;
            else if(option=="--verify-ide-diagnostics") verifyIdeDiagnosticsDir=value;
            else if(option=="--verify-ide-session") verifyIdeSessionDir=value;
            else if(option=="--verify-ide-preview") verifyIdePreviewDir=value;
            else if(option=="--verify-ide-binding-latency") verifyIdeBindingLatencyDir=value;
            else if(option=="--verify-ide-math") verifyIdeMathDir=value;
            else if(option=="--verify-ide-port-selectors") verifyIdePortSelectorsDir=value;
            else if(option=="--verify-ide-port-transform-definitions") verifyIdePortTransformDefinitionsDir=value;
            else if(option=="--verify-ide-port-tolerances") verifyIdePortTolerancesDir=value;
            else if(option=="--verify-ide-port-view-transforms") verifyIdePortViewTransformsDir=value;
            else if(option=="--verify-ide-port-torus-display") verifyIdePortTorusDisplayDir=value;
            else if(option=="--verify-ide-port-strings") verifyIdePortStringsDir=value;
            else if(option=="--verify-ide-port-special") verifyIdePortSpecialDir=value;
            else if(option=="--verify-ide-port-simplex") verifyIdePortSimplexDir=value;
            else if(option=="--verify-ide-port-targets") verifyIdePortTargetsDir=value;
            else if(option=="--verify-ide-port-variables") verifyIdePortVariablesDir=value;
            else if(option=="--verify-ide-port-runtime-commands") verifyIdePortRuntimeCommandsDir=value;
            else if(option=="--verify-ide-port-periodic") verifyIdePortPeriodicDir=value;
            else if(option=="--verify-ide-port-references") verifyIdePortReferencesDir=value;
            else if(option=="--verify-ide-port-quantity-methods") verifyIdePortQuantityMethodsDir=value;
            else if(option=="--verify-ide-port-quantities") verifyIdePortQuantitiesDir=value;
            else if(option=="--verify-ide-port-output") verifyIdePortOutputDir=value;
            else if(option=="--verify-ide-port-physical-settings") verifyIdePortPhysicalSettingsDir=value;
            else if(option=="--verify-ide-port-metric-view") verifyIdePortMetricViewDir=value;
            else if(option=="--verify-ide-port-macros") verifyIdePortMacrosDir=value;
            else if(option=="--verify-ide-port-internals") verifyIdePortInternalsDir=value;
            else if(option=="--verify-ide-port-lexical") verifyIdePortLexicalDir=value;
            else if(option=="--verify-ide-port-integrands") verifyIdePortIntegrandsDir=value;
            else if(option=="--verify-ide-port-legacy-energies") verifyIdePortLegacyEnergiesDir=value;
            else if(option=="--verify-ide-port-geometry-calls") verifyIdePortGeometryCallsDir=value;
            else if(option=="--verify-ide-port-file-commands") verifyIdePortFileCommandsDir=value;
            else if(option=="--verify-ide-port-evolution-settings") verifyIdePortEvolutionSettingsDir=value;
            else if(option=="--verify-ide-port-element-values") verifyIdePortElementValuesDir=value;
            else if(option=="--verify-ide-port-element-ops") verifyIdePortElementOpsDir=value;
            else if(option=="--verify-ide-port-element-flags") verifyIdePortElementFlagsDir=value;
            else if(option=="--verify-ide-port-attributes") verifyIdePortAttributesDir=value;
            else if(option=="--verify-ide-port-arrays") verifyIdePortArraysDir=value;
            else if(option=="--verify-ide-port-aliases") verifyIdePortAliasesDir=value;
            else if(option=="--verify-ide-port-debugger") verifyIdePortDebuggerDir=value;
            else if(option=="--verify-ide-port-chrome") verifyIdePortChromeDir=value;
            else if(option=="--verify-ide-port-definitions") verifyIdePortDefinitionsDir=value;
            else if(option=="--verify-regime-map") verifyRegimeMapDir=value;
            else if(option=="--verify-research-ui") verifyResearchUiDir=value;
            else if(option=="--verify-agent-attach"||option=="--verify-mcp-attach"||option=="--verify-mcp-equivalence"||option=="--verify-mcp-capture") verifyAgentAttachDir=value;
            else if(option=="--verify-acceleration-ui") verifyAccelerationUiDir=value;
            else if(option=="--verify-agent") verifyAgentDir=value;
            else if(option=="--verify-automation") verifyAutomationDir=value;
            else if(option=="--verify-fluid-walls") verifyFluidWallsDir=value;
            else if(option=="--verify-fluid-multiphase") verifyFluidMultiphaseDir=value;
            else if(option=="--verify-fluid-core") verifyFluidCoreDir=value;
            else if(option=="--verify-workflow") verifyWorkflowDir=value;
            else if(option=="--verify-actions") verifyActionsDir=value;
            else if(option=="--verify-evolution") verifyEvolutionDir=value;
            else if(option=="--verify-model") verifyModelDir=value;
            else if(option=="--verify-analysis") verifyAnalysisDir=value;
            else if(option=="--verify-critical-point") verifyCriticalPointDir=value;
            else if(option=="--verify-display") verifyDisplayDir=value;
            else if(option=="--verify-files") verifyFilesDir=value;
            // Phase 20: the checkpoint store lives inside the run's own
            // evidence directory, so the gate writes nothing to the user's
            // application data.
            else if(option=="--verify-checkpoints") { verifyCheckpointsDir=value;
                shell.checkpointRoot=QDir(QFileInfo(value).absoluteFilePath()).filePath("store"); }
            else if(option=="--verify-startup") verifyStartupDir=value;
            else if(option=="--verify-session") verifySessionDir=value;
            else if(option=="--verify-session-files") verifySessionFilesDir=value;
            else if(option=="--verify-external-io") verifyExternalIODir=value;
            else if(option=="--verify-display-entry") verifyDisplayEntryDir=value;
            else if(option=="--verify-display-text") verifyDisplayTextDir=value;
            else if(option=="--verify-display-backend") verifyDisplayBackendDir=value;
            else if(option=="--verify-jiggle") verifyJiggleDir=value;
            else if(option=="--verify-topology-toggles") verifyTopologyTogglesDir=value;
            else if(option=="--verify-merge-rebody") verifyMergeRebodyDir=value;
            else if(option=="--verify-delete-dissolve") verifyDeleteDissolveDir=value;
            else if(option=="--verify-torus-duplicate") verifyTorusDuplicateDir=value;
            else if(option=="--verify-model-order") verifyModelOrderDir=value;
            else if(option=="--verify-runtime-attributes") verifyRuntimeAttributesDir=value;
            else if(option=="--verify-element-creation") verifyElementCreationDir=value;
            else if(option=="--verify-element-orientation") verifyElementOrientationDir=value;
            else if(option=="--verify-element-reports") verifyElementReportsDir=value;
            else if(option=="--verify-energy-force") verifyEnergyForceDir=value;
            else if(option=="--verify-geometry-queries") verifyGeometryQueriesDir=value;
            else if(option=="--verify-info-queries") verifyInfoQueriesDir=value;
            else if(option=="--verify-quantity-tools") verifyQuantityToolsDir=value;
            else if(option=="--verify-curvature-settings") verifyCurvatureSettingsDir=value;
            else if(option=="--verify-second-order") verifySecondOrderDir=value;
            else if(option=="--verify-flow-models") verifyFlowModelsDir=value;
            else if(option=="--verify-numeric-settings") verifyNumericSettingsDir=value;
            else if(option=="--verify-output-settings") verifyOutputSettingsDir=value;
            else if(option=="--verify-memory-diagnostics") verifyMemoryDiagnosticsDir=value;
            else if(option=="--verify-platform-toggles") verifyPlatformTogglesDir=value;
            else if(option=="--verify-optional-builds") verifyOptionalBuildsDir=value;
            else if(option=="--verify-usability") verifyUsabilityDir=value;
            else if(option=="--verify-layout") verifyLayoutDir=value;
            else if(option=="--verify-package") verifyPackageDir=QFileInfo(value).absoluteFilePath();
            else if(option=="--verify-qa-inventory") verifyQaInventoryDir=value;
            else if(option=="--verify-qa-explore") verifyQaExploreDir=value;
            else if(option=="--verify-ui-sweep") verifyUiSweepDir=value;
            else if(option=="--monkey") uiSweepSeed=value.toULongLong();
            else if(option=="--steps") uiSweepSteps=value.toInt();
            else if(option=="--verify-qa-forms") verifyQaFormsDir=value;
            else if(option=="--verify-qa-pairwise") verifyQaPairwiseDir=value;
            else if(option=="--verify-topology-settings") verifyTopologySettingsDir=value;
            else if(option=="--verify-optimization") verifyOptimizationDir=value;
            else if(option=="--verify-gravity") verifyGravityDir=value;
            else if(option=="--verify-camera-commands") verifyCameraCommandsDir=value;
            else if(option=="--verify-worker-crash") verifyCrash=value;
            else if(option=="--verify-startup-failure") verifyStartup=value;
            else if(!routes.parse(option,value)) return 2;
            if (!value.isEmpty() && (option.startsWith("--verify-") || option == "--author-fluid-templates"))
                verifying.append(value);
        }
        // Phase 23: an installed GUI started in its install directory (or
        // in one it cannot write) works in <Documents>/Surface Evolver, and
        // its own file dialogs start there too.
        if(!testProfile.isEmpty()) {
            directory=QDir(testProfile).filePath("workspace");
            QDir::setCurrent(directory);
        } else if(!directoryGiven) {
            const auto chosen=Install::defaultWorkingDirectory(directory);
            if(chosen!=directory && QDir::setCurrent(chosen)) directory=QDir::currentPath();
        }
        if(!verifyUiSweepDir.isEmpty()) {
            // Try the cube looks under the engine working directory. Keep
            // that shortcut and every restart on the sweep's private copy.
            if(!model.isEmpty() || !Install::samplesDirectory().isEmpty()) {
                qCritical("UI sweep requires a source build and no startup model");
                return 2;
            }
            directory=QDir(verifyUiSweepDir).absoluteFilePath("input-"+QUuid::createUuid().toString(QUuid::Id128));
            if(!QDir().mkpath(directory+"/fe") || !QFile::copy("fe/cube.fe",directory+"/fe/cube.fe")) {
                qCritical("Cannot stage UI sweep cube");
                return 2;
            }
        }
        // D-299: only this route tests the walls that a load shows by itself.
        if(!verifying.isEmpty() && verifyConstraintSurfacesDir.isEmpty()) shell.setProperty("constraintDefaultOff",true);
        // D-314: after an update the program opens where it was.
        Update::Resume resume;
        if((personal || (testModeRequested && !testUnattended)) && verifying.isEmpty()) {
            resume=Update::takeResume();
            if(model.isEmpty()) model=resume.model; else resume.present=false;
        }
        auto engine=new Engine(&shell); shell.attachEngine(engine);
        engine->options=TestWritePolicy::engineOptions(engine->options);
        if(!model.isEmpty()) shell.noteModelLoaded(model,-1,true);
        // Phase 19: a workspace records the engine's own command-line options,
        // which `src/tmain.c` reads once at startup, so applying a recorded
        // launch profile means starting a fresh isolated engine with it.
        shell.relaunchRequested=[&,directory,enginePath=executable]
                (const QStringList &options,const QString &wanted) {
            if(!QFileInfo(enginePath).isFile()) return;
            const auto next=TestWritePolicy::engineOptions(options);
            shell.replaceEngine(next,wanted,enginePath,directory);
        };
        shell.restartRequested=[&,directory,enginePath=executable]() mutable {
            if(!QFileInfo(enginePath).isFile()) {
                const auto selected=QFileDialog::getOpenFileName(&shell,"Choose Evolver engine",
                    directory,"Evolver engine (*.exe);;All files (*)");
                if(selected.isEmpty()) return;
                enginePath=QFileInfo(selected).absoluteFilePath();
            }
            // 21ad: a restart keeps the launch profile the engine ran with, so
            // an engine that -x ended comes back with -x.
            shell.replaceEngine(shell.engine->options,shell.loadedModelPath,enginePath,directory);
        };
        engine->launch(executable,model,directory);
        if (splash) Boot::followStartup(*splash,shell);
        if (!verifyTestModeDir.isEmpty()) QTimer::singleShot(1000,&shell,[&] {
            app.exit(verifyTestMode(shell,verifyTestModeDir,nativeBefore));
        });
        if (!verifyUiRealInputDir.isEmpty()) QTimer::singleShot(1000,&shell,[&] {
            app.exit(Assist::verifyRealInput(shell,verifyUiRealInputDir));
        });
        if (!verifyUiInventoryDir.isEmpty()) QTimer::singleShot(1000,&shell,[&] {
            app.exit(Assist::verifyUiInventory(shell,verifyUiInventoryDir));
        });
        if (!verifyUiCaptureDir.isEmpty()) QTimer::singleShot(1000,&shell,[&] {
            app.exit(Assist::verifyUiCapture(shell,verifyUiCaptureDir));
        });
        const bool routeRunning = !verifying.isEmpty() && !routes.usesStartupPreference();
        const QString preference = appSettings().value("startup/workspace").toString();
        if (resume.present)
            QTimer::singleShot(0, &shell, [&shell, resume] { Update::restorePlace(shell, resume); });
        else if (startWorkspace(!model.isEmpty(), routeRunning, preference) == StartWorkspace::Design)
            QTimer::singleShot(0, &shell, [&shell] { shell.startUntitledDesign(); });
        if(!verification.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verification] {
            app.exit(verifyBridge(shell,*engine,verification));
        });
        if(!verifyTankReferenceDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyTankReferenceDir] {
            app.exit(verifyTankReference(shell,*engine,verifyTankReferenceDir));
        });
        if(!verifyLiveGeometryDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyLiveGeometryDir] {
            app.exit(verifyLiveGeometry(shell,*engine,verifyLiveGeometryDir));
        });
        if(!verifyConstraintSurfacesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyConstraintSurfacesDir] {
            app.exit(verifyConstraintSurfaces(shell,*engine,verifyConstraintSurfacesDir));
        });
        if(!verifyStateDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyStateDir] {
            app.exit(verifyState(shell,*engine,verifyStateDir));
        });
        if(!verifyGeometryDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyGeometryDir] {
            app.exit(verifyGeometry(shell,*engine,verifyGeometryDir));
        });
        if(!verifySketchDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifySketchDir] {
            app.exit(verifySketch(shell,*engine,verifySketchDir));
        });
        if (!verifySketchToolsDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifySketchToolsDir] {
            app.exit(verifySketchTools(shell, *engine, verifySketchToolsDir));
        });
        if (!verifyTankFamilyDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyTankFamilyDir] {
            app.exit(verifyTankFamily(shell, *engine, verifyTankFamilyDir));
        });
        if (!verifySteadySpinDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifySteadySpinDir] {
            app.exit(verifySteadySpin(shell, *engine, verifySteadySpinDir));
        });
        if (!verifyPlanarCavityDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyPlanarCavityDir] {
            app.exit(verifyPlanarCavity(shell, *engine, verifyPlanarCavityDir));
        });
        if (!verifyDesignCommandsDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyDesignCommandsDir] {
            app.exit(verifyDesignCommands(shell, *engine, verifyDesignCommandsDir));
        });
        if (!verifyCadImportDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyCadImportDir] {
            app.exit(verifyCadImport(shell, *engine, verifyCadImportDir));
        });
        if (!verifyCadSectionDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyCadSectionDir] {
            app.exit(verifyCadSection(shell, *engine, verifyCadSectionDir));
        });
        if (!verifyDesignBooleansDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyDesignBooleansDir] {
            app.exit(verifyDesignBooleans(shell, *engine, verifyDesignBooleansDir));
        });
        if (!verifyCadBodyDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyCadBodyDir] {
            app.exit(verifyCadBody(shell, *engine, verifyCadBodyDir));
        });
        if (!verifyDesignModifyDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyDesignModifyDir] {
            app.exit(verifyDesignModify(shell, *engine, verifyDesignModifyDir));
        });
        if (!verifyCadReimportDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyCadReimportDir] {
            app.exit(verifyCadReimport(shell, *engine, verifyCadReimportDir));
        });
        if (!verifyCadConvertDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyCadConvertDir] {
            app.exit(verifyCadConvert(shell, *engine, verifyCadConvertDir));
        });
        if (!verifyDesignInteractionDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyDesignInteractionDir] {
            app.exit(verifyDesignInteraction(shell, *engine, verifyDesignInteractionDir));
        });
        if (!verifyDesignSaveFollowDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyDesignSaveFollowDir] {
            app.exit(verifyDesignSaveFollow(shell, *engine, verifyDesignSaveFollowDir));
        });
        if (!verifyMotionDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyMotionDir] {
            app.exit(verifyMotion(shell, *engine, verifyMotionDir));
        });
        if (!verifyControlLedgerDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyControlLedgerDir] {
            app.exit(verifyControlLedger(shell, *engine, verifyControlLedgerDir));
        });
        if (!verifyWorkspaceNavigationDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyWorkspaceNavigationDir] {
            app.exit(verifyWorkspaceNavigation(shell, *engine, verifyWorkspaceNavigationDir));
        });
        if (!verifyVisualOverhaulDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyVisualOverhaulDir] {
            app.exit(verifyVisualOverhaul(shell, *engine, verifyVisualOverhaulDir));
        });
        if (!verifyWorkspaceVisualDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyWorkspaceVisualDir] {
            app.exit(verifyWorkspaceVisual(shell, *engine, verifyWorkspaceVisualDir));
        });
        if (!verifyTutorialDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyTutorialDir] {
            app.exit(verifyTutorial(shell, *engine, verifyTutorialDir));
        });
        if (!verifyTutorialExerciseDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyTutorialExerciseDir] {
            app.exit(verifyTutorialExercise(shell, *engine, verifyTutorialExerciseDir));
        });
        if (!verifyTutorialPracticeDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyTutorialPracticeDir] {
            app.exit(verifyTutorialPractice(shell, *engine, verifyTutorialPracticeDir));
        });
        if (!verifyTutorialAuthorDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyTutorialAuthorDir] {
            app.exit(verifyTutorialAuthor(shell, *engine, verifyTutorialAuthorDir));
        });
        if (!verifyTutorialCoachDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyTutorialCoachDir] {
            app.exit(verifyTutorialCoach(shell, *engine, verifyTutorialCoachDir));
        });
        if (!verifyControlHelpDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyControlHelpDir] {
            app.exit(verifyControlHelp(shell, *engine, verifyControlHelpDir));
        });
        if (!verifyAgentOverlayDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyAgentOverlayDir] {
            app.exit(verifyAgentOverlay(shell, *engine, verifyAgentOverlayDir));
        });
        if (!verifyAgentChatDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyAgentChatDir] {
            app.exit(verifyAgentChat(shell, *engine, verifyAgentChatDir));
        });
        if (!verifyEditorAssistDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyEditorAssistDir] {
            app.exit(verifyEditorAssist(shell, *engine, verifyEditorAssistDir));
        });
        if (!verifyAgentDriveDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyAgentDriveDir] {
            app.exit(verifyAgentDrive(shell, *engine, verifyAgentDriveDir));
        });
        if (!verifyTutorialP5Dir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyTutorialP5Dir] {
            app.exit(verifyTutorialP5(shell, *engine, verifyTutorialP5Dir));
        });
        if (!verifyTutorialTubeDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyTutorialTubeDir] {
            app.exit(verifyTutorialTube(shell, *engine, verifyTutorialTubeDir));
        });
        if (!verifyDesignDatafileDir.isEmpty()) QTimer::singleShot(1000, &shell, [&, engine, verifyDesignDatafileDir] {
            app.exit(verifyDesignDatafile(shell, *engine, verifyDesignDatafileDir));
        });
        if(!verifyVisualFixesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyVisualFixesDir] {
            app.exit(verifyVisualFixes(shell,*engine,verifyVisualFixesDir));
        });
        if(!verifyDesignLayoutDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyDesignLayoutDir] {
            app.exit(verifyDesignLayout(shell,*engine,verifyDesignLayoutDir));
        });
        routes.schedule(shell,*engine);
        if(!verifyEvolveStartDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyEvolveStartDir] {
            app.exit(verifyEvolveStart(shell,*engine,verifyEvolveStartDir));
        });
        if(!verifyEvolveDropDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyEvolveDropDir,model] {
            app.exit(verifyEvolveDrop(shell,*engine,verifyEvolveDropDir,model));
        });
        if(!verifyFluidTemplatesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyFluidTemplatesDir] {
            app.exit(verifyFluidTemplates(shell,*engine,verifyFluidTemplatesDir));
        });
        // FM7.1: rebuilds the template library through the Design workspace controls.
        if(!authorFluidTemplatesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,authorFluidTemplatesDir] {
            app.exit(authorFluidTemplates(shell,*engine,authorFluidTemplatesDir));
        });
        if(!verifyFluidResultsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyFluidResultsDir] {
            app.exit(verifyFluidResults(shell,*engine,verifyFluidResultsDir));
        });
        if(!verifyFluidSweepDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyFluidSweepDir] {
            app.exit(verifyFluidSweep(shell,*engine,verifyFluidSweepDir));
        });
        if(!verifyFluidVanesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyFluidVanesDir] {
            app.exit(verifyFluidVanes(shell,*engine,verifyFluidVanesDir));
        });
        if(!verifyVisualStylesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyVisualStylesDir] {
            app.exit(verifyVisualStyles(shell,*engine,verifyVisualStylesDir));
        });
        if(!verifyPresentationDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyPresentationDir] {
            app.exit(verifyPresentation(shell,*engine,verifyPresentationDir));
        });
        if(!verifyNavigationDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyNavigationDir] {
            app.exit(verifyNavigation(shell,*engine,verifyNavigationDir));
        });
        if(!verifyDesignWorkspaceDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyDesignWorkspaceDir] {
            app.exit(verifyDesignWorkspace(shell,*engine,verifyDesignWorkspaceDir));
        });
        if(!verifyFluidPhysicsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyFluidPhysicsDir] {
            app.exit(verifyFluidPhysics(shell,*engine,verifyFluidPhysicsDir));
        });
        if(!verifyCriticalFillDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyCriticalFillDir] { app.exit(verifyCriticalFill(shell,*engine,verifyCriticalFillDir)); });
        if(!verifyLimitSearchDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyLimitSearchDir] { app.exit(verifyLimitSearch(shell,*engine,verifyLimitSearchDir)); });
        if(!verifyChannelPhysicsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyChannelPhysicsDir] { app.exit(verifyChannelPhysics(shell,*engine,verifyChannelPhysicsDir)); });
        if(!verifyChannelAuthoringDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyChannelAuthoringDir] { app.exit(verifyChannelAuthoring(shell,*engine,verifyChannelAuthoringDir)); });
        if(!verifyIdeEditorDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyIdeEditorDir] { app.exit(verifyIdeEditor(shell,*engine,verifyIdeEditorDir)); });
        if(!verifyIdeWritingDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyIdeWritingDir] { app.exit(verifyIdeWriting(shell,*engine,verifyIdeWritingDir)); });
        if(!verifyIdeNavigationDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyIdeNavigationDir] { app.exit(verifyIdeNavigation(shell,*engine,verifyIdeNavigationDir)); });
        if(!verifyIdeDiagnosticsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyIdeDiagnosticsDir] { app.exit(verifyIdeDiagnostics(shell,*engine,verifyIdeDiagnosticsDir)); });
        if(!verifyIdePreviewDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyIdePreviewDir] { app.exit(verifyIdePreview(shell,*engine,verifyIdePreviewDir)); });
        if(!verifyIdeBindingLatencyDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyIdeBindingLatencyDir] {
            app.exit(verifyIdeBindingLatency(shell,*engine,verifyIdeBindingLatencyDir));
        });
        if(!verifyIdeSessionDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyIdeSessionDir] { app.exit(verifyIdeSession(shell,*engine,verifyIdeSessionDir)); });
        if(!verifyIdeMathDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyIdeMathDir] { app.exit(verifyIdeMath(shell,*engine,verifyIdeMathDir)); });
        if(!verifyIdePortSelectorsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortSelectorsDir,executable] { app.exit(verifyIdePortSelectors(shell,*shell.engine,executable,verifyIdePortSelectorsDir)); });
        if(!verifyIdePortTransformDefinitionsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortTransformDefinitionsDir,executable] { app.exit(verifyIdePortTransformDefinitions(shell,*shell.engine,executable,verifyIdePortTransformDefinitionsDir)); });
        if(!verifyIdePortTolerancesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortTolerancesDir,executable] { app.exit(verifyIdePortTolerances(shell,*shell.engine,executable,verifyIdePortTolerancesDir)); });
        if(!verifyIdePortViewTransformsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortViewTransformsDir,executable] { app.exit(verifyIdePortViewTransforms(shell,*shell.engine,executable,verifyIdePortViewTransformsDir)); });
        if(!verifyIdePortTorusDisplayDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortTorusDisplayDir,executable] { app.exit(verifyIdePortTorusDisplay(shell,*shell.engine,executable,verifyIdePortTorusDisplayDir)); });
        if(!verifyIdePortStringsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortStringsDir,executable] { app.exit(verifyIdePortStrings(shell,*shell.engine,executable,verifyIdePortStringsDir)); });
        if(!verifyIdePortSpecialDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortSpecialDir,executable] { app.exit(verifyIdePortSpecial(shell,*shell.engine,executable,verifyIdePortSpecialDir)); });
        if(!verifyIdePortSimplexDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortSimplexDir,executable] { app.exit(verifyIdePortSimplex(shell,*shell.engine,executable,verifyIdePortSimplexDir)); });
        if(!verifyIdePortTargetsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortTargetsDir,executable] { app.exit(verifyIdePortTargets(shell,*shell.engine,executable,verifyIdePortTargetsDir)); });
        if(!verifyIdePortVariablesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortVariablesDir,executable] { app.exit(verifyIdePortVariables(shell,*shell.engine,executable,verifyIdePortVariablesDir)); });
        if(!verifyIdePortRuntimeCommandsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortRuntimeCommandsDir,executable] { app.exit(verifyIdePortRuntimeCommands(shell,*shell.engine,executable,verifyIdePortRuntimeCommandsDir)); });
        if(!verifyIdePortPeriodicDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortPeriodicDir,executable] { app.exit(verifyIdePortPeriodic(shell,*shell.engine,executable,verifyIdePortPeriodicDir)); });
        if(!verifyIdePortReferencesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortReferencesDir,executable] { app.exit(verifyIdePortReferences(shell,*shell.engine,executable,verifyIdePortReferencesDir)); });
        if(!verifyIdePortQuantityMethodsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortQuantityMethodsDir,executable] { app.exit(verifyIdePortQuantityMethods(shell,*shell.engine,executable,verifyIdePortQuantityMethodsDir)); });
        if(!verifyIdePortQuantitiesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortQuantitiesDir,executable] { app.exit(verifyIdePortQuantities(shell,*shell.engine,executable,verifyIdePortQuantitiesDir)); });
        if(!verifyIdePortOutputDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortOutputDir,executable] { app.exit(verifyIdePortOutput(shell,*shell.engine,executable,verifyIdePortOutputDir)); });
        if(!verifyIdePortPhysicalSettingsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortPhysicalSettingsDir,executable] { app.exit(verifyIdePortPhysicalSettings(shell,*shell.engine,executable,verifyIdePortPhysicalSettingsDir)); });
        if(!verifyIdePortMetricViewDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortMetricViewDir,executable] { app.exit(verifyIdePortMetricView(shell,*shell.engine,executable,verifyIdePortMetricViewDir)); });
        if(!verifyIdePortMacrosDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortMacrosDir,executable] { app.exit(verifyIdePortMacros(shell,*shell.engine,executable,verifyIdePortMacrosDir)); });
        if(!verifyIdePortInternalsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortInternalsDir,executable] { app.exit(verifyIdePortInternals(shell,*shell.engine,executable,verifyIdePortInternalsDir)); });
        if(!verifyIdePortLexicalDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortLexicalDir,executable] { app.exit(verifyIdePortLexical(shell,*shell.engine,executable,verifyIdePortLexicalDir)); });
        if(!verifyIdePortIntegrandsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortIntegrandsDir,executable] { app.exit(verifyIdePortIntegrands(shell,*shell.engine,executable,verifyIdePortIntegrandsDir)); });
        if(!verifyIdePortLegacyEnergiesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortLegacyEnergiesDir,executable] { app.exit(verifyIdePortLegacyEnergies(shell,*shell.engine,executable,verifyIdePortLegacyEnergiesDir)); });
        if(!verifyIdePortGeometryCallsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortGeometryCallsDir,executable] { app.exit(verifyIdePortGeometryCalls(shell,*shell.engine,executable,verifyIdePortGeometryCallsDir)); });
        if(!verifyIdePortFileCommandsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortFileCommandsDir,executable] { app.exit(verifyIdePortFileCommands(shell,*shell.engine,executable,verifyIdePortFileCommandsDir)); });
        if(!verifyIdePortEvolutionSettingsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortEvolutionSettingsDir,executable] { app.exit(verifyIdePortEvolutionSettings(shell,*shell.engine,executable,verifyIdePortEvolutionSettingsDir)); });
        if(!verifyIdePortElementValuesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortElementValuesDir,executable] { app.exit(verifyIdePortElementValues(shell,*shell.engine,executable,verifyIdePortElementValuesDir)); });
        if(!verifyIdePortElementOpsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortElementOpsDir,executable] { app.exit(verifyIdePortElementOps(shell,*shell.engine,executable,verifyIdePortElementOpsDir)); });
        if(!verifyIdePortElementFlagsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortElementFlagsDir,executable] { app.exit(verifyIdePortElementFlags(shell,*shell.engine,executable,verifyIdePortElementFlagsDir)); });
        if(!verifyIdePortAttributesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortAttributesDir,executable] { app.exit(verifyIdePortAttributes(shell,*shell.engine,executable,verifyIdePortAttributesDir)); });
        if(!verifyIdePortArraysDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortArraysDir,executable] { app.exit(verifyIdePortArrays(shell,*shell.engine,executable,verifyIdePortArraysDir)); });
        if(!verifyIdePortAliasesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortAliasesDir,executable] { app.exit(verifyIdePortAliases(shell,*shell.engine,executable,verifyIdePortAliasesDir)); });
        if(!verifyIdePortDebuggerDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortDebuggerDir,executable] { app.exit(verifyIdePortDebugger(shell,*shell.engine,executable,verifyIdePortDebuggerDir)); });
        if(!verifyIdePortChromeDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortChromeDir,executable] { app.exit(verifyIdePortChrome(shell,*shell.engine,executable,verifyIdePortChromeDir)); });
        if(!verifyIdePortDefinitionsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyIdePortDefinitionsDir,executable] { app.exit(verifyIdePortDefinitions(shell,*shell.engine,executable,verifyIdePortDefinitionsDir)); });
        if(!verifyRegimeMapDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyRegimeMapDir] { app.exit(verifyRegimeMap(shell,*engine,verifyRegimeMapDir)); });
        if(!verifyResearchUiDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyResearchUiDir] { app.exit(verifyResearchUi(shell,*engine,verifyResearchUiDir)); });
        if(!verifyAgentAttachDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyAgentAttachDir] { app.exit(verifyAgentAttach(shell,*engine,verifyAgentAttachDir)); });
        if(!verifyAccelerationUiDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyAccelerationUiDir] { app.exit(verifyAccelerationUi(shell,*engine,verifyAccelerationUiDir)); });
        if(!verifyAgentDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyAgentDir] {
            app.exit(verifyAgentDock(shell,*engine,verifyAgentDir));
        });
        if(!verifyAutomationDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyAutomationDir] {
            app.exit(verifyAutomation(shell,*engine,verifyAutomationDir));
        });
        if(!verifyConsoleDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyConsoleDir] {
            app.exit(verifyConsole(shell,*engine,verifyConsoleDir));
        });
        if(!verifyFluidGgDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyFluidGgDir] {
            app.exit(verifyFluidGg(shell,*engine,verifyFluidGgDir));
        });
        if(!verifyVaneProfilesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyVaneProfilesDir] {
            app.exit(verifyVaneProfiles(shell,*engine,verifyVaneProfilesDir));
        });
        if(!verifyFluidWallsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyFluidWallsDir] {
            app.exit(verifyFluidWalls(shell,*engine,verifyFluidWallsDir));
        });
        if(!verifyFluidMultiphaseDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyFluidMultiphaseDir] {
            app.exit(verifyFluidMultiphase(shell,*engine,verifyFluidMultiphaseDir));
        });
        if(!verifyFluidCoreDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyFluidCoreDir] {
            app.exit(verifyFluidCore(shell,*engine,verifyFluidCoreDir));
        });
        if(!verifyViewportDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyViewportDir] {
            app.exit(verifyViewport(shell,*engine,verifyViewportDir));
        });
        if(!verifyWorkflowDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyWorkflowDir] {
            app.exit(verifyWorkflow(shell,*engine,verifyWorkflowDir));
        });
        if(!verifyActionsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyActionsDir] {
            app.exit(verifyActions(shell,*engine,verifyActionsDir));
        });
        if(!verifyEvolutionDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyEvolutionDir] {
            app.exit(verifyEvolution(shell,*engine,verifyEvolutionDir));
        });
        if(!verifyModelDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyModelDir] {
            app.exit(verifyModel(shell,*engine,verifyModelDir));
        });
        if(!verifyCriticalPointDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyCriticalPointDir] {
            app.exit(verifyCriticalPoint(shell,*engine,verifyCriticalPointDir));
        });
        if(!verifyAnalysisDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyAnalysisDir] {
            app.exit(verifyAnalysis(shell,*engine,verifyAnalysisDir));
        });
        if(!verifyDisplayDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyDisplayDir] {
            app.exit(verifyDisplay(shell,*engine,verifyDisplayDir));
        });
        if(!verifyFilesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyFilesDir] {
            app.exit(verifyFiles(shell,*shell.engine,verifyFilesDir));
        });
        if(!verifyCheckpointsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyCheckpointsDir] {
            app.exit(verifyCheckpoints(shell,*shell.engine,verifyCheckpointsDir));
        });
        if(!verifyStartupDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyStartupDir,executable] {
            app.exit(verifyStartupOptions(shell,*shell.engine,executable,verifyStartupDir));
        });
        if(!verifySessionDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifySessionDir,executable] {
            app.exit(verifySession(shell,*shell.engine,executable,verifySessionDir));
        });
        if(!verifyExternalIODir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyExternalIODir,executable] {
            app.exit(verifyExternalIO(shell,*shell.engine,executable,verifyExternalIODir));
        });
        if(!verifyDisplayEntryDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyDisplayEntryDir,executable] {
            app.exit(verifyDisplayEntry(shell,*shell.engine,executable,verifyDisplayEntryDir));
        });
        if(!verifyDisplayTextDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyDisplayTextDir,executable] {
            app.exit(verifyDisplayText(shell,*shell.engine,executable,verifyDisplayTextDir));
        });
        if(!verifyDisplayBackendDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyDisplayBackendDir,executable] {
            app.exit(verifyDisplayBackend(shell,*shell.engine,executable,verifyDisplayBackendDir));
        });
        if(!verifyJiggleDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyJiggleDir,executable] {
            app.exit(verifyJiggle(shell,*shell.engine,executable,verifyJiggleDir));
        });
        if(!verifyTopologyTogglesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyTopologyTogglesDir,executable] {
            app.exit(verifyTopologyToggles(shell,*shell.engine,executable,verifyTopologyTogglesDir));
        });
        if(!verifyMergeRebodyDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyMergeRebodyDir,executable] {
            app.exit(verifyMergeRebody(shell,*shell.engine,executable,verifyMergeRebodyDir));
        });
        if(!verifyDeleteDissolveDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyDeleteDissolveDir,executable] {
            app.exit(verifyDeleteDissolve(shell,*shell.engine,executable,verifyDeleteDissolveDir));
        });
        if(!verifyTorusDuplicateDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyTorusDuplicateDir,executable] {
            app.exit(verifyTorusDuplicate(shell,*shell.engine,executable,verifyTorusDuplicateDir));
        });
        if(!verifyModelOrderDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyModelOrderDir,executable] {
            app.exit(verifyModelOrder(shell,*shell.engine,executable,verifyModelOrderDir));
        });
        if(!verifyRuntimeAttributesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyRuntimeAttributesDir,executable] {
            app.exit(verifyRuntimeAttributes(shell,*shell.engine,executable,verifyRuntimeAttributesDir));
        });
        if(!verifyElementCreationDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyElementCreationDir,executable] {
            app.exit(verifyElementCreation(shell,*shell.engine,executable,verifyElementCreationDir));
        });
        if(!verifyElementOrientationDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyElementOrientationDir,executable] {
            app.exit(verifyElementOrientation(shell,*shell.engine,executable,verifyElementOrientationDir));
        });
        if(!verifyElementReportsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyElementReportsDir,executable] {
            app.exit(verifyElementReports(shell,*shell.engine,executable,verifyElementReportsDir));
        });
        if(!verifyEnergyForceDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyEnergyForceDir,executable] {
            app.exit(verifyEnergyForce(shell,*shell.engine,executable,verifyEnergyForceDir));
        });
        if(!verifyGeometryQueriesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyGeometryQueriesDir,executable] {
            app.exit(verifyGeometryQueries(shell,*shell.engine,executable,verifyGeometryQueriesDir));
        });
        if(!verifyInfoQueriesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyInfoQueriesDir,executable] {
            app.exit(verifyInfoQueries(shell,*shell.engine,executable,verifyInfoQueriesDir));
        });
        if(!verifyQuantityToolsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyQuantityToolsDir,executable] {
            app.exit(verifyQuantityTools(shell,*shell.engine,executable,verifyQuantityToolsDir));
        });
        if(!verifyCurvatureSettingsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyCurvatureSettingsDir,executable] {
            app.exit(verifyCurvatureSettings(shell,*shell.engine,executable,verifyCurvatureSettingsDir));
        });
        if(!verifySecondOrderDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifySecondOrderDir,executable] {
            app.exit(verifySecondOrder(shell,*shell.engine,executable,verifySecondOrderDir));
        });
        if(!verifyFlowModelsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyFlowModelsDir,executable] {
            app.exit(verifyFlowModels(shell,*shell.engine,executable,verifyFlowModelsDir));
        });
        if(!verifyNumericSettingsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyNumericSettingsDir,executable] {
            app.exit(verifyNumericSettings(shell,*shell.engine,executable,verifyNumericSettingsDir));
        });
        if(!verifyOutputSettingsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyOutputSettingsDir,executable] {
            app.exit(verifyOutputSettings(shell,*shell.engine,executable,verifyOutputSettingsDir));
        });
        if(!verifyMemoryDiagnosticsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyMemoryDiagnosticsDir,executable] {
            app.exit(verifyMemoryDiagnostics(shell,*shell.engine,executable,verifyMemoryDiagnosticsDir));
        });
        if(!verifyPlatformTogglesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyPlatformTogglesDir,executable] {
            app.exit(verifyPlatformToggles(shell,*shell.engine,executable,verifyPlatformTogglesDir));
        });
        if(!verifyOptionalBuildsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyOptionalBuildsDir,executable] {
            app.exit(verifyOptionalBuilds(shell,*shell.engine,executable,verifyOptionalBuildsDir));
        });
        if(!verifyUsabilityDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyUsabilityDir,executable] {
            app.exit(verifyUsability(shell,*shell.engine,executable,verifyUsabilityDir));
        });
        if(!verifyPackageDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyPackageDir,executable] {
            app.exit(verifyPackage(shell,*shell.engine,executable,verifyPackageDir));
        });
        if(!verifyQaInventoryDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyQaInventoryDir,executable] {
            app.exit(verifyQaInventory(shell,*shell.engine,executable,verifyQaInventoryDir));
        });
        if(!verifyUiSweepDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyUiSweepDir,uiSweepSeed,uiSweepSteps] {
            app.exit(verifyUiSweep(shell,*shell.engine,verifyUiSweepDir,uiSweepSeed,uiSweepSteps));
        });
        if(!verifyQaExploreDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyQaExploreDir,executable] {
            app.exit(verifyQaExplore(shell,*shell.engine,executable,verifyQaExploreDir));
        });
        if(!verifyQaFormsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyQaFormsDir,executable] {
            app.exit(verifyQaForms(shell,*shell.engine,executable,verifyQaFormsDir));
        });
        if(!verifyQaPairwiseDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyQaPairwiseDir,executable] {
            app.exit(verifyQaPairwise(shell,*shell.engine,executable,verifyQaPairwiseDir));
        });
        if(!verifyLayoutDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyLayoutDir,executable] {
            app.exit(verifyLayout(shell,*shell.engine,executable,verifyLayoutDir));
        });
        if(!verifyTopologySettingsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyTopologySettingsDir,executable] {
            app.exit(verifyTopologySettings(shell,*shell.engine,executable,verifyTopologySettingsDir));
        });
        if(!verifyOptimizationDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyOptimizationDir,executable] {
            app.exit(verifyOptimization(shell,*shell.engine,executable,verifyOptimizationDir));
        });
        if(!verifyGravityDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyGravityDir,executable] {
            app.exit(verifyGravity(shell,*shell.engine,executable,verifyGravityDir));
        });
        if(!verifyCameraCommandsDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifyCameraCommandsDir,executable] {
            app.exit(verifyCameraCommands(shell,*shell.engine,executable,verifyCameraCommandsDir));
        });
        if(!verifySessionFilesDir.isEmpty()) QTimer::singleShot(1000,&shell,[&,verifySessionFilesDir,executable] {
            app.exit(verifySessionFiles(shell,*shell.engine,executable,verifySessionFilesDir));
        });
        if(!verifyCrash.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyCrash] {
            app.exit(verifyWorkerCrash(shell,*engine,verifyCrash));
        });
        if(!verifyStartup.isEmpty()) QTimer::singleShot(1000,&shell,[&,engine,verifyStartup] {
            app.exit(verifyStartupFailure(shell,*engine,verifyStartup));
        });
    }
    const int code = app.exec();
    // Review R1: the route's terminal line. The regression runner requires it
    // to match the process exit code, so a route that stops early, or crashes
    // while the window is torn down after its last PASS, cannot pass.
    if (!routeEvidence.isEmpty()) {
        // Review R1 step 2: the executables this child actually resolved,
        // so the runner can reject a child that ran another engine.
        auto sha = [](const QString &path) {
            QFile f(path);
            if (path.isEmpty() || !f.open(QIODevice::ReadOnly)) return QByteArray("absent");
            QCryptographicHash h(QCryptographicHash::Sha256);
            h.addData(&f);
            return h.result().toHex();
        };
        QFile tools(QDir(routeEvidence).filePath("resolved-tools.txt"));
        if (tools.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            const QString gui = QCoreApplication::applicationFilePath();
            const QString engineFile = shell.engine ? shell.engine->executablePath() : QString();
            tools.write("gui " + sha(gui) + " " + QDir::toNativeSeparators(gui).toUtf8() + "\n");
            tools.write("engine " + sha(engineFile) + " " + QDir::toNativeSeparators(engineFile).toUtf8() + "\n");
        }
        QFile checks(QDir(routeEvidence).filePath("checks.txt"));
        if (checks.exists() && checks.open(QIODevice::Append | QIODevice::Text))
            checks.write("ROUTE-EXIT " + QByteArray::number(code) + "\n");
    }
    return code;
}
