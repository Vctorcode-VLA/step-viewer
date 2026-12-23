#include "app/assembly_tree.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <utility>

#include "app/part_palette.h"

namespace {

// 零件各面的颜色里覆盖三角形最多的一种；没有颜色的三角形不比它少时，返回“没有颜色”
ColorBytes DominantFaceColor(const ModelPart& part)
{
    std::map<ColorBytes, std::uint64_t> triangleCounts;
    std::uint64_t uncolored = 0;
    for (std::size_t face = 0; face < part.faceColors.size(); ++face) {
        const ColorBytes& color = part.faceColors[face];
        (color[3] != 0 ? triangleCounts[color] : uncolored) += part.mesh.faces[face].triangleCount;
    }
    ColorBytes dominant = {};
    std::uint64_t most = uncolored;
    for (const auto& [color, count] : triangleCounts) {
        if (count > most) {
            dominant = color;
            most = count;
        }
    }
    return dominant;
}

QColor PaletteColor(std::size_t partIndex)
{
    const float* color = PartPaletteColor(partIndex);
    return QColor::fromRgbF(color[0], color[1], color[2]);
}

} // namespace

bool AssemblyRow::operator==(const AssemblyRow& other) const
{
    return key == other.key && name == other.name && unnamed == other.unnamed && occurrence == other.occurrence
        && depth == other.depth && isAssembly == other.isAssembly && expanded == other.expanded
        && swatchColor == other.swatchColor && hidden == other.hidden && selected == other.selected
        && matchStart == other.matchStart && matchLength == other.matchLength;
}

QVariant AssemblyRow::value(int role) const
{
    switch (role) {
    case NodeIndexRole:
        return int(key);
    case NameRole:
        return name;
    case UnnamedRole:
        return unnamed;
    case OccurrenceRole:
        return occurrence;
    case DepthRole:
        return depth;
    case IsAssemblyRole:
        return isAssembly;
    case ExpandedRole:
        return expanded;
    case SwatchColorRole:
        return swatchColor;
    case HiddenRole:
        return hidden;
    case SelectedRole:
        return selected;
    case MatchStartRole:
        return matchStart;
    case MatchLengthRole:
        return matchLength;
    }
    return {};
}

QHash<int, QByteArray> AssemblyRow::roleNames()
{
    return {{NodeIndexRole, "nodeIndex"},   {NameRole, "name"},
            {UnnamedRole, "unnamed"},       {OccurrenceRole, "occurrence"},
            {DepthRole, "depth"},           {IsAssemblyRole, "isAssembly"},
            {ExpandedRole, "expanded"},     {SwatchColorRole, "swatchColor"},
            {HiddenRole, "hidden"},         {SelectedRole, "selected"},
            {MatchStartRole, "matchStart"}, {MatchLengthRole, "matchLength"}};
}

AssemblyTree::AssemblyTree(QObject* parent) : QObject(parent) {}

void AssemblyTree::setDocument(StepDocument* document)
{
    if (m_document == document) {
        return;
    }
    if (m_document) {
        disconnect(m_document, nullptr, this, nullptr);
    }
    m_document = document;
    if (m_document) {
        connect(m_document, &StepDocument::modelChanged, this, &AssemblyTree::reset);
    }
    reset();
    emit documentChanged();
}

void AssemblyTree::setUseFileColors(bool use)
{
    if (m_useFileColors == use) {
        return;
    }
    m_useFileColors = use;
    refreshSwatches();
    refreshRows();
    emit useFileColorsChanged();
}

void AssemblyTree::setSearchText(const QString& text)
{
    if (m_searchText == text) {
        return;
    }
    m_searchText = text;
    refreshRows();
    emit searchTextChanged();
    emit stateChanged(); // matchCount
}

void AssemblyTree::toggleExpanded(int node)
{
    const bool isAssembly = node >= 0 && node < m_nodeRows.size() && m_nodeRows[node].isAssembly;
    if (isAssembly && m_searchText.trimmed().isEmpty()) {
        m_isExpanded[node] = !m_isExpanded[node];
        refreshRows();
    }
}

void AssemblyTree::select(int node, bool toggle)
{
    m_state.select(node, toggle);
    publishState();
}

void AssemblyTree::clearSelection()
{
    m_state.clearSelection();
    publishState();
}

void AssemblyTree::setHidden(int node, bool hidden)
{
    m_state.setHidden(node, hidden);
    publishState();
}

void AssemblyTree::setSelectionHidden(bool hidden)
{
    m_state.setSelectionHidden(hidden);
    publishState();
}

void AssemblyTree::isolateSelection()
{
    m_state.isolateSelection();
    publishState();
}

void AssemblyTree::exitIsolate()
{
    m_state.exitIsolate();
    publishState();
}

void AssemblyTree::showAll()
{
    m_state.showAll();
    publishState();
}

int AssemblyTree::nodeForInstance(std::size_t part, std::size_t instance) const
{
    return m_state.nodeForInstance(part, instance);
}

