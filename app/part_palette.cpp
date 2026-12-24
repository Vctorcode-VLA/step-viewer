#include "app/part_palette.h"

#include <cstdint>
#include <map>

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

std::array<float, 3> InstanceSwatchColor(const ModelPart& part, std::size_t partIndex, std::size_t instance,
                                         const ColorBytes& dominantFaceColor, bool useFileColors)
{
    if (useFileColors) {
        ColorBytes color = dominantFaceColor;
        if (color[3] == 0 && !part.instanceColors.empty()) {
            color = part.instanceColors[instance];
        }
        if (color[3] != 0) {
            return {float(color[0]) / 255.0f, float(color[1]) / 255.0f, float(color[2]) / 255.0f};
        }
    }
    const float* color = PartPaletteColor(partIndex);
    return {color[0], color[1], color[2]};
}
