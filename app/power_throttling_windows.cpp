#include "app/power_throttling.h"

// OpenCASCADE 的 CMake 目标把它定为 Windows 7，头文件因此不声明 SetProcessInformation；
// Qt 6.12 本来就要求 Windows 10 以上
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#include <windows.h>

namespace {

// 失败时忽略：较早的 Windows 10 不支持这项设置，只是读入慢一些
void SetExecutionSpeedControl(ULONG controlMask)
{
    PROCESS_POWER_THROTTLING_STATE state = {};
    state.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    state.ControlMask = controlMask;
    state.StateMask = 0;
    SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &state, sizeof(state));
}

} // namespace

PowerThrottlingDisabler::PowerThrottlingDisabler()
{
    // 控制这一项而状态为 0，表示不限速
    SetExecutionSpeedControl(PROCESS_POWER_THROTTLING_EXECUTION_SPEED);
}

PowerThrottlingDisabler::~PowerThrottlingDisabler()
{
    SetExecutionSpeedControl(0); // 不再控制，由系统决定
}
