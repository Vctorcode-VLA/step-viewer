// 给界面用：把装配体里的若干种零件各写成一个 STEP 文件。不包含 OpenCASCADE 头文件。
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "core/model_loader.h"

// 登记零件时记下的三样，导出时用来核对重新读出的零件是不是同一个
struct PartIdentity {
    std::string name;                // UTF-8，可能为空
    std::array<double, 3> size = {}; // 零件自身坐标系下包围盒的边长，X、Y、Z 的顺序，毫米
    std::uint32_t faceCount = 0;     // MeshData::faces 的个数，含没有划出网格的面
};

// 从读入结果里取登记要记的三样。与 ExportParts 重新读文件后算出的逐项相同
PartIdentity IdentityOf(const ModelPart& part);

// 导出时能不能确定地找回 model.parts[partIndex]。文件里有转换失败的零件时，读入结果里的序号
// 与重新读出的会错开，只能靠那三样找；这时如果另有一种零件三样都相同，或失败的零件里有同名的，
// 就分不清是哪一个，可能导出错件。这样的零件不应登记
bool IsFindableOnExport(const LoadedModel& model, std::size_t partIndex);

struct PartExportRequest {
    std::int32_t partIndex = -1;  // 登记时零件在 LoadedModel::parts 里的序号
    PartIdentity identity;        // 登记时记下的
    std::filesystem::path target; // 写到哪个文件，不能已经存在；所在的文件夹要已经存在
};

enum class PartExportStatus {
    Written,
    NotFound, // 文件里找不到与登记相符的零件，没有写
    Failed,   // 找到了，但写文件失败；target 不留半截文件
};

enum class PartExportStage { ReadFile, Transfer, WriteParts };

struct PartExportOptions {
    // 含义同 LoadOptions::onProgress；WriteParts 按已处理的零件数
    std::function<void(PartExportStage stage, double fraction)> onProgress;
    // 含义同 LoadOptions::cancelRequested，取消时抛出 LoadCancelled
    const std::atomic<bool>* cancelRequested = nullptr;
};

// 把 stepFile 重新读一遍，按 requests 逐个找出零件并写成 STEP，返回值与 requests 一一对应。
// 找零件：先看 partIndex 处的零件与 identity 是否相符；不符时在全部零件里找相符的，恰好一个才算找到
// （读入结果不含转换失败的零件，序号可能与这里重新读出的错开）。
// 写出的是零件自身坐标系下的几何，不带它在装配体里的位置，不带颜色；产品名是零件的名称，空的写“未命名”。
// 同步执行，文件读一遍，与 requests 的个数无关。不能与 LoadStepModel 或另一次 ExportParts 同时调用。
// 文件读不了时抛出 std::runtime_error，内存不足时抛出 std::bad_alloc，取消时抛出 LoadCancelled；
// 抛出异常时已经写好的文件留在原处，由调用者清理。
std::vector<PartExportStatus> ExportParts(const std::filesystem::path& stepFile,
                                          const std::vector<PartExportRequest>& requests,
                                          const PartExportOptions& options = {});
