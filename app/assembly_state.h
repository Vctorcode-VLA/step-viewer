// 装配树的状态：选中、隐藏、透明和孤立，以及隐藏、透明和孤立的撤回、重做。只用标准库，不含 Qt。
// 节点指 LoadedModel::nodes 的序号。
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "core/model_loader.h"

enum InstanceFlag : std::uint8_t {
    InstanceHidden = 1,
    InstanceSelected = 2, // 算选中：它自己或某一级上级在选中集合里
    InstanceTransparent = 4,
};

// 交给三维视图的显示状态。建好后不再修改：渲染线程可能还拿着旧的，有变化时换一个新的对象。
struct InstanceDisplay {
    std::shared_ptr<const LoadedModel> model;
    // 每个零件实例一个字节，按零件顺序、零件内按实例顺序，与 ModelRenderer 给实例排的序号相同
    std::vector<std::uint8_t> flags;
};

class AssemblyState {
public:
    // 换模型，所有状态重置。model 可以为空
    void setModel(std::shared_ptr<const LoadedModel> model);
    const std::shared_ptr<const LoadedModel>& model() const { return m_model; }

    // 以下四个的参数必须有效
    int nodeCount() const { return int(m_subtreeEnd.size()); }
    int subtreeEnd(int node) const { return m_subtreeEnd[node]; } // 以 node 为根的子树是 [node, subtreeEnd(node))
    int nodeForInstance(std::size_t part, std::size_t instance) const
    {
        return m_instanceNodes[m_firstInstances[part] + instance];
    }
    std::string displayName(int node) const; // UTF-8，没有名称时是“未命名零件”或“未命名装配”

    // 以下的节点序号无效时（例如 -1）忽略或返回 false

    // toggle 为 false 时只选中它；为 true 时按 Ctrl + 单击的规则加进或去掉
    void select(int node, bool toggle);
    void clearSelection();
    bool isInSelection(int node) const { return isValid(node) && m_inSelection[node]; }
    bool isSelected(int node) const { return isValid(node) && m_isSelected[node]; } // 算选中
    int onlySelectedNode() const; // 选中集合里恰好有一个节点时返回它，否则 -1
    bool hasSelection() const { return m_selectedShownCount + m_selectedHiddenCount > 0; }

    void setHidden(int node, bool hidden); // 作用于它下面的全部实例
    void setSelectionHidden(bool hidden);
    bool isHidden(int node) const { return isValid(node) && m_shownCounts[node] == 0; } // 子装配看下面是否全部隐藏

    void setSelectionTransparent(bool transparent); // 隐藏着的实例也照设
    // 零件实例节点是否透明；子装配不汇总，一律返回 false
    bool isTransparent(int node) const;

    void isolateSelection(); // 没有选中时忽略
    void exitIsolate();
    void showAll(); // 全部显示并结束孤立
    // 以上六个改变了某个实例的隐藏、透明状态或是否在孤立时记一步，最多 100 步，换模型时清空。
    // 撤回和重做只改隐藏、透明和孤立，不动选中集合
    bool canUndo() const { return !m_undoSteps.empty(); }
    bool canRedo() const { return !m_redoSteps.empty(); }
    void undo();
    void redo();
    bool isIsolating() const { return m_isIsolating; }
    const std::string& isolateLabel() const { return m_isolateLabel; } // UTF-8，没有孤立时为空

    int instanceCount() const { return int(m_flags.size()); }
    int hiddenCount() const { return m_hiddenCount; }
    int selectedShownCount() const { return m_selectedShownCount; }   // 算选中的实例里可见的
    int selectedHiddenCount() const { return m_selectedHiddenCount; } // 算选中的实例里隐藏的
    int selectedTransparentCount() const { return m_selectedTransparentCount; } // 算选中的实例里透明的
    const std::vector<std::uint8_t>& flags() const { return m_flags; } // 含义同 InstanceDisplay::flags

private:
    // 撤回和重做要恢复的内容
    struct Snapshot {
        std::vector<char> isHidden;
        bool isIsolating = false;
        std::vector<char> hiddenBeforeIsolate;
        std::string isolateLabel;
        std::vector<char> isTransparent;
    };

    Snapshot takeSnapshot() const;
    void recordStep(Snapshot before); // 与 before 相比有变化时记一步
    void restoreStep(std::vector<Snapshot>& from, std::vector<Snapshot>& to);
    bool isValid(int node) const { return node >= 0 && node < nodeCount(); }
    void refresh(); // 选中集合、m_isHidden 或 m_isTransparent 变化后重算后面的派生数据

    std::shared_ptr<const LoadedModel> m_model;
    // 只与模型有关
    std::vector<int> m_subtreeEnd;
    std::vector<std::size_t> m_firstInstances; // 各零件的第一个实例的序号
    std::vector<int> m_instanceNodes;          // 实例序号 → 节点

    std::vector<char> m_inSelection; // 按节点
    std::vector<char> m_isHidden;    // 按实例
    std::vector<char> m_isTransparent; // 按实例
    bool m_isIsolating = false;
    std::vector<char> m_hiddenBeforeIsolate; // 只在孤立时有意义
    std::string m_isolateLabel;
    std::vector<Snapshot> m_undoSteps; // 最后一个是最近的
    std::vector<Snapshot> m_redoSteps;

    // 由 refresh() 算出
    std::vector<char> m_isSelected; // 按节点
    std::vector<int> m_shownCounts; // 按节点，它下面可见的实例数
    std::vector<std::uint8_t> m_flags;
    int m_hiddenCount = 0;
    int m_selectedShownCount = 0;
    int m_selectedHiddenCount = 0;
    int m_selectedTransparentCount = 0;
};
