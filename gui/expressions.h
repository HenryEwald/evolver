#pragma once
// V06 - the visual expression builder.
//
// One expression is built as a typed tree (Authoring::Expressions::Expr) from
// a picker of catalog leaves, functions and operators, from exact literals and
// from imported text.  The formula view, the canonical source and the tree are
// three views of the same tree.  Nothing here evaluates the expression: the
// only numeric authority is the isolated engine, reached through an ordinary
// author-document commit (parameter value or body target volume) or by placing
// a `print` in the console input for the user to send.
#include "authoring/expression.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTreeWidget;
class Shell;

class ExpressionPanel : public QWidget
{
public:
    ExpressionPanel(Shell *shell,QWidget *parent=nullptr);

    Authoring::Expressions::Builder builder;
    Authoring::Expressions::Context context() const;
    QList<Authoring::Diagnostic> diagnostics() const;
    void refresh();
    // Picker entries are "kind:name" keys, for example "function:sqrt".
    bool pick(const QString &key);

    QLabel *formula=nullptr,*status=nullptr;
    QLineEdit *source=nullptr,*filter=nullptr,*literal=nullptr,*binding=nullptr,
              *importText=nullptr,*elementIndex=nullptr,*parameterName=nullptr;
    QTreeWidget *tree=nullptr;
    QListWidget *picker=nullptr,*problems=nullptr;
    QComboBox *operatorChoice=nullptr,*aggregateChoice=nullptr,*generatorChoice=nullptr,
              *elementChoice=nullptr,*contextChoice=nullptr,*target=nullptr;
    QCheckBox *withPredicate=nullptr;
    QPushButton *insert=nullptr,*insertIndexed=nullptr,*setLiteral=nullptr,*setString=nullptr,*combine=nullptr,
                *conditional=nullptr,*aggregate=nullptr,*aggregateManual=nullptr,*clear=nullptr,*undo=nullptr,
                *redo=nullptr,*importButton=nullptr,*commit=nullptr,*nextHole=nullptr,*manual=nullptr,
                *addOperand=nullptr,   // 21h
                *ofNamed=nullptr,*ofIndexed=nullptr,*throughSubelement=nullptr,*attributeIndex=nullptr;   // 21i
    QComboBox *elementName=nullptr;   // 21i: element names in scope

private:
    Shell *shell;
    bool refreshing=false;
    void populatePicker();
    void selectTreePath();
    void commitResult();
};
