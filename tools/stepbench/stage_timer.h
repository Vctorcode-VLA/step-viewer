#pragma once

#include <chrono>
#include <cstdio>
#include <string>

#include "stepbench/bench_report.h"

// 依次记录各阶段：每次 Finish 记下从上一次到现在的耗时和当时的内存。
class StageTimer {
public:
    explicit StageTimer(BenchReport& report) : report_(report) {}

    void Finish(const std::string& stageName)
    {
        const auto now = std::chrono::steady_clock::now();
        StageRecord stage;
        stage.name = stageName;
        stage.seconds = std::chrono::duration<double>(now - start_).count();
        stage.memory = ReadProcessMemoryUsage();
        report_.stages.push_back(stage);
        start_ = now;
        std::fprintf(stderr, "阶段 %s 完成：%.1f 秒，私有内存 %.0f MB\n", stageName.c_str(),
                     stage.seconds, stage.memory.privateBytes / 1048576.0);
    }

private:
    BenchReport& report_;
    std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
};
