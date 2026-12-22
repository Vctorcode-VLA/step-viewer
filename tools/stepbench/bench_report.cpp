#include "stepbench/bench_report.h"

#include <algorithm>
#include <cstdio>
#include <exception>
#include <fstream>
#include <new>
#include <stdexcept>

#include <Standard_OutOfMemory.hxx>
#include <TopExp_Explorer.hxx>
#include <gp_Pnt.hxx>

#include "stepbench/out_of_memory.h"

namespace {

// 从 text[i] 开始的合法 UTF-8 序列长度，不合法时返回 0
size_t Utf8SequenceLength(const std::string& text, size_t i)
{
    const unsigned char lead = static_cast<unsigned char>(text[i]);
    size_t length = 0;
    unsigned int code = 0;
    if (lead < 0x80) {
        return 1;
    } else if ((lead & 0xE0) == 0xC0) {
        length = 2;
        code = lead & 0x1F;
    } else if ((lead & 0xF0) == 0xE0) {
        length = 3;
        code = lead & 0x0F;
    } else if ((lead & 0xF8) == 0xF0) {
        length = 4;
        code = lead & 0x07;
    } else {
        return 0;
    }
    if (i + length > text.size()) {
        return 0;
    }
    for (size_t k = 1; k < length; ++k) {
        const unsigned char next = static_cast<unsigned char>(text[i + k]);
        if ((next & 0xC0) != 0x80) {
            return 0;
        }
        code = (code << 6) | (next & 0x3F);
    }
    const unsigned int smallest = length == 2 ? 0x80 : (length == 3 ? 0x800 : 0x10000);
    if (code < smallest || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) {
        return 0;
    }
    return length;
}

// 名称来自外部文件，可能不是合法 UTF-8；非法字节换成 U+FFFD，保证输出是合法 JSON
std::string Quoted(const std::string& text)
{
    std::string result = "\"";
    for (size_t i = 0; i < text.size();) {
        const size_t length = Utf8SequenceLength(text, i);
        if (length == 0) {
            result += "\\ufffd";
            ++i;
            continue;
        }
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == '"' || c == '\\') {
            result += '\\';
            result += text[i];
        } else if (c < 0x20) {
            char escaped[8];
            std::snprintf(escaped, sizeof(escaped), "\\u%04x", c);
            result += escaped;
        } else {
            result.append(text, i, length);
        }
        i += length;
    }
    return result + "\"";
}

std::string Number(double value)
{
    char text[40];
    std::snprintf(text, sizeof(text), "%.17g", value);
    return text;
}

std::string Number(std::uint64_t value) { return std::to_string(value); }

template <typename Array>
std::string List(const Array& values)
{
    std::string result = "[";
    for (const auto value : values) {
        if (result.size() > 1) {
            result += ", ";
        }
        result += Number(value);
    }
    return result + "]";
}

std::string List(const std::array<std::uint32_t, kMeshLevelCount>& values)
{
    return List(std::vector<std::uint64_t>(values.begin(), values.end()));
}

std::string MemoryFields(const ProcessMemory& memory)
{
    return "\"working_set_bytes\": " + Number(memory.workingSetBytes)
           + ", \"private_bytes\": " + Number(memory.privateBytes)
           + ", \"peak_working_set_bytes\": " + Number(memory.peakWorkingSetBytes)
           + ", \"peak_private_bytes\": " + Number(memory.peakPrivateBytes);
}

