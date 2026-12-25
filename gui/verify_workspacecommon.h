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
#include <QApplication>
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

// FIX-024 (review R2): QTest::keyClick on a null widget fails QTEST_ASSERT,
// and Qt's qAbort on MinGW then calls RaiseFailFastException, so the route
// ended with exit 0xC0000602 and no message. The off-desktop route window
// loses Qt activation whenever another window takes the foreground, and
// QApplication::focusWidget() is then null. Re-establish the focus fixture
// main.cpp sets up (the window's own last focus child comes back), count it,
// and press the key there. False when the window still has no focus widget.
inline int &refocusCount()
{
    static int count=0;
    return count;
}

// Make the window active in Qt before a check of keyboard focus. Windows
// refuses activateWindow() while another program has the foreground, or the
// route window is minimized, and focus checks then failed for the host's sake
// (FIX-106, FIX-141). This also leaves the user's keyboard alone.
inline void activate(Shell &shell)
{
    QApplication::setActiveWindow(&shell);
}

inline bool keyOnFocus(Shell &shell,Qt::Key key)
{
    if(!QApplication::focusWidget()) {
        ++refocusCount();
        QApplication::setActiveWindow(&shell);
        QTest::qWait(50);
    }
    auto widget=QApplication::focusWidget();
    if(!widget) return false;
    QTest::keyClick(widget,key);
    return true;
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
    if(shell.designMode) return {-1,"no visible workspace control in Design"};
    if(auto mode=shell.findChild<QComboBox *>("workspaceMode"); mode && mode->isVisible())
        return {2,"workspace toolbar > workspace combo > "+mode->itemText(index)};
    return {-1,"no visible workspace control"};
}

// The user's own switch, by the control a user would use: a click on the bar
// button, or the combo's popup item (which emits activated, exactly as a
// mouse choice does). Design has no selector of its own since D-244 Stage 4.
inline bool userSwitch(Shell &shell,int index)
{
    if(auto button=barButton(shell,index); button && button->isVisible()) {
        QTest::mouseClick(button,Qt::LeftButton);
        return settle(shell,index);
    }
    if(shell.designMode) return false;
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

// D-244: routes that set the pre-redesign "workspaceMode" combo drive the
// visible workspace bar through this adapter. Each switch is a click on a
// shown, enabled button, and each name is that button's own label, so a
// route cannot pass through a hidden compatibility widget.
class Selector {
public:
    explicit Selector(Shell &shell) : shell(shell) {}
    int count() const { int n=0; for(int i=0;i<3;++i) if(barButton(shell,i)) ++n; return n; }
    QString itemText(int index) const { auto b=barButton(shell,index); return b?b->text():QString(); }
    int findText(const QString &text) const
    {
        for(int i=0;i<3;++i) if(itemText(i)==text) return i;
        // The pre-redesign combo named the Evolve workspace "Explore / Evolve";
        // route data written against it still uses that label.
        return text==QLatin1String("Explore / Evolve") && itemText(0)==QLatin1String("Evolve")?0:-1;
    }
    int currentIndex() const { return current(shell); }
    bool isVisible() const { for(int i=0;i<3;++i) { auto b=barButton(shell,i); if(!b || !b->isVisible()) return false; } return true; }
    void setCurrentIndex(int index)
    {
        auto b=barButton(shell,index);
        if(b && b->isVisible() && b->isEnabled()) b->click();
    }
private:
    Shell &shell;
};

inline Selector *selector(Shell &shell)
{
    static Selector instance(shell);
    return barButton(shell,0)?&instance:nullptr;
}

// D-244 added rows above the Design viewport: the workspace bar and, from
// the document strip on, Design ribbon rows beyond its former 96 px. A route
// whose canvas picks were calibrated in a 1600x960 window grows the window by
// this much to keep that Design viewport.
inline int addedDesignChrome(Shell &shell)
{
    int extra=0;
    if(auto bar=shell.findChild<QWidget *>("workspaceBar")) extra+=bar->height();
    if(auto ribbon=shell.findChild<QWidget *>("designRibbon")) extra+=qMax(0,ribbon->maximumHeight()-96);
    return extra;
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
