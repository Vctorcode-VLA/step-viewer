// 本进程占用的内存和设备的内存总量，供“上次解析”的统计用。取不到时返回 0
#pragma once

#include <cstdint>

std::int64_t CurrentProcessMemoryBytes(); // 当前占用的内存：物理内存，安卓上另加被换出的部分
std::int64_t TotalPhysicalMemoryBytes();  // 设备的物理内存总量
