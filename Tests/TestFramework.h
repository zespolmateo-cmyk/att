// Mateo Engineering Studio Pro - minimal test framework (no dependencies, runs in CI)
#pragma once

#include <cstdio>
#include <functional>
#include <string>
#include <vector>
#include <cmath>
#include <chrono>
#include <csignal>
#include <cstdlib>

namespace mtest
{
struct Case { std::string name; std::function<void()> fn; };

inline std::vector<Case>& registry() { static std::vector<Case> r; return r; }
inline int& failures() { static int f = 0; return f; }
inline int& checks() { static int c = 0; return c; }

struct Registrar { Registrar (const char* n, std::function<void()> f) { registry().push_back ({ n, std::move (f) }); } };

inline void check (bool ok, const std::string& what, const char* file, int line)
{
    ++checks();
    if (! ok)
    {
        ++failures();
        std::printf ("    FAIL  %s  (%s:%d)\n", what.c_str(), file, line);
    }
}

// the test that is running now, for the crash report (Tests/CrashReport.cpp on Windows)
inline const char*& currentTest() { static const char* t = "(before the first test)"; return t; }

inline void onFatalSignal (int sig)
{
    std::printf ("\n!!! CRASH: signal %d in test %s\n", sig, currentTest());
    std::fflush (stdout);
    std::_Exit (100 + sig);
}

inline void report (const std::string& label, double value, const char* unit = "")
{
    std::printf ("    %-46s %14.6g %s\n", label.c_str(), value, unit);
}

inline int runAll (const char* filter = nullptr)
{
    // unbuffered output and a crash report: if a test brings the program down, the log shows where
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    for (int sig : { SIGSEGV, SIGABRT, SIGFPE, SIGILL })
        std::signal (sig, onFatalSignal);
    const auto t0 = std::chrono::steady_clock::now();
    for (auto& c : registry())
    {
        if (filter != nullptr && c.name.find (filter) == std::string::npos) continue;
        currentTest() = c.name.c_str();
        std::printf ("[ RUN ] %s\n", c.name.c_str());
        const int before = failures();
        c.fn();
        std::printf ("[ %s ] %s\n", failures() == before ? " OK " : "FAIL", c.name.c_str());
    }
    currentTest() = "(after the last test)";
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("\n%d checks, %d failures, %.2f s\n", checks(), failures(), secs);
    return failures() == 0 ? 0 : 1;
}
}

#define MTEST(name) static void name(); static mtest::Registrar reg_##name (#name, name); static void name()
#define CHECK(cond) mtest::check ((cond), #cond, __FILE__, __LINE__)
#define CHECK_NEAR(a, b, tol) mtest::check (std::abs ((a) - (b)) <= (tol), std::string (#a " ~ " #b " (got ") + std::to_string (a) + ", want " + std::to_string (b) + ")", __FILE__, __LINE__)
