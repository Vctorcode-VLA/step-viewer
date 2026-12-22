// 实现单独成一个编译单元：OpenCASCADE 头文件会以 NONLS 等开关包含 windows.h，
// 与本文件放在一起时 WideCharToMultiByte 可能没有声明。
#include "utf8_args.h"

#include <windows.h>
#include <shellapi.h>

namespace {

std::string WideToUtf8(const wchar_t* text)
{
    const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) {
        return std::string();
    }
    std::string result(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, &result[0], size, nullptr, nullptr);
    result.resize(size - 1); // 去掉结尾的空字符
    return result;
}

} // namespace

std::vector<std::string> Utf8CommandLineArgs()
{
    std::vector<std::string> args;
    int count = 0;
    wchar_t** wideArgs = CommandLineToArgvW(GetCommandLineW(), &count);
    if (wideArgs == nullptr) {
        return args;
    }
    for (int i = 0; i < count; ++i) {
        args.push_back(WideToUtf8(wideArgs[i]));
    }
    LocalFree(wideArgs);
    return args;
}
