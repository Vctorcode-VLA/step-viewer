#include "stepbench/out_of_memory.h"

#include <cstdlib>
#include <cstring>

#include <io.h>

#include <windows.h>

namespace {

char currentPart[256] = "";

void WriteError(const char* text)
{
    _write(2, text, static_cast<unsigned>(std::strlen(text)));
}

int HandleAllocationFailure(size_t)
{
    ExitOutOfMemory();
}

} // namespace

void TerminateOnOutOfMemory()
{
    // 项目用 Qt 自带的 MinGW 构建，它链接 msvcrt.dll。这两个函数在 msvcrt.dll 里按 MSVC 的 C++ 命名规则导出，
    // MinGW 的 <new.h> 按 GCC 的规则声明它们，链接时对不上，所以按导出名在运行时取地址。
    using NewHandler = int(__cdecl*)(size_t);
    using SetNewHandler = NewHandler(__cdecl*)(NewHandler);
    using SetNewMode = int(__cdecl*)(int);
    const HMODULE runtime = GetModuleHandleA("msvcrt.dll");
    const auto setNewHandler = reinterpret_cast<SetNewHandler>(
        reinterpret_cast<void*>(GetProcAddress(runtime, "?_set_new_handler@@YAP6AH_K@ZP6AH0@Z@Z")));
    const auto setNewMode = reinterpret_cast<SetNewMode>(
        reinterpret_cast<void*>(GetProcAddress(runtime, "?_set_new_mode@@YAHH@Z")));
    if (setNewHandler == nullptr || setNewMode == nullptr) {
        WriteError("错误：无法在 C 运行库里注册内存不足处理函数。\n");
        _exit(4);
    }
    setNewHandler(HandleAllocationFailure);
    setNewMode(1); // 让 malloc 等 C 函数失败时也调用处理函数
}

void SetCurrentPart(const std::string& name)
{
    std::strncpy(currentPart, name.c_str(), sizeof(currentPart) - 1);
}

void ExitOutOfMemory()
{
    WriteError("错误：内存不足，已终止。");
    if (currentPart[0] != '\0') {
        WriteError("当时在处理零件：");
        WriteError(currentPart);
    } else {
        WriteError("当时还没有开始逐个处理零件");
    }
    WriteError("\n");
    _exit(3);
}
