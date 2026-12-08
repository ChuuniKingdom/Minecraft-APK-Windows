// SysV shims for the Windows host "OS library" libm.
//
// Guests call everything with the SysV ABI. The host UCRT is Win64 (and
// long double == double there), so raw host pointers must never be published
// into a guest-callable virtual library. Instead every symbol is a small
// __attribute__((sysv_abi)) forwarder that converts arguments where the ABIs
// differ and hands off to the host implementation.
//
// libz is NOT here: shim::win32::lookup_zlib_symbol (libc-shim win32/libz_shim.cpp)
// provides GuestZStream-translating wrappers (the guest z_stream has 64-bit
// uLong fields, the host one does not) and is wired into the libz.so virtual
// library from MinecraftUtils::setupHybris.
//
// COMPILED WITH -mlong-double-80 (see CMakeLists): `long double` here is the
// SysV x87 80-bit type, exactly what the guest passes for the `l` math
// family (SysV class X87 -> 16-byte stack slot for args, st0 for returns;
// the compiler generates all of that once the type is 80-bit). No library
// call inside this file receives a long double; they are always narrowed to
// double first.

#ifdef _WIN32

#include <mcpelauncher/win32_os_shims.h>

#include <cmath>
#include <cstring>
#include <cstdint>
#include <cfloat>
#include <fenv.h>
#include <float.h>
#include <intrin.h>

#define SYSV __attribute__((sysv_abi))

namespace {

// ---------------------------------------------------------------- libm ----

int mce_signgam = 0;

static int gammaSign(double x) {
    if (x > 0)
        return 1;
    if (x == std::floor(x))
        return 0; // pole
    return std::fmod(std::floor(x), 2.0) == 0.0 ? 1 : -1;
}

// ---- double family ----

#define MCE_D1(name) SYSV double mce_m_##name(double x) { return name(x); }
#define MCE_D2(name) SYSV double mce_m_##name(double x, double y) { return name(x, y); }
#define MCE_F1(name, ucrt) SYSV float mce_m_##name(float x) { return ucrt(x); }
#define MCE_F2(name, ucrt) SYSV float mce_m_##name(float x, float y) { return ucrt(x, y); }
// SysV long double (x87 80-bit, thanks to -mlong-double-80) narrowed to the
// host's double math and widened back.
#define MCE_L1(name) SYSV long double mce_m_##name(long double x) { return (long double) name((double) x); }
#define MCE_L2(name) SYSV long double mce_m_##name(long double x, long double y) { \
        return (long double) name((double) x, (double) y); }

// Guest `long` is 64-bit; Win64 `long` is 32-bit, so the l* integer-returning
// math uses the ll* host functions (64-bit) and long long to fill the full
// SysV register.
#define MCE_LRET1(name, ucrt) SYSV long long mce_m_##name(double x) { return (long long) ucrt(x); }
#define MCE_LRETF1(name, ucrt) SYSV long long mce_m_##name(float x) { return (long long) ucrt(x); }
#define MCE_LRETL1(name, ucrt) SYSV long long mce_m_##name(long double x) { return (long long) ucrt((double) x); }

MCE_D1(acos) MCE_D1(asin) MCE_D1(atan) MCE_D1(cbrt) MCE_D1(ceil) MCE_D1(cos)
MCE_D1(cosh) MCE_D1(erf) MCE_D1(erfc) MCE_D1(exp) MCE_D1(exp2) MCE_D1(expm1)
MCE_D1(fabs) MCE_D1(floor) MCE_D1(log) MCE_D1(log10) MCE_D1(log1p) MCE_D1(log2)
MCE_D1(logb) MCE_D1(sin) MCE_D1(sinh) MCE_D1(sqrt) MCE_D1(tan) MCE_D1(tanh)
MCE_D1(tgamma) MCE_D1(lgamma) MCE_D1(nearbyint) MCE_D1(rint) MCE_D1(round)
MCE_D1(trunc)

