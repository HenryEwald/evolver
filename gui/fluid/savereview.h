// gui/fluid/savereview.h
// The review a Design save shows when Generate reports problems: errors mean
// the saved .fe holds the design but no model, so Explore / Evolve opens an
// empty surface; warnings mean the model is generated with a caveat.
#pragma once
#include <QDialog>
#include <QStringList>
#include <QVector>

class QCheckBox;

namespace Fluid {
struct SaveIssue {
    bool error = false;
    QString title;    // short plain-language name of the problem
    QString detail;   // the generator's own message
    QString hint;     // what to change; empty when there is no specific advice
};
QVector<SaveIssue> saveIssues(const QStringList &errors, const QStringList &warnings);

class SaveReviewDialog : public QDialog {
public:
    // `datafile`: the save writes a .fe (an .evfd holds no model either way).
    SaveReviewDialog(QWidget *parent, const QString &fileName, bool datafile, const QVector<SaveIssue> &issues);
    // Warnings only: the user asked not to see this review for warnings again.
    bool skipWarningsLater() const;

private:
    QCheckBox *skipWarnings = nullptr;
};
}
