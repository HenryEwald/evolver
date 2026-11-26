#pragma once
// Editor math view (D-242, Task 2): a structure-only tree of one Evolver
// expression. It reproduces the precedence and associativity of
// src/command.yac (measured in planning/ide/validation/math-task-1) so the
// view can lay it out; it never evaluates anything (D-003, IDE-2). Unedited
// nodes print their own source slice, so print() returns the input bytes
// (IDE-8).
#include <QString>
#include <QStringView>
#include <QVector>

namespace Ide {

struct MathNode {
    enum class Kind { Number, Name, Call, Unary, Binary, Relation, Conditional, Group };
    Kind kind=Kind::Number;
    QString text;                // number or name spelling, operator, function name
    QVector<int> children;       // indices into MathTree::nodes, in source order
    int begin=0, end=0;          // UTF-16 slice of the source span
    bool edited=false;           // print canonically instead of the slice
};

struct MathTree {
    QString source;
    QVector<MathNode> nodes;
    int root=-1;
    bool ok() const { return root>=0; }
    static MathTree parse(QStringView expression);   // root -1 when any part is unsupported
    QString print() const;                           // == source when nothing is edited
    QString printNode(int index) const;
    QString latex() const;                           // for "Copy as LaTeX"
};

// Binding strength of a binary or relation operator, from the src/command.yac
// precedence block (lines 198-213); higher binds tighter, 0 when unknown.
// "u-" and "u+" name unary minus and plus (UMINUS_TOK, UPLUS_TOK).
int precedence(const QString &op);

}