std::string PartJson(const PartRecord& part)
{
    const PartMetrics& m = part.metrics;
    std::string centers;
    for (const std::array<double, 3>& center : part.instanceCenters) {
        centers += (centers.empty() ? "" : ", ") + List(center);
    }
    const FaceTypeCounts& t = m.facesByType;
    return "{\"name\": " + Quoted(part.name) + ", \"instances\": " + Number(part.instances)
           + ", \"solids\": " + std::to_string(m.solids) + ", \"faces\": " + std::to_string(m.faces)
           + ", \"faces_by_type\": {\"plane\": " + std::to_string(t.plane)
           + ", \"cylinder\": " + std::to_string(t.cylinder)
           + ", \"cone\": " + std::to_string(t.cone) + ", \"sphere\": " + std::to_string(t.sphere)
           + ", \"torus\": " + std::to_string(t.torus) + ", \"other\": " + std::to_string(t.other)
           + "}, \"volume\": " + Number(m.volume) + ", \"area\": " + Number(m.area)
           + ", \"bbox\": " + List(m.bbox) + ", \"triangles\": " + List(m.triangles)
           + ", \"faces_without_mesh\": " + std::to_string(m.facesWithoutMesh)
           + ", \"instance_centers\": [" + centers + "]}";
}

void ExtendAssemblyBox(BenchReport& report,
                       const std::array<double, 6>& bbox,
                       const TopLoc_Location& location)
{
    const gp_Trsf placement = location.Transformation();
    for (int corner = 0; corner < 8; ++corner) {
        gp_Pnt point(bbox[corner & 1 ? 3 : 0], bbox[corner & 2 ? 4 : 1], bbox[corner & 4 ? 5 : 2]);
        point.Transform(placement);
        std::array<double, 6>& box = report.assemblyBox;
        for (int axis = 0; axis < 3; ++axis) {
            const double value = point.Coord(axis + 1);
            if (!report.hasAssemblyBox) {
                box[axis] = box[axis + 3] = value;
            }
            box[axis] = std::min(box[axis], value);
            box[axis + 3] = std::max(box[axis + 3], value);
        }
        report.hasAssemblyBox = true;
    }
}

} // namespace

bool HasFaces(const TopoDS_Shape& shape)
{
    return !shape.IsNull() && TopExp_Explorer(shape, TopAbs_FACE).More();
}

void ProcessPart(BenchReport& report,
                 const std::filesystem::path& cacheDirectory,
                 const std::string& name,
                 TopoDS_Shape shape,
                 std::vector<TopLoc_Location> instances)
{
    if (!HasFaces(shape)) {
        ++report.emptyParts;
        return;
    }
    const TopLoc_Location own = shape.Location();
    shape.Location(TopLoc_Location());
    for (TopLoc_Location& instance : instances) {
        instance = instance * own;
    }

    SetCurrentPart(name);
    char number[16];
    std::snprintf(number, sizeof(number), "%06u", static_cast<unsigned>(report.parts.size() + 1));
    PartRecord part;
    part.name = name;
    part.instances = instances.size();
    try {
        part.metrics = ConvertPart(shape, cacheDirectory / number);
    } catch (const std::bad_alloc&) {
        throw;
    } catch (const Standard_OutOfMemory&) {
        throw;
    } catch (const std::exception& failure) { // Standard_Failure 也由它派生
        report.failedParts.push_back({name, std::string("转换失败：") + failure.what()});
        std::fprintf(stderr, "警告：零件 %s 转换失败：%s\n", name.c_str(), failure.what());
        return;
    }
    if (part.metrics.facesWithoutMesh > 0) {
        std::fprintf(stderr, "警告：零件 %s 有 %u 个面没有划出网格\n",
                     name.c_str(), part.metrics.facesWithoutMesh);
    }
    const std::array<double, 6>& bbox = part.metrics.bbox;
    const gp_Pnt center(
        (bbox[0] + bbox[3]) / 2, (bbox[1] + bbox[4]) / 2, (bbox[2] + bbox[5]) / 2);
    for (const TopLoc_Location& instance : instances) {
        ExtendAssemblyBox(report, bbox, instance);
        const gp_Pnt placed = center.Transformed(instance.Transformation());
        part.instanceCenters.push_back({placed.X(), placed.Y(), placed.Z()});
    }
    report.parts.push_back(part);
    if (report.parts.size() % 100 == 0) {
        std::fprintf(stderr, "已处理 %u 个零件\n", static_cast<unsigned>(report.parts.size()));
    }
}

