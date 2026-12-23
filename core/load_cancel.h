// 读入各步骤共用的取消检查。
#pragma once

#include <atomic>

#include <Message_ProgressIndicator.hxx>

#include "core/model_loader.h"

// cancelRequested 可以为空，表示不可取消
inline bool IsCancelled(const std::atomic<bool>* cancelRequested)
{
    return cancelRequested != nullptr && cancelRequested->load();
}

inline void ThrowIfCancelled(const std::atomic<bool>* cancelRequested)
{
    if (IsCancelled(cancelRequested)) {
        throw LoadCancelled();
    }
}

// 让 OpenCASCADE 的算法在取消后中途停下，不报进度。
// 算法停下时不抛出异常，返回值也不可靠，调用者要在它返回后先调用 ThrowIfCancelled。
class CancelIndicator : public Message_ProgressIndicator {
public:
    explicit CancelIndicator(const std::atomic<bool>* cancelRequested)
        : cancelRequested_(cancelRequested)
    {
    }

protected:
    bool UserBreak() override { return IsCancelled(cancelRequested_); }
    void Show(const Message_ProgressScope&, bool) override {}

private:
    const std::atomic<bool>* cancelRequested_;
};
