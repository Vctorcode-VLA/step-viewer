// 安卓用的也是这一份：/proc 是 Linux 内核提供的
#include "app/process_memory.h"

#include <fstream>
#include <limits>
#include <string>

namespace {

// 这类文件每行是“名称: 数值 kB”
std::int64_t ReadKilobytesField(const char* file, const std::string& name)
{
    std::ifstream stream(file);
    std::string word;
    while (stream >> word) {
        if (word == name) {
            std::int64_t kilobytes = 0;
            return stream >> kilobytes ? kilobytes * 1024 : 0;
        }
        stream.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    }
    return 0;
}

} // namespace

std::int64_t CurrentProcessMemoryBytes()
{
    // 加上被换出的部分：安卓普遍开着压缩交换，内存吃紧时页面被换出，只看 VmRSS 反而会变小
    return ReadKilobytesField("/proc/self/status", "VmRSS:") + ReadKilobytesField("/proc/self/status", "VmSwap:");
}

std::int64_t TotalPhysicalMemoryBytes()
{
    return ReadKilobytesField("/proc/meminfo", "MemTotal:");
}
