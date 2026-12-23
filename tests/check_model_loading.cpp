// 检查读入接口的多线程、取消和共享归组。CTest 用小样例运行，也可以对任意 STEP 文件手工运行。
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <string>
#include <vector>

#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRep_Builder.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Pln.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

#include "common/utf8_args.h"
#include "core/model_loader.h"
#include "core/part_processing.h"
#include "core/step_reader.h"

namespace {

using Clock = std::chrono::steady_clock;

double SecondsBetween(Clock::time_point begin, Clock::time_point end)
{
    return std::chrono::duration<double>(end - begin).count();
}

// 按进度回调里各步骤首次出现的时刻计时
class StageTimer {
public:
    void OnProgress(LoadStage stage)
    {
        const int index = static_cast<int>(stage);
        if (index > last_) {
            last_ = index;
            begins_[index] = Clock::now();
        }
    }

    void Print(const std::string& title) const
    {
        const Clock::time_point end = Clock::now();
        std::printf("%s：读文件 %.2f 秒，转换 %.2f 秒，处理零件 %.2f 秒\n",
                    title.c_str(),
                    SecondsBetween(begins_[0], begins_[1]),
                    SecondsBetween(begins_[1], begins_[2]),
                    SecondsBetween(begins_[2], end));
        std::fflush(stdout);
    }

private:
    int last_ = -1;
    Clock::time_point begins_[3];
};

// 按字节比较，因为要求结果完全相同
template <typename T>
bool SameBytes(const std::vector<T>& a, const std::vector<T>& b)
{
    return a.size() == b.size()
           && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(T)) == 0);
}

template <std::size_t N>
bool SameBytes(const std::array<double, N>& a, const std::array<double, N>& b)
{
    return std::memcmp(a.data(), b.data(), sizeof(a)) == 0;
}

// 返回第一个不同的字段，全部相同时返回空字符串
std::string FirstDifference(const LoadedModel& a, const LoadedModel& b)
{
    if (a.parts.size() != b.parts.size()) {
        return "parts 的数量";
    }
    for (std::size_t i = 0; i < a.parts.size(); ++i) {
        const ModelPart& p = a.parts[i];
        const ModelPart& q = b.parts[i];
        const char* field = nullptr;
        if (p.name != q.name) {
            field = "name";
        } else if (!SameBytes(p.mesh.positions, q.mesh.positions)) {
            field = "positions";
        } else if (!SameBytes(p.mesh.normals, q.mesh.normals)) {
            field = "normals";
        } else if (!SameBytes(p.mesh.indices, q.mesh.indices)) {
            field = "indices";
        } else if (!SameBytes(p.mesh.faces, q.mesh.faces)) {
            field = "faces";
        } else if (!SameBytes(p.bbox, q.bbox)) {
            field = "bbox";
        } else if (!SameBytes(p.instances, q.instances)) {
            field = "instances";
        }
        if (field != nullptr) {
            return "第 " + std::to_string(i + 1) + " 个零件的 " + field;
        }
    }
    if (!SameBytes(a.bbox, b.bbox)) {
        return "整体的 bbox";
    }
    if (a.facesWithoutMesh != b.facesWithoutMesh) {
        return "facesWithoutMesh";
    }
    return a.failedParts != b.failedParts ? "failedParts" : "";
}

std::size_t CountFaces(const TopoDS_Shape& shape)
{
    std::size_t count = 0;
    for (TopExp_Explorer explorer(shape, TopAbs_FACE); explorer.More(); explorer.Next()) {
        ++count;
    }
    return count;
}

void PrintGroups(const std::vector<SourcePart>& parts)
{
    const std::vector<std::vector<std::size_t>> groups = GroupPartsBySharedShapes(parts);
    std::size_t totalFaces = 0;
    std::size_t largestGroupFaces = 0;
    std::size_t largestGroupParts = 0;
    for (const std::vector<std::size_t>& group : groups) {
        std::size_t faces = 0;
        for (const std::size_t index : group) {
            faces += CountFaces(parts[index].shape);
        }
        totalFaces += faces;
        if (faces > largestGroupFaces) {
            largestGroupFaces = faces;
            largestGroupParts = group.size();
        }
    }
    std::printf("零件 %zu 个，共 %zu 个面；分成 %zu 组，最大的组有 %zu 个面、%zu 个零件\n",
                parts.size(), totalFaces, groups.size(), largestGroupFaces, largestGroupParts);
}

// 先单线程读一次作基准，再用各线程数各读 repeat 次，与基准比较
bool CompareThreadCounts(const std::filesystem::path& file,
                         int repeat,
                         const std::vector<unsigned>& threadCounts)
{
    LoadedModel baseline;
    {
        StageTimer timer;
        LoadOptions options;
        options.threadCount = 1;
        options.onProgress = [&timer](LoadStage stage, double) { timer.OnProgress(stage); };
        // 与 LoadStepModel 的步骤相同，分开调用是为了统计归组情况而不必多读一次文件
        const std::vector<SourcePart> parts = ReadSourceParts(file, options);
        baseline = ProcessParts(parts, options);
        timer.Print("基准，1 个线程");
        PrintGroups(parts);
    }
    std::printf("有网格的零件 %zu 个，失败 %zu 个，没有网格的面 %llu 个\n",
                baseline.parts.size(),
                baseline.failedParts.size(),
                static_cast<unsigned long long>(baseline.facesWithoutMesh));

    bool allSame = true;
    for (const unsigned threadCount : threadCounts) {
        for (int run = 1; run <= repeat; ++run) {
            StageTimer timer;
            LoadOptions options;
            options.threadCount = threadCount;
            options.onProgress = [&timer](LoadStage stage, double) { timer.OnProgress(stage); };
            const LoadedModel model = LoadStepModel(file, options);
            timer.Print(std::to_string(threadCount) + " 个线程，第 " + std::to_string(run) + " 次");
            const std::string difference = FirstDifference(baseline, model);
            std::printf("  与基准%s%s\n",
                        difference.empty() ? "相同" : "不同：",
                        difference.c_str());
            allSame = allSame && difference.empty();
        }
    }
    return allSame;
}

