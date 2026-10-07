#include "unit.h"
#include "startup.h"
UNIT_SUITE(startChoice)
{
    u.check(startWorkspace(false, false, "") == StartWorkspace::Design, "plain launch opens Design");
    u.check(startWorkspace(false, false, "explore") == StartWorkspace::Explore, "preference Explore is honoured");
    u.check(startWorkspace(true, false, "") == StartWorkspace::Explore, "--model keeps Explore");
    u.check(startWorkspace(false, true, "design") == StartWorkspace::Explore, "verification routes keep Explore");
}
