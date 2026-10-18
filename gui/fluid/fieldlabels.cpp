// gui/fluid/fieldlabels.cpp
#include "fieldlabels.h"
#include <QHash>
#include <QStringList>

namespace Fluid {
QString fieldLabel(const QString &key)
{
    static const QHash<QString, QString> known = {
        {"origin_x", "Origin X"}, {"origin_y", "Origin Y"}, {"origin_z", "Origin Z"},
        {"axis_x", "Rotation axis X"}, {"axis_y", "Rotation axis Y"}, {"axis_z", "Rotation axis Z"},
        {"angle", "Rotation angle (deg)"}, {"mesh", "Mesh length"}, {"profile_index", "Profile"},
        {"high_aspect", "Top dome aspect"}, {"low_aspect", "Bottom dome aspect"},
        {"half_thickness", "Half thickness"}, {"inner_radius", "Inner radius"},
        {"top_shift_x", "Top shift X"}, {"top_shift_y", "Top shift Y"},
        {"support_radius", "Support radius"}, {"contact_angle", "Contact angle (deg)"},
        {"target_volume", "Target volume"}, {"ambient_pressure", "Ambient pressure"},
        {"gx", "Gravity X"}, {"gy", "Gravity Y"}, {"gz", "Gravity Z"},
    };
    if (known.contains(key))
        return known.value(key);
    QStringList words = key.split('_', Qt::SkipEmptyParts);
    for (QString &word : words)
        if (word.size() == 1)
            word = word.toUpper();
    if (words.isEmpty())
        return key;
    words[0][0] = words[0][0].toUpper();
    return words.join(' ');
}

QString fieldTooltip(const QString &key)
{
    return "Key: " + key;
}
}
