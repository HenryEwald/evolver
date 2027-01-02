#pragma once
// 21ad - the engine's startup options.
//
// `src/tmain.c` reads its command-line options once, before the datafile, so
// the only way to change one is to start a new isolated engine with a new
// option list (phase 19's launch profile). The Startup options dialog composes
// that list from named controls; it never edits a free-text option line.
// Options this editor has no control for are kept exactly as recorded.
#include <QDialog>
#include <QList>
#include <QString>
#include <QStringList>

enum class StartWorkspace { Explore, Design };
// RD-17: a plain launch starts in the preferred workspace (Evolve, named
// Explore here, unless the user chose Design; D-309); --model and every --verify-* route keep Explore.
inline StartWorkspace startWorkspace(bool modelGiven, bool verifying, const QString &preference)
{
    if (modelGiven || verifying)
        return StartWorkspace::Explore;
    return preference == "design" ? StartWorkspace::Design : StartWorkspace::Explore;
}

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class SettingsStore;
class Shell;

struct StartupProfile
{
    QString commandFile;          // -f <file>
    bool exitOnError=false;       // -x
    bool exitOnWarning=false;     // -w (the engine then sets -x as well)
    bool echo=false;              // -e
    QString quantities;           // "", "-a", "-a-" or "-q"
    bool parserDebug=false;       // -d
    bool memoryDebug=false;       // -m
    bool errorToken=false;        // -E
    bool lexFlag=false;           // -l
    bool pause=false;             // -Z
    bool preserveIds=false;       // -i
    int threads=0;                // -p<n>; 0 means no -p option
    QStringList kept;             // recorded options with no control here
    // Reads an option list the way `src/tmain.c` does: one leading '-' option
    // per argument, `-f` taking the rest of its argument or the next one.
    static StartupProfile parse(const QStringList &options);
    QStringList options() const;
};

// One composable option: its spelling, what it does in the GUI engine as
// measured, and its local manual anchor in doc/general.htm.
struct StartupFlag
{
    QString id,spelling,title,effect,manualAnchor;
};
const QList<StartupFlag> &startupFlags();
const StartupFlag *startupFlag(const QString &id);

// The options Restart engine uses: the running engine's, with the Engine
// startup settings that wait for a restart in place of their old values
// (FIX-330). `why` is set when a waiting command file does not exist.
QStringList pendingStartupOptions(const Shell &shell,QString *why=nullptr);
// Stores the values an engine was started with, so none of them waits.
void syncStartupSettings(SettingsStore *store,const QStringList &options);

class StartupDialog : public QDialog
{
public:
    StartupDialog(Shell *shell);
    // Shows the given profile in the controls.
    void load(const QStringList &options);
    // The option list the controls compose, or an empty list with `why` set
    // when a control's value cannot be sent (a missing command file).
    QStringList composed(QString *why=nullptr) const;
    QString manualUrl(const QString &id) const;
    // Starts a new engine with the composed options and the loaded model.
    bool restart();

    QLineEdit *commandFile=nullptr;
    QCheckBox *exitOnError=nullptr,*exitOnWarning=nullptr,*echo=nullptr;
    QComboBox *quantities=nullptr;
    QSpinBox *threads=nullptr;
    QCheckBox *preserveIds=nullptr;
    QCheckBox *parserDebug=nullptr,*memoryDebug=nullptr,*errorToken=nullptr,
              *lexFlag=nullptr,*pause=nullptr;
    QLabel *kept=nullptr,*preview=nullptr,*status=nullptr,*current=nullptr;
    QPushButton *restartButton=nullptr;

private:
    Shell *shell;
    QStringList keptOptions;
    void refresh();
};
