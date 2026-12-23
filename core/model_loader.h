// 给界面用的读入接口：把一个 STEP 文件读成内存里的网格和实例位置。不包含 OpenCASCADE 头文件。
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "core/mesh_data.h"

struct ModelPart {
    std::string name;                // UTF-8，可能为空
    MeshData mesh;                   // 中等一级，零件自身坐标系
    std::array<double, 6> bbox = {}; // 零件自身坐标系，xmin ymin zmin xmax ymax zmax
    // 各实例从零件自身坐标系到世界坐标系的 3x4 矩阵，行主序，第 4 列是平移
    std::vector<std::array<double, 12>> instances;
};

struct LoadedModel {
    std::vector<ModelPart> parts; // 不重复的零件，不含没有面的和转换失败的
    // 世界坐标系，由各实例包围盒的 8 个角点求得，可能略大于实际；parts 为空时全为 0
    std::array<double, 6> bbox = {};
    std::uint64_t facesWithoutMesh = 0; // parts 里没有划出网格的面的总数，不含小到看不见的面，不乘实例数
    std::vector<std::string> failedParts; // 有面但一个三角形都没有划出来的零件名称，UTF-8
};

enum class LoadStage { ReadFile, Transfer, ProcessParts };

struct LoadOptions {
    // 报告当前步骤和它的进度（0 到 1，同一步骤里不倒退）。各步骤开始时报一次 0，但不保证报到 1：
    // ReadFile 按已读的字节数，读完后还要建立实体，这一段没有进度也不能中断；
    // Transfer 按装配层级等分，快慢不均；
    // ProcessParts 按已完成零件的面数。
    // 在调用线程或工作线程里被调用，不会并发，但可能很频繁，要尽快返回，不得抛出异常。
    std::function<void(LoadStage stage, double fraction)> onProgress;
    // 非空时，读入过程中定期检查；变为 true 后尽快停下并抛出 LoadCancelled。返回前不能改回 false。
    const std::atomic<bool>* cancelRequested = nullptr;
    // 处理零件用的线程数，不影响结果；0 表示按处理器核心数决定，1 表示不另开线程。
    unsigned threadCount = 0;
};

class LoadCancelled : public std::exception {
public:
    const char* what() const noexcept override { return "读入已取消"; }
};

// 同步执行，大文件可能需要几分钟。不能同时在多个线程里调用：OpenCASCADE 读 STEP 时用到全局变量。
// 文件读不了或没有可转换的产品时抛出 std::runtime_error；内存不足时抛出 std::bad_alloc。
// 错误信息不含文件路径，由调用者决定怎样称呼这个文件。
// 单个零件失败不抛出异常，记入 failedParts；没有面的零件（只含草图或参考几何）直接跳过。所以返回的 parts 可能为空。
LoadedModel LoadStepModel(const std::filesystem::path& stepFile, const LoadOptions& options = {});