void AssemblyTree::selectInstance(std::size_t part, std::size_t instance, bool toggle)
{
    const int node = nodeForInstance(part, instance);
    m_state.select(node, toggle);
    if (m_searchText.trimmed().isEmpty()) { // 搜索时不动展开状态，清空搜索后要回到原来的样子
        const std::vector<AssemblyNode>& nodes = m_state.model()->nodes;
        for (int parent = nodes[node].parent; parent >= 0; parent = nodes[parent].parent) {
            m_isExpanded[parent] = 1;
        }
    }
    publishState();
    const int row = rowOf(node);
    if (row >= 0) {
        emit revealRequested(row);
    }
}

void AssemblyTree::setInstanceHidden(std::size_t part, std::size_t instance, bool hidden)
{
    setHidden(nodeForInstance(part, instance), hidden);
}

void AssemblyTree::reset()
{
    m_state.setModel(m_document ? m_document->model() : nullptr);
    m_nodeRows.clear();
    m_isExpanded.assign(m_state.nodeCount(), 0);
    const bool hadSearchText = !m_searchText.isEmpty();
    m_searchText.clear();

    m_nodeRows.reserve(m_state.nodeCount());
    for (int node = 0; node < m_state.nodeCount(); ++node) {
        const AssemblyNode& source = m_state.model()->nodes[node];
        const bool isTopLevel = source.parent < 0;
        AssemblyRow row;
        row.key = node;
        row.name = QString::fromStdString(m_state.displayName(node));
        row.unnamed = source.name.empty();
        row.occurrence = isTopLevel ? 0 : int(source.occurrence);
        row.depth = isTopLevel ? 0 : m_nodeRows[source.parent].depth + 1;
        row.isAssembly = source.part < 0;
        m_nodeRows.append(row);
        m_isExpanded[node] = isTopLevel && row.isAssembly;
    }
    refreshSwatches();
    publishState();
    if (hadSearchText) {
        emit searchTextChanged();
    }
}

void AssemblyTree::publishState()
{
    const std::shared_ptr<const LoadedModel>& model = m_state.model();
    const bool isSameDisplay =
        m_display ? m_display->model == model && m_display->flags == m_state.flags() : !model;
    if (!isSameDisplay) {
        m_display =
            model ? std::make_shared<const InstanceDisplay>(InstanceDisplay{model, m_state.flags()}) : nullptr;
    }
    refreshRows();
    if (!isSameDisplay) {
        emit displayChanged();
    }
    emit stateChanged();
}

void AssemblyTree::refreshSwatches()
{
    if (!m_state.model()) {
        return;
    }
    const LoadedModel& model = *m_state.model();
    std::vector<ColorBytes> faceColors(model.parts.size()); // 各零件统计一次，实例共用
    if (m_useFileColors) {
        std::transform(model.parts.begin(), model.parts.end(), faceColors.begin(), DominantFaceColor);
    }
    for (int node = 0; node < m_state.nodeCount(); ++node) {
        const AssemblyNode& source = model.nodes[node];
        if (source.part < 0) {
            continue;
        }
        ColorBytes color = faceColors[source.part];
        const std::vector<ColorBytes>& instanceColors = model.parts[source.part].instanceColors;
        if (m_useFileColors && color[3] == 0 && !instanceColors.empty()) {
            color = instanceColors[source.instance];
        }
        m_nodeRows[node].swatchColor =
            color[3] != 0 ? QColor(color[0], color[1], color[2]) : PaletteColor(source.part);
    }
}

void AssemblyTree::refreshRows()
{
    const int nodeCount = m_state.nodeCount();
    const QString search = m_searchText.trimmed();
    QList<AssemblyRow> rows;
    m_rowNodes.clear();
    m_matchCount = 0;
    const auto appendRow = [&](int node, bool expanded, qsizetype matchStart) {
        AssemblyRow row = m_nodeRows[node];
        row.expanded = expanded;
        row.hidden = m_state.isHidden(node);
        row.selected = m_state.isInSelection(node);
        if (matchStart >= 0) {
            row.matchStart = int(matchStart);
            row.matchLength = int(search.size());
        }
        rows.append(row);
        m_rowNodes.push_back(node);
    };

    if (search.isEmpty()) {
        for (int node = 0; node < nodeCount;) {
            appendRow(node, m_isExpanded[node], -1);
            node = m_isExpanded[node] ? node + 1 : m_state.subtreeEnd(node); // 零件的子树只有它自己
        }
    } else {
        std::vector<qsizetype> matchStarts(nodeCount);
        std::vector<char> hasMatchBelow(nodeCount, 0);
        for (int node = nodeCount - 1; node >= 0; --node) { // 下级在后，先于上级处理
            matchStarts[node] = m_nodeRows[node].name.indexOf(search, 0, Qt::CaseInsensitive);
            m_matchCount += matchStarts[node] >= 0;
            const int parent = m_state.model()->nodes[node].parent;
            if (parent >= 0 && (matchStarts[node] >= 0 || hasMatchBelow[node])) {
                hasMatchBelow[parent] = 1;
            }
        }
        for (int node = 0; node < nodeCount; ++node) {
            if (matchStarts[node] >= 0 || hasMatchBelow[node]) {
                appendRow(node, hasMatchBelow[node], matchStarts[node]);
            }
        }
    }
    m_rows.setRecords(rows);
}

int AssemblyTree::rowOf(int node) const
{
    const auto found = std::lower_bound(m_rowNodes.begin(), m_rowNodes.end(), node);
    return found != m_rowNodes.end() && *found == node ? int(found - m_rowNodes.begin()) : -1;
}