MCE_F1(acosf, acosf) MCE_F1(asinf, asinf) MCE_F1(atanf, atanf) MCE_F1(cbrtf, cbrtf)
MCE_F1(ceilf, ceilf) MCE_F1(cosf, cosf) MCE_F1(coshf, coshf) MCE_F1(erff, erff)
MCE_F1(erfcf, erfcf) MCE_F1(expf, expf) MCE_F1(exp2f, exp2f) MCE_F1(expm1f, expm1f)
MCE_F1(fabsf, fabsf) MCE_F1(floorf, floorf) MCE_F1(logf, logf) MCE_F1(log10f, log10f)
MCE_F1(log1pf, log1pf) MCE_F1(log2f, log2f) MCE_F1(logbf, logbf) MCE_F1(sinf, sinf)
MCE_F1(sinhf, sinhf) MCE_F1(sqrtf, sqrtf) MCE_F1(tanf, tanf) MCE_F1(tanhf, tanhf)
MCE_F1(tgammaf, tgammaf) MCE_F1(lgammaf, lgammaf) MCE_F1(nearbyintf, nearbyintf)
MCE_F1(rintf, rintf) MCE_F1(roundf, roundf) MCE_F1(truncf, truncf)

MCE_L1(acosl) MCE_L1(asinl) MCE_L1(atanl) MCE_L1(cbrtl) MCE_L1(ceill) MCE_L1(cosl)
MCE_L1(coshl) MCE_L1(erfl) MCE_L1(erfcl) MCE_L1(expl) MCE_L1(exp2l) MCE_L1(expm1l)
MCE_L1(fabsl) MCE_L1(floorl) MCE_L1(logl) MCE_L1(log10l) MCE_L1(log1pl) MCE_L1(log2l)
MCE_L1(logbl) MCE_L1(sinl) MCE_L1(sinhl) MCE_L1(sqrtl) MCE_L1(tanl) MCE_L1(tanhl)
MCE_L1(tgammal) MCE_L1(lgammal) MCE_L1(nearbyintl) MCE_L1(rintl) MCE_L1(roundl)
MCE_L1(truncl)

MCE_D2(atan2) MCE_D2(copysign) MCE_D2(fdim) MCE_D2(fmax) MCE_D2(fmin) MCE_D2(fmod)
MCE_D2(hypot) MCE_D2(nextafter) MCE_D2(pow) MCE_D2(remainder)

MCE_F2(atan2f, atan2f) MCE_F2(copysignf, copysignf) MCE_F2(fdimf, fdimf)
MCE_F2(fmaxf, fmaxf) MCE_F2(fminf, fminf) MCE_F2(fmodf, fmodf) MCE_F2(hypotf, hypotf)
MCE_F2(nextafterf, nextafterf) MCE_F2(powf, powf) MCE_F2(remainderf, remainderf)

MCE_L2(atan2l) MCE_L2(copysignl) MCE_L2(fdiml) MCE_L2(fmaxl) MCE_L2(fminl)
MCE_L2(fmodl) MCE_L2(hypotl) MCE_L2(nextafterl) MCE_L2(powl) MCE_L2(remainderl)

MCE_LRET1(llrint, llrint) MCE_LRET1(llround, llround) MCE_LRET1(lrint, llrint)
MCE_LRET1(lround, llround)
MCE_LRETF1(llrintf, llrintf) MCE_LRETF1(llroundf, llroundf) MCE_LRETF1(lrintf, llrintf)
MCE_LRETF1(lroundf, llroundf)
MCE_LRETL1(llrintl, llrint) MCE_LRETL1(llroundl, llround) MCE_LRETL1(lrintl, llrint)
MCE_LRETL1(lroundl, llround)

// ---- 3-arg / pointer-out families ----

SYSV double mce_m_fma(double x, double y, double z) { return fma(x, y, z); }
SYSV float mce_m_fmaf(float x, float y, float z) { return fmaf(x, y, z); }
SYSV long double mce_m_fmal(long double x, long double y, long double z) {
    return (long double) fma((double) x, (double) y, (double) z);
}

SYSV double mce_m_remquo(double x, double y, int* quo) { return remquo(x, y, quo); }
SYSV float mce_m_remquof(float x, float y, int* quo) { return remquof(x, y, quo); }
SYSV long double mce_m_remquol(long double x, long double y, int* quo) {
    return (long double) remquo((double) x, (double) y, quo);
}

SYSV double mce_m_frexp(double x, int* exp) { return frexp(x, exp); }
SYSV float mce_m_frexpf(float x, int* exp) { return frexpf(x, exp); }
SYSV long double mce_m_frexpl(long double x, int* exp) {
    return (long double) frexp((double) x, exp);
}

