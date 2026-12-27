#pragma once
// Phase 11 - the shared action registry.
//
// One description of an operation serves the menus, the toolbar controls, the
// action search and the generated forms: the same parameter schema, the same
// capability rule, the same manual reference and the same command text. A
// control and a search result therefore cannot disagree about what will be
// sent, and every one of them still goes out through `Shell::dispatch`, the
// single dispatcher of D-031.
//
// The registry describes the engine's own command language. It never invents a
// spelling: each `commandTemplate` is a form that `src/command.yac` accepts,
// and each entry names the manual page that documents it.
#include <QDialog>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QPair>
#include <QString>
#include <QStringList>
#include <functional>

struct ParamSpec
{
    enum Kind {
        SelectedElement, // a captured, confirmed selection; never typed
        Count,       // a positive repetition count, e.g. the argument of `go`
        Number,      // a REAL literal or an Evolver expression evaluating to one
        Enum,        // one of a fixed set of engine words
        FilePath,    // a path, sent as an Evolver string literal
        Selector,    // an element generator, e.g. `edges where length > 0.1`
        Text,        // free text, sent verbatim
        Name,        // an Evolver identifier: a parameter, attribute or p1/p2
        Quoted       // free text, sent as an Evolver string literal
    };
    QString id, label, help;
    QString prompt; // Expected engine prompt substring for a reply field (21aj).
    Kind kind=Number;
    QString defaultValue;
    QStringList choices;                 // Enum
    qlonglong minimum=1,maximum=1000000; // Count
    bool mustExist=false;                // FilePath: the file has to be there
    bool directory=false;                // FilePath: an existing directory (21ae)
    bool optional=false;                 // empty is valid and adds no text (21ae)
    bool multiline=false;                // Quoted: positioned caption text (21ah1)
    bool orientedReference=false;        // SelectedElement: signed ordinal in typed reference (21aq)
    // A parameter that only applies when another parameter has a given value.
    // 21am1: dependsValue may list alternatives separated by '|', and a
    // leading '!' makes the parameter apply when the value is none of them.
    QString dependsOn,dependsValue;
    // V13a. Number: the Selector parameter whose generated elements this
    // expression is evaluated on, so a bare attribute such as `length` refers
    // to each generated element, as the engine's element_gen scope does.
    QString scopeFrom;
};

struct ActionSpec
{
    QString coverageRow; // Optional grouped operational inventory row.
    QString id;            // the id used in gui/commands/coverage.csv
    QString title,menu,summary,keywords;
    QString icon;          // optional Theme resource name (VP5 / VD-7)
    // D-174 / RD-1: placement in the Design ribbon. An empty ribbonTab keeps
    // the action off the ribbon; menus and action search are unaffected.
    QString ribbonTab;
    QString ribbonGroup;
    int ribbonOrder = 0;
    bool ribbonLarge = false;
    QString manualFile,manualAnchor;
    QString capability;    // published capability key; empty means no gate
    bool needsModel=true;
    // The single letter this operation is also spelled as, when it has one.
    // A datafile or a command can redefine a single letter (doc/single.htm),
    // so the registry never sends a bare letter: it sends an explicit word
    // command when the grammar has one, and otherwise the quoted form 'X',
    // which the lexer always resolves to the built-in meaning.
    QString letter;
    // The bare-letter spelling of exactly this operation, where one exists and
    // is equivalent. It is never the default: it is offered so a user who has
    // redefined the letter can deliberately run their own definition, and the
    // form says that is what it would do.
    QString letterTemplate;
    QString commandTemplate;             // {parameter} placeholders
    QList<ParamSpec> parameters;
};

