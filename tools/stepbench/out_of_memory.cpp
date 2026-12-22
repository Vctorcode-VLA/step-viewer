#include "stepbench/out_of_memory.h"

#include <cstdlib>
#include <cstring>

#include <io.h>
#include <new.h>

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
    _set_new_handler(HandleAllocationFailure);
    _set_new_mode(1); // 让 malloc 等 C 函数失败时也调用处理函数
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
