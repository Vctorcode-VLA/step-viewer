// 读取当前进程的内存占用。
#pragma once

#include <cstdint>

struct ProcessMemory {
    std::uint64_t workingSetBytes = 0;
    std::uint64_t privateBytes = 0;
    std::uint64_t peakWorkingSetBytes = 0;
    std::uint64_t peakPrivateBytes = 0;
};

// 读取失败时抛出 std::runtime_error。
ProcessMemory ReadProcessMemoryUsage();
