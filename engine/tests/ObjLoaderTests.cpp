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
    check(mesh.texcoords.size() == 6, "stores one UV pair per imported vertex");
    check(mesh.texcoords[0] == 0.0f && mesh.texcoords[1] == 0.0f,
          "preserves OBJ texture coordinates");
    const auto uvSeam = writeFixture("uv_seam.obj",
        "v 0 0 0\n"
        "v 1 0 0\n"
        "v 0 1 0\n"
        "vt 0 0\n"
        "vt 1 0\n"
        "vt 0 1\n"
        "vt 1 1\n"
        "f 1/1 2/2 3/3\n"
        "f 1/4 3/3 2/2\n");
    check(aige::ObjLoader::load(uvSeam, mesh, &error), "loads OBJ texture seams");
    check(mesh.positions.size() == 12, "duplicates vertices when UV seams require it");
    check(mesh.texcoords.size() == 8, "keeps UV coordinates aligned with split vertices");
    const auto negativeUv = writeFixture("negative_uv.obj",
        "v 0 0 0\n"
        "v 1 0 0\n"
        "v 0 1 0\n"
        "vt 0 0\n"
        "vt 1 0\n"
        "vt 0 1\n"
        "f 1/-3 2/-2 3/-1\n");
    check(aige::ObjLoader::load(negativeUv, mesh, &error), "supports negative OBJ texture indices");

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

    const auto oversized = std::filesystem::temp_directory_path() /
        "aige_obj_loader_tests" / "oversized_indices.obj";
    {
        std::ofstream file(oversized, std::ios::binary);
        file << "v 0 0 0\\nv 1 0 0\\nv 0 1 0\\n";
        for (int i = 0; i < 1'000'001; ++i) file << "f 1 2 3\\n";
    }
    const std::size_t preservedIndices = mesh.indices.size();
    check(!aige::ObjLoader::load(oversized, mesh, &error),
          "rejects OBJ meshes above the total triangle budget");
    check(error.find("limite de triangulos") != std::string::npos,
          "reports the OBJ triangle budget limit");
    check(mesh.indices.size() == preservedIndices,
          "oversized OBJ failure preserves previous output");

    std::error_code ignored;
    std::filesystem::remove_all(triangle.parent_path(), ignored);

    if (failures != 0) {
        std::cerr << failures << " OBJ loader test(s) failed.\n";
        return 1;
    }
    std::cout << "All OBJ loader tests passed.\n";
    return 0;
}