// 在指定步骤的进度到达 fraction 时取消。事先置位只会走到第一个取消点，所以要在途中置位
bool CancelsAt(const std::filesystem::path& file,
               unsigned threadCount,
               const char* title,
               LoadStage cancelStage,
               double fraction)
{
    std::atomic<bool> cancelRequested{false};
    Clock::time_point cancelTime;
    LoadOptions options;
    options.threadCount = threadCount;
    options.cancelRequested = &cancelRequested;
    options.onProgress = [&](LoadStage stage, double value) {
        if (!cancelRequested && stage == cancelStage && value >= fraction) {
            cancelTime = Clock::now();
            cancelRequested = true;
        }
    };
    const char* outcome = "没有抛出异常";
    bool isCancelled = false;
    try {
        LoadStepModel(file, options);
    } catch (const LoadCancelled&) {
        isCancelled = true;
    } catch (const std::exception&) {
        outcome = "抛出了别的异常";
    }
    if (isCancelled) {
        std::printf("%s取消：%.3f 秒后返回\n", title, SecondsBetween(cancelTime, Clock::now()));
    } else {
        std::printf("%s取消：错误，%s\n", title, outcome);
    }
    std::fflush(stdout);
    return isCancelled;
}

bool CancelsInEveryStage(const std::filesystem::path& file, unsigned threadCount)
{
    bool allCancelled = true;
    const auto check = [&](const char* title, LoadStage stage, double fraction) {
        allCancelled = CancelsAt(file, threadCount, title, stage, fraction) && allCancelled;
    };
    check("读文件途中", LoadStage::ReadFile, 0.5);
    check("读完文件时", LoadStage::ReadFile, 1.0); // 之后建立实体的一段不能中断，返回最慢
    check("转换开始时", LoadStage::Transfer, 0.0);
    check("转换途中", LoadStage::Transfer, 0.5);
    check("处理零件开始时", LoadStage::ProcessParts, 0.0);
    // 第一个零件完成时，其他线程还在工作。各线程有没有提前停下，只能从打印的耗时看：
    // 即使它们把剩下的零件都做完，最后也会抛出 LoadCancelled
    check("处理零件途中", LoadStage::ProcessParts, 1e-9);
    return allCancelled;
}

TopoDS_Compound MakeCompound(const std::vector<TopoDS_Shape>& children)
{
    TopoDS_Compound compound;
    const BRep_Builder builder;
    builder.MakeCompound(compound);
    for (const TopoDS_Shape& child : children) {
        builder.Add(compound, child);
    }
    return compound;
}

// 零件 0 和 2 以不同位置共用一个面，1 和 3 只共用一条边，4 不与别的零件共用
bool GroupsSharedShapes()
{
    gp_Trsf shift;
    shift.SetTranslation(gp_Vec(10.0, 0.0, 0.0));
    const auto makeFace = [] {
        return BRepBuilderAPI_MakeFace(gp_Pln(), 0.0, 1.0, 0.0, 1.0).Shape();
    };
    const TopoDS_Shape sharedFace = makeFace();
    const TopoDS_Shape faceWithSharedEdge = makeFace();
    const TopoDS_Shape sharedEdge = TopExp_Explorer(faceWithSharedEdge, TopAbs_EDGE).Current();
    const std::vector<SourcePart> parts = {
        {"", MakeCompound({sharedFace}), {}},
        {"", MakeCompound({faceWithSharedEdge}), {}},
        {"", MakeCompound({sharedFace.Moved(shift)}), {}},
        {"", MakeCompound({makeFace(), sharedEdge.Moved(shift)}), {}},
        {"", MakeCompound({makeFace()}), {}},
    };
    const std::vector<std::vector<std::size_t>> expected = {{0, 2}, {1, 3}, {4}};
    if (GroupPartsBySharedShapes(parts) != expected) {
        std::puts("错误：共用面或边的零件没有归到同一组");
        return false;
    }
    return true;
}

int Usage()
{
    std::fputs("用法：\n"
               "  check_model_loading compare <文件.step> <重复次数> <线程数>...\n"
               "  check_model_loading cancel <文件.step> <线程数>\n"
               "  check_model_loading grouping\n",
               stderr);
    return 2;
}

} // namespace

int main()
{
    const std::vector<std::string> args = Utf8CommandLineArgs();
    const std::string mode = args.size() > 1 ? args[1] : "";
    const auto number = [&args](std::size_t index) { return std::atoi(args[index].c_str()); };
    try {
        bool isPassed = false;
        if (mode == "compare" && args.size() >= 5) {
            std::vector<unsigned> threadCounts;
            for (std::size_t i = 4; i < args.size(); ++i) {
                threadCounts.push_back(number(i));
            }
            isPassed =
                CompareThreadCounts(std::filesystem::u8path(args[2]), number(3), threadCounts);
        } else if (mode == "cancel" && args.size() == 4) {
            isPassed = CancelsInEveryStage(std::filesystem::u8path(args[2]), number(3));
        } else if (mode == "grouping" && args.size() == 2) {
            isPassed = GroupsSharedShapes();
        } else {
            return Usage();
        }
        std::puts(isPassed ? "通过" : "未通过");
        return isPassed ? 0 : 1;
    } catch (const std::exception& failure) {
        std::fprintf(stderr, "错误：%s\n", failure.what());
        return 1;
    }
}
