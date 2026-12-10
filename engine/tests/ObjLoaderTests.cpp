#include "aige/assets/ObjLoader.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {
int failures = 0;

void check(bool condition, const char* message) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

std::filesystem::path writeFixture(const std::string& name, const std::string& content) {
    const auto directory = std::filesystem::temp_directory_path() / "aige_obj_loader_tests";
    std::filesystem::create_directories(directory);
    const auto path = directory / name;
    std::ofstream file(path, std::ios::binary);
    file << content;
    return path;
}
}

int main() {
    aige::ObjMeshData mesh;
    std::string error;

    const auto triangle = writeFixture("triangle.obj",
        "# simple triangle\n"
        "v 0 0 0\n"
        "v 1 0 0\n"
        "v 0 1 0\n"
        "f 1 2 3\n");
    check(aige::ObjLoader::load(triangle, mesh, &error), "loads a triangle");
    check(mesh.positions.size() == 9, "stores three positions");
    check(mesh.indices.size() == 3, "stores one triangle");

    const auto quad = writeFixture("quad.obj",
        "v 0 0 0\n"
        "v 1 0 0\n"
        "v 1 1 0\n"
        "v 0 1 0\n"
        "f -4 -3 -2 -1\n");
    check(aige::ObjLoader::load(quad, mesh, &error), "loads negative OBJ indices");
    check(mesh.indices.size() == 6, "triangulates a quad");

    const auto slash = writeFixture("slash.obj",
        "v 0 0 0\n"
        "v 1 0 0\n"
        "v 0 1 0\n"
        "vt 0 0\n"
        "f 1/1 2/1 3/1\n");
    check(aige::ObjLoader::load(slash, mesh, &error), "accepts vertex texture index syntax");

    const auto invalid = writeFixture("invalid.obj",
        "v 0 0 0\n"
        "v 1 0 0\n"
        "v 0 1 0\n"
        "f 1 2 9\n");
    const std::size_t previousIndexCount = mesh.indices.size();
    check(!aige::ObjLoader::load(invalid, mesh, &error), "rejects out-of-range face index");
    check(mesh.indices.size() == previousIndexCount, "failed load preserves previous output");

    const auto empty = writeFixture("empty.obj", "# no geometry\n");
    check(!aige::ObjLoader::load(empty, mesh, &error), "rejects empty geometry");

    std::error_code ignored;
    std::filesystem::remove_all(triangle.parent_path(), ignored);

    if (failures != 0) {
        std::cerr << failures << " OBJ loader test(s) failed.\n";
        return 1;
    }
    std::cout << "All OBJ loader tests passed.\n";
    return 0;
}
