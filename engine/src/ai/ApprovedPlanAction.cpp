#include "aige/ai/ApprovedPlanAction.hpp"
#include "aige/ai/ApprovedPlanFields.hpp"

#include <algorithm>
#include <cstddef>

namespace aige {
namespace {
bool validRelativeAssetPath(const std::string& value, const char* extension) {
    if (value.empty() || value.size() > 240) return false;
    const std::filesystem::path relative(value);
    if (relative.is_absolute() || relative.has_root_name() ||
        relative.has_root_directory() || relative.extension() != extension) return false;
    for (const auto& part : relative) {
        if (part == "." || part == "..") return false;
    }
    return true;
}
bool validSceneName(const std::string& value) {
    return isValidApprovedPlanLabel(value) &&
        std::all_of(value.begin(), value.end(), [](unsigned char ch) {
            return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                   (ch >= '0' && ch <= '9') || ch == ' ' || ch == '-' || ch == '_';
        });
}
}

bool parseApprovedPlanAction(const std::vector<std::string>& fields,
                             bool allowCreateScene,
                             ApprovedPlanAction& action,
                             std::string& error) {
    action = ApprovedPlanAction{};
    error.clear();
    if (fields.empty() || fields[0].empty()) {
        error = "acao vazia.";
        return false;
    }
    const auto bad = [&](const char* message) { error = message; return false; };

    if (fields[0] == "CREATE_SCENE" && fields.size() == 2 &&
        allowCreateScene && validSceneName(fields[1])) {
        action.type = fields[0]; action.name = fields[1]; return true;
    }
    if (fields[0] == "CREATE_ENTITY" && fields.size() == 2 &&
        isValidApprovedPlanLabel(fields[1])) {
        action.type = fields[0]; action.name = fields[1]; return true;
    }
    if (fields[0] == "SET_TRANSFORM" && fields.size() == 11 &&
        isValidApprovedPlanLabel(fields[1])) {
        action.type = fields[0]; action.target = fields[1];
        float* values[] = {&action.position.x, &action.position.y, &action.position.z,
                           &action.rotation.x, &action.rotation.y, &action.rotation.z,
                           &action.scale.x, &action.scale.y, &action.scale.z};
        for (std::size_t i = 0; i < 9; ++i) {
            if (fields[i + 2].empty()) continue;
            if (!parseApprovedPlanFloat(fields[i + 2], *values[i]))
                return bad("valor de transformacao invalido.");
            if (i < 3) action.hasPosition = true;
            else if (i < 6) action.hasRotation = true;
            else action.hasScale = true;
        }
        if (!action.hasPosition && !action.hasRotation && !action.hasScale)
            return bad("transformacao vazia.");
        if (action.hasScale && (action.scale.x <= 0 || action.scale.y <= 0 || action.scale.z <= 0))
            return bad("escala precisa ser positiva.");
        return true;
    }
    if (fields[0] == "SET_MESH" && fields.size() == 3 &&
        isValidApprovedPlanLabel(fields[1]) && validRelativeAssetPath(fields[2], ".obj")) {
        action.type = fields[0]; action.target = fields[1]; action.scriptPath = fields[2]; return true;
    }
    if (fields[0] == "SET_MATERIAL" && fields.size() == 7 &&
        isValidApprovedPlanLabel(fields[1])) {
        action.type = fields[0]; action.target = fields[1];
        if (!parseApprovedPlanFloat(fields[2], action.baseColor.r) ||
            !parseApprovedPlanFloat(fields[3], action.baseColor.g) ||
            !parseApprovedPlanFloat(fields[4], action.baseColor.b) ||
            !parseApprovedPlanFloat(fields[5], action.roughness) ||
            !parseApprovedPlanFloat(fields[6], action.metallic) ||
            action.baseColor.r < 0 || action.baseColor.r > 1 ||
            action.baseColor.g < 0 || action.baseColor.g > 1 ||
            action.baseColor.b < 0 || action.baseColor.b > 1 ||
            action.roughness < 0.04f || action.roughness > 1.0f ||
            action.metallic < 0.0f || action.metallic > 1.0f)
            return bad("valores de material invalidos.");
        return true;
    }
    if (fields[0] == "SET_PHYSICS" && fields.size() == 9 &&
        isValidApprovedPlanLabel(fields[1])) {
        action.type = fields[0]; action.target = fields[1];
        if (!parseApprovedPlanFloat(fields[2], action.physicsMass) ||
            !parseApprovedPlanFloat(fields[3], action.physicsRestitution) ||
            !parseApprovedPlanFloat(fields[6], action.physicsHalfExtents.x) ||
            !parseApprovedPlanFloat(fields[7], action.physicsHalfExtents.y) ||
            !parseApprovedPlanFloat(fields[8], action.physicsHalfExtents.z) ||
            (fields[4] != "0" && fields[4] != "1") ||
            (fields[5] != "0" && fields[5] != "1") ||
            action.physicsMass < 0.05f || action.physicsMass > 10000.0f ||
            action.physicsRestitution < 0 || action.physicsRestitution > 1 ||
            action.physicsHalfExtents.x < 0.05f || action.physicsHalfExtents.x > 1000 ||
            action.physicsHalfExtents.y < 0.05f || action.physicsHalfExtents.y > 1000 ||
            action.physicsHalfExtents.z < 0.05f || action.physicsHalfExtents.z > 1000)
            return bad("configuracao fisica invalida.");
        action.physicsUseGravity = fields[4] == "1";
        action.physicsIsStatic = fields[5] == "1";
        return true;
    }
    if (fields[0] == "SET_CAMERA" && fields.size() == 6 &&
        isValidApprovedPlanLabel(fields[1])) {
        action.type = fields[0]; action.target = fields[1];
        if (!parseApprovedPlanFloat(fields[2], action.fovDegrees) ||
            !parseApprovedPlanFloat(fields[3], action.nearPlane) ||
            !parseApprovedPlanFloat(fields[4], action.farPlane) ||
            (fields[5] != "0" && fields[5] != "1") ||
            action.fovDegrees < 1 || action.fovDegrees > 179 ||
            action.nearPlane < 0.001f || action.nearPlane > 99999 ||
            action.farPlane <= action.nearPlane || action.farPlane > 100000)
            return bad("configuracao de camera invalida.");
        action.primaryCamera = fields[5] == "1";
        return true;
    }
    if (fields[0] == "SET_DIRECTIONAL_LIGHT" && fields.size() == 6 &&
        isValidApprovedPlanLabel(fields[1])) {
        action.type = fields[0]; action.target = fields[1];
        if (!parseApprovedPlanFloat(fields[2], action.lightColor.r) ||
            !parseApprovedPlanFloat(fields[3], action.lightColor.g) ||
            !parseApprovedPlanFloat(fields[4], action.lightColor.b) ||
            !parseApprovedPlanFloat(fields[5], action.lightIntensity) ||
            action.lightColor.r < 0 || action.lightColor.r > 1 ||
            action.lightColor.g < 0 || action.lightColor.g > 1 ||
            action.lightColor.b < 0 || action.lightColor.b > 1 ||
            action.lightIntensity < 0 || action.lightIntensity > 100)
            return bad("configuracao de luz direcional invalida.");
        return true;
    }
    if ((fields[0] == "ATTACH_LUA_SCRIPT" || fields[0] == "UPDATE_LUA_SCRIPT") &&
        fields.size() == 3 && isValidApprovedPlanLabel(fields[1]) &&
        validRelativeAssetPath(fields[2], ".lua")) {
        action.type = fields[0]; action.target = fields[1]; action.scriptPath = fields[2]; return true;
    }
    return bad("acao desconhecida ou campos invalidos.");
}

} // namespace aige
