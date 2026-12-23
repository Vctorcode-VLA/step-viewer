#include "core/assembly_nodes.h"

#include <cstddef>
#include <utility>

void RemapNodeParts(std::vector<AssemblyNode>& nodes,
                    const std::vector<std::int32_t>& newPartIndex)
{
    // 先序排列里下级总在上级后面，所以从后往前走一遍，到子装配时它的下级都已有结论
    std::vector<char> isKept(nodes.size(), 0);
    for (std::size_t i = nodes.size(); i-- > 0;) {
        AssemblyNode& node = nodes[i];
        if (node.part >= 0) {
            node.part = newPartIndex[node.part];
            isKept[i] = node.part >= 0;
        }
        if (isKept[i] && node.parent >= 0) {
            isKept[node.parent] = 1;
        }
    }

    std::vector<std::int32_t> newNodeIndex(nodes.size(), -1);
    std::size_t count = 0;
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        if (!isKept[i]) {
            continue;
        }
        newNodeIndex[i] = static_cast<std::int32_t>(count);
        if (nodes[i].parent >= 0) {
            nodes[i].parent = newNodeIndex[nodes[i].parent]; // 留下的节点，上级也一定留下
        }
        if (count != i) {
            nodes[count] = std::move(nodes[i]);
        }
        ++count;
    }
    nodes.resize(count);
}
