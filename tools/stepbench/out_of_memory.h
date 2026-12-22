// 内存不足时立即终止整个程序，而不是当成某个零件的失败继续跑。
//
// 只靠捕获异常不够：OpenCASCADE 8.0.2 的 Standard::Allocate 失败时抛 Standard_OutOfMemory，
// 它派生自 Standard_Failure，会被 STEPControl_ActorRead、Transfer_ProcessForTransient 等处的
// catch (Standard_Failure) 吞掉，变成“几何项没有结果”；Standard::AllocateOptimal 则直接返回空指针。
// 所以在 C 运行库里注册处理函数，任何 malloc / calloc / realloc / new 失败都会先到这里。
#pragma once

#include <string>

void TerminateOnOutOfMemory();

// 记下正在处理的零件，供终止时输出。
void SetCurrentPart(const std::string& name);

// 输出内存不足的说明并以返回值 3 结束进程，过程中不分配内存。
[[noreturn]] void ExitOutOfMemory();
