#include "aige/ai/ApprovedPlanAction.hpp"
#include <iostream>
#include <string>
#include <vector>

namespace {
int failures = 0;
void check(bool ok, const char* label) {
    if (ok) std::cout << "[PASS] " << label << '\n';
    else { std::cerr << "[FAIL] " << label << '\n'; ++failures; }
}
bool parse(std::vector<std::string> fields, aige::ApprovedPlanAction& action,
           std::string& error, bool allowScene = false) {
    return aige::parseApprovedPlanAction(fields, allowScene, action, error);
}
}
int main() {
    aige::ApprovedPlanAction a; std::string error;
    check(parse({"CREATE_SCENE","Demo"},a,error,true) && a.name=="Demo",
          "parse scene creation only when explicitly allowed");
    check(!parse({"CREATE_SCENE","Demo"},a,error,false),
          "reject scene creation outside the first action");
    check(parse({"CREATE_ENTITY","Player"},a,error) && a.name=="Player",
          "parse entity creation");
    check(parse({"CREATE_TERRAIN","WorldTerrain","65","65","1","1337","4","0.08","4","10","2","-5"},a,error) &&
          a.terrainWidth==65 && a.terrainDepth==65 && a.terrainSeed==1337 &&
          a.position==glm::vec3(10,2,-5), "parse bounded procedural terrain generation");
    check(!parse({"CREATE_TERRAIN","WorldTerrain","1025","1025","1","1","4","0.08","4","0","0","0"},a,error),
          "reject terrain dimensions above the sample budget");
    check(!parse({"CREATE_TERRAIN","WorldTerrain","65","65","0","1","4","0.08","4","0","0","0"},a,error),
          "reject invalid terrain cell size");
    check(parse({"SET_TRANSFORM","Player","1","2","3","","","","1","1","1"},a,error) &&
          a.hasPosition && a.hasScale && !a.hasRotation && a.position.y==2.0f,
          "parse partial transforms and preserve omitted components");
    check(parse({"SET_TRANSFORM","OakTree","4","0.2","-3","","","","1","1","1","WorldTerrain"},a,error) &&
          a.terrainTarget=="WorldTerrain" && a.position.y==0.2f,
          "parse explicit terrain-aware placement with vertical clearance");
    check(!parse({"SET_TRANSFORM","OakTree","","","","","","","1","1","1","WorldTerrain"},a,error),
          "reject terrain snapping without an explicit position");
    check(parse({"SET_TRANSFORM","House","4","0","-3","","","","1","1","1","WorldTerrain",
                       "3","2","18","0.75"},a,error) &&
          a.hasTerrainFootprint && a.terrainFootprintHalfWidth==3.0f &&
          a.terrainFootprintHalfDepth==2.0f && a.terrainMaxSlopeDegrees==18.0f &&
          a.terrainMaxHeightVariation==0.75f,
          "parse terrain footprint and construction slope limits");
    check(parse({"SET_TRANSFORM","House","4","0","-3","","","","1","1","1","WorldTerrain",
                       "3","2","18","0.75","AUTO","5","1","0.25","128"},a,error) &&
          a.hasTerrainFootprint && a.autoTerrainPlacement &&
          a.placementSearchRadius==5.0f && a.placementGridSpacing==1.0f &&
          a.placementClearance==0.25f && a.placementCandidateBudget==128,
          "parse explicit opt-in deterministic auto-placement settings");
    check(!parse({"SET_TRANSFORM","House","4","0","-3","","","","1","1","1","WorldTerrain",
                        "3","2","18","0.75","AUTO","5","0","0.25","128"},a,error),
          "reject invalid auto-placement grid spacing");
    check(!parse({"SET_TRANSFORM","House","4","0","-3","","","","1","1","1","WorldTerrain",
                        "3","2","18","0.75","AUTO","5","1","0.25","5000"},a,error),
          "reject auto-placement candidate budgets above the safety limit");
    check(!parse({"SET_TRANSFORM","House","4","0","-3","","","","1","1","1","WorldTerrain",
                        "3","2","90","0.75"},a,error),
          "reject construction slope limits above 89 degrees");
    check(!parse({"SET_TRANSFORM","House","4","0","-3","","","","1","1","1","WorldTerrain",
                        "3","2","18","-0.1"},a,error),
          "reject negative construction height variation");
    check(!parse({"SET_TRANSFORM","Player","","","","","","","","",""},a,error),
          "reject an empty transform");
    check(!parse({"SET_TRANSFORM","Player","1","2","3","","","","0","1","1"},a,error),
          "reject non-positive transform scale");
    check(parse({"SET_MATERIAL","Player","0.2","0.3","0.4","0.5","0.6"},a,error) &&
          a.metallic==0.6f, "parse bounded material values");
    check(!parse({"SET_MATERIAL","Player","2","0","0","0.5","0"},a,error),
          "reject out-of-range material values");
    check(parse({"SET_PHYSICS","Player","10","0.2","1","0","0.5","1","2"},a,error) &&
          a.physicsUseGravity && !a.physicsIsStatic && a.physicsHalfExtents.z==2.0f,
          "parse physics properties and boolean flags");
    check(!parse({"SET_PHYSICS","Player","10","0.2","yes","0","0.5","1","2"},a,error),
          "reject malformed physics flags");
    check(parse({"SET_CAMERA","Camera","70","0.1","500","1"},a,error) &&
          a.primaryCamera && a.fovDegrees==70.0f, "parse camera settings");
    check(!parse({"SET_CAMERA","Camera","180","0.1","500","1"},a,error),
          "reject invalid camera field of view");
    check(parse({"SET_HEALTH","Player","75","100"},a,error) &&
          a.healthCurrent==75.0f && a.healthMaximum==100.0f,
          "parse health component values");
    check(!parse({"SET_HEALTH","Player","101","100"},a,error),
          "reject current health above maximum");
    check(!parse({"SET_HEALTH","Player","10","0"},a,error),
          "reject non-positive maximum health");
    check(!parse({"SET_HEALTH","Player","-1","100"},a,error),
          "reject negative current health");
    check(parse({"SET_DIRECTIONAL_LIGHT","Sun","1","0.9","0.8","2"},a,error) &&
          a.lightIntensity==2.0f, "parse directional light settings");
    check(!parse({"SET_DIRECTIONAL_LIGHT","Sun","1","2","0.8","2"},a,error),
          "reject invalid directional light color");
    check(parse({"SET_INTERACTABLE","Chest","1","2.5","Open chest"},a,error) &&
          a.interactableEnabled && a.interactablePrompt=="Open chest" &&
          a.interactableMaxDistance==2.5f, "parse interactable component settings");
    check(!parse({"SET_INTERACTABLE","Chest","1","0","Open chest"},a,error),
          "reject zero interaction distance");
    check(!parse({"SET_INTERACTABLE","Chest","yes","2.5","Open chest"},a,error),
          "reject malformed interactable enabled flag");
    check(!parse({"SET_INTERACTABLE","Chest","1","2.5","   "},a,error),
          "reject blank interaction prompt");
    check(parse({"SET_MESH","Player","Models/player.obj"},a,error) &&
          a.scriptPath=="Models/player.obj", "parse relative OBJ asset path");
    check(!parse({"SET_MESH","Player","../player.obj"},a,error),
          "reject OBJ traversal path");
    check(!parse({"SET_MESH","Player","C:\\player.obj"},a,error),
          "reject absolute OBJ path");
    check(parse({"ATTACH_LUA_SCRIPT","Player","Scripts/player.lua"},a,error),
          "parse Lua script attachment path");
    check(parse({"UPDATE_LUA_SCRIPT","Player","Scripts/player.lua"},a,error),
          "parse Lua script update path");
    check(!parse({"ATTACH_LUA_SCRIPT","Player","../player.lua"},a,error),
          "reject Lua traversal path");
    check(!parse({"CREATE_ENTITY","Player","extra"},a,error),
          "reject extra action fields");
    if (failures) return 1;
    std::cout << "All approved-plan action parser tests passed.\n";
    return 0;
}
