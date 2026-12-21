#pragma once

// Around a `switch` over an enum, without a `default`: a value the switch does not name stops the build on every
// compiler, whatever warning level the build sets (a `default` would hide the next value added).
#if defined(_MSC_VER)
#define KRTU_EXHAUSTIVE_SWITCH_BEGIN __pragma(warning(push)) __pragma(warning(error : 4062))
#define KRTU_EXHAUSTIVE_SWITCH_END __pragma(warning(pop))
#else
#define KRTU_EXHAUSTIVE_SWITCH_BEGIN _Pragma("GCC diagnostic push") _Pragma("GCC diagnostic error \"-Wswitch\"")
#define KRTU_EXHAUSTIVE_SWITCH_END _Pragma("GCC diagnostic pop")
#endif
