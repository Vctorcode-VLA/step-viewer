// 单独成一个编译单元：OpenCASCADE 头文件会以裁剪开关包含 windows.h，不能与本文件混用。
#include "common/process_memory.h"

#include <windows.h>
#include <psapi.h>

#include <stdexcept>

ProcessMemory ReadProcessMemoryUsage()
{
    PROCESS_MEMORY_COUNTERS_EX counters = {};
    counters.cb = sizeof(counters);
    if (!GetProcessMemoryInfo(GetCurrentProcess(),
                              reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                              sizeof(counters))) {
        throw std::runtime_error("读取进程内存占用失败");
    }
    ProcessMemory memory;
    memory.workingSetBytes = counters.WorkingSetSize;
    memory.privateBytes = counters.PrivateUsage;
    memory.peakWorkingSetBytes = counters.PeakWorkingSetSize;
    memory.peakPrivateBytes = counters.PeakPagefileUsage;
    return memory;
}
