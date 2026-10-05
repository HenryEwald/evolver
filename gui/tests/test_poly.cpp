#include "unit.h"
#include "fluid/poly.h"
using namespace Fluid;
UNIT_SUITE(fluidPoly)
{
    const Poly x = Poly::var(2, 0), y = Poly::var(2, 1);
    const Poly p = (x * x * 3.0 + y * 2.0) * (x + Poly::constant(2, 1));
    u.near(p.evaluate({2, 5}), (12 + 10) * 3, 1e-12, "multiply and evaluate");
    u.near(p.integrate(0).evaluate({1, 0}) - p.integrate(0).evaluate({0, 0}), 3.0 / 4 + 1, 1e-15,
           "integrate x: 3x^3+3x^2 from 0 to 1 at y=0");
    const Poly c = (x * y).compose({x + y, x - y});
    u.near(c.evaluate({3, 1}), 8, 1e-15, "compose (x+y)(x-y)");
    const Poly F = Poly::var(2, 1), s = Poly::var(2, 0);
    const Poly r = (F * F * F).reducePower(1, 2, Poly::constant(2, 4) - s * s);
    u.near(r.evaluate({1, std::sqrt(3.0)}), std::pow(3.0, 1.5), 1e-12, "F^3 with F^2 = 4 - s^2");
    const TrigPoly cc = TrigPoly::cosPhi(1) * TrigPoly::cosPhi(1);
    u.near(cc.mean().evaluate({0}), 0.5, 1e-15, "mean of cos^2 is 1/2");
    const TrigPoly i = (TrigPoly::cosPhi(1) * TrigPoly::sinPhi(1)).zeroMeanIntegral();   // sin(2phi)/2 -> -cos(2phi)/4
    u.near(i.modes.value(2).first.evaluate({0}), -0.25, 1e-15, "integral of cos*sin");
    u.check(x.text({"x", "y"}) == "1*x", "text spelling");
}
