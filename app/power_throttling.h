// 窗口没有焦点时，Windows 会对进程启用节能限速（EcoQoS），把线程放到能效核上，
// 实测读入时间接近翻倍。对象存在期间关闭本进程的限速，销毁时交还系统决定。
// 只影响本进程的调度，不是系统设置；其他平台上什么也不做。不能嵌套使用。
#pragma once

class PowerThrottlingDisabler {
public:
#ifdef _WIN32
    PowerThrottlingDisabler();
    ~PowerThrottlingDisabler();
#else
    PowerThrottlingDisabler() {}
    ~PowerThrottlingDisabler() {}
#endif
    PowerThrottlingDisabler(const PowerThrottlingDisabler&) = delete;
    PowerThrottlingDisabler& operator=(const PowerThrottlingDisabler&) = delete;
};
