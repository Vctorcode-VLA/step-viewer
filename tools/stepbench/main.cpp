// 阶段 0 内存验证工具：用两种读法处理同一个 STEP 文件，输出同样格式的 JSON 报告。
#include <chrono>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <new>
#include <string>
#include <system_error>
#include <vector>

#include <Message.hxx>
#include <Message_Messenger.hxx>
#include <Message_PrinterOStream.hxx>
#include <Standard_OutOfMemory.hxx>

#include "common/utf8_args.h"
#include "stepbench/bench_modes.h"
#include "stepbench/out_of_memory.h"

namespace fs = std::filesystem;

namespace {

struct Options {
    std::string mode;
    std::string file;
    std::string cache;
    std::string report;
};

bool ParseOptions(const std::vector<std::string>& args, Options& options)
{
    if (args.size() != 7) {
        return false;
    }
    options.mode = args[1];
    options.file = args[2];
    for (size_t i = 3; i + 1 < args.size(); i += 2) {
        if (args[i] == "--cache") {
            options.cache = args[i + 1];
        } else if (args[i] == "--report") {
            options.report = args[i + 1];
        } else {
            return false;
        }
    }
    return (options.mode == "whole" || options.mode == "staged") && !options.file.empty()
           && !options.cache.empty() && !options.report.empty();
}

// 返回空字符串表示可以开始
std::string PreparePaths(const Options& options)
{
    std::error_code error;
    if (!fs::is_regular_file(fs::u8path(options.file), error)) {
        return "文件不存在：" + options.file;
    }
    const fs::path reportFolder = fs::absolute(fs::u8path(options.report), error).parent_path();
    if (error || !fs::is_directory(reportFolder, error)) {
        return "报告所在目录不存在：" + options.report;
    }
    const fs::path cache = fs::u8path(options.cache);
    if (fs::exists(cache, error)) {
        const bool empty = fs::is_directory(cache, error) && fs::is_empty(cache, error);
        if (error || !empty) {
            return "缓存目录已存在且非空，或者不是目录：" + options.cache;
        }
    } else if (fs::create_directories(cache, error); error) {
        return "无法创建缓存目录：" + options.cache;
    }
    return std::string();
}

} // namespace

int main()
{
    Options options;
    if (!ParseOptions(Utf8CommandLineArgs(), options)) {
        std::fputs("用法：stepbench <whole|staged> <文件.step> --cache <目录> --report <报告.json>\n",
                   stderr);
        return 2;
    }
    const std::string problem = PreparePaths(options);
    if (!problem.empty()) {
        std::fprintf(stderr, "错误：%s\n", problem.c_str());
        return 1;
    }

    TerminateOnOutOfMemory();

    // OpenCASCADE 默认往标准输出打印统计信息；只保留失败信息，并改到标准错误
    const occ::handle<Message_Messenger>& messenger = Message::DefaultMessenger();
    messenger->ChangePrinters().Clear();
    messenger->AddPrinter(new Message_PrinterOStream("cerr", false, Message_Fail));

    try {
        const auto start = std::chrono::steady_clock::now();
        BenchReport report;
        report.mode = options.mode;
        report.file = options.file;
        report.fileBytes = fs::file_size(fs::u8path(options.file));
        const fs::path cache = fs::u8path(options.cache);
        if (options.mode == "whole") {
            RunWholeMode(options.file, cache, report);
        } else {
            RunStagedMode(options.file, cache, report);
        }
        report.totalSeconds =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        WriteReport(report, fs::u8path(options.report));
        std::fprintf(stderr, "完成：%u 个零件，%u 个失败，共 %.1f 秒\n",
                     static_cast<unsigned>(report.parts.size()),
                     static_cast<unsigned>(report.failedParts.size()),
                     report.totalSeconds);
    } catch (const std::bad_alloc&) {
        ExitOutOfMemory();
    } catch (const Standard_OutOfMemory&) {
        ExitOutOfMemory();
    } catch (const std::exception& failure) {
        std::fprintf(stderr, "错误：%s\n", failure.what());
        return 1;
    }
    return 0;
}
