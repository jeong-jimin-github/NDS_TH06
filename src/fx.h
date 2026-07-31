// 20.12 fixed-point arithmetic for the ARM946E-S, which has no FPU.
//
// EoSD's logic is written in float throughout.  Emulating that in software costs
// roughly 30 cycles per operation, and a busy frame issues tens of thousands of
// them -- more than the 1.1M cycles a 60 Hz frame affords at 67 MHz.  Everything
// therefore runs in 20.12 fixed point instead:
//
//   range      +-524288      (comfortably covers 640x480 space and 640^2 = 409600)
//   resolution 1/4096        (about 1/1750 of a rendered pixel after the 3/7 downscale)
//
// Multiplies compile to a single ARM `smull` plus a shift; divides and square
// roots go through the DS's hardware divide/sqrt units via libnds.
#pragma once

#include <nds.h>

// libnds (via calico) already provides u8..u64 / s8..s64; the decompilation
// spells the signed types i8..i64, so alias rather than redeclare.
typedef s8 i8;
typedef s16 i16;
typedef s32 i32;
typedef s64 i64;

#define FX_SHIFT 12
#define FX_ONE (1 << FX_SHIFT)

// Minimal stand-in for std::enable_if_t<std::is_integral_v<T>>; <type_traits> is
// avoided here because fx.h is included by nearly every translation unit.
template <typename T> struct __fx_is_integral
{
    static const bool value = false;
};
#define FX_MARK_INTEGRAL(T)                                                                                            \
    template <> struct __fx_is_integral<T>                                                                             \
    {                                                                                                                  \
        static const bool value = true;                                                                                \
    }
FX_MARK_INTEGRAL(char);
FX_MARK_INTEGRAL(signed char);
FX_MARK_INTEGRAL(unsigned char);
FX_MARK_INTEGRAL(short);
FX_MARK_INTEGRAL(unsigned short);
FX_MARK_INTEGRAL(int);
FX_MARK_INTEGRAL(unsigned int);
FX_MARK_INTEGRAL(long);
FX_MARK_INTEGRAL(unsigned long);
FX_MARK_INTEGRAL(long long);
FX_MARK_INTEGRAL(unsigned long long);
#undef FX_MARK_INTEGRAL

template <typename T, bool B = __fx_is_integral<T>::value> struct __enable_if_integral
{
};
template <typename T> struct __enable_if_integral<T, true>
{
    typedef void type;
};

struct fx
{
    i32 v;

    constexpr fx() : v(0)
    {
    }
    // Integers and literals convert implicitly; a float operand is folded at
    // compile time by the constant evaluator, so no softfloat reaches the ROM
    // as long as callers only ever pass literals.
    //
    // The integral case is a template so that int / long / short all bind
    // exactly: int32_t is `long int` on devkitARM, and separate int and long
    // overloads would make every literal ambiguous against the float one.
    template <typename T, typename = typename __enable_if_integral<T>::type> constexpr fx(T n) : v((i32)n * FX_ONE)
    {
    }
    constexpr fx(float f) : v((i32)(f * (float)FX_ONE + (f >= 0.0f ? 0.5f : -0.5f)))
    {
    }
    constexpr fx(double f) : v((i32)(f * (double)FX_ONE + (f >= 0.0 ? 0.5 : -0.5)))
    {
    }

    static constexpr fx raw(i32 r)
    {
        fx x;
        x.v = r;
        return x;
    }

    // Truncates toward zero, matching a C float-to-int cast.
    constexpr int toInt() const
    {
        return v >= 0 ? (v >> FX_SHIFT) : -((-v) >> FX_SHIFT);
    }
    constexpr int floorInt() const
    {
        return v >> FX_SHIFT;
    }
    constexpr int roundInt() const
    {
        return (v + (FX_ONE / 2)) >> FX_SHIFT;
    }
    float toFloat() const
    {
        return (float)v / (float)FX_ONE;
    }

    constexpr fx operator-() const
    {
        return raw(-v);
    }
    constexpr fx operator+(fx b) const
    {
        return raw(v + b.v);
    }
    constexpr fx operator-(fx b) const
    {
        return raw(v - b.v);
    }
    fx operator*(fx b) const
    {
        return raw((i32)(((i64)v * (i64)b.v) >> FX_SHIFT));
    }
    fx operator/(fx b) const
    {
        return raw(divf32(v, b.v));
    }
    constexpr fx operator*(int n) const
    {
        return raw(v * n);
    }
    fx operator/(int n) const
    {
        return raw(v / n);
    }

    fx &operator+=(fx b)
    {
        v += b.v;
        return *this;
    }
    fx &operator-=(fx b)
    {
        v -= b.v;
        return *this;
    }
    fx &operator*=(fx b)
    {
        *this = *this * b;
        return *this;
    }
    fx &operator/=(fx b)
    {
        *this = *this / b;
        return *this;
    }

