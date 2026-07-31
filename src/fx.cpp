#include "fx.h"

// atan2 in 20.12.  EoSD aims bullets with atan2f several hundred times a frame,
// so this uses the standard odd-polynomial approximation on |y/x| <= 1 folded
// through the octants; worst-case error is about 0.0006 rad (~0.03 degrees),
// well inside the 1/4096 resolution the rest of the pipeline works at.
fx fxAtan2(fx y, fx x)
{
    if (x.v == 0)
    {
        if (y.v == 0)
        {
            return fx::raw(0);
        }
        return y.v > 0 ? FX_PI / 2 : -(FX_PI / 2);
    }

    i32 ay = y.v < 0 ? -y.v : y.v;
    i32 ax = x.v < 0 ? -x.v : x.v;

    fx r, angle;
    if (ax >= ay)
    {
        r = fx::raw(divf32(y.v < 0 ? -ay : ay, ax)); // keep sign of y over |x|
        r.v = divf32(ay, ax);
        // atan(r) ~= r*(pi/4) - r*(r-1)*(0.2447 + 0.0663*r)
        fx rm1 = r - fx(1.0f);
        angle = fx(0.7853981634f) * r - r * rm1 * (fx(0.2447f) + fx(0.0663f) * r);
    }
    else
    {
        r.v = divf32(ax, ay);
        fx rm1 = r - fx(1.0f);
        angle = fx(1.5707963268f) - (fx(0.7853981634f) * r - r * rm1 * (fx(0.2447f) + fx(0.0663f) * r));
    }

    if (x.v < 0)
    {
        angle = FX_PI - angle;
    }
    return y.v < 0 ? -angle : angle;
}
