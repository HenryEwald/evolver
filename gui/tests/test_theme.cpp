#include "unit.h"
#include "theme.h"
#include "actions.h"
#include "ribbonmodel.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
UNIT_SUITE(themeContrast)
{
    u.near(Theme::contrast(Qt::black, Qt::white), 21.0, 1e-9, "black on white is 21:1");
    for (auto scheme : {Theme::Scheme::Dark, Theme::Scheme::Light}) {
        const auto &t = Theme::tokens(scheme);
        const QString s = scheme == Theme::Scheme::Dark ? "dark" : "light";
        u.check(Theme::contrast(t.text, t.panel) >= 4.5, s + " text on panel >= 4.5");
        u.check(Theme::contrast(t.mutedText, t.panel) >= 4.5, s + " muted text on panel >= 4.5");
        u.check(Theme::contrast(t.text, t.window) >= 4.5, s + " text on window >= 4.5");
        u.check(Theme::contrast(t.finish, t.panel) >= 4.5, s + " valid-state text on panel >= 4.5");
        // D-297: the level words are drawn in these colours on each of the three grounds.
        const struct { const char *name; QColor ink; } levels[] = {{"level1", t.level1}, {"level2", t.level2}, {"level3", t.level3}};
        const struct { const char *name; QColor ground; } grounds[] = {{"window", t.window}, {"panel", t.panel}, {"raised", t.raised}};
        for (const auto &l : levels)
            for (const auto &g : grounds) {
                const double c = Theme::contrast(l.ink, g.ground);
                u.check(l.ink.isValid() && c >= 4.5, QString("%1 %2 on %3 %4:1 >= 4.5").arg(s, l.name, g.name).arg(c, 0, 'f', 2));
            }
    }
    // RD-19: every ribbon icon resolves to an Evolver SVG, and accents survive recolouring.
    for (const RibbonTab &tab : Ribbon::build(Actions::all()))
        for (const RibbonGroup &group : tab.groups)
            for (const QString &id : group.actionIds) {
                const QString name = Actions::find(id)->icon;
                u.check(QFile::exists(":/icons/evolver/" + name + ".svg"), "icon file " + name);
                u.check(!Theme::icon(name).isNull(), "icon renders " + name);
            }
    for (const char *name : {"ev-save", "ev-undo", "ev-redo", "ev-search", "ev-document", "ev-origin", "ev-c-fix", "ev-dimension"})
        u.check(QFile::exists(QString(":/icons/evolver/") + name + ".svg"), QString("icon file ") + name);
    QFile liquid(":/icons/evolver/ev-liquid.svg");
    u.check(liquid.open(QIODevice::ReadOnly) && liquid.readAll().contains("#5aa9ff"), "liquid accent is a fixed colour");
    // FIX-437: every icon reads on the panel of its theme, and the feature colours stay apart.
    for (auto scheme : {Theme::Scheme::Dark, Theme::Scheme::Light}) {
        const auto &t = Theme::tokens(scheme);
        const QString s = scheme == Theme::Scheme::Dark ? "dark " : "light ";
        QStringList weak;
        auto strongest = [&](const QString &name) {
            const QImage image = Theme::icon(name, t.text).pixmap(QSize(32, 32), 3.0).toImage();
            QHash<QRgb, int> count;
            for (int y = 0; y < image.height(); ++y)
                for (int x = 0; x < image.width(); ++x)
                    if (qAlpha(image.pixel(x, y)) == 255) ++count[image.pixel(x, y)];
            return count;
        };
        for (const QString &file : QDir(":/icons/evolver").entryList({"*.svg"}, QDir::Files)) {
            const auto count = strongest(QFileInfo(file).completeBaseName());
            // Every flat colour of the icon, but the hollow handles filled with the ground.
            for (auto it = count.begin(); it != count.end(); ++it)
                if (it.value() > 60 && Theme::contrast(QColor(it.key()), t.panel) < 4.5 && Theme::contrast(QColor(it.key()), t.panel) > 1.3)
                    weak << file + " " + QColor(it.key()).name();
        }
        u.check(weak.isEmpty(), s + "Evolver icons read on the panel: " + weak.join(", "));
    }
    auto hue = [](const char *name, const QColor &ink) {
        const QImage image = Theme::icon(name, ink).pixmap(QSize(32, 32), 3.0).toImage();
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                if (qAlpha(image.pixel(x, y)) == 255) return image.pixelColor(x, y).hslHue();
        return -2;
    };
    const QColor lightInk = Theme::tokens(Theme::Scheme::Light).text, darkInk = Theme::tokens(Theme::Scheme::Dark).text;
    for (const char *name : {"ev-bubble", "ev-wall", "ev-pinned", "ev-constraint"})
        u.check(qAbs(hue(name, lightInk) - hue(name, darkInk)) <= 4, QString("%1 keeps its hue in the light theme").arg(name));
}

