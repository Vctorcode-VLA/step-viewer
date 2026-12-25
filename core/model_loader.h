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
#include "core/part_geometry.h"

using ColorBytes = std::array<std::uint8_t, 4>; // sRGB 的红、绿、蓝，是否有颜色（255 或 0）

struct ModelPart {
    std::string name;                // UTF-8，可能为空
    MeshData mesh;                   // 中等一级，零件自身坐标系
    PartGeometry geometry;           // 测量用的精确几何参数，geometry.faces 与 mesh.faces 一一对应
    std::array<double, 6> bbox = {}; // 零件自身坐标系，xmin ymin zmin xmax ymax zmax
    // 各实例从零件自身坐标系到世界坐标系的 3x4 矩阵，行主序，第 4 列是平移
    std::vector<std::array<double, 12>> instances;
    // 各面自己的颜色，与 mesh.faces 一一对应；整个零件没有任何面带颜色时为空
    std::vector<ColorBytes> faceColors;
    // 各实例整体的颜色，与 instances 一一对应；所有实例都没有时为空。面有自己的颜色时以面的为准
    std::vector<ColorBytes> instanceColors;
    // 网格是封闭的：每条边都被偶数个三角形共用。剖切时只给这样的零件封口。
    // 曲面零件、有面没有划出网格的零件为 false。
    bool meshIsClosed = false;
};

struct AssemblyNode {
    std::string name;             // 产品名称，UTF-8，可能为空
    std::int32_t parent = -1;     // nodes 里的序号；-1 表示顶层
    std::int32_t part = -1;       // 零件实例：parts 的序号；子装配为 -1
    std::int32_t instance = -1;   // 零件实例：该零件 instances 的序号；子装配为 -1
    std::uint32_t occurrence = 1; // 同一个父节点下第几个相同的零件或子装配，从 1 起，可能有空号
};

struct LoadedModel {
    std::vector<ModelPart> parts; // 不重复的零件，不含没有面的和转换失败的
    // 世界坐标系，由各实例包围盒的 8 个角点求得，可能略大于实际；parts 为空时全为 0
    std::array<double, 6> bbox = {};
    std::uint64_t facesWithoutMesh = 0; // parts 里没有划出网格的面的总数，不含小到看不见的面，不乘实例数
    std::vector<std::string> failedParts; // 有面但一个三角形都没有划出来的零件名称，UTF-8
    // 装配树，先序排列。下面几条界面都会依赖，读写缓存时逐条核对：
    // 1. 节点 i 的 parent 是 -1、i-1，或 i-1 的某一级上级（所以每棵子树是一段连续的区间）；
    // 2. parent 指向的节点是子装配（part 为 -1）；
    // 3. 子装配的 part 和 instance 都是 -1；叶子的 part、instance 在范围内；
    // 4. 每个 parts[i].instances[j] 恰好对应一个叶子，同一个零件的各叶子按 j 递增出现；
    // 5. 每个子装配下面至少有一个零件实例。
    std::vector<AssemblyNode> nodes;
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
    // 非空时，开始处理零件后写入实际使用的线程数。另外传出而不放进结果：没有读完时调用者也要能知道。
    std::atomic<unsigned>* usedThreads = nullptr;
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
