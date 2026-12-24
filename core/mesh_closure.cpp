#include "core/mesh_closure.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <numeric>
#include <utility>
#include <vector>

namespace {

// 各顶点所在位置的编号：三个坐标逐位相同的顶点编号相同，-0.0 当作 0.0
std::vector<std::uint32_t> NumberPositions(const std::vector<float>& positions)
{
    using Key = std::array<std::uint32_t, 3>;
    std::vector<Key> keys(positions.size() / 3);
    for (std::size_t i = 0; i < keys.size(); ++i) {
        for (int axis = 0; axis < 3; ++axis) {
            const float value = positions[3 * i + axis] + 0.0f; // -0.0 加 0.0 得 0.0
            std::memcpy(&keys[i][axis], &value, sizeof(value));
        }
    }
    std::vector<std::uint32_t> order(keys.size());
    std::iota(order.begin(), order.end(), std::uint32_t{0});
    std::sort(order.begin(), order.end(),
              [&keys](std::uint32_t a, std::uint32_t b) { return keys[a] < keys[b]; });
    std::vector<std::uint32_t> numbers(keys.size());
    std::uint32_t number = 0;
    for (std::size_t i = 0; i < order.size(); ++i) {
        if (i > 0 && keys[order[i]] != keys[order[i - 1]]) {
            ++number;
        }
        numbers[order[i]] = number;
    }
    return numbers;
}

} // namespace

bool IsClosedMesh(const MeshData& mesh)
{
    if (mesh.indices.size() < 3) {
        return false;
    }
    const std::vector<std::uint32_t> numbers = NumberPositions(mesh.positions);
    // 一条边的两端编号拼成一个数，小的在高位
    std::vector<std::uint64_t> edges;
    edges.reserve(mesh.indices.size());
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        for (int side = 0; side < 3; ++side) {
            std::uint32_t a = numbers[mesh.indices[i + side]];
            std::uint32_t b = numbers[mesh.indices[i + (side + 1) % 3]];
            if (a == b) {
                continue; // 长度为零的边
            }
            if (a > b) {
                std::swap(a, b);
            }
            edges.push_back(std::uint64_t{a} << 32 | b);
        }
    }
    std::sort(edges.begin(), edges.end());
    for (std::size_t first = 0; first < edges.size();) {
        std::size_t next = first + 1;
        while (next < edges.size() && edges[next] == edges[first]) {
            ++next;
        }
        if ((next - first) % 2 != 0) {
            return false;
        }
        first = next;
    }
    return true;
}
