// Allocation counter of the test program (defined with the replaced operator new in InfinityM2Tests.cpp)
#pragma once

#include <atomic>

extern std::atomic<bool> gCountAllocs;
extern std::atomic<long> gAllocs;
