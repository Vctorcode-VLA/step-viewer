#include "core/part_processing.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <exception>
#include <mutex>
#include <new>
#include <numeric>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>

#include <pthread.h>

#include <BRepTools.hxx>
#include <Standard_OutOfMemory.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_TShape.hxx>
#include <gp_Trsf.hxx>

#include "core/assembly_nodes.h"
#include "core/face_mesh.h"
#include "core/large_block_cache.h"
#include "core/load_cancel.h"
#include "core/mesh_closure.h"
#include "core/part_convert.h"
#include "core/part_geometry_extract.h"

namespace {

constexpr MeshLevel kDisplayLevel = kMeshLevels[1]; // 中等

// OpenCASCADE 处理嵌套很深的形状时递归较深，安卓默认的线程栈只有 1 MB。
// 用 pthread 是因为 std::thread 不能设置栈的大小；Qt 自带的 MinGW 和安卓 NDK 都提供它
constexpr std::size_t kWorkerStackBytes = std::size_t{16} * 1024 * 1024;

// 返回后 shape 上不残留网格。facesWithoutMesh 得到 MeshPart 的返回值，geometry 得到测量用的几何参数。
MeshData MeshForDisplay(const TopoDS_Shape& shape,
                        const std::array<double, 6>& bbox,
                        std::uint32_t& facesWithoutMesh,
                        PartGeometry& geometry,
                        const std::atomic<bool>* cancelRequested)
{
    // STEP 文件可以自带三角剖分，先清掉，免得被直接沿用
    BRepTools::Clean(shape);
    try {
        facesWithoutMesh = MeshPart(shape, bbox, kDisplayLevel, cancelRequested);
        const ShapeFaceMeshes faces = CollectFaceMeshes(shape);
        MeshData mesh = ExtractMesh(faces);
        geometry = ExtractPartGeometry(shape, faces); // 边的折线取自网格，要在清掉之前
        BRepTools::Clean(shape);
        return mesh;
    } catch (...) {
        BRepTools::Clean(shape);
        throw;
    }
}

std::uint64_t CountFaces(const TopoDS_Shape& shape)
{
    std::uint64_t count = 0;
    for (TopExp_Explorer explorer(shape, TopAbs_FACE); explorer.More(); explorer.Next()) {
        ++count;
    }
    return count;
}

struct PartResult {
    std::array<double, 6> bbox = {};
    MeshData mesh; // 没有三角形表示失败
    PartGeometry geometry;
    std::uint32_t facesWithoutMesh = 0;
    bool meshIsClosed = false;
};

class PartProcessor {
public:
    PartProcessor(const std::vector<SourcePart>& parts, const LoadOptions& options)
        : parts_(parts), options_(options), results_(parts.size())
    {
        for (const SourcePart& part : parts) {
            faceCounts_.push_back(CountFaces(part.shape));
        }
        totalFaces_ = std::accumulate(faceCounts_.begin(), faceCounts_.end(), std::uint64_t{0});
        groups_ = GroupPartsBySharedShapes(parts);
        // 最慢的零件要最先开始，否则它会拖在最后，其他线程都空等
        std::stable_sort(groups_.begin(), groups_.end(), [this](const auto& a, const auto& b) {
            return GroupFaces(a) > GroupFaces(b);
        });
    }

    // 各零件的结果，顺序与 parts 相同
    std::vector<PartResult> Run()
    {
        // 不给界面留核心：读入时界面线程大多在等待，需要时由系统抢占调度，留一个只会拖慢核心少的机器
        const std::size_t requested = options_.threadCount != 0
                                          ? options_.threadCount
                                          : std::max(1u, std::thread::hardware_concurrency());
        const std::size_t threadCount = std::min(requested, groups_.size());
        if (threadCount <= 1 || !RunInThreads(threadCount)) {
            ReportUsedThreads(1);
            Work();
        }
        // 取消优先于其他线程里碰巧同时发生的错误
        ThrowIfCancelled(options_.cancelRequested);
        if (error_) {
            std::rethrow_exception(error_);
        }
        return std::move(results_);
    }

private:
    std::uint64_t GroupFaces(const std::vector<std::size_t>& group) const
    {
        std::uint64_t count = 0;
        for (const std::size_t index : group) {
            count += faceCounts_[index];
        }
        return count;
    }