SYSV double mce_m_modf(double x, double* ip) { return modf(x, ip); }
SYSV float mce_m_modff(float x, float* ip) { return modff(x, ip); }
SYSV long double mce_m_modfl(long double x, long double* ip) {
    double ipd;
    double r = std::modf((double) x, &ipd);
    *ip = (long double) ipd;
    return (long double) r;
}

SYSV double mce_m_ldexp(double x, int exp) { return ldexp(x, exp); }
SYSV float mce_m_ldexpf(float x, int exp) { return ldexpf(x, exp); }
SYSV long double mce_m_ldexpl(long double x, int exp) {
    return (long double) ldexp((double) x, exp);
}

SYSV double mce_m_scalbn(double x, int exp) { return scalbn(x, exp); }
SYSV float mce_m_scalbnf(float x, int exp) { return scalbnf(x, exp); }
SYSV long double mce_m_scalbnl(long double x, int exp) {
    return (long double) scalbn((double) x, exp);
}

// Guest long is 64-bit: take the long argument as long long.
SYSV double mce_m_scalbln(double x, long long n) { return scalbln(x, (long) n); }
SYSV float mce_m_scalblnf(float x, long long n) { return scalblnf(x, (long) n); }
SYSV long double mce_m_scalblnl(long double x, long long n) {
    return (long double) scalbln((double) x, (long) n);
}

SYSV double mce_m_nexttoward(double x, long double y) { return nextafter(x, (double) y); }
SYSV float mce_m_nexttowardf(float x, long double y) { return nextafterf(x, (float) y); }
SYSV long double mce_m_nexttowardl(long double x, long double y) {
    return (long double) nextafter((double) x, (double) y);
}

// ---- nan / predicates ----

SYSV double mce_m_nan(const char* tagp) {
    (void) tagp;
    double d;
    std::uint64_t bits = 0x7ff8000000000000ull;
    std::memcpy(&d, &bits, 8);
    return d;
}

SYSV float mce_m_nanf(const char* tagp) {
    (void) tagp;
    float f;
    std::uint32_t bits = 0x7fc00000u;
    std::memcpy(&f, &bits, 4);
    return f;
}

SYSV long double mce_m_nanl(const char* tagp) {
    (void) tagp;
    long double r;
    std::uint64_t man = 0xC000000000000000ull;
    std::uint16_t se = 0x7FFF;
    std::memset(&r, 0, sizeof r);
    std::memcpy(&r, &man, 8);
    std::memcpy((char*) &r + 8, &se, 2);
    return r;
}

SYSV int mce_m_isnan(double x) { return std::isnan(x) ? 1 : 0; }
SYSV int mce_m_isinf(double x) { return std::isinf(x) ? 1 : 0; }

SYSV int mce_m___signbit(double x) { return std::signbit(x) ? 1 : 0; }
SYSV int mce_m___signbitf(float x) { return std::signbit(x) ? 1 : 0; }
SYSV int mce_m___signbitl(long double x) {
    // With -mlong-double-80 the memory form is the 16-byte x87 slot; the
    // sign bit lives in byte 9.
    unsigned char b[16];
    std::memcpy(b, &x, 16);
    std::uint16_t se;
    std::memcpy(&se, b + 8, 2);
    return (se >> 15) & 1;
}

SYSV int mce_m_finite(double x) { return _finite(x); }
SYSV int mce_m_finitef(float x) { return std::isfinite(x) ? 1 : 0; }

// ---- BSD aliases ----

SYSV double mce_m_drem(double x, double y) { return remainder(x, y); }
SYSV float mce_m_dremf(float x, float y) { return remainderf(x, y); }

SYSV double mce_m_scalb(double x, double fn) { return scalbn(x, (int) fn); }
SYSV float mce_m_scalbf(float x, float fn) { return scalbnf(x, (int) fn); }

SYSV double mce_m_significand(double x) {
    if (!std::isfinite(x) || x == 0)
        return x;
    return scalbn(x, -std::ilogb(x));
}

SYSV float mce_m_significandf(float x) {
    if (!std::isfinite(x) || x == 0)
        return x;
    return scalbnf(x, -std::ilogbf(x));
}

