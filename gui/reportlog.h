#pragma once
#include <QString>

class Shell;

namespace ReportLog {
void start(Shell &shell);
void diagnostic(const QString &severity,const QString &code);
void command(bool success);
void engineStopped(int exitCode);
QString session();
QString lastFailure();
}
