// 用界面的读入接口读一个 STEP 文件，把各项数量写成 JSON，字段名与 stepbench 的报告对应。
// 写到文件而不是标准输出，因为 OpenCASCADE 也会往标准输出打印信息。
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "common/utf8_args.h"
#include "core/model_loader.h"

int main()
{
    const std::vector<std::string> args = Utf8CommandLineArgs();
    if (args.size() != 3) {
        std::fputs("用法：write_model_counts <文件.step> <输出.json>\n", stderr);
        return 2;
    }
    try {
        const LoadedModel model = LoadStepModel(std::filesystem::u8path(args[1]));
        std::uint64_t instances = 0;
        std::uint64_t triangles = 0;
        for (const ModelPart& part : model.parts) {
            instances += part.instances.size();
            triangles += part.mesh.indices.size() / 3;
        }
        std::ofstream out(std::filesystem::u8path(args[2]), std::ios::binary | std::ios::trunc);
        out << "{\"unique_parts\": " << model.parts.size() << ", \"instances_total\": " << instances
            << ", \"medium_triangles\": " << triangles
            << ", \"faces_without_mesh\": " << model.facesWithoutMesh << "}\n";
        out.close();
        if (!out) {
            std::fputs("错误：写输出文件失败\n", stderr);
            return 1;
        }
    } catch (const std::exception& failure) {
        std::fprintf(stderr, "错误：%s\n", failure.what());
        return 1;
    }
    return 0;
}
