#ifndef WINDOWS_LEAN_H
#define WINDOWS_LEAN_H

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#ifndef _SILENCE_ALL_CXX17_DEPRECATION_WARNINGS
#define _SILENCE_ALL_CXX17_DEPRECATION_WARNINGS
#endif
#include <windows.h>
#ifdef ERROR
#undef ERROR
#endif
// NOTE: Do NOT #undef near/far — they are needed by Windows SDK headers (NEAR/FAR macros
// in minwindef.h → commctrl.h). Only undef conflicting utility macros below.
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif
#ifdef OPTIONAL
#undef OPTIONAL
#endif
#endif // _WIN32

#endif // WINDOWS_LEAN_H
