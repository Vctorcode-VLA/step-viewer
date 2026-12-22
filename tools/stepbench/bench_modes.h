#pragma once

#include <filesystem>
#include <string>

#include "stepbench/bench_report.h"

// 常规做法：整体读入，一次转换全部零件，再逐个零件写缓存。
// 文件读取或整体转换失败时抛出 std::runtime_error（两种模式相同）。
void RunWholeMode(const std::string& stepFile,
                  const std::filesystem::path& cacheDirectory,
                  BenchReport& report);

// 读一次文件，先取装配结构，再逐个零件转换、写缓存、释放。
void RunStagedMode(const std::string& stepFile,
                   const std::filesystem::path& cacheDirectory,
                   BenchReport& report);
