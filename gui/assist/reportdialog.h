#pragma once
// D-258 Task 10: Report broken on a control's help card (plan section 4.7).
#include <QString>
class QWidget;
// Asks what was tried and what happened, then records a user entry for the
// control `target` in the configured fix ledger. Returns the FIX-nnn id, or
// an empty string when the user cancels. `path` receives the ledger's path.
QString reportBroken(QWidget *parent, const QString &target, const QString &title, QString *path = nullptr);
