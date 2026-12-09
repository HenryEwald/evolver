#pragma once
// D-258 Task 3: Help > Control help. Per workspace, how many catalog entries
// are complete (Help::incompleteReasons is empty) out of the total, and the
// ids still incomplete with what is missing.
#include <QDialog>

class ControlHelpCoverageDialog : public QDialog
{
public:
    explicit ControlHelpCoverageDialog(QWidget *parent = nullptr);
};
