// Qt-free harness for the SE-FIT search core (planning/gui/SE-FIT-HANDOFF.md,
// "isolated C++ harness"). The same cases run in evolver-gui-unit as suite
// limitSearch. Build from the repository root:
//   g++ -std=c++17 -Wall -Wextra -Wpedantic -Igui gui/fluid/limitsearch.cpp
//       gui/tests/portable/limitsearch_check.cpp -o limitsearch_check
#include "tests/limitsearch_cases.h"
#include <cstdio>
int main()
{
    int failures = 0, passes = 0;
    LimitCases::run([&](bool ok, const std::string &name) {
        std::printf("%s limitSearch: %s\n", ok ? "PASS" : "FAIL", name.c_str());
        ok ? ++passes : ++failures;
    });
    std::printf("%d passed, %d failed\n", passes, failures);
    return failures ? 1 : 0;
}
