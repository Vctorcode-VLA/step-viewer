// 检查把装配体里的零件各写成一个 STEP 文件：写出的内容、按登记核对零件、已有的文件和取消。
// 参数是 small_assembly.step 和放临时文件的目录。
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "common/utf8_args.h"
#include "core/part_export.h"

namespace {

// 写出的 STEP 是十进制文本，读回的边长不会逐位相同
bool SameIdentity(const PartIdentity& a, const PartIdentity& b)
{
    for (std::size_t axis = 0; axis < a.size.size(); ++axis) {
        if (std::abs(a.size[axis] - b.size[axis]) > 1.0e-6) {
            return false;
        }
    }
    return a.name == b.name && a.faceCount == b.faceCount;
}

// 文件里恰好是 expected 这一个零件，一个实例，没有带上装配里的位置
bool ContainsOnly(const std::filesystem::path& file, const PartIdentity& expected)
{
    const LoadedModel model = LoadStepModel(file);
    constexpr std::array<double, 12> kIdentityMatrix = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    return model.parts.size() == 1 && model.failedParts.empty()
           && model.parts[0].instances == std::vector<std::array<double, 12>>{kIdentityMatrix}
           && SameIdentity(IdentityOf(model.parts[0]), expected);
}

// 有转换失败的零件时序号会错开：另有一种三样都相同的零件，或失败的零件里有同名的，就不该允许登记，
// 否则导出时会拿错零件
bool CheckFindable(LoadedModel model)
{
    model.parts.push_back(model.parts[0]); // 与第 0 个三样都相同的另一种零件
    const std::size_t twin = model.parts.size() - 1;
    if (!IsFindableOnExport(model, 0) || !IsFindableOnExport(model, twin)) {
        std::puts("错误：没有转换失败的零件时序号不会错开，都应该能登记");
        return false;
    }
    model.failedParts.push_back(model.parts[1].name);
    if (IsFindableOnExport(model, 0) || IsFindableOnExport(model, twin) || IsFindableOnExport(model, 1)) {
        std::puts("错误：分不清的零件被允许登记了");
        return false;
    }
    if (!IsFindableOnExport(model, 2)) {
        std::puts("错误：三样在文件里唯一的零件应该能登记");
        return false;
    }
    return true;
}

bool Check(const std::filesystem::path& assembly, const std::filesystem::path& directory)
{
    std::filesystem::remove_all(directory); // 上次运行留下的
    std::filesystem::create_directories(directory);
    const LoadedModel model = LoadStepModel(assembly);
    const std::size_t partCount = model.parts.size();
    if (partCount < 3) {
        std::puts("错误：样例里的零件不够");
        return false;
    }

    // 前 partCount 个照登记的写；接着各项故意让序号、登记的内容或目标文件不对
    std::vector<PartExportRequest> requests;
    const auto addRequest = [&](std::size_t index, const PartIdentity& identity) {
        const std::string fileName = u8"零件 " + std::to_string(requests.size()) + ".step";
        requests.push_back({static_cast<std::int32_t>(index), identity,
                            directory / std::filesystem::u8path(fileName)});
        return requests.size() - 1;
    };
    for (std::size_t index = 0; index < partCount; ++index) {
        addRequest(index, IdentityOf(model.parts[index]));
    }
    const PartIdentity first = IdentityOf(model.parts[0]);
    const std::size_t shifted = addRequest(1, first);
    PartIdentity resized = first;
    resized.size[0] += 0.01;
    const std::size_t mismatched = addRequest(0, resized);
    const std::size_t occupied = addRequest(0, first);
    const std::string existingText = "existing";
    std::ofstream(requests[occupied].target, std::ios::binary) << existingText;

    const std::vector<PartExportStatus> statuses = ExportParts(assembly, requests);
    if (statuses.size() != requests.size()) {
        std::puts("错误：结果与请求的个数不同");
        return false;
    }
    for (std::size_t index = 0; index <= shifted; ++index) {
        if (statuses[index] != PartExportStatus::Written
            || !ContainsOnly(requests[index].target, requests[index].identity)) {
            std::printf("错误：%s没有写出，或内容与登记的零件不同\n",
                        index == shifted ? "序号错开的零件" : "序号相符的零件");
            return false;
        }
    }
    if (statuses[mismatched] != PartExportStatus::NotFound
        || std::filesystem::exists(requests[mismatched].target)) {
        std::puts("错误：边长与登记不符的零件被写出来了");
        return false;
    }
    std::ifstream existing(requests[occupied].target, std::ios::binary);
    const std::string textAfter{std::istreambuf_iterator<char>(existing),
                                std::istreambuf_iterator<char>()};
    if (statuses[occupied] != PartExportStatus::Failed || textAfter != existingText) {
        std::puts("错误：已有的文件被覆盖了，或没有报告失败");
        return false;
    }

    const std::atomic<bool> cancelRequested{true};
    PartExportOptions options;
    options.cancelRequested = &cancelRequested;
    try {
        ExportParts(assembly, {}, options);
    } catch (const LoadCancelled&) {
        return CheckFindable(model);
    }
    std::puts("错误：取消后没有停下");
    return false;
}

} // namespace

int main()
{
    const std::vector<std::string> args = Utf8CommandLineArgs();
    if (args.size() != 3) {
        std::fputs("用法：check_part_export <small_assembly.step> <临时目录>\n", stderr);
        return 2;
    }
    try {
        const bool isPassed =
            Check(std::filesystem::u8path(args[1]), std::filesystem::u8path(args[2]));
        std::puts(isPassed ? "通过" : "未通过");
        return isPassed ? 0 : 1;
    } catch (const std::exception& failure) {
        std::fprintf(stderr, "错误：%s\n", failure.what());
        return 1;
    }
}
