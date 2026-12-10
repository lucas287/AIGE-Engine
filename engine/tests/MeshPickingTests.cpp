#include "aige/renderer/MeshPicking.hpp"

#include <cmath>
#include <iostream>

namespace {
int failures = 0;

void check(bool condition, const char* message) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}
}

int main() {
    const glm::vec3 a(-1.0f, -1.0f, 0.0f);
    const glm::vec3 b(1.0f, -1.0f, 0.0f);
    const glm::vec3 c(0.0f, 1.0f, 0.0f);
    float distance = -1.0f;

    check(aige::intersectRayTriangle(
        glm::vec3(0.0f, 0.0f, 2.0f), glm::vec3(0.0f, 0.0f, -1.0f),
        a, b, c, distance), "ray hits triangle");
    check(std::abs(distance - 2.0f) < 0.0001f, "returns ray parameter");

    check(!aige::intersectRayTriangle(
        glm::vec3(2.0f, 0.0f, 2.0f), glm::vec3(0.0f, 0.0f, -1.0f),
        a, b, c, distance), "ray outside triangle misses");

    check(!aige::intersectRayTriangle(
        glm::vec3(0.0f, 0.0f, -2.0f), glm::vec3(0.0f, 0.0f, -1.0f),
        a, b, c, distance), "triangle behind ray misses");

    check(!aige::intersectRayTriangle(
        glm::vec3(0.0f, 0.0f, 2.0f), glm::vec3(1.0f, 0.0f, 0.0f),
        a, b, c, distance), "parallel ray misses");

    // Non-normalized directions preserve the same t parameterization.
    check(aige::intersectRayTriangle(
        glm::vec3(0.0f, 0.0f, 4.0f), glm::vec3(0.0f, 0.0f, -2.0f),
        a, b, c, distance), "accepts non-normalized ray direction");
    check(std::abs(distance - 2.0f) < 0.0001f, "non-normalized ray returns correct t");


    const std::vector<glm::vec3> squarePositions = {
        {-1.0f, -1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, {0.0f, 1.0f, 0.0f},
        {1.0f, -1.0f, 0.0f}, {1.0f, 1.0f, 0.0f}
    };
    const std::vector<std::uint32_t> squareIndices = {0, 1, 2, 1, 3, 4, 1, 4, 2};
    check(aige::intersectRayMesh(
        glm::vec3(-0.5f, 0.0f, 2.0f), glm::vec3(0.0f, 0.0f, -1.0f),
        squarePositions, squareIndices, distance), "ray hits indexed mesh");
    check(std::abs(distance - 2.0f) < 0.0001f, "mesh returns nearest triangle distance");

    const std::vector<glm::vec3> sparsePositions = {
        {-1.0f, -1.0f, 0.0f}, {1.0f, -1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}
    };
    const std::vector<std::uint32_t> sparseIndices = {0, 1, 2};
    check(!aige::intersectRayMesh(
        glm::vec3(0.9f, 0.9f, 2.0f), glm::vec3(0.0f, 0.0f, -1.0f),
        sparsePositions, sparseIndices, distance), "ray inside bounds but outside triangle misses");

    const std::vector<std::uint32_t> invalidIndices = {0, 1, 99};
    check(!aige::intersectRayMesh(
        glm::vec3(0.0f, 0.0f, 2.0f), glm::vec3(0.0f, 0.0f, -1.0f),
        sparsePositions, invalidIndices, distance), "invalid mesh indices are ignored");

    if (failures != 0) {
        std::cerr << failures << " mesh picking test(s) failed.\n";
        return 1;
    }
    std::cout << "All mesh picking tests passed.\n";
    return 0;
}