    void ReportUsedThreads(std::size_t count) const
    {
        if (options_.usedThreads) {
            *options_.usedThreads = static_cast<unsigned>(count);
        }
    }

    // 返回时线程都已结束。一个线程都建不出来时返回 false；只建出一部分时由它们做完全部零件。
    bool RunInThreads(std::size_t threadCount)
    {
        std::vector<pthread_t> threads;
        threads.reserve(threadCount); // 事先分配，免得已有线程在运行时抛出异常
        pthread_attr_t attributes;
        if (pthread_attr_init(&attributes) != 0) {
            return false;
        }
        if (pthread_attr_setstacksize(&attributes, kWorkerStackBytes) != 0) {
            pthread_attr_destroy(&attributes);
            return false; // 宁可在调用线程里做，也不用栈不够深的线程
        }
        while (threads.size() < threadCount) {
            pthread_t thread;
            if (pthread_create(&thread, &attributes, &PartProcessor::ThreadMain, this) != 0) {
                break;
            }
            threads.push_back(thread);
        }
        pthread_attr_destroy(&attributes);
        if (!threads.empty()) {
            ReportUsedThreads(threads.size());
        }
        for (const pthread_t thread : threads) {
            pthread_join(thread, nullptr);
        }
        return !threads.empty();
    }

    static void* ThreadMain(void* self)
    {
        static_cast<PartProcessor*>(self)->Work();
        return nullptr;
    }

    // 异常逃出线程函数会终止进程，所以全部存下来，由 Run 在调用线程里重新抛出
    void Work() noexcept
    {
        LargeBlockCache largeBlocks; // 没有它，多个线程会在 Windows 堆的锁上排队
        try {
            while (true) {
                const std::size_t next = nextGroup_++;
                if (next >= groups_.size()) {
                    return;
                }
                for (const std::size_t index : groups_[next]) {
                    if (stopRequested_) {
                        return;
                    }
                    ThrowIfCancelled(options_.cancelRequested);
                    ProcessPart(index);
                    ReportFinished(faceCounts_[index]);
                }
            }
        } catch (...) {
            const std::lock_guard<std::mutex> lock(mutex_);
            if (!error_) {
                error_ = std::current_exception();
            }
            stopRequested_ = true;
        }
    }

    void ProcessPart(std::size_t index)
    {
        const TopoDS_Shape& shape = parts_[index].shape;
        PartResult result;
        try {
            result.bbox = PartBounds(shape, options_.cancelRequested);
            ThrowIfCancelled(options_.cancelRequested);
            result.mesh = MeshForDisplay(shape,
                                         result.bbox,
                                         result.facesWithoutMesh,
                                         result.geometry,
                                         options_.cancelRequested);
            result.meshIsClosed = IsClosedMesh(result.mesh);
        } catch (const LoadCancelled&) {
            throw;
        } catch (const std::bad_alloc&) {
            throw;
        } catch (const Standard_OutOfMemory&) {
            throw;
        } catch (const std::exception&) { // Standard_Failure 也由它派生
            return; // 留下空的结果，表示失败
        }
        results_[index] = std::move(result);
    }

    // 在锁里调用回调，保证回调不会并发，进度也不会倒退
    void ReportFinished(std::uint64_t faces)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        finishedFaces_ += faces;
        if (options_.onProgress) {
            options_.onProgress(LoadStage::ProcessParts,
                                static_cast<double>(finishedFaces_) / totalFaces_);
        }
    }

    const std::vector<SourcePart>& parts_;
    const LoadOptions& options_;
    std::vector<std::uint64_t> faceCounts_;
    std::uint64_t totalFaces_ = 0;
    std::vector<std::vector<std::size_t>> groups_;

    std::atomic<std::size_t> nextGroup_{0};
    std::atomic<bool> stopRequested_{false};
    std::vector<PartResult> results_; // 各线程只写自己处理的零件，不需要锁

    std::mutex mutex_; // 保护下面两项和进度回调
    std::uint64_t finishedFaces_ = 0;
    std::exception_ptr error_;
};

std::array<double, 12> RowMajorMatrix(const gp_Trsf& transform)
{
    std::array<double, 12> matrix = {};
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 4; ++column) {
            matrix[row * 4 + column] = transform.Value(row + 1, column + 1);
        }
    }
    return matrix;
}