#include "fluid/historymodel.h"
UNIT_SUITE(themeSelection)
{
    for (auto scheme : {Theme::Scheme::Dark, Theme::Scheme::Light}) {
        const auto &t = Theme::tokens(scheme);
        const QString s = scheme == Theme::Scheme::Dark ? "dark" : "light";
        const QColor fill = Theme::selectedFill(scheme);
        u.check(fill.alpha() == 255, s + " selected fill is opaque");
        u.check(Theme::contrast(Theme::readableOn(fill), fill) >= 4.5, s + " selected text >= 4.5:1");
        // The error state also draws a dot (Task 20), so 2:1 is the floor for the outline.
        u.check(Theme::contrast(t.error, fill) >= 2.0, s + " error outline stays visible on the selected fill");
        u.check(Theme::contrast(fill, t.panel) >= 1.2, s + " selected fill differs from panel");
    }
    u.check(Theme::contrast(QColor("#e6e9ef"), QColor("#ffd21a")) < 1.3, "audit pairing (text on yellow) is the defect VA-06 removes");
    for (int role = 0; role <= int(Fluid::Role::Obstacle); ++role) {
        const QString name = Fluid::roleIcon(Fluid::Role(role));
        u.check(!name.isEmpty() && !Theme::icon(name).isNull(), QString("history icon for role %1").arg(role));
    }
}

// D-253: every enabled text state of the six button roles, both schemes.
UNIT_SUITE(themeButtonRoles)
{
    for (auto scheme : {Theme::Scheme::Dark, Theme::Scheme::Light}) {
        const QString s = scheme == Theme::Scheme::Dark ? "dark" : "light";
        const auto pairs = Theme::roleTextPairs(scheme);
        u.check(pairs.size() >= 20, s + " role text pairs listed");
        for (const auto &p : pairs)
            u.check(Theme::contrast(p.ink, p.ground) >= 4.5,
                    QString("%1 %2 %3 text %4:1 >= 4.5").arg(s, p.role, p.state).arg(Theme::contrast(p.ink, p.ground), 0, 'f', 2));
        QStringList roles;
        for (const auto &p : pairs) roles << p.role;
        for (const char *role : {"primary", "command", "apply", "segment", "caution", "help"})
            u.check(roles.contains(role), s + " pairs cover " + role);
    }
    u.near(Theme::contrast(Theme::tokens(Theme::Scheme::Dark).cautionText, Theme::tokens(Theme::Scheme::Dark).panel), 6.0, 0.1,
           "dark cautionText on panel");
    // The icons the roles use resolve.
    for (const char *name : {"arrow-left", "arrow-right", "check", "trash-2", "book-open", "circle-help", "replace", "replace-all",
                             "file-text", "repeat", "mouse-pointer-click"})
        u.check(QFile::exists(QString(":/icons/lucide/") + name + ".svg"), QString("lucide icon ") + name);
}