SYSV long double mce_m_significandl(long double x) {
    return (long double) mce_m_significand((double) x);
}

// ---- sincos ----

SYSV void mce_m_sincos(double x, double* s, double* c) {
    *s = std::sin(x);
    *c = std::cos(x);
}

SYSV void mce_m_sincosf(float x, float* s, float* c) {
    *s = std::sin(x);
    *c = std::cos(x);
}

SYSV void mce_m_sincosl(long double x, long double* s, long double* c) {
    *s = (long double) std::sin((double) x);
    *c = (long double) std::cos((double) x);
}

// ---- gamma with signgam ----

SYSV double mce_m_gamma(double x) {
    double v = lgamma(x);
    mce_signgam = gammaSign(x);
    return v;
}

SYSV float mce_m_gammaf(float x) {
    float v = lgammaf(x);
    mce_signgam = gammaSign(x);
    return v;
}

SYSV long double mce_m_gammal(long double x) {
    long double v = (long double) lgamma((double) x);
    mce_signgam = gammaSign((double) x);
    return v;
}

SYSV double mce_m_gamma_r(double x, int* signp) {
    *signp = gammaSign(x);
    return lgamma(x);
}

SYSV float mce_m_gammaf_r(float x, int* signp) {
    *signp = gammaSign(x);
    return lgammaf(x);
}

SYSV long double mce_m_gammal_r(long double x, int* signp) {
    *signp = gammaSign((double) x);
    return (long double) lgamma((double) x);
}

SYSV double mce_m_lgamma_r(double x, int* signp) {
    *signp = gammaSign(x);
    return lgamma(x);
}

SYSV float mce_m_lgammaf_r(float x, int* signp) {
    *signp = gammaSign(x);
    return lgammaf(x);
}

SYSV long double mce_m_lgammal_r(long double x, int* signp) {
    *signp = gammaSign((double) x);
    return (long double) lgamma((double) x);
}

// ---- Bessel (UCRT _j0/_j1/_jn/_y0/_y1/_yn) ----

SYSV double mce_m_j0(double x) { return _j0(x); }
SYSV double mce_m_j1(double x) { return _j1(x); }
SYSV double mce_m_jn(int n, double x) { return _jn(n, x); }
SYSV double mce_m_y0(double x) { return _y0(x); }
SYSV double mce_m_y1(double x) { return _y1(x); }
SYSV double mce_m_yn(int n, double x) { return _yn(n, x); }

SYSV float mce_m_j0f(float x) { return (float) _j0(x); }
SYSV float mce_m_j1f(float x) { return (float) _j1(x); }
SYSV float mce_m_jnf(int n, float x) { return (float) _jn(n, x); }
SYSV float mce_m_y0f(float x) { return (float) _y0(x); }
SYSV float mce_m_y1f(float x) { return (float) _y1(x); }
SYSV float mce_m_ynf(int n, float x) { return (float) _yn(n, x); }

// ---- integer helper that lives in bionic's libm ----

struct MceLldiv {
    long long quot;
    long long rem;
};

SYSV MceLldiv mce_m_lldiv(long long numer, long long denom) {
    MceLldiv r;
    r.quot = numer / denom;
    r.rem = numer % denom;
    return r;
}

// ---- fenv ----
// Bionic x86_64 fenv_t (FreeBSD-derived layout), 32 bytes. The FE_* bit
// values on x86 match the x87/SSE exception mask bits used by _control87.
// The int-mask fenv entry points forward straight to UCRT (identical bits).

SYSV int mce_m_feclearexcept(int excepts) { return feclearexcept(excepts); }
SYSV int mce_m_feraiseexcept(int excepts) { return feraiseexcept(excepts); }
SYSV int mce_m_fetestexcept(int excepts) { return fetestexcept(excepts); }
SYSV int mce_m_fegetexceptflag(unsigned int* flagp, int excepts) {
    return fegetexceptflag((fexcept_t*) flagp, excepts);
}
SYSV int mce_m_fesetexceptflag(const unsigned int* flagp, int excepts) {
    return fesetexceptflag((const fexcept_t*) flagp, excepts);
}
SYSV int mce_m_fegetround() { return fegetround(); }
SYSV int mce_m_fesetround(int mode) { return fesetround(mode); }

