// M∞ Mateo Infinity Pro - crash report for the test programs on Windows (etap M12, CI)
// An access violation or a fast-fail does not raise a C signal on Windows; this filter prints the exception code
// and the running test before the program ends, so the GitHub log shows where it happened.
#if defined(_WIN32)
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <cstdio>
 #include "TestFramework.h"

static LONG WINAPI mateoTestCrash (EXCEPTION_POINTERS* e)
{
    std::printf ("\n!!! CRASH: exception 0x%08lX at %p in test %s\n",
                 static_cast<unsigned long> (e->ExceptionRecord->ExceptionCode), e->ExceptionRecord->ExceptionAddress,
                 mtest::currentTest());
    std::fflush (stdout);
    return EXCEPTION_EXECUTE_HANDLER;
}

static const bool mateoTestCrashInstalled = []
{
    SetErrorMode (SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    SetUnhandledExceptionFilter (mateoTestCrash);
    return true;
}();
#endif