    constexpr bool operator==(fx b) const
    {
        return v == b.v;
    }
    constexpr bool operator!=(fx b) const
    {
        return v != b.v;
    }
    constexpr bool operator<(fx b) const
    {
        return v < b.v;
    }
    constexpr bool operator<=(fx b) const
    {
        return v <= b.v;
    }
    constexpr bool operator>(fx b) const
    {
        return v > b.v;
    }
    constexpr bool operator>=(fx b) const
    {
        return v >= b.v;
    }
};

static inline fx operator*(int n, fx b)
{
    return fx::raw(b.v * n);
}

static inline fx fxAbs(fx a)
{
    return fx::raw(a.v < 0 ? -a.v : a.v);
}
static inline fx fxMin(fx a, fx b)
{
    return a.v < b.v ? a : b;
}
static inline fx fxMax(fx a, fx b)
{
    return a.v > b.v ? a : b;
}
static inline fx fxSqrt(fx a)
{
    return a.v <= 0 ? fx::raw(0) : fx::raw(sqrtf32(a.v));
}

// pi in 20.12 == 12868
#define FX_PI (fx::raw(12868))
#define FX_2PI (fx::raw(25736))

// libnds trig takes a "DS angle" where 1<<15 == 360 degrees and returns f32.
// radians -> DS angle is r * 32768 / (2*pi) == r * 5215.19; in 20.12 that is a
// multiply by 5215.19*4096 >> 12, i.e. raw multiply by 21361352 >> 12.
static inline int fxRadToAngle(fx r)
{
    return (int)(((i64)r.v * 21361352LL) >> 24);
}
static inline fx fxSin(fx r)
{
    return fx::raw(sinLerp(fxRadToAngle(r)));
}
static inline fx fxCos(fx r)
{
    return fx::raw(cosLerp(fxRadToAngle(r)));
}

// Both are needed together almost everywhere (velocity from angle+speed).
static inline void fxSinCos(fx r, fx *outSin, fx *outCos)
{
    int a = fxRadToAngle(r);
    *outSin = fx::raw(sinLerp(a));
    *outCos = fx::raw(cosLerp(a));
}

fx fxAtan2(fx y, fx x);

// Convert an IEEE-754 single stored in a data file to 20.12, with integer ops
// only.  ECL and STD scripts are left in their original binary layout -- their
// float fields sit at opcode-dependent offsets, so converting them at build time
// would need a per-opcode table -- and they execute rarely enough (tens of
// instructions per frame, versus hundreds of bullets) that converting on read is
// free.  ANM scripts, which run per sprite per frame, are converted offline.
static inline fx fxFromIeee(u32 b)
{
    int e = (int)((b >> 23) & 0xFF);
    if (e == 0)
    {
        return fx::raw(0); // zero or denormal, both round to 0 at 1/4096
    }
    i32 m = (i32)((b & 0x7FFFFF) | 0x800000); // 1.mantissa in Q23
    int sh = e - 127 - 23 + FX_SHIFT;
    i32 v;
    if (sh >= 0)
    {
        if (sh > 7)
        {
            v = 0x7FFFFFFF; // saturates well outside any coordinate we use
        }
        else
        {
            v = m << sh;
        }
    }
    else if (sh < -31)
    {
        v = 0;
    }
    else
    {
        v = m >> (-sh);
    }
    return fx::raw((b & 0x80000000u) ? -v : v);
}

// Wraps an angle into (-pi, pi], matching utils::AddNormalizeAngle.
static inline fx fxNormalizeAngle(fx a)
{
    while (a.v > FX_PI.v)
    {
        a.v -= FX_2PI.v;
    }
    while (a.v <= -FX_PI.v)
    {
        a.v += FX_2PI.v;
    }
    return a;
}

struct fxVec2
{
    fx x, y;
    constexpr fxVec2() : x(), y()
    {
    }
    constexpr fxVec2(fx x_, fx y_) : x(x_), y(y_)
    {
    }
};

struct fxVec3
{
    fx x, y, z;
    constexpr fxVec3() : x(), y(), z()
    {
    }
    constexpr fxVec3(fx x_, fx y_, fx z_) : x(x_), y(y_), z(z_)
    {
    }

    fxVec3 operator+(const fxVec3 &b) const
    {
        return fxVec3(x + b.x, y + b.y, z + b.z);
    }
    fxVec3 operator-(const fxVec3 &b) const
    {
        return fxVec3(x - b.x, y - b.y, z - b.z);
    }
    fxVec3 &operator+=(const fxVec3 &b)
    {
        x += b.x;
        y += b.y;
        z += b.z;
        return *this;
    }
    fxVec3 operator*(fx m) const
    {
        return fxVec3(x * m, y * m, z * m);
    }
    fx magnitude2D() const
    {
        return fxSqrt(x * x + y * y);
    }
};