struct MceBionicFenv {
    std::uint32_t __control;
    std::uint32_t __status;
    std::uint32_t __tag;
    char __other[16];
    std::uint32_t __mxcsr;
};

SYSV int mce_m_fegetenv(void* envp) {
    auto* f = (MceBionicFenv*) envp;
    f->__control = (std::uint32_t) _control87(0, 0);
    f->__status = _statusfp();
    f->__tag = 0xFFFF; // we cannot read the x87 tag word without fnstenv
    std::memset(f->__other, 0, sizeof(f->__other));
    f->__mxcsr = _mm_getcsr();
    return 0;
}

SYSV int mce_m_fesetenv(const void* envp) {
    if (envp == nullptr) { // FE_DFL_ENV: mask all, round-to-nearest
        _control87(_MCW_EM | _RC_NEAR, _MCW_EM | _MCW_RC);
        _mm_setcsr((_mm_getcsr() & ~0x3Fu) | 0x1F80u);
        return 0;
    }
    auto* f = (const MceBionicFenv*) envp;
    _control87((unsigned int) f->__control, 0xFFFF);
    _mm_setcsr(f->__mxcsr);
    return 0;
}

SYSV int mce_m_feholdexcept(void* envp) {
    mce_m_fegetenv(envp);
    _control87(_MCW_EM, _MCW_EM);
    _mm_setcsr((_mm_getcsr() | 0x1F80u) & ~0x3Fu);
    return 0;
}

SYSV int mce_m_feupdateenv(const void* envp) {
    int raised = fetestexcept(FE_ALL_EXCEPT);
    mce_m_fesetenv(envp);
    feraiseexcept(raised & FE_ALL_EXCEPT);
    return 0;
}

SYSV int mce_m_fegetexcept() {
    unsigned int cw = _control87(0, 0);
    return (int) (~cw & 0x3Fu);
}

SYSV int mce_m_feenableexcept(int excepts) {
    unsigned int old = _control87(0, 0);
    _control87(0, (unsigned int) excepts & 0x3Fu);
    return (int) (~old & 0x3Fu);
}

SYSV int mce_m_fedisableexcept(int excepts) {
    unsigned int old = _control87(0, 0);
    _control87((unsigned int) excepts & 0x3Fu, (unsigned int) excepts & 0x3Fu);
    return (int) (~old & 0x3Fu);
}

// ---- complex long double (x87 pair; -mlong-double-80 makes the type real) ----

SYSV long double mce_m_cabsl(long double _Complex z) {
    return (long double) hypot((double) __real__ z, (double) __imag__ z);
}

SYSV long double _Complex mce_m_cprojl(long double _Complex z) {
    long double _Complex r = z;
    if (std::isinf((double) __real__ z) || std::isinf((double) __imag__ z)) {
        __real__ r = (long double) INFINITY;
        __imag__ r = std::copysign(0.0, (double) __imag__ z);
    }
    return r;
}

SYSV long double _Complex mce_m_csqrtl(long double _Complex z) {
    double a = (double) __real__ z;
    double b = (double) __imag__ z;
    double re, im;
    if (a == 0.0 && b == 0.0) {
        re = 0.0;
        im = 0.0;
    } else {
        double c = std::hypot(a, b);
        re = std::sqrt((c + a) / 2.0);
        im = (b >= 0.0 ? 1.0 : -1.0) * std::sqrt((c - a) / 2.0);
    }
    long double _Complex r;
    __real__ r = (long double) re;
    __imag__ r = (long double) im;
    return r;
}

} // namespace

