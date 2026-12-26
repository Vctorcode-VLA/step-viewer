// 读入结果的缓存文件：再次打开同一个文件时不必重新解析。不依赖 OpenCASCADE。
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>

#include "core/model_loader.h"

// 缓存格式号。文件布局改变、划网格或提取几何参数的做法改变会使结果不同时，或升级 OpenCASCADE 时，
// 要提高它，否则用户看到的仍是旧缓存里的结果。
constexpr std::uint32_t kModelCacheFormat = 4;

// 把读入结果写成一个缓存文件，目录不存在时建好。先写到同目录的临时文件，写完再改名，
// 所以不会留下半个文件。写不了时抛出 std::runtime_error；
// model 自相矛盾（例如法向比位置短，几何参数里有越界的序号，或 nodes 不满足 LoadedModel
// 注释里的几条）时抛出 std::logic_error，
// 什么都不写。
void WriteModelCache(const LoadedModel& model, const std::filesystem::path& cacheFile);

// 读缓存。文件不存在、格式号不符、内容不完整或自相矛盾时返回空，不抛出异常（内存不足除外）。
std::optional<LoadedModel> ReadModelCache(const std::filesystem::path& cacheFile);

// 只读文件头，取整个模型的包围盒（LoadedModel::bbox：xmin ymin zmin xmax ymax zmax），不核对后面的内容。
// 文件不存在、不是缓存文件、格式号不符或长度不够时返回空。
std::optional<std::array<double, 6>> ReadModelCacheBounds(const std::filesystem::path& cacheFile);

// 删除目录里残留的临时文件（写到一半时进程被结束会留下）。目录不存在或删不掉都忽略。
void RemoveStaleCacheTempFiles(const std::filesystem::path& cacheDirectory);
