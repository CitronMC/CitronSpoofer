// Citron Lite — tiny append logger.  Off by default (normal users get no log file); opt in with
// the --debug flag or a "debug.txt" marker in the data dir (see main.cpp).
#pragma once
#include <string>
#if !defined(CITRON_RELEASE_HARDENED)
#include <cstdio>
#include <cstdarg>
#include <chrono>
#include <mutex>
#endif

namespace citron {

// Diagnostic logging toggle — false by default, flipped on at startup only when debugging.
inline bool& LogEnabled() { static bool e = false; return e; }

// Absolute path of the log file. Set once at startup to the data directory; falls back to the
// working directory if nobody sets it. Writing it relative to the working directory meant the log
// landed wherever the exe happened to be unpacked, which is exactly the wrong property for the one
// file that answers "did it attach to Minecraft".
inline std::string& LogPath() { static std::string p = "citron-lite.log"; return p; }

#if defined(CITRON_RELEASE_HARDENED)
// Do not ship detailed diagnostic format strings in production artifacts.
//
// A no-op inline template (Log(Args&&...) {}) is not enough: the format literal is
// still a call argument, so the compiler front-end materializes it, and g++ -O2 -flto
// can leave it behind in .rdata (mergeable .rodata.str sections are not reliably
// dropped by --gc-sections, so a dead string rides along with live ones). A
// function-like macro deletes the arguments in the preprocessor, so the literal never
// reaches the compiler and cannot be emitted. Debug builds keep the real, type-checked
// function in the #else branch.
#define Log(...) ((void)0)
#else
inline void Log(const char* fmt, ...) {
    if (!LogEnabled()) return;
    static std::mutex m;
    std::lock_guard<std::mutex> g(m);
    FILE* f = std::fopen(LogPath().c_str(), "a");
    if (!f) return;
    // elapsed-ms prefix (since first log this run) so wall-clock gaps between
    // events — e.g. attach -> first module effect — are directly visible.
    static const auto t0 = std::chrono::steady_clock::now();
    long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::steady_clock::now() - t0).count();
    std::fprintf(f, "[%8lld] ", ms);
    va_list ap; va_start(ap, fmt);
    std::vfprintf(f, fmt, ap);
    va_end(ap);
    std::fputc('\n', f);
    std::fclose(f);
}
#endif

} // namespace citron