std::unordered_map<std::string, void*> MceWinShims::libMSymbols() {
    std::unordered_map<std::string, void*> m;
    // double family
    #define REG(name) m[#name] = (void*) &mce_m_##name
    REG(acos); REG(asin); REG(atan); REG(cbrt); REG(ceil); REG(cos); REG(cosh);
    REG(erf); REG(erfc); REG(exp); REG(exp2); REG(expm1); REG(fabs); REG(floor);
    REG(log); REG(log10); REG(log1p); REG(log2); REG(logb); REG(sin); REG(sinh);
    REG(sqrt); REG(tan); REG(tanh); REG(tgamma); REG(lgamma); REG(nearbyint);
    REG(rint); REG(round); REG(trunc);
    REG(atan2); REG(copysign); REG(fdim); REG(fmax); REG(fmin); REG(fmod);
    REG(hypot); REG(nextafter); REG(pow); REG(remainder);
    REG(llrint); REG(llround); REG(lrint); REG(lround);
    REG(fma); REG(remquo); REG(frexp); REG(modf); REG(ldexp); REG(scalbn);
    REG(scalbln); REG(nexttoward);
    REG(nan); REG(isnan); REG(isinf); REG(__signbit); REG(finite);
    REG(drem); REG(scalb); REG(significand); REG(sincos);
    REG(gamma); REG(gamma_r); REG(lgamma_r);
    REG(j0); REG(j1); REG(jn); REG(y0); REG(y1); REG(yn);
    // float family
    REG(acosf); REG(asinf); REG(atanf); REG(cbrtf); REG(ceilf); REG(cosf);
    REG(coshf); REG(erff); REG(erfcf); REG(expf); REG(exp2f); REG(expm1f);
    REG(fabsf); REG(floorf); REG(logf); REG(log10f); REG(log1pf); REG(log2f);
    REG(logbf); REG(sinf); REG(sinhf); REG(sqrtf); REG(tanf); REG(tanhf);
    REG(tgammaf); REG(lgammaf); REG(nearbyintf); REG(rintf); REG(roundf);
    REG(truncf);
    REG(atan2f); REG(copysignf); REG(fdimf); REG(fmaxf); REG(fminf); REG(fmodf);
    REG(hypotf); REG(nextafterf); REG(powf); REG(remainderf);
    REG(llrintf); REG(llroundf); REG(lrintf); REG(lroundf);
    REG(fmaf); REG(remquof); REG(frexpf); REG(modff); REG(ldexpf);
    REG(scalbnf); REG(scalblnf); REG(nexttowardf);
    REG(nanf); REG(__signbitf); REG(finitef);
    REG(dremf); REG(scalbf); REG(significandf); REG(sincosf);
    REG(gammaf); REG(gammaf_r); REG(lgammaf_r);
    REG(j0f); REG(j1f); REG(jnf); REG(y0f); REG(y1f); REG(ynf);
    // long double family
    REG(acosl); REG(asinl); REG(atanl); REG(cbrtl); REG(ceill); REG(cosl);
    REG(coshl); REG(erfl); REG(erfcl); REG(expl); REG(exp2l); REG(expm1l);
    REG(fabsl); REG(floorl); REG(logl); REG(log10l); REG(log1pl); REG(log2l);
    REG(logbl); REG(sinl); REG(sinhl); REG(sqrtl); REG(tanl); REG(tanhl);
    REG(tgammal); REG(lgammal); REG(nearbyintl); REG(rintl); REG(roundl);
    REG(truncl);
    REG(atan2l); REG(copysignl); REG(fdiml); REG(fmaxl); REG(fminl); REG(fmodl);
    REG(hypotl); REG(nextafterl); REG(powl); REG(remainderl);
    REG(llrintl); REG(llroundl); REG(lrintl); REG(lroundl);
    REG(fmal); REG(remquol); REG(frexpl); REG(modfl); REG(ldexpl);
    REG(scalbnl); REG(scalblnl); REG(nexttowardl);
    REG(nanl); REG(__signbitl);
    REG(significandl); REG(sincosl);
    REG(gammal); REG(lgammal_r);
    // fenv
    REG(feclearexcept); REG(feraiseexcept); REG(fetestexcept);
    REG(fegetexceptflag); REG(fesetexceptflag); REG(fegetround); REG(fesetround);
    REG(fegetenv); REG(fesetenv); REG(feholdexcept); REG(feupdateenv);
    REG(fegetexcept); REG(feenableexcept); REG(fedisableexcept);
    // misc
    REG(lldiv);
    #undef REG
    // complex long double
    m["cabsl"] = (void*) &mce_m_cabsl;
    m["cprojl"] = (void*) &mce_m_cprojl;
    m["csqrtl"] = (void*) &mce_m_csqrtl;
    // signgam is a data symbol
    m["signgam"] = (void*) &mce_signgam;
    return m;
}

#endif // _WIN32
