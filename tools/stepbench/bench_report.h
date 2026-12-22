// 两种模式共用的报告数据，以及逐个零件处理的公共步骤。
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include <TopLoc_Location.hxx>
#include <TopoDS_Shape.hxx>

#include "core/part_convert.h"
#include "common/process_memory.h"

struct StageRecord {
    std::string name;
    double seconds = 0.0;
    ProcessMemory memory; // 阶段结束时
};

struct PartRecord {
    std::string name;
    std::uint64_t instances = 0;
    // 零件局部包围盒的中心在各实例位置下的坐标，用来比对实例位置
    std::vector<std::array<double, 3>> instanceCenters;
    PartMetrics metrics;
};

struct FailedPart {
    std::string name;
    std::string reason;
};

struct BenchReport {
    std::string mode;
    std::string file; // UTF-8
    std::uint64_t fileBytes = 0;
    std::vector<StageRecord> stages;
    double totalSeconds = 0.0;
    // convert 阶段每处理完一个零件采样一次私有内存
    bool hasConvertSample = false;
    std::uint64_t convertPrivateFirst = 0;
    std::uint64_t convertPrivateLast = 0;
    std::uint64_t convertPrivateMax = 0;
    int emptyParts = 0;
    bool hasAssemblyBox = false;
    std::array<double, 6> assemblyBox = {};
    std::vector<PartRecord> parts;
    std::vector<FailedPart> failedParts;
};

// 处理一个叶子形状：没有面则计入 emptyParts，否则转换、写缓存并记录指标。
// 形状自带的位置先剥离并乘到各实例的位置上，指标只反映局部几何。
// 转换失败记入 failedParts，不抛出异常；内存不足除外，它会原样抛出。
void ProcessPart(BenchReport& report,
                 const std::filesystem::path& cacheDirectory,
                 const std::string& name,
                 TopoDS_Shape shape,
                 std::vector<TopLoc_Location> instances);

// 在零件的几何释放之后调用。
void SampleConvertMemory(BenchReport& report);

bool HasFaces(const TopoDS_Shape& shape);

// 写失败时抛出 std::runtime_error。
void WriteReport(const BenchReport& report, const std::filesystem::path& path);
