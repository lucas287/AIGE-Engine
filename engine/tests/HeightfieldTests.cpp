#include "aige/terrain/Heightfield.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <vector>

namespace {
int failures = 0;
void check(bool condition, const char* message) {
    if (condition) std::cout << "[PASS] " << message << '\n';
    else { std::cerr << "[FAIL] " << message << '\n'; ++failures; }
}
bool near(float a, float b, float epsilon = 0.0001f) {
    return std::fabs(a - b) <= epsilon;
}
}

int main() {
    aige::Heightfield first;
    aige::Heightfield sameSeed;
    check(aige::Heightfield::generate(17, 13, 2.0f, {-4.0f, 7.0f},
          12345u, 8.0f, 0.08f, 4, first),
          "generate a bounded heightfield");
    check(aige::Heightfield::generate(17, 13, 2.0f, {-4.0f, 7.0f},
          12345u, 8.0f, 0.08f, 4, sameSeed),
          "generate a second heightfield with the same seed");
    check(first.samples() == sameSeed.samples(),
          "same seed and parameters produce identical samples");
    check(first.width() == 17 && first.depth() == 13 &&
          first.samples().size() == 221,
          "heightfield stores the expected row-major sample count");
    check(first.valid(), "generated heightfield passes structural validation");

    aige::Heightfield otherSeed;
    check(aige::Heightfield::generate(17, 13, 2.0f, {-4.0f, 7.0f},
          54321u, 8.0f, 0.08f, 4, otherSeed) &&
          first.samples() != otherSeed.samples(),
          "different seeds produce a different terrain");

    aige::Heightfield flat;
    check(aige::Heightfield::fromSamples(2, 2, 1.0f, {0.0f, 0.0f},
          {3.0f, 3.0f, 3.0f, 3.0f}, flat),
          "construct a flat terrain from explicit samples");
    float height = -999.0f;
    check(flat.sampleHeight(0.0f, 0.0f, height) && near(height, 3.0f),
          "sample terrain at the origin");
    check(flat.sampleHeight(0.5f, 0.5f, height) && near(height, 3.0f),
          "sample terrain inside a cell");
    check(flat.sampleHeight(1.0f, 1.0f, height) && near(height, 3.0f),
          "sample terrain at the far boundary");
    check(!flat.sampleHeight(-0.001f, 0.0f, height) &&
          !flat.sampleHeight(1.001f, 0.0f, height),
          "reject positions outside terrain bounds");
    check(!flat.sampleHeight(std::numeric_limits<float>::quiet_NaN(), 0.0f, height),
          "reject non-finite world coordinates");

    aige::Heightfield slope;
    check(aige::Heightfield::fromSamples(2, 2, 1.0f, {0.0f, 0.0f},
          {0.0f, 2.0f, 4.0f, 6.0f}, slope),
          "construct a sloped terrain");
    check(slope.sampleHeight(0.75f, 0.25f, height) && near(height, 2.5f),
          "interpolate on the first triangle of the cell");
    check(slope.sampleHeight(0.25f, 0.75f, height) && near(height, 3.5f),
          "interpolate on the second triangle of the cell");

    aige::HeightfieldFootprint footprint;
    check(flat.analyzeFootprint(0.5f, 0.5f, 0.4f, 0.4f, footprint) &&
          near(footprint.minHeight, 3.0f) && near(footprint.maxHeight, 3.0f) &&
          near(footprint.maxSlopeDegrees, 0.0f) && footprint.sampleCount >= 5,
          "analyze a flat structure footprint with zero slope");
    check(slope.analyzeFootprint(0.5f, 0.5f, 0.4f, 0.4f, footprint) &&
          footprint.maxSlopeDegrees > 0.0f && footprint.maxHeight > footprint.minHeight,
          "measure height variation and steepest triangle slope across a footprint");
    check(!slope.analyzeFootprint(0.5f, 0.5f, 0.6f, 0.4f, footprint),
          "reject a construction footprint extending beyond terrain bounds");
    const auto previousFootprint = footprint;
    check(!slope.analyzeFootprint(0.5f, 0.5f, 0.0f, 0.4f, footprint) &&
          footprint.minHeight == previousFootprint.minHeight &&
          footprint.maxHeight == previousFootprint.maxHeight,
          "reject invalid footprint dimensions without changing output");

    aige::HeightfieldMesh mesh;
    check(slope.buildMesh(mesh), "build indexed terrain mesh");
    check(mesh.positions.size() == 4 && mesh.normals.size() == 4 &&
          mesh.indices.size() == 6,
          "mesh contains four vertices and two triangles for one cell");
    check(mesh.normals.size() == 4 &&
          std::all_of(mesh.normals.begin(), mesh.normals.end(),
              [](const glm::vec3& n) {
                  return std::isfinite(n.x) && std::isfinite(n.y) &&
                         std::isfinite(n.z) && n.y > 0.0f &&
                         near(glm::length(n), 1.0f);
              }),
          "mesh normals are finite, normalized and upward-facing");
    check(mesh.indices[0] == 0 && mesh.indices[1] == 3 &&
          mesh.indices[2] == 1 && mesh.indices[3] == 0 &&
          mesh.indices[4] == 2 && mesh.indices[5] == 3,
          "mesh triangles use the documented v00-v11 diagonal");

    aige::Heightfield untouched;
    check(!aige::Heightfield::generate(1, 8, 1.0f, {}, 1, 1.0f, 0.1f, 1, untouched),
          "reject dimensions smaller than two samples");
    check(!aige::Heightfield::generate(1026, 2, 1.0f, {}, 1, 1.0f, 0.1f, 1, untouched),
          "reject dimensions above the configured limit");
    check(!aige::Heightfield::generate(1025, 1025, 1.0f, {}, 1, 1.0f, 0.1f, 1, untouched),
          "reject sample counts above the memory budget");
    check(!aige::Heightfield::generate(8, 8, 0.0f, {}, 1, 1.0f, 0.1f, 1, untouched),
          "reject zero cell size");
    check(!aige::Heightfield::generate(8, 8, 1.0f, {}, 1,
          std::numeric_limits<float>::infinity(), 0.1f, 1, untouched),
          "reject non-finite amplitude");
    check(!aige::Heightfield::generate(8, 8, 1.0f, {}, 1, 1.0f, 0.1f, 0, untouched),
          "reject zero octaves");
    check(!aige::Heightfield::fromSamples(2, 2, 1.0f, {},
          {0.0f, 1.0f, 2.0f}, untouched),
          "reject sample arrays with mismatched dimensions");
    check(!aige::Heightfield::fromSamples(2, 2, 1.0f, {},
          {0.0f, 1.0f, std::numeric_limits<float>::quiet_NaN(), 3.0f}, untouched),
          "reject non-finite sample values");
    check(untouched.width() == 0 && untouched.samples().empty(),
          "failed generation leaves the output object unchanged");

    return failures == 0 ? 0 : 1;
}
