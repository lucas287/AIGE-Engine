#include "aige/ai/ApprovedPlanExecutor.hpp"

#include <iostream>
#include <string>
#include <vector>

namespace {
int failures = 0;
void check(bool ok, const char* label) {
    if (ok) std::cout << "[PASS] " << label << '\n';
    else { std::cerr << "[FAIL] " << label << '\n'; ++failures; }
}
aige::ApprovedPlanAction action(const std::string& type, const std::string& target = {}) {
    aige::ApprovedPlanAction a; a.type=type; a.target=target; return a;
}
}
int main() {
    using namespace aige;
    Scene scene;
    const EntityId camera = scene.createEntity("Main Camera");
    CameraComponent oldCamera; oldCamera.primary=true;
    scene.setCamera(camera,oldCamera);
    const EntityId player = scene.createEntity("Player");
    SceneSnapshot before; EntityId last=InvalidEntity; std::string error;

    std::vector<ApprovedPlanAction> actions;
    auto create=action("CREATE_ENTITY"); create.name="Generated Player"; actions.push_back(create);
    auto transform=action("SET_TRANSFORM","Generated Player");
    transform.hasPosition=true; transform.position=glm::vec3(3,4,5);
    transform.hasScale=true; transform.scale=glm::vec3(2); actions.push_back(transform);
    auto mesh=action("SET_MESH","Generated Player"); mesh.scriptPath="Models/player.obj"; actions.push_back(mesh);
    auto material=action("SET_MATERIAL","Generated Player");
    material.baseColor=glm::vec3(0.1f,0.2f,0.3f); material.roughness=0.4f; material.metallic=0.7f;
    actions.push_back(material);
    auto physics=action("SET_PHYSICS","Generated Player");
    physics.physicsMass=5; physics.physicsUseGravity=true; physics.physicsIsStatic=false;
    physics.physicsHalfExtents=glm::vec3(0.6f); actions.push_back(physics);
    auto cameraAction=action("SET_CAMERA","Generated Player");
    cameraAction.primaryCamera=true; cameraAction.fovDegrees=75; actions.push_back(cameraAction);
    auto light=action("SET_DIRECTIONAL_LIGHT","Generated Player");
    light.lightColor=glm::vec3(0.8f,0.9f,1.0f); light.lightIntensity=2.5f; actions.push_back(light);
    auto script=action("ATTACH_LUA_SCRIPT","Generated Player"); script.scriptPath="Scripts/player.lua"; actions.push_back(script);

    check(applyApprovedPlanActions(scene,actions,before,last,error),
          "apply a complete validated entity component batch");
    check(last!=InvalidEntity && scene.exists(last) && scene.name(last)->value=="Generated Player",
          "return the id of the last created entity");
    check(scene.transform(last)->value.position==glm::vec3(3,4,5) &&
          scene.transform(last)->value.scale==glm::vec3(2),
          "apply position and scale");
    check(scene.mesh(last) && scene.mesh(last)->assetId=="Models/player.obj",
          "apply mesh reference");
    check(scene.material(last) && scene.material(last)->metallic==0.7f,
          "apply material values");
    check(scene.physics(last) && scene.physics(last)->body.mass==5 &&
          scene.physics(last)->collider.halfExtents==glm::vec3(0.6f),
          "apply physics settings");
    check(scene.camera(last) && scene.camera(last)->primary &&
          scene.camera(camera) && !scene.camera(camera)->primary,
          "enforce a single primary camera");
    check(scene.directionalLight(last) && scene.directionalLight(last)->intensity==2.5f,
          "apply directional light");
    check(scene.script(last) && scene.script(last)->assetPath=="Scripts/player.lua",
          "attach Lua script component");

    const EntityId generatedPlayer = last;
    const auto stable=scene.createSnapshot();
    std::vector<ApprovedPlanAction> missingTarget;
    auto missingCreate=action("CREATE_ENTITY"); missingCreate.name="Should Not Exist";
    missingTarget.push_back(missingCreate);
    missingTarget.push_back(action("SET_TRANSFORM","Missing Target"));
    check(!validateApprovedPlanTargets(scene,missingTarget,error) &&
          error.find("inexistente")!=std::string::npos,
          "preflight missing targets without mutating the scene");

    std::vector<ApprovedPlanAction> invalid;
    auto first=action("CREATE_ENTITY"); first.name="Should Not Exist"; invalid.push_back(first);
    auto invalidMaterial=action("SET_MATERIAL","Should Not Exist");
    invalidMaterial.baseColor=glm::vec3(2.0f,0.2f,0.3f);
    invalid.push_back(invalidMaterial);
    check(!applyApprovedPlanActions(scene,invalid,before,last,error) &&
          error.find("material")!=std::string::npos,
          "reject an invalid component after an earlier mutation");
    bool leakedEntity=false;
    for (const EntityId id : scene.entities()) {
        const NameComponent* entityName=scene.name(id);
        if (entityName && entityName->value=="Should Not Exist") leakedEntity=true;
    }
    check(scene.createSnapshot().entities.size()==stable.entities.size() &&
          scene.exists(generatedPlayer) && !leakedEntity,
          "roll back the entire scene after a mid-batch failure");

    std::vector<ApprovedPlanAction> duplicate;
    auto duplicateCreate=action("CREATE_ENTITY"); duplicateCreate.name="Player"; duplicate.push_back(duplicateCreate);
    check(!applyApprovedPlanActions(scene,duplicate,before,last,error) &&
          error.find("duplicado")!=std::string::npos,
          "reject a duplicate entity name");

    Scene ambiguous;
    ambiguous.createEntity("Twin"); ambiguous.createEntity("Twin");
    std::vector<ApprovedPlanAction> ambiguousTarget{action("SET_TRANSFORM","Twin")};
    check(!applyApprovedPlanActions(ambiguous,ambiguousTarget,before,last,error) &&
          error.find("ambiguo")!=std::string::npos,
          "reject ambiguous pre-existing target names");

    if (failures) return 1;
    std::cout << "All approved-plan executor tests passed.\n";
    return 0;
}