namespace Actions {

const QList<ActionSpec> &all();
const ActionSpec *find(const QString &id);
// Named variants of the session.read inventory family (21af).
ActionSpec fileReadAction(const QString &scope);
QList<const ActionSpec *> search(const QString &query);

enum class Availability { Available, NeedsModel, Disabled, Unknown };
struct Status
{
    Availability state=Availability::Unknown;
    QString explanation;
    bool usable() const { return state==Availability::Available; }
};
// Capability filtering. `Unknown` is reported, never silently treated as
// disabled: an engine that has published no state yet, or a build that does
// not publish this capability key at all, is a different situation from a
// capability the engine published as false.
Status availability(const ActionSpec &,const QJsonObject &stateValues,bool haveState);

// Validation. Returns an empty string when the value is acceptable, and
// otherwise the reason, in the words shown to the user.
// `values` holds the form's other parameters; a Number with scopeFrom reads
// its generator from them.
// How the last solve of this model ended, from the published second_order
// object; empty when none ran or the engine does not publish it (D-285).
QString solveResult(const QJsonObject &stateValues);
QString validate(const ParamSpec &,const QString &value,
                 const QMap<QString,QString> &values=QMap<QString,QString>());
// The text this parameter contributes to the command.
QString substitute(const ParamSpec &,const QString &value);
// The exact command this action would send, or an empty string with `error`
// set when some parameter is not yet valid.
struct Preparation {
    Status capability;
    QString command,error;
    QStringList required,selectionFields,promptFields;
};
Preparation prepare(const ActionSpec &,const QMap<QString,QString> &values,
                    const QJsonObject &state,bool haveState,bool useLetter=false);
QString preview(const ActionSpec &,const QMap<QString,QString> &values,QString *error);
bool applies(const ParamSpec &,const QMap<QString,QString> &values);
// 21at: the ordered (expected prompt, reply) plan of a hessian_menu.* form,
// ending with the 0 that exits the menu; empty with `error` set when a reply
// is not valid.
QList<QPair<QString,QString>> hessianMenuReplies(const ActionSpec &,
    const QMap<QString,QString> &values,QString *error=nullptr);
// 21am2: top-level comma-separated arguments of a function call.
QStringList splitArguments(const QString &);
QMap<QString,QString> defaults(const ActionSpec &);

// An Evolver string literal: only the backslash and the quote need escaping.
QString quoteString(const QString &);
// The single letters the engine published as redefined in the loaded model.
QStringList redefinedLetters(const QJsonObject &stateValues);
// What this action can honestly say about its single letter, given what the
// engine has actually published. Empty for an action that has no letter.
QString letterDisclosure(const ActionSpec &,const QJsonObject &stateValues,
                         bool haveState);
// The local manual file for this action, resolved against the documentation
// directory; empty when the file is not there.
QString manualPath(const ActionSpec &,const QString &docRoot);
QString manualUrl(const ActionSpec &,const QString &docRoot);
// The documentation directory: the packaged doc/ of an installed GUI, else
// EVOLVERPATH's `doc` entry, else <cwd>/doc.
QString documentationRoot();

}

class QCheckBox;
class QDialogButtonBox;
class QFormLayout;
class QLabel;
class Shell;

// A dialog generated from an ActionSpec: one field per parameter, with its
// help, live validation, the exact command preview, the single-letter
// disclosure and a link to the local manual page.
class ActionForm : public QDialog
{
public:
    ActionForm(const ActionSpec &,Shell *,QWidget *parent);
    QString command() const { return previewText; }
    void setValue(const QString &id,const QString &value);
    QString value(const QString &id) const;
    QMap<QString,QString> values() const { return currentValues(); }
    void refresh();
    // V09: the same form edits an operation block of a program.  The button
    // becomes "Use in block" and hands the values to `use` instead of sending
    // anything; the engine's current availability does not gate authoring,
    // and the bare-letter choice is not offered (a block always emits the
    // explicit form).
    void setBlockMode(std::function<void(const QMap<QString,QString> &)> use);
    bool blockMode() const { return bool(blockUse); }
private:
    std::function<void(const QMap<QString,QString> &)> blockUse;
    const ActionSpec spec;
    Shell *shell;
    QMap<QString,QWidget *> fields;
    QMap<QString,QWidget *> rowLabels;
    QLabel *previewLabel=nullptr,*errorLabel=nullptr,*disclosureLabel=nullptr;
    QLabel *availabilityLabel=nullptr;
    QLabel *currentLabel=nullptr; // 21an: captured element's published value
    QCheckBox *useDefinition=nullptr;
    QDialogButtonBox *buttons=nullptr;
    QString previewText;
    QMap<QString,QString> currentValues() const;
};

// The action search: one filtered list over the same registry, showing each
// action's availability and the command it would send.
class ActionSearch : public QDialog
{
public:
    explicit ActionSearch(Shell *,QWidget *parent);
private:
    Shell *shell;
};
