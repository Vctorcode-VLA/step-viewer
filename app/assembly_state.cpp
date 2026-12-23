#include "app/assembly_state.h"

#include <algorithm>
#include <utility>

void AssemblyState::setModel(std::shared_ptr<const LoadedModel> model)
{
    *this = AssemblyState();
    m_model = std::move(model);
    if (!m_model) {
        return;
    }
    std::size_t instanceCount = 0;
    for (const ModelPart& part : m_model->parts) {
        m_firstInstances.push_back(instanceCount);
        instanceCount += part.instances.size();
    }
    const std::vector<AssemblyNode>& nodes = m_model->nodes;
    m_instanceNodes.resize(instanceCount);
    m_subtreeEnd.resize(nodes.size());
    // 先序排列，从后往前走，到上级时它的下级都已算好
    for (int node = nodeCount() - 1; node >= 0; --node) {
        m_subtreeEnd[node] = std::max(m_subtreeEnd[node], node + 1);
        const AssemblyNode& source = nodes[node];
        if (source.parent >= 0) {
            m_subtreeEnd[source.parent] = std::max(m_subtreeEnd[source.parent], m_subtreeEnd[node]);
        }
        if (source.part >= 0) {
            m_instanceNodes[m_firstInstances[source.part] + source.instance] = node;
        }
    }
    m_inSelection.assign(nodes.size(), 0);
    m_isHidden.assign(instanceCount, 0);
    refresh();
}

std::string AssemblyState::displayName(int node) const
{
    const AssemblyNode& source = m_model->nodes[node];
    if (!source.name.empty()) {
        return source.name;
    }
    return source.part >= 0 ? "未命名零件" : "未命名装配";
}

void AssemblyState::select(int node, bool toggle)
{
    if (!isValid(node)) {
        return;
    }
    if (!toggle) {
        std::fill(m_inSelection.begin(), m_inSelection.end(), 0);
        m_inSelection[node] = 1;
    } else if (m_inSelection[node]) {
        m_inSelection[node] = 0;
    } else if (m_isSelected[node]) {
        return; // 它的某一级上级在集合里
    } else {
        std::fill(m_inSelection.begin() + node, m_inSelection.begin() + m_subtreeEnd[node], 0);
        m_inSelection[node] = 1;
    }
    refresh();
}

void AssemblyState::clearSelection()
{
    std::fill(m_inSelection.begin(), m_inSelection.end(), 0);
    refresh();
}

void AssemblyState::setHidden(int node, bool hidden)
{
    if (!isValid(node)) {
        return;
    }
    for (int i = node; i < m_subtreeEnd[node]; ++i) {
        const AssemblyNode& source = m_model->nodes[i];
        if (source.part >= 0) {
            m_isHidden[m_firstInstances[source.part] + source.instance] = hidden;
        }
    }
    refresh();
}

void AssemblyState::setSelectionHidden(bool hidden)
{
    for (std::size_t i = 0; i < m_flags.size(); ++i) {
        if (m_flags[i] & InstanceSelected) {
            m_isHidden[i] = hidden;
        }
    }
    refresh();
}

void AssemblyState::isolateSelection()
{
    if (!hasSelection()) {
        return;
    }
    if (!m_isIsolating) { // 孤立中再次孤立时，仍要能回到第一次孤立之前
        m_hiddenBeforeIsolate = m_isHidden;
        m_isIsolating = true;
    }
    if (std::count(m_inSelection.begin(), m_inSelection.end(), 1) == 1) {
        const auto only = std::find(m_inSelection.begin(), m_inSelection.end(), 1);
        m_isolateLabel = displayName(int(only - m_inSelection.begin()));
    } else {
        m_isolateLabel = std::to_string(m_selectedShownCount + m_selectedHiddenCount) + " 个零件";
    }
    for (std::size_t i = 0; i < m_flags.size(); ++i) {
        m_isHidden[i] = !(m_flags[i] & InstanceSelected);
    }
    clearSelection(); // 否则孤立出来的零件全是高亮色，看不到本色
}

void AssemblyState::exitIsolate()
{
    if (!m_isIsolating) {
        return;
    }
    m_isHidden = std::move(m_hiddenBeforeIsolate);
    m_hiddenBeforeIsolate.clear();
    m_isIsolating = false;
    m_isolateLabel.clear();
    refresh();
}

void AssemblyState::showAll()
{
    std::fill(m_isHidden.begin(), m_isHidden.end(), 0);
    m_hiddenBeforeIsolate.clear();
    m_isIsolating = false;
    m_isolateLabel.clear();
    refresh();
}

void AssemblyState::refresh()
{
    m_isSelected = m_inSelection;
    m_shownCounts.assign(m_inSelection.size(), 0);
    m_flags.assign(m_isHidden.size(), 0);
    m_hiddenCount = 0;
    m_selectedShownCount = 0;
    m_selectedHiddenCount = 0;
    for (int node = 0; node < nodeCount(); ++node) { // 上级在前
        const AssemblyNode& source = m_model->nodes[node];
        if (source.parent >= 0 && m_isSelected[source.parent]) {
            m_isSelected[node] = 1;
        }
        if (source.part < 0) {
            continue;
        }
        const std::size_t instance = m_firstInstances[source.part] + source.instance;
        const bool hidden = m_isHidden[instance];
        const bool selected = m_isSelected[node];
        m_flags[instance] = std::uint8_t((hidden ? InstanceHidden : 0) | (selected ? InstanceSelected : 0));
        m_shownCounts[node] = hidden ? 0 : 1;
        m_hiddenCount += hidden;
        m_selectedShownCount += selected && !hidden;
        m_selectedHiddenCount += selected && hidden;
    }
    for (int node = nodeCount() - 1; node >= 0; --node) {
        const int parent = m_model->nodes[node].parent;
        if (parent >= 0) {
            m_shownCounts[parent] += m_shownCounts[node];
        }
    }
}