void SampleConvertMemory(BenchReport& report)
{
    const std::uint64_t bytes = ReadProcessMemoryUsage().privateBytes;
    if (!report.hasConvertSample) {
        report.hasConvertSample = true;
        report.convertPrivateFirst = bytes;
    }
    report.convertPrivateLast = bytes;
    report.convertPrivateMax = std::max(report.convertPrivateMax, bytes);
}

void WriteReport(const BenchReport& report, const std::filesystem::path& path)
{
    std::uint64_t instancesTotal = 0;
    std::uint64_t faceParamsBytes = 0;
    std::array<std::uint64_t, kMeshLevelCount> meshBytes = {};
    double totalVolume = 0.0;
    double totalArea = 0.0;
    for (const PartRecord& part : report.parts) {
        instancesTotal += part.instances;
        totalVolume += part.metrics.volume * static_cast<double>(part.instances);
        totalArea += part.metrics.area * static_cast<double>(part.instances);
        faceParamsBytes += EstimateFaceParamsBytes(part.metrics.facesByType);
        for (int level = 0; level < kMeshLevelCount; ++level) {
            meshBytes[level] += part.metrics.meshBytes[level];
        }
    }
    const ProcessMemory memory = ReadProcessMemoryUsage();

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << "{\n  \"mode\": " << Quoted(report.mode) << ",\n  \"file\": " << Quoted(report.file)
        << ", \"file_bytes\": " << report.fileBytes << ",\n  \"stages\": [";
    for (size_t i = 0; i < report.stages.size(); ++i) {
        const StageRecord& stage = report.stages[i];
        out << (i == 0 ? "\n" : ",\n") << "    {\"name\": " << Quoted(stage.name)
            << ", \"seconds\": " << Number(stage.seconds) << ", " << MemoryFields(stage.memory)
            << "}";
    }
    out << "\n  ],\n  \"total_seconds\": " << Number(report.totalSeconds)
        << ",\n  \"peak_working_set_bytes\": " << memory.peakWorkingSetBytes
        << ", \"peak_private_bytes\": " << memory.peakPrivateBytes
        << ",\n  \"convert_private_bytes\": {\"first_part\": " << report.convertPrivateFirst
        << ", \"last_part\": " << report.convertPrivateLast
        << ", \"max\": " << report.convertPrivateMax << "},\n  \"cache_bytes\": {";
    std::uint64_t cacheTotal = faceParamsBytes;
    for (int level = 0; level < kMeshLevelCount; ++level) {
        out << "\"mesh_" << kMeshLevels[level].name << "\": " << meshBytes[level] << ", ";
        cacheTotal += meshBytes[level];
    }
    out << "\"face_params_estimate\": " << faceParamsBytes << ", \"total\": " << cacheTotal
        << "},\n  \"unique_parts\": " << report.parts.size()
        << ", \"instances_total\": " << instancesTotal
        << ", \"empty_parts\": " << report.emptyParts
        << ",\n  \"total_volume\": " << Number(totalVolume)
        << ", \"total_area\": " << Number(totalArea)
        << ",\n  \"assembly_bbox\": " << List(report.assemblyBox) << ",\n  \"parts\": [";
    for (size_t i = 0; i < report.parts.size(); ++i) {
        out << (i == 0 ? "\n    " : ",\n    ") << PartJson(report.parts[i]);
    }
    out << "\n  ],\n  \"failed_parts\": [";
    for (size_t i = 0; i < report.failedParts.size(); ++i) {
        out << (i == 0 ? "\n    " : ",\n    ") << "{\"name\": " << Quoted(report.failedParts[i].name)
            << ", \"reason\": " << Quoted(report.failedParts[i].reason) << "}";
    }
    out << "\n  ]\n}\n";
    out.close();
    if (!out) {
        throw std::runtime_error("写报告失败：" + path.u8string());
    }
}
