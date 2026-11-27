#pragma once
// Workspace redesign evidence (D-244): helpers shared by the control-ledger
// and workspace-navigation routes. They compile against the pre-redesign
// shell (a "workspaceMode" combo box, the Design ribbon's workspace menu) and
// the redesigned one (the fixed workspace bar), so the same route records the
// baseline and the candidate with identical fixtures and gestures. Nothing
// here sends an engine command.
#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include <QAbstractButton>
#include <QAction>
#include <QComboBox>
#include <QCoreApplication>
#include <QDockWidget>
#include <QFileInfo>
#include <QListView>
#include <QMenu>
#include <QTabBar>
#include <QToolButton>
#include <QtTest/QTest>

namespace WorkspaceEvidence {

inline const QStringList &names()
{
    static const QStringList list{"Evolve","Editor","Design"};
    return list;
}

inline int current(const Shell &shell)
{
    return shell.editorMode?1:shell.designMode?2:0;
}

// The redesigned bar's button for a workspace, when this build has one.
inline QAbstractButton *barButton(Shell &shell,int index)
{
    static const char *objects[]={"workspaceEvolve","workspaceEditor","workspaceDesign"};
    return index>=0 && index<3?shell.findChild<QAbstractButton *>(objects[index]):nullptr;
}

inline bool settle(Shell &shell,int index,int limit=3000)
{
    QElapsedTimer t; t.start();
    while(current(shell)!=index && t.elapsed()<limit) QTest::qWait(20);
    QTest::qWait(150); QCoreApplication::processEvents();
    return current(shell)==index;
}

// What a user does to change workspace in this build, and how many clicks it
// takes from where they are. Records the visible control used.
struct Gesture { int clicks=-1; QString control; };

inline Gesture userGesture(Shell &shell,int index)
{
    if(auto button=barButton(shell,index); button && button->isVisible())
        return {1,"workspace bar > "+button->text().remove('&')};
    if(shell.designMode) {
        if(auto menuButton=shell.findChild<QToolButton *>("ribbonWorkspace"); menuButton && menuButton->isVisible())
            return {2,"Design ribbon > "+menuButton->text()+" > "+QStringList{"Explore / Evolve","Editor","Design"}.value(index)};
        return {-1,"no visible workspace control in Design"};
    }
    if(auto mode=shell.findChild<QComboBox *>("workspaceMode"); mode && mode->isVisible())
        return {2,"workspace toolbar > workspace combo > "+mode->itemText(index)};
    return {-1,"no visible workspace control"};
}

// The user's own switch, by the control a user would use: a click on the bar
// button, or the combo's popup item (which emits activated, exactly as a
// mouse choice does), or the Design ribbon's workspace menu item.
inline bool userSwitch(Shell &shell,int index)
{
    if(auto button=barButton(shell,index); button && button->isVisible()) {
        QTest::mouseClick(button,Qt::LeftButton);
        return settle(shell,index);
    }
    if(shell.designMode) {
        auto menuButton=shell.findChild<QToolButton *>("ribbonWorkspace");
        if(!menuButton || !menuButton->menu()) return false;
        const auto items=menuButton->menu()->actions();
        if(index>=items.size()) return false;
        items.at(index)->trigger();
        return settle(shell,index);
    }
    auto mode=shell.findChild<QComboBox *>("workspaceMode");
    if(!mode || !mode->isVisible()) return false;
    // A mouse choice in the combo's popup emits currentIndexChanged, then
    // activated; the popup itself is not exercised (it is a native-styled
    // transient window that xcb/Xvfb maps late).
    mode->setFocus();
    mode->setCurrentIndex(index);
    emit mode->activated(index);
    return settle(shell,index);
}

// A programmatic switch without the user's follow-on behaviour (the
// pre-redesign combo's currentIndexChanged; the redesign's bar button).
inline bool quietSwitch(Shell &shell,int index)
{
    if(auto button=barButton(shell,index)) { button->click(); return settle(shell,index); }
    if(auto mode=shell.findChild<QComboBox *>("workspaceMode")) mode->setCurrentIndex(index);
    return settle(shell,index);
}

// The model-continuity facts compared at each boundary.
struct Boundary {
    QString workspace,modelPath,designPath,designId,editorDocument,viewportOwner;
    quint64 generation=0,revision=0;
    int history=0;
    bool designClean=true,editorDirty=false,busy=false;
    QString prompt;
    QString text() const
    {
        return QString("workspace=%1 model=%2 generation=%3 revision=%4 history=%5 design=%6 design_id=%7 "
                       "design_clean=%8 editor_doc=%9 editor_dirty=%10 viewport=%11 busy=%12 prompt=%13")
            .arg(workspace,QFileInfo(modelPath).fileName()).arg(generation).arg(revision).arg(history)
            .arg(QFileInfo(designPath).fileName(),designId).arg(designClean?"yes":"no")
            .arg(QFileInfo(editorDocument).fileName(),editorDirty?"yes":"no",viewportOwner,busy?"yes":"no",prompt);
    }
};

}
