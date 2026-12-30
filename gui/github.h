#pragma once

#include <QUrl>

class QMenu;
class QWidget;

namespace GitHub {
struct Release {
    QString tag;
    QUrl url;
    QByteArray sha256;
    qint64 size=0;
};

Release selectRelease(const QByteArray &json,const QString &installed,QString &error);
bool verifyInstaller(const QString &path,const Release &release);
QUrl issueUrl(const QString &title,const QString &details);
void report(QWidget *window,const QString &summary={},const QString &description={},const QString &target={});
void addActions(QMenu *help,QWidget *window);
}

class Shell;
class Engine;
int verifyGithub(Shell &,Engine &,const QString &);
