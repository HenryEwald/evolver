// Menu organization gate. Writes the live menu tree to menus.tsv and checks it:
// no menu taller than a laptop screen, submenus at most three deep, a picture on
// every entry and none used twice, plain-language titles, every registry action
// in exactly one place.
#include "actions.h"
#include "engine.h"
#include "menulayout.h"
#include "shell.h"
#include "verifycapture.h"
#include <QAction>
#include <QDir>
#include <QFile>
#include <QMenu>
#include <QMenuBar>
#include <QPixmap>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>
#include <QtTest/QTest>

namespace {
QString clean(QString text) { return text.remove('&').section('\t', 0, 0).trimmed(); }

struct Entry { QAction *action; QMenu *menu; QString path; int depth; };

// Menus are never popped up: a popup would cover the user's desktop.
void walk(QMenu *menu, const QString &path, int depth, QList<Entry> &entries, QList<QPair<QMenu *, QString>> &menus)
{
    emit menu->aboutToShow();
    menus << qMakePair(menu, path);
    for (auto *a : menu->actions()) {
        if (a->isSeparator()) continue;
        const QString here = path + " > " + clean(a->text());
        entries << Entry{a, menu, here, depth};
        if (a->menu()) walk(a->menu(), here, depth + 1, entries, menus);
    }
}
}

int verifyMenus(Shell &shell, Engine &, const QString &directory)
{
    QDir().mkpath(directory);
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile file(out.filePath("checks.txt")), tree(out.filePath("menus.tsv"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text) || !tree.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&file), rows(&tree);
    bool passed = true;
    auto check = [&](bool ok, const QString &name, const QStringList &bad = {}) {
        log << (ok ? "PASS " : "FAIL ") << name;
        if (!bad.isEmpty()) log << ": " << bad.join("; ");
        log << '\n';
        log.flush();
        passed &= ok;
    };
    // The Design workspace adds its own File and Edit entries when first built.
    shell.buildDesignWorkspace();
    QTest::qWait(300);

    QList<Entry> entries;
    QList<QPair<QMenu *, QString>> menus;
    for (auto *top : shell.menuBar()->actions())
        if (top->menu() && top->isVisible()) walk(top->menu(), clean(top->text()), 1, entries, menus);
    rows << "depth\tpath\tobject\ticon\tvisible\tenabled\n";
    for (const auto &e : entries)
        rows << e.depth << '\t' << e.path << '\t' << (e.action->menu() ? e.action->menu()->objectName() : e.action->objectName()) << '\t'
             << e.action->property("themeIcon").toString() << '\t' << e.action->isVisible() << '\t' << e.action->isEnabled() << '\n';
    rows.flush();
    int number = 0;
    for (const auto &[menu, path] : menus) {
        menu->ensurePolished();
        rows << "size\t" << path << '\t' << menu->actions().size() << '\t' << menu->sizeHint().width() << 'x' << menu->sizeHint().height() << '\n';
        menu->resize(menu->sizeHint());
        menu->grab().save(out.filePath(QString("menu-%1.png").arg(++number, 2, 10, QChar('0'))));
    }
    check(!entries.isEmpty(), "menus were read");

    QStringList tops;
    for (auto *top : shell.menuBar()->actions())
        if (top->menu() && top->isVisible()) tops << clean(top->text());
    check(tops == QStringList{"File", "Edit", "View", "Model", "Mesh", "Analysis", "Scripts", "History", "Window", "Help"} ||
              tops == QStringList{"File", "Edit", "View", "Model", "Mesh", "Analysis", "History", "Scripts", "Window", "Help"},
          "the menu bar has its ten menus in order", {tops.join(", ")});

    // Menus that list files, views, lessons or model states fill themselves.
    const QStringList selfFilled{"recentModelsMenu", "namedViewsMenu", "tutorialMenu", "modelHistoryMenu", "windowDrawerMenu"};
    QStringList tall, deep, bare, shared, twins, syntax, unlisted, moved;
    for (const auto &[menu, path] : menus) {
        int count = 0;
        for (auto *a : menu->actions()) count += a->isSeparator() ? 0 : 1;
        if (!selfFilled.contains(menu->objectName()) && (count > 18 || menu->sizeHint().height() > 620))
            tall << QString("%1 (%2 entries, %3 px)").arg(path).arg(count).arg(menu->sizeHint().height());
    }
    check(tall.isEmpty(), "every menu has at most 18 entries and fits a laptop screen", tall);

    QSet<QString> listed;
    for (const auto &menu : MenuLayout::menus())
        for (const auto &item : menu.items)
            for (const auto &name : item.names) listed << name;
    QHash<QString, QString> byName, byPixels;
    QHash<QAction *, QString> places;
    QSet<QString> paths;
    static const QRegularExpression command("_|^[a-z]|\\([A-Za-z] ?\\w?\\)$");
    for (const auto &e : entries) {
        const QString title = clean(e.action->text());
        if (e.depth > 3) deep << e.path;
        if (places.contains(e.action)) twins << e.path + " = " + places.value(e.action);
        places.insert(e.action, e.path);
        const bool filled = selfFilled.contains(e.menu->objectName());
        if (paths.contains(e.path) && !filled) twins << e.path;
        paths << e.path;
        if (filled) continue;
        const QString icon = e.action->property("themeIcon").toString();
        const QImage image = e.action->icon().pixmap(32, 32).toImage().convertToFormat(QImage::Format_ARGB32);
        bool drawn = false;
        for (int y = 0; y < image.height() && !drawn; ++y)
            for (int x = 0; x < image.width() && !drawn; ++x) drawn = qAlpha(image.pixel(x, y)) > 60;
        if (icon.isEmpty() || !drawn) { bare << e.path; continue; }
        const QString pixels = QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(image.constBits()), image.sizeInBytes()).toBase64());
        if (byName.contains(icon)) shared << e.path + " = " + byName.value(icon) + " (" + icon + ")";
        else if (byPixels.contains(pixels) && e.action->isEnabled()) shared << e.path + " looks like " + byPixels.value(pixels);
        byName.insert(icon, e.path);
        byPixels.insert(pixels, e.path);
        if (command.match(title).hasMatch()) syntax << e.path;
        const QString name = e.action->menu() ? '>' + e.action->menu()->objectName() : e.action->objectName();
        if (!listed.contains(name) && !listed.contains('=' + title)) unlisted << e.path + " [" + name + "]";
    }
    check(deep.isEmpty(), "submenus are at most three deep", deep);
    check(twins.isEmpty(), "every entry stands in one place", twins);
    check(bare.isEmpty(), "every entry has a picture", bare);
    check(shared.isEmpty(), "no picture is used twice", shared);
    check(syntax.isEmpty(), "no title is command syntax", syntax);
    check(unlisted.isEmpty(), "every entry has a row in menulayout.cpp", unlisted);

    auto order = [&shell] {
        QStringList names;
        for (auto *menu : shell.findChildren<QMenu *>())
            if (!menu->objectName().isEmpty())
                for (auto *a : menu->actions()) names << menu->objectName() + ':' + (a->isSeparator() ? QString("-") : clean(a->text()));
        return names;
    };
    const auto before = order();
    MenuLayout::organize(shell.menuBar());
    check(order() == before, "organizing again changes nothing");
    return passed ? 0 : 1;
}
