#include "app/process_memory.h"

#include <windows.h>
#include <psapi.h>

std::int64_t CurrentProcessMemoryBytes()
{
    PROCESS_MEMORY_COUNTERS counters = {};
    counters.cb = sizeof(counters);
    return GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))
               ? static_cast<std::int64_t>(counters.WorkingSetSize)
               : 0;
}

std::int64_t TotalPhysicalMemoryBytes()
{
    MEMORYSTATUSEX status = {};
    status.dwLength = sizeof(status);
    return GlobalMemoryStatusEx(&status) ? static_cast<std::int64_t>(status.ullTotalPhys) : 0;
}
