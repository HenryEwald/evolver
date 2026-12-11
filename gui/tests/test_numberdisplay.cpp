// gui/tests/test_numberdisplay.cpp: display precision of published numbers (critique F2).
#include "unit.h"
#include "numberdisplay.h"

UNIT_SUITE(numberDisplay)
{
    using NumberDisplay::format;
    u.check(format("5.1124931277273991",10)=="5.112493128","long energy rounds to 10 significant digits");
    u.check(format("3.4083287518155654",10)=="3.408328752","pressure rounds");
    u.check(format("0.10000000000000001",10)=="0.1","binary noise in the scale goes away");
    u.check(format("6",10)=="6" && format("0",10)=="0" && format("1",10)=="1","short values are unchanged");
    u.check(format("-2.5",10)=="-2.5","a short negative value is unchanged");
    u.check(format("5.1124931277273991",0)=="5.1124931277273991","0 digits shows the published decimal");
    u.check(format("n/a",10)=="n/a" && format("",10).isEmpty(),"text is unchanged");
    u.check(format("1.2345678901234567e-05",10)=="1.23456789e-05","exponent form keeps its exponent");
    u.check(format("0.000123",10)=="0.000123","leading zeros are not significant");
    u.check(format("inf",10)=="inf","non-finite text is unchanged");
}
