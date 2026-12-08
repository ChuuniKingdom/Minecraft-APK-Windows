// GAMMA (Stage 4): libm symbols libminecraftpe.so imports.
// Fixed-argument SysV wrappers over the MSVC UCRT math library.
//
// Android x86_64 long doubles use the SysV X87 class (16-byte stack slots),
// not ST(0) arguments. The correct -mlong-double-80 implementations live in
// mcpelauncher-core's libm.so virtual library. Do not shadow them here.
#include "abi.h"

#include <cerrno>
#include <cstdint>
#include <cmath>

namespace shim::win32 {
namespace {

SHIM_SYSV double api_acos(double x) { return acos(x); }
SHIM_SYSV float api_acosf(float x) { return acosf(x); }
SHIM_SYSV double api_acosh(double x) { return acosh(x); }
SHIM_SYSV double api_asin(double x) { return asin(x); }
SHIM_SYSV float api_asinf(float x) { return asinf(x); }
SHIM_SYSV double api_asinh(double x) { return asinh(x); }
SHIM_SYSV double api_atan(double x) { return atan(x); }
SHIM_SYSV double api_atan2(double y, double x) { return atan2(y, x); }
SHIM_SYSV float api_atan2f(float y, float x) { return atan2f(y, x); }
SHIM_SYSV float api_atanf(float x) { return atanf(x); }
SHIM_SYSV double api_atanh(double x) { return atanh(x); }
SHIM_SYSV double api_cbrt(double x) { return cbrt(x); }
SHIM_SYSV double api_ceil(double x) { return ceil(x); }
SHIM_SYSV double api_cos(double x) { return cos(x); }
SHIM_SYSV float api_cosf(float x) { return cosf(x); }
SHIM_SYSV double api_cosh(double x) { return cosh(x); }

// sincosf: guest passes pointers in RSI (sin out) and RDX (cos out).
SHIM_SYSV void api_sincosf(float x, float* s, float* c) {
    if (s) *s = sinf(x);
    if (c) *c = cosf(x);
}

SHIM_SYSV double api_exp(double x) { return exp(x); }
SHIM_SYSV double api_exp2(double x) { return exp2(x); }
SHIM_SYSV float api_exp2f(float x) { return exp2f(x); }
SHIM_SYSV float api_expf(float x) { return expf(x); }
SHIM_SYSV double api_expm1(double x) { return expm1(x); }
SHIM_SYSV double api_fabs(double x) { return fabs(x); }
SHIM_SYSV double api_floor(double x) { return floor(x); }
SHIM_SYSV float api_fmaxf(float a, float b) { return fmaxf(a, b); }
SHIM_SYSV float api_fminf(float a, float b) { return fminf(a, b); }
SHIM_SYSV double api_hypot(double a, double b) { return hypot(a, b); }
SHIM_SYSV float api_hypotf(float a, float b) { return hypotf(a, b); }
SHIM_SYSV int api_ilogbf(float x) { return ilogbf(x); }
SHIM_SYSV double api_log(double x) { return log(x); }
SHIM_SYSV double api_log10(double x) { return log10(x); }
SHIM_SYSV float api_log10f(float x) { return log10f(x); }
SHIM_SYSV double api_log1p(double x) { return log1p(x); }
SHIM_SYSV double api_log2(double x) { return log2(x); }
SHIM_SYSV float api_log2f(float x) { return log2f(x); }
SHIM_SYSV float api_logf(float x) { return logf(x); }
SHIM_SYSV double api_modf(double x, double* i) { return modf(x, i); }
SHIM_SYSV float api_modff(float x, float* i) { return modff(x, i); }
SHIM_SYSV double api_nan(const char*) { return std::nan(""); }
SHIM_SYSV float api_nanf(const char*) { return nanf(""); }
SHIM_SYSV double api_nextafter(double from, double to) { return nextafter(from, to); }
SHIM_SYSV float api_nextafterf(float from, float to) { return nextafterf(from, to); }
SHIM_SYSV double api_pow(double b, double e) { return pow(b, e); }
SHIM_SYSV float api_powf(float b, float e) { return powf(b, e); }
SHIM_SYSV double api_round(double x) { return round(x); }
SHIM_SYSV float api_roundf(float x) { return roundf(x); }
SHIM_SYSV long long api_llround(double x) { return llround(x); }
SHIM_SYSV double api_scalbn(double x, int n) { return scalbn(x, n); }
SHIM_SYSV double api_sin(double x) { return sin(x); }
SHIM_SYSV float api_sinf(float x) { return sinf(x); }
SHIM_SYSV double api_sinh(double x) { return sinh(x); }
SHIM_SYSV double api_sqrt(double x) { return sqrt(x); }
SHIM_SYSV float api_sqrtf(float x) { return sqrtf(x); }
SHIM_SYSV double api_tan(double x) { return tan(x); }
SHIM_SYSV float api_tanf(float x) { return tanf(x); }
SHIM_SYSV double api_tanh(double x) { return tanh(x); }
SHIM_SYSV double api_trunc(double x) { return trunc(x); }

SHIM_SYSV float api_frexpf(float x, int* exponent) {
    return frexpf(x, exponent);
}
SHIM_SYSV double api_frexp(double x, int* exponent) {
    return frexp(x, exponent);
}
SHIM_SYSV double api_ldexp(double x, int exponent) {
    return ldexp(x, exponent);
}
SHIM_SYSV float api_ldexpf(float x, int exponent) {
    return ldexpf(x, exponent);
}

} // namespace

void add_math_symbols(std::vector<shimmed_symbol>& list) {
    list.insert(list.end(), {
        {"acos", (void*)api_acos}, {"acosf", (void*)api_acosf}, {"acosh", (void*)api_acosh},
        {"asin", (void*)api_asin}, {"asinf", (void*)api_asinf}, {"asinh", (void*)api_asinh},
        {"atan", (void*)api_atan}, {"atan2", (void*)api_atan2}, {"atan2f", (void*)api_atan2f},
        {"atanf", (void*)api_atanf}, {"atanh", (void*)api_atanh},
        {"cbrt", (void*)api_cbrt}, {"ceil", (void*)api_ceil},
        {"cos", (void*)api_cos}, {"cosf", (void*)api_cosf}, {"cosh", (void*)api_cosh},
        {"sincosf", (void*)api_sincosf},
        {"exp", (void*)api_exp}, {"exp2", (void*)api_exp2}, {"exp2f", (void*)api_exp2f},
        {"expf", (void*)api_expf}, {"expm1", (void*)api_expm1},
        {"fabs", (void*)api_fabs}, {"floor", (void*)api_floor},
        {"fmaxf", (void*)api_fmaxf}, {"fminf", (void*)api_fminf},
        {"hypot", (void*)api_hypot}, {"hypotf", (void*)api_hypotf},
        {"ilogbf", (void*)api_ilogbf},
        {"log", (void*)api_log}, {"log10", (void*)api_log10}, {"log10f", (void*)api_log10f},
        {"log1p", (void*)api_log1p}, {"log2", (void*)api_log2}, {"log2f", (void*)api_log2f},
        {"logf", (void*)api_logf},
        {"modf", (void*)api_modf}, {"modff", (void*)api_modff},
        {"nan", (void*)api_nan}, {"nanf", (void*)api_nanf},
        {"nextafter", (void*)api_nextafter}, {"nextafterf", (void*)api_nextafterf},
        {"pow", (void*)api_pow}, {"powf", (void*)api_powf},
        {"round", (void*)api_round}, {"roundf", (void*)api_roundf},
        // lround/lroundf belong to core libm.so: UCRT long is 32-bit, while
        // bionic x86_64 long is 64-bit and needs the full SysV return register.
        {"llround", (void*)api_llround},
        {"scalbn", (void*)api_scalbn},
        {"sin", (void*)api_sin}, {"sinf", (void*)api_sinf}, {"sinh", (void*)api_sinh},
        {"sqrt", (void*)api_sqrt}, {"sqrtf", (void*)api_sqrtf},
        {"tan", (void*)api_tan}, {"tanf", (void*)api_tanf}, {"tanh", (void*)api_tanh},
        {"trunc", (void*)api_trunc},
        // frexpl/ldexpl likewise come only from core libm.so (-mlong-double-80).
        {"frexp", (void*)api_frexp}, {"frexpf", (void*)api_frexpf},
        {"ldexp", (void*)api_ldexp}, {"ldexpf", (void*)api_ldexpf},
    });
}

} // namespace shim::win32