std::array<double, 6> WorldBounds(const std::vector<ModelPart>& parts)
{
    std::array<double, 6> bounds = {};
    bool isEmpty = true;
    for (const ModelPart& part : parts) {
        const std::array<double, 6>& b = part.bbox;
        for (const std::array<double, 12>& m : part.instances) {
            for (int corner = 0; corner < 8; ++corner) {
                const double x = b[corner & 1 ? 3 : 0];
                const double y = b[corner & 2 ? 4 : 1];
                const double z = b[corner & 4 ? 5 : 2];
                for (int axis = 0; axis < 3; ++axis) {
                    const double* row = &m[axis * 4];
                    const double value = row[0] * x + row[1] * y + row[2] * z + row[3];
                    bounds[axis] = isEmpty ? value : std::min(bounds[axis], value);
                    bounds[axis + 3] = isEmpty ? value : std::max(bounds[axis + 3], value);
                }
                isEmpty = false;
            }
        }
    }
    return bounds;
}

} // namespace

std::vector<std::vector<std::size_t>> GroupPartsBySharedShapes(
    const std::vector<SourcePart>& parts)
{
    // 并查集，每组以序号最小的零件为根
    std::vector<std::size_t> parents(parts.size());
    std::iota(parents.begin(), parents.end(), std::size_t{0});
    const auto findRoot = [&parents](std::size_t index) {
        while (parents[index] != index) {
            parents[index] = parents[parents[index]];
            index = parents[index];
        }
        return index;
    };

    // 三角剖分存在 TShape 上，与位置无关，所以用指针作键；
    // IsSame 和 TopTools_ShapeMapHasher 连位置一起比，会漏掉以不同位置引用的同一个面
    std::unordered_map<const TopoDS_TShape*, std::size_t> firstUsers;
    for (std::size_t index = 0; index < parts.size(); ++index) {
        for (const TopAbs_ShapeEnum type : {TopAbs_FACE, TopAbs_EDGE}) {
            for (TopExp_Explorer explorer(parts[index].shape, type); explorer.More();
                 explorer.Next()) {
                const auto [user, isFirst] =
                    firstUsers.try_emplace(explorer.Current().TShape().get(), index);
                if (!isFirst && user->second != index) {
                    const std::size_t a = findRoot(user->second);
                    const std::size_t b = findRoot(index);
                    parents[std::max(a, b)] = std::min(a, b);
                }
            }
        }
    }

    std::vector<std::vector<std::size_t>> groups;
    std::vector<std::size_t> groupOfRoot(parts.size());
    for (std::size_t index = 0; index < parts.size(); ++index) {
        const std::size_t root = findRoot(index);
        if (root == index) {
            groupOfRoot[root] = groups.size();
            groups.emplace_back();
        }
        groups[groupOfRoot[root]].push_back(index);
    }
    return groups;
}

LoadedModel ProcessParts(const SourceModel& source, const LoadOptions& options)
{
    if (options.onProgress) {
        options.onProgress(LoadStage::ProcessParts, 0.0);
    }
    std::vector<PartResult> results = PartProcessor(source.parts, options).Run();

    LoadedModel model;
    std::vector<std::int32_t> newPartIndex;
    for (std::size_t index = 0; index < source.parts.size(); ++index) {
        const SourcePart& sourcePart = source.parts[index];
        PartResult& result = results[index];
        if (result.mesh.indices.empty()) {
            model.failedParts.push_back(sourcePart.name);
            newPartIndex.push_back(-1);
            continue;
        }
        model.facesWithoutMesh += result.facesWithoutMesh;
        ModelPart part;
        part.name = sourcePart.name;
        part.mesh = std::move(result.mesh);
        part.geometry = std::move(result.geometry);
        part.bbox = result.bbox;
        part.meshIsClosed = result.meshIsClosed;
        for (const TopLoc_Location& instance : sourcePart.instances) {
            part.instances.push_back(RowMajorMatrix(instance.Transformation()));
        }
        // mesh.faces 对每个面都有一项，没划出网格的面也有，所以颜色不必重新对齐
        part.faceColors = sourcePart.faceColors;
        part.instanceColors = sourcePart.instanceColors;
        newPartIndex.push_back(static_cast<std::int32_t>(model.parts.size()));
        model.parts.push_back(std::move(part));
    }
    model.bbox = WorldBounds(model.parts);
    model.nodes = source.nodes;
    RemapNodeParts(model.nodes, newPartIndex);
    return model;
}
