#pragma once

#include <QByteArray>
#include <QString>
#include <QUrl>

class QMenu;
class QWidget;

namespace GitHub {
struct Release {
    QString tag;
    QUrl url;                  // the update package; empty when the release has none
    QByteArray sha256;
    qint64 size=0;
    QUrl page;                 // the release on GitHub
    QString notes;             // its description, Markdown
    QString version() const { return tag.mid(1); }
};

constexpr char site[]="https://github.com/HenryEwald/evolver";
// The newest release after `installed`. An error with a tag means the release
// exists but cannot be installed from here.
Release selectRelease(const QByteArray &json,const QString &installed,bool betas,QString &error,const QString &site=GitHub::site);
bool newer(const QString &version,const QString &than);
bool isBeta(const QString &version);
QUrl issueUrl(const QString &title,const QString &details);
void report(QWidget *window,const QString &summary={},const QString &description={},const QString &target={});
void addActions(QMenu *help,QWidget *window);
}

class Shell;
class Engine;
int verifyGithub(Shell &,Engine &,const QString &);
