// Exercise the production sketch delete and line tools on the saved prism.
#include "fluid/fluiddesign.h"
#include "fluid/sketchcontroller.h"
#include <QFile>
#include <QJsonDocument>
#include <algorithm>
#include <iostream>

using namespace Fluid;

int main(int argc, char **argv)
{
    if (argc != 2)
        return 2;
    QFile file(QString::fromLocal8Bit(argv[1]));
    if (!file.open(QIODevice::ReadOnly))
        return 2;
    QString error;
    const auto design = FluidDesign::fromJson(QJsonDocument::fromJson(file.readAll()).object(), &error);
    if (!design || design->sketches.size() != 1 || design->sketches[0].entities.size() != 4)
        return 2;
    const Sketch &source = design->sketches[0];
    const auto last = std::max_element(source.entities.cbegin(), source.entities.cend(),
                                      [](const auto &a, const auto &b) { return a.id < b.id; });
    if (last->kind != EntityKind::Line)
        return 2;
    const auto position = [&](int id) {
        const auto p = std::find_if(source.points.cbegin(), source.points.cend(),
                                    [id](const auto &point) { return point.id == id; });
        return p == source.points.cend() ? QPointF() : QPointF(p->x, p->y);
    };
    const QPointF a = position(last->a), b = position(last->b);
    if (a == b)
        return 2;
    QStringList edits;
    SketchController controller(source, [&](const NewParameters &) { return Evaluator(*design); },
        [&](const Sketch &, const QString &what, int, const NewParameters &) { edits.append(what); });
    controller.setPixelsPerUnit(100);
    const auto click = [&](QPointF at) {
        controller.move(at, Qt::NoModifier);
        controller.press(at, Qt::NoModifier);
        controller.release(at, Qt::NoModifier);
    };
    click(a + 0.3 * (b - a));
    if (controller.view().selection.entities != QVector<int>{last->id}
            || !controller.key(Qt::Key_Delete, Qt::NoModifier)
            || controller.sketch().entities.size() != 3)
        return 1;
    controller.setTool(SketchTool::Line);
    click(a);
    click(b);
    const auto &entities = controller.sketch().entities;
    if (edits.size() != 2 || edits[0] != QStringLiteral("Delete") || entities.size() != 4)
        return 1;
    const auto &replacement = entities.last();
    std::cout << "Deleted entity " << last->id << " endpoints " << last->a << "," << last->b
              << "; recreated entity " << replacement.id << " endpoints "
              << replacement.a << "," << replacement.b << "\n";
    return !(replacement.kind == last->kind && replacement.id == last->id
             && replacement.a == last->a && replacement.b == last->b);
}
