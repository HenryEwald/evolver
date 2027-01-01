#include "symmetrycatalog.h"

namespace Authoring {

const QList<SymmetryGroupInfo> &symmetryGroups()
{
    // src/registry.c sym_register[], in table order.  Parameters and their
    // defaults are the globals src/quotient.c looks up (new_rot_order(),
    // screw_wrap(), quarter_turn_wrap()); summaries follow doc/model.htm.
    static const QList<SymmetryGroupInfo> groups={
        {"torus",{},{},true,"translations by the period vectors; wrap codes are 6-bit two's-complement "
                            "fields, one per axis"},
        {"genus2",{"NEED_FORM_UNWRAPPING"},{},false,"2-dimensional genus 2 hyperbolic quotient space "
                                                     "(Klein model)"},
        {"dodecahedron",{"NEED_FORM_UNWRAPPING"},{},false,"3-dimensional hyperbolic quotient space with a "
                                                           "dodecahedral fundamental region"},
        {"xyz",{"HAS_FIXED_PTS","NEED_FORM_UNWRAPPING"},{},false,"cyclic permutations of x, y, z; a wrap is a "
                                                                  "power of (x,y,z) -> (z,x,y)"},
        {"rotate",{"HAS_FIXED_PTS","NEED_FORM_UNWRAPPING"},
         {{"rotation_order","4","order n of the cyclic group"},
          {"generator_power","1","rotation angle is 2 pi generator_power / rotation_order"}},false,
         "cyclic rotations in the x-y plane; a wrap is a power of the generator"},
        {"cubocta",{"HAS_FIXED_PTS","NEED_FORM_UNWRAPPING"},{},false,"full point group of a cube"},
        {"cubelat",{"HAS_FIXED_PTS","NEED_FORM_UNWRAPPING"},{},false,"full symmetry group of the unit "
                                                                      "cubic lattice"},
        {"flip_rotate",{"HAS_FIXED_PTS","DOUBLE_AXIAL","NEED_FORM_UNWRAPPING"},
         {{"rotation_order","4","order n of the cyclic group; must be even (engine error 1618)"},
          {"generator_power","1","rotation angle is 2 pi generator_power / rotation_order"}},false,
         "cyclic rotations in the x-y plane with z -> -z on every odd rotation"},
        {"central_symmetry",{"HAS_FIXED_PTS","NEED_FORM_UNWRAPPING"},{},false,"inversion through the "
                                                                               "origin, X -> -X"},
        {"screw_symmetry",{"HAS_FIXED_PTS","NEED_FORM_UNWRAPPING"},
         {{"screw_height","4","translation along z per generator"},
          {"screw_angle","0","rotation about z per generator, degrees"}},false,
         "screw motion along the z axis; a wrap is a power of the generator"},
        {"quarter_turn",{"NEED_FORM_UNWRAPPING"},
         {{"quarter_turn_period","","z translation of the quarter-turn generator (required; engine "
                                    "error 4008)"}},false,
         "3-torus with unit x and y periods whose z translation also turns a quarter, (x,y,z) -> (-y,x,z)"},
    };
    return groups;
}

const SymmetryGroupInfo *findSymmetryGroup(const QString &name)
{
    for(const auto &group: symmetryGroups())
        if(group.name.compare(name,Qt::CaseInsensitive)==0) return &group;
    return nullptr;
}

} // namespace Authoring
