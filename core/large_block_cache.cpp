#include "core/large_block_cache.h"

#ifdef __MINGW64__

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include <malloc.h>

namespace {

constexpr std::size_t kMinBlockSize = 16 * 1000; // 略小于 16 KB，更小的块在 Windows 堆里不争用全局锁
constexpr std::size_t kMaxBlockSize = std::size_t{2} << 20; // 限制为 1 MB 时实测慢两成左右
constexpr std::size_t kMaxTotalSize = std::size_t{16} << 20; // 每个线程最多留用这么多

thread_local LargeBlockCache* currentCache = nullptr;

bool IsCacheable(std::size_t size)
{
    return size >= kMinBlockSize && size <= kMaxBlockSize;
}

} // namespace

LargeBlockCache::LargeBlockCache()
{
    currentCache = this;
}

LargeBlockCache::~LargeBlockCache()
{
    currentCache = nullptr;
    while (count_ > 0) {
        ReleaseOldest();
    }
}

void* LargeBlockCache::Take(std::size_t size) noexcept
{
    // 从最近放入的找起，它最可能还在处理器缓存里；大出四分之一以上的不用，免得长期占着多余的内存
    for (int i = count_ - 1; i >= 0; --i) {
        const Entry entry = entries_[i];
        if (entry.size >= size && entry.size <= size + size / 4) {
            std::copy(entries_ + i + 1, entries_ + count_, entries_ + i);
            --count_;
            totalSize_ -= entry.size;
            return entry.block;
        }
    }
    return nullptr;
}

void LargeBlockCache::Put(void* block, std::size_t size) noexcept
{
    while (count_ == kMaxEntries || (count_ > 0 && totalSize_ + size > kMaxTotalSize)) {
        ReleaseOldest();
    }
    entries_[count_++] = {block, size};
    totalSize_ += size;
}

void LargeBlockCache::ReleaseOldest() noexcept
{
    std::free(entries_[0].block);
    totalSize_ -= entries_[0].size;
    std::copy(entries_ + 1, entries_ + count_, entries_);
    --count_;
}

// core/CMakeLists.txt 用链接选项 --wrap 把对 Standard 这三个函数的调用转到这里，
// __real_ 开头的是原来的函数。名字是 Standard::Allocate(size_t)、AllocateOptimal(size_t)
// 和 Free(void*) 编译后的符号名。
extern "C" {

void* __real__ZN8Standard8AllocateEy(std::size_t size);
void* __real__ZN8Standard15AllocateOptimalEy(std::size_t size);
void __real__ZN8Standard4FreeEPv(void* block);

void* __wrap__ZN8Standard8AllocateEy(std::size_t size)
{
    if (IsCacheable(size) && currentCache != nullptr) {
        if (void* block = currentCache->Take(size)) {
            return std::memset(block, 0, size); // Standard::Allocate 保证内容为零
        }
    }
    return __real__ZN8Standard8AllocateEy(size);
}

void* __wrap__ZN8Standard15AllocateOptimalEy(std::size_t size)
{
    if (IsCacheable(size) && currentCache != nullptr) {
        if (void* block = currentCache->Take(size)) {
            return block;
        }
    }
    return __real__ZN8Standard15AllocateOptimalEy(size);
}

void __wrap__ZN8Standard4FreeEPv(void* block)
{
    if (block != nullptr && currentCache != nullptr) {
        const std::size_t size = _msize(block);
        if (IsCacheable(size)) {
            currentCache->Put(block, size);
            return;
        }
    }
    __real__ZN8Standard4FreeEPv(block);
}

} // extern "C"

#else

LargeBlockCache::LargeBlockCache() = default;
LargeBlockCache::~LargeBlockCache() = default;

#endif
