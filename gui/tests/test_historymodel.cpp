#include "unit.h"
#include "fluid/historymodel.h"
#include "fluidfixture.h"
using namespace Fluid;

UNIT_SUITE(historyModel) {
    auto d = polygonPinDesign();
    auto wall = sessileDesign().features[0];
    d.features.prepend(wall);
    d.angles = { { d.fluids[1].id, wall.id, "60" }, { d.fluids[1].id, d.features[1].id, "70" } };
    // Items follow the document: sketches, then features, each in order.
    {
        const auto items = historyItems(d);
        u.check(items.size() == d.sketches.size() + d.features.size(), "one item per sketch and feature");
        u.check(items[0].isSketch && items[0].id == d.sketches[0].id && items[0].icon == "ev-sketch", "sketches come first");
        bool order = true;
        for (int i = 0; i < d.features.size(); ++i) {
            const auto &item = items[d.sketches.size() + i];
            order = order && !item.isSketch && item.id == d.features[i].id && item.featureIndex == i && item.name == d.features[i].name;
        }
        u.check(order, "features follow in document order with their indices");
        u.check(items[d.sketches.size()].icon == "ev-wall", "a feature's icon follows its role");
    }
    // Error state: a sweep whose sketch is gone.
    {
        auto broken = d;
        broken.sketches.clear();
        const auto items = historyItems(broken);
        int errors = 0;
        for (const auto &item : items)
            errors += item.error ? 1 : 0;
        u.check(errors == 2 && !historyItems(d)[0].error, "only the sweeps without a sketch are in error");
    }
    // Move keeps every feature and every angle.
    {
        const auto moved = moveFeature(d, 0, 2);
        u.check(moved.features.size() == d.features.size() && moved.features[2].id == d.features[0].id && moved.features[0].id == d.features[1].id,
                "move puts the feature at the target index");
        auto ids = [](const FluidDesign &x) {
            QStringList out;
            for (const auto &f : x.features)
                out << f.id;
            out.sort();
            return out;
        };
        u.check(ids(moved) == ids(d), "move keeps every feature");
        u.check(moved.angles.size() == d.angles.size() && moved.angles[0].wall == d.angles[0].wall && moved.angles[1].degrees == "70", "move keeps every angle");
        u.check(moveFeature(d, 1, 1).sameDocument(d) && moveFeature(d, -1, 0).sameDocument(d) && moveFeature(d, 0, 9).sameDocument(d), "a move to the same or an invalid place changes nothing");
    }
    // Suppress toggles.
    {
        const auto once = toggleSuppressed(d, d.features[1].id);
        u.check(once.features[1].suppressed && !once.features[0].suppressed, "suppress flips only that feature");
        u.check(historyItems(once)[d.sketches.size() + 1].suppressed, "the item shows the suppressed state");
        u.check(toggleSuppressed(once, d.features[1].id).sameDocument(d), "suppress twice restores the document");
    }
    // Delete takes the feature's contact angles with it.
    {
        const auto after = deleteFeature(d, wall.id);
        u.check(after.features.size() == d.features.size() - 1 && !after.feature(wall.id), "delete removes the feature");
        u.check(after.angles.size() == 1 && after.angles[0].wall == d.features[1].id, "delete removes the angles that name it as wall");
    }
}
