// 工作线程自己留用刚释放的大块内存，避开 Windows 堆的全局锁。内部头文件。
#pragma once

#include <cstddef>

// Windows 的堆对超过约 16 KB 的内存块逐次加全局锁，而 OpenCASCADE 求精确包围盒和划网格时
// 反复申请、释放这样的块（例如 MathOpt::PSO 每次约 200 KB），多个线程会在锁上排队。
//
// 对象存在期间，创建它的线程通过 Standard::Free 释放的大块先留在这里，供同一线程下次申请时取用；
// 析构时全部还给堆。块始终是普通的 malloc 内存，所以可以由别的线程或在对象析构之后释放。
// 每个线程同时只能有一个。只在 Windows 上用 MinGW 构建时起作用，其他平台上什么也不做。
class LargeBlockCache {
public:
    LargeBlockCache();
    ~LargeBlockCache();
    LargeBlockCache(const LargeBlockCache&) = delete;
    LargeBlockCache& operator=(const LargeBlockCache&) = delete;

    // 没有大小合适的块时返回空。内容不清零。
    void* Take(std::size_t size) noexcept;
    // size 是块的实际大小
    void Put(void* block, std::size_t size) noexcept;

private:
    struct Entry {
        void* block;
        std::size_t size;
    };

    void ReleaseOldest() noexcept;

    static constexpr int kMaxEntries = 32;
    Entry entries_[kMaxEntries]; // 按放入的先后排列
    int count_ = 0;
    std::size_t totalSize_ = 0;
};
