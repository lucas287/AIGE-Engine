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

    if (failures != 0) {
        std::cerr << failures << " mesh picking test(s) failed.\n";
        return 1;
    }
    std::cout << "All mesh picking tests passed.\n";
    return 0;
}
