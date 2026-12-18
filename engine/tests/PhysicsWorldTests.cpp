#include "aige/physics/PhysicsWorld.hpp"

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
bool near(float a, float b, float epsilon = 0.001f) {
    return std::fabs(a - b) <= epsilon;
}
}

int main() {
    aige::Scene scene;
    aige::PhysicsWorld world;
    const auto falling = scene.createEntity("Falling");
    check(world.addBoxBody(falling), "register a dynamic box body");
    check(!world.addBoxBody(falling), "reject duplicate physics body");

    const auto shapeExclusive = scene.createEntity("Exclusive Collider Shape");
    aige::RampCollider exclusiveRamp;
    aige::RigidBody exclusiveStatic;
    exclusiveStatic.isStatic = true;
    exclusiveStatic.useGravity = false;
    aige::PhysicsWorld shapeWorld;
    check(shapeWorld.addRampBody(shapeExclusive, exclusiveRamp, exclusiveStatic),
          "register ramp collider for shape exclusivity test");
    check(!shapeWorld.addBoxBody(shapeExclusive),
          "reject box collider when entity already has a ramp collider");
    check(shapeWorld.removeBody(shapeExclusive) &&
          shapeWorld.addBoxBody(shapeExclusive),
          "allow box collider after removing ramp collider");
    check(!shapeWorld.addRampBody(shapeExclusive, exclusiveRamp, exclusiveStatic),
          "reject ramp collider when entity already has a box collider");
    check(!world.addBoxBody(aige::InvalidEntity), "reject invalid entity ID");
    aige::BoxCollider invalidCollider;
    invalidCollider.halfExtents.x = 0.0f;
    check(!world.addBoxBody(100, invalidCollider), "reject zero-sized collider");

    const float startY = scene.transform(falling)->value.position.y;
    const auto steps = world.step(scene, 1.0f / 30.0f);
    check(steps == 2, "fixed timestep runs the expected number of substeps");
    check(scene.transform(falling)->value.position.y < startY,
          "gravity moves dynamic body downward");
    check(world.rigidBody(falling) &&
          world.rigidBody(falling)->velocity.y < 0.0f,
          "gravity updates rigid body velocity");

    const auto floor = scene.createEntity("Floor");
    scene.transform(floor)->value.position.y = -1.0f;
    aige::RigidBody staticBody;
    staticBody.isStatic = true;
    staticBody.useGravity = false;
    check(world.addBoxBody(floor, {{5.0f, 0.5f, 5.0f}}, staticBody),
          "register static floor collider");

    scene.transform(falling)->value.position = {0.0f, 0.2f, 0.0f};
    world.rigidBody(falling)->velocity = {0.0f, -2.0f, 0.0f};
    for (int i = 0; i < 12; ++i) world.step(scene, 1.0f / 60.0f);
    check(scene.transform(falling)->value.position.y >= -0.001f,
          "box collision prevents dynamic body passing through floor");
    check(world.rigidBody(falling)->velocity.y >= -0.001f,
          "inelastic floor collision removes downward velocity");

    check(world.isGrounded(scene, falling),
          "grounded query detects a supporting floor beneath the player");
    const float groundedY = scene.transform(falling)->value.position.y;
    check(world.jump(scene, falling, 5.0f),
          "grounded player can jump with an upward speed");
    check(!world.jump(scene, falling, 5.0f),
          "player cannot trigger a second jump before leaving the ground");
    check(world.rigidBody(falling)->velocity.y > 4.9f,
          "jump applies the configured upward velocity");
    world.step(scene, 1.0f / 60.0f);
    check(scene.transform(falling)->value.position.y > groundedY,
          "jump moves the player upward on the next physics step");
    check(!world.isGrounded(scene, falling),
          "grounded query becomes false after the player leaves the floor");

    aige::Scene characterScene;
    aige::PhysicsWorld characterWorld({0.0f, 0.0f, 0.0f});
    const auto character = characterScene.createEntity("Character");
    const auto wall = characterScene.createEntity("Wall");
    characterScene.transform(wall)->value.position = {2.0f, 0.0f, 0.0f};
    aige::RigidBody characterBody;
    characterBody.useGravity = false;
    aige::RigidBody wallBody;
    wallBody.isStatic = true;
    wallBody.useGravity = false;
    check(characterWorld.addBoxBody(character, {{0.5f, 0.5f, 0.5f}}, characterBody) &&
          characterWorld.addBoxBody(wall, {{0.5f, 2.0f, 2.0f}}, wallBody),
          "register character and wall for collision-aware movement");
    check(characterWorld.moveCharacter(characterScene, character, {10.0f, 0.0f, 0.0f}),
          "accept finite horizontal character movement");
    check(characterScene.transform(character)->value.position.x < 1.001f &&
          characterScene.transform(character)->value.position.x > 0.99f,
          "character movement stops at a wall without tunneling");
    check(characterWorld.moveCharacter(characterScene, character, {0.0f, 0.0f, 3.0f}) &&
          near(characterScene.transform(character)->value.position.z, 3.0f),
          "character can slide along a wall on the unobstructed axis");
    check(!characterWorld.moveCharacter(characterScene, character,
          {std::numeric_limits<float>::infinity(), 0.0f, 0.0f}),
          "reject non-finite character movement");
    
    // Regression: horizontal input must not push an airborne character
    // farther through a wall after a previous physics contact left overlap.
    aige::Scene airborneWallScene;
    aige::PhysicsWorld airborneWallWorld({0.0f, 0.0f, 0.0f});
    const auto airbornePlayer = airborneWallScene.createEntity("Airborne Player");
    const auto airborneWall = airborneWallScene.createEntity("Airborne Wall");
    airborneWallScene.transform(airbornePlayer)->value.position = {0.8f, 0.8f, 0.0f};
    airborneWallScene.transform(airborneWall)->value.position = {1.0f, 0.0f, 0.0f};
    aige::RigidBody airbornePlayerBody;
    airbornePlayerBody.useGravity = false;
    aige::RigidBody airborneWallBody;
    airborneWallBody.isStatic = true;
    airborneWallBody.useGravity = false;
    check(airborneWallWorld.addBoxBody(airbornePlayer, {{0.5f, 0.5f, 0.5f}}, airbornePlayerBody) &&
          airborneWallWorld.addBoxBody(airborneWall, {{0.5f, 2.0f, 2.0f}}, airborneWallBody),
          "register airborne character and wall regression scene");
    check(airborneWallWorld.moveCharacter(airborneWallScene, airbornePlayer,
          {0.25f, 0.0f, 0.0f}),
          "accept horizontal movement attempt from an existing wall overlap");
    check(airborneWallScene.transform(airbornePlayer)->value.position.x <= 0.001f,
          "resolve existing wall overlap without allowing movement through it");

    // A grounded character can climb a low box step, but not a taller wall.
    aige::Scene stepScene;
    aige::PhysicsWorld stepWorld({0.0f, -9.81f, 0.0f});
    const auto stepPlayer = stepScene.createEntity("Step Player");
    const auto stepFloor = stepScene.createEntity("Step Floor");
    const auto lowStep = stepScene.createEntity("Low Step");
    stepScene.transform(stepPlayer)->value.position = {0.0f, 0.5f, 0.0f};
    stepScene.transform(stepFloor)->value.position = {0.0f, -0.5f, 0.0f};
    stepScene.transform(lowStep)->value.position = {1.0f, 0.15f, 0.0f};
    aige::RigidBody stepPlayerBody;
    stepPlayerBody.useGravity = false;
    aige::RigidBody stepStaticBody;
    stepStaticBody.isStatic = true;
    stepStaticBody.useGravity = false;
    check(stepWorld.addBoxBody(stepPlayer, {{0.5f, 0.5f, 0.5f}}, stepPlayerBody) &&
          stepWorld.addBoxBody(stepFloor, {{5.0f, 0.5f, 5.0f}}, stepStaticBody) &&
          stepWorld.addBoxBody(lowStep, {{0.5f, 0.15f, 0.5f}}, stepStaticBody),
          "create grounded character and low step test scene");
    check(stepWorld.isGrounded(stepScene, stepPlayer),
          "step test character starts grounded");
    check(stepWorld.moveCharacter(stepScene, stepPlayer, {1.0f, 0.0f, 0.0f}, 0.35f),
          "accept movement toward a climbable step");
    check(stepScene.transform(stepPlayer)->value.position.y > 0.79f &&
          stepScene.transform(stepPlayer)->value.position.x > 0.49f,
          "character climbs a low step without getting stuck");

    // Heightfield terrain is a walkable static surface for characters.
    aige::Scene terrainScene;
    aige::PhysicsWorld terrainWorld({0.0f, -9.81f, 0.0f});
    const auto terrainPlayer = terrainScene.createEntity("Terrain Player");
    const auto terrainEntity = terrainScene.createEntity("Heightfield Terrain");
    aige::TerrainComponent terrain;
    terrain.width = 3;
    terrain.depth = 3;
    terrain.cellSize = 1.0f;
    terrain.origin = {-1.0f, -1.0f};
    terrain.samples = {0.0f, 0.5f, 1.0f,
                       0.0f, 0.5f, 1.0f,
                       0.0f, 0.5f, 1.0f};
    check(terrainScene.setTerrain(terrainEntity, terrain),
          "attach sloped heightfield terrain to scene");
    terrainScene.transform(terrainPlayer)->value.position = {-0.5f, 0.75f, 0.0f};
    aige::RigidBody terrainPlayerBody;
    terrainPlayerBody.useGravity = false;
    check(terrainWorld.addBoxBody(terrainPlayer, {{0.25f, 0.5f, 0.25f}},
                                  terrainPlayerBody),
          "register character above heightfield terrain");
    check(terrainWorld.isGrounded(terrainScene, terrainPlayer, 0.08f),
          "grounded query recognizes heightfield surface");
    check(terrainWorld.jump(terrainScene, terrainPlayer, 4.0f),
          "character can jump from heightfield terrain");
    terrainWorld.rigidBody(terrainPlayer)->velocity.y = 0.0f;
    terrainScene.transform(terrainPlayer)->value.position.y = 0.75f;
    check(terrainWorld.moveCharacter(terrainScene, terrainPlayer,
                                     {0.5f, 0.0f, 0.0f}, 0.6f),
          "character can traverse uphill over heightfield");
    check(near(terrainScene.transform(terrainPlayer)->value.position.y, 1.0f, 0.01f),
          "character height follows the sampled terrain slope");
    check(terrainWorld.moveCharacter(terrainScene, terrainPlayer,
                                     {0.5f, 0.0f, 0.0f}, 0.6f),
          "character can continue over the terrain crest");
    check(near(terrainScene.transform(terrainPlayer)->value.position.y, 1.25f, 0.01f),
          "character follows terrain elevation at the next sample");

    aige::Scene fallingTerrainScene;
    aige::PhysicsWorld fallingTerrainWorld({0.0f, -9.81f, 0.0f});
    const auto fallingTerrainPlayer = fallingTerrainScene.createEntity("Falling Terrain Player");
    const auto flatTerrainEntity = fallingTerrainScene.createEntity("Flat Heightfield");
    aige::TerrainComponent flatTerrain;
    flatTerrain.width = 2;
    flatTerrain.depth = 2;
    flatTerrain.samples = {1.0f, 1.0f, 1.0f, 1.0f};
    check(fallingTerrainScene.setTerrain(flatTerrainEntity, flatTerrain),
          "attach flat heightfield for falling-body test");
    fallingTerrainScene.transform(fallingTerrainPlayer)->value.position = {0.5f, 3.0f, 0.5f};
    aige::RigidBody fallingTerrainBody;
    check(fallingTerrainWorld.addBoxBody(fallingTerrainPlayer, {{0.25f, 0.5f, 0.25f}},
                                         fallingTerrainBody),
          "register falling body above terrain");
    for (int i = 0; i < 90; ++i)
        fallingTerrainWorld.step(fallingTerrainScene, 1.0f / 60.0f);
    check(near(fallingTerrainScene.transform(fallingTerrainPlayer)->value.position.y, 1.5f, 0.02f),
          "gravity lands dynamic body on heightfield without tunneling");
    check(near(fallingTerrainWorld.rigidBody(fallingTerrainPlayer)->velocity.y, 0.0f),
          "heightfield landing cancels downward velocity");

    aige::Scene ceilingScene;
    aige::PhysicsWorld ceilingWorld({0.0f, 0.0f, 0.0f});
    const auto ceilingPlayer = ceilingScene.createEntity("Ceiling Player");
    const auto ceilingFloor = ceilingScene.createEntity("Ceiling Floor");
    const auto ceilingStep = ceilingScene.createEntity("Ceiling Step");
    const auto ceiling = ceilingScene.createEntity("Low Ceiling");
    ceilingScene.transform(ceilingPlayer)->value.position = {0.0f, 0.5f, 0.0f};
    ceilingScene.transform(ceilingFloor)->value.position = {0.0f, -0.5f, 0.0f};
    ceilingScene.transform(ceilingStep)->value.position = {1.0f, 0.15f, 0.0f};
    ceilingScene.transform(ceiling)->value.position = {0.0f, 1.2f, 0.0f};
    aige::RigidBody ceilingPlayerBody;
    ceilingPlayerBody.useGravity = false;
    aige::RigidBody ceilingStaticBody;
    ceilingStaticBody.isStatic = true;
    ceilingStaticBody.useGravity = false;
    check(ceilingWorld.addBoxBody(ceilingPlayer, {{0.5f, 0.5f, 0.5f}}, ceilingPlayerBody) &&
          ceilingWorld.addBoxBody(ceilingFloor, {{5.0f, 0.5f, 5.0f}}, ceilingStaticBody) &&
          ceilingWorld.addBoxBody(ceilingStep, {{0.5f, 0.15f, 0.5f}}, ceilingStaticBody) &&
          ceilingWorld.addBoxBody(ceiling, {{2.0f, 0.2f, 2.0f}}, ceilingStaticBody),
          "create low-ceiling step test scene");
    check(ceilingWorld.moveCharacter(ceilingScene, ceilingPlayer, {1.0f, 0.0f, 0.0f}, 0.35f),
          "allow movement attempt beneath a low ceiling");
    check(ceilingScene.transform(ceilingPlayer)->value.position.y < 0.51f &&
          ceilingScene.transform(ceilingPlayer)->value.position.x < 0.501f,
          "do not step upward into a low ceiling");

    // Static wedge support and character movement along an inclined surface.
    aige::Scene rampScene;
    aige::PhysicsWorld rampWorld({0.0f, -9.81f, 0.0f});
    const auto rampPlayer = rampScene.createEntity("Ramp Player");
    const auto rampFloor = rampScene.createEntity("Ramp Floor");
    const auto rampEntity = rampScene.createEntity("Ramp");
    rampScene.transform(rampPlayer)->value.position = {-1.8f, 0.5f, 0.0f};
    rampScene.transform(rampFloor)->value.position = {0.0f, -0.5f, 0.0f};
    rampScene.transform(rampEntity)->value.position = {0.0f, 0.5f, 0.0f};
    aige::RigidBody rampPlayerBody;
    rampPlayerBody.useGravity = false;
    aige::RigidBody rampStaticBody;
    rampStaticBody.isStatic = true;
    rampStaticBody.useGravity = false;
    aige::RampCollider rampShape;
    rampShape.halfExtents = {2.0f, 0.5f, 1.0f};
    check(rampWorld.addBoxBody(rampPlayer, {{0.5f, 0.5f, 0.5f}}, rampPlayerBody) &&
          rampWorld.addBoxBody(rampFloor, {{5.0f, 0.5f, 5.0f}}, rampStaticBody) &&
          rampWorld.addRampBody(rampEntity, rampShape, rampStaticBody),
          "register player, floor and static ramp collider");
    check(rampWorld.isGrounded(rampScene, rampPlayer, 0.08f),
          "grounded query recognizes the ramp surface");
    check(rampWorld.moveCharacter(rampScene, rampPlayer, {0.5f, 0.0f, 0.0f}),
          "accept character movement onto the ramp");
    check(rampScene.transform(rampPlayer)->value.position.y > 0.60f &&
          rampScene.transform(rampPlayer)->value.position.y < 0.70f,
          "character rises with the ramp surface");
    check(rampWorld.isGrounded(rampScene, rampPlayer, 0.08f),
          "character remains grounded while traversing the ramp");
    check(rampWorld.moveCharacter(rampScene, rampPlayer, {1.0f, 0.0f, 0.0f}),
          "continue moving uphill along the ramp");
    check(rampScene.transform(rampPlayer)->value.position.y > 0.85f,
          "ramp height increases consistently along its incline");
    check(rampWorld.removeBody(rampEntity) && !rampWorld.hasBody(rampEntity),
          "remove ramp collider from physics world");

    aige::Scene zRampScene;
    aige::PhysicsWorld zRampWorld({0.0f, -9.81f, 0.0f});
    const auto zPlayer = zRampScene.createEntity("Z Ramp Player");
    const auto zRamp = zRampScene.createEntity("Z Ramp");
    zRampScene.transform(zPlayer)->value.position = {0.0f, 0.5f, -1.8f};
    zRampScene.transform(zRamp)->value.position = {0.0f, 0.5f, 0.0f};
    aige::RampCollider zRampShape;
    zRampShape.halfExtents = {1.0f, 0.5f, 2.0f};
    zRampShape.riseAxis = aige::RampAxis::Z;
    zRampShape.risesTowardPositive = true;
    check(zRampWorld.addBoxBody(zPlayer, {{0.5f, 0.5f, 0.5f}}, rampPlayerBody) &&
          zRampWorld.addRampBody(zRamp, zRampShape, rampStaticBody),
          "register ramp rising along positive Z");
    check(zRampWorld.isGrounded(zRampScene, zPlayer, 0.08f),
          "grounded detection supports ramps along Z");
    check(zRampWorld.moveCharacter(zRampScene, zPlayer, {0.0f, 0.0f, 0.5f}),
          "move character along Z-oriented ramp");
    check(zRampScene.transform(zPlayer)->value.position.y > 0.60f &&
          zRampScene.transform(zPlayer)->value.position.y < 0.70f,
          "Z-oriented ramp raises the character along its slope");


    // Reverse-direction ramp traversal must descend with the surface rather
    // than keeping the character at the previous height.
    aige::Scene descendingRampScene;
    aige::PhysicsWorld descendingRampWorld({0.0f, -9.81f, 0.0f});
    const auto descendingPlayer = descendingRampScene.createEntity("Descending Ramp Player");
    const auto descendingRamp = descendingRampScene.createEntity("Descending Ramp");
    descendingRampScene.transform(descendingPlayer)->value.position = {-1.8f, 1.45f, 0.0f};
    descendingRampScene.transform(descendingRamp)->value.position = {0.0f, 0.5f, 0.0f};
    aige::RampCollider descendingRampShape;
    descendingRampShape.halfExtents = {2.0f, 0.5f, 1.0f};
    descendingRampShape.riseAxis = aige::RampAxis::X;
    descendingRampShape.risesTowardPositive = false;
    check(descendingRampWorld.addBoxBody(descendingPlayer, {{0.5f, 0.5f, 0.5f}}, rampPlayerBody) &&
          descendingRampWorld.addRampBody(descendingRamp, descendingRampShape, rampStaticBody),
          "register ramp descending toward positive X");
    check(descendingRampWorld.isGrounded(descendingRampScene, descendingPlayer, 0.08f),
          "grounded detection supports reverse-direction ramp");
    const float descendingStartY = descendingRampScene.transform(descendingPlayer)->value.position.y;
    check(descendingRampWorld.moveCharacter(descendingRampScene, descendingPlayer, {0.5f, 0.0f, 0.0f}),
          "move character down a reverse-direction ramp");
    check(descendingRampScene.transform(descendingPlayer)->value.position.y < descendingStartY,
          "character descends when moving down the ramp");

    aige::Scene tallStepScene;
    aige::PhysicsWorld tallStepWorld({0.0f, 0.0f, 0.0f});
    const auto tallStepPlayer = tallStepScene.createEntity("Tall Step Player");
    const auto tallObstacle = tallStepScene.createEntity("Tall Obstacle");
    tallStepScene.transform(tallStepPlayer)->value.position = {0.0f, 0.5f, 0.0f};
    tallStepScene.transform(tallObstacle)->value.position = {1.0f, 0.75f, 0.0f};
    check(tallStepWorld.addBoxBody(tallStepPlayer, {{0.5f, 0.5f, 0.5f}}, stepPlayerBody) &&
          tallStepWorld.addBoxBody(tallObstacle, {{0.5f, 0.75f, 0.5f}}, stepStaticBody),
          "register character and obstacle taller than the step limit");
    check(tallStepWorld.moveCharacter(tallStepScene, tallStepPlayer, {1.0f, 0.0f, 0.0f}, 0.35f),
          "accept movement attempt toward an obstacle above step limit");
    check(tallStepScene.transform(tallStepPlayer)->value.position.x < 0.501f &&
          near(tallStepScene.transform(tallStepPlayer)->value.position.y, 0.5f),
          "character cannot climb an obstacle taller than the configured step limit");

    const auto beforeInvalid = scene.transform(falling)->value.position;
    check(world.step(scene, std::numeric_limits<float>::quiet_NaN()) == 0,
          "ignore non-finite frame delta");
    check(world.step(scene, -1.0f) == 0, "ignore negative frame delta");
    check(near(scene.transform(falling)->value.position.y, beforeInvalid.y),
          "invalid frame delta does not move bodies");

    scene.destroyEntity(falling);
    const auto orphanFloorStep = world.step(scene, 1.0f / 60.0f);
    check(orphanFloorStep == 1, "world safely skips entities removed from scene");
    check(world.removeBody(floor) && !world.hasBody(floor),
          "remove physics body");
    check(!world.removeBody(floor), "removing missing body reports failure");

    aige::PhysicsWorld cappedWorld;
    const auto cappedEntity = scene.createEntity("Capped");
    check(cappedWorld.addBoxBody(cappedEntity), "register body for catch-up cap");
    check(cappedWorld.step(scene, 10.0f) <= 8,
          "cap catch-up work after a long frame");
    check(near(cappedWorld.fixedTimeStep(), 1.0f / 60.0f),
          "default simulation rate is 60 Hz");

    aige::Scene pairScene;
    aige::PhysicsWorld pairWorld({0.0f, 0.0f, 0.0f});
    const auto left = pairScene.createEntity("Left");
    const auto right = pairScene.createEntity("Right");
    pairScene.transform(left)->value.position.x = -0.375f;
    pairScene.transform(right)->value.position.x = 0.375f;
    aige::RigidBody leftBody;
    leftBody.useGravity = false;
    leftBody.velocity = {1.0f, 0.0f, 0.0f};
    aige::RigidBody rightBody;
    rightBody.useGravity = false;
    rightBody.velocity = {-1.0f, 0.0f, 0.0f};
    check(pairWorld.addBoxBody(left, {}, leftBody) &&
          pairWorld.addBoxBody(right, {}, rightBody),
          "register two dynamic bodies for collision response");
    pairWorld.step(pairScene, 1.0f / 60.0f);
    check(pairScene.transform(left)->value.position.x <
          pairScene.transform(right)->value.position.x - 0.999f,
          "dynamic bodies are separated after overlap");
    check(near(pairWorld.rigidBody(left)->velocity.x, 0.0f) &&
          near(pairWorld.rigidBody(right)->velocity.x, 0.0f),
          "inelastic dynamic collision conserves center-of-mass momentum");
    check(pairWorld.stats().broadphaseCandidates == 1 &&
          pairWorld.stats().narrowphaseTests == 1 &&
          pairWorld.stats().contactsResolved == 1,
          "physics statistics count the overlapping collision pair");

    aige::Scene bounceScene;
    aige::PhysicsWorld bounceWorld({0.0f, 0.0f, 0.0f});
    const auto bouncingLeft = bounceScene.createEntity("BouncingLeft");
    const auto bouncingRight = bounceScene.createEntity("BouncingRight");
    bounceScene.transform(bouncingLeft)->value.position.x = -0.375f;
    bounceScene.transform(bouncingRight)->value.position.x = 0.375f;
    leftBody.restitution = 1.0f;
    rightBody.restitution = 1.0f;
    check(bounceWorld.addBoxBody(bouncingLeft, {}, leftBody) &&
          bounceWorld.addBoxBody(bouncingRight, {}, rightBody),
          "register elastic collision bodies");
    bounceWorld.step(bounceScene, 1.0f / 60.0f);
    check(bounceWorld.rigidBody(bouncingLeft)->velocity.x < -0.99f &&
          bounceWorld.rigidBody(bouncingRight)->velocity.x > 0.99f,
          "restitution produces an elastic bounce");

    // A sparse scene should only produce a small number of X-overlapping pairs.
    aige::Scene sparseScene;
    aige::PhysicsWorld sparseWorld({0.0f, 0.0f, 0.0f});
    aige::RigidBody stationaryBody;
    stationaryBody.useGravity = false;
    constexpr std::size_t sparseBodyCount = 300;
    for (std::size_t i = 0; i < sparseBodyCount; ++i) {
        const auto entity = sparseScene.createEntity("SparseBody");
        sparseScene.transform(entity)->value.position.x = static_cast<float>(i) * 3.0f;
        check(sparseWorld.addBoxBody(entity, {}, stationaryBody),
              "register sparse-scene body");
    }
    check(sparseWorld.step(sparseScene, 1.0f / 60.0f) == 1,
          "simulate sparse scene with many bodies");
    const std::size_t allPairs = sparseBodyCount * (sparseBodyCount - 1) / 2;
    check(sparseWorld.stats().broadphaseCandidates < allPairs / 100,
          "sweep broadphase prunes almost all pairs in a sparse scene");
    check(sparseWorld.stats().narrowphaseTests == 0 &&
          sparseWorld.stats().contactsResolved == 0,
          "separated sparse bodies perform no narrowphase tests or contacts");

    // A chain of overlapping boxes needs multiple solver passes to settle.
    aige::Scene chainScene;
    aige::PhysicsWorld chainWorld({0.0f, 0.0f, 0.0f});
    aige::RigidBody chainBody;
    chainBody.useGravity = false;
    const auto chainA = chainScene.createEntity("ChainA");
    const auto chainB = chainScene.createEntity("ChainB");
    const auto chainC = chainScene.createEntity("ChainC");
    chainScene.transform(chainA)->value.position.x = -0.75f;
    chainScene.transform(chainB)->value.position.x = 0.0f;
    chainScene.transform(chainC)->value.position.x = 0.75f;
    check(chainWorld.addBoxBody(chainA, {}, chainBody) &&
          chainWorld.addBoxBody(chainB, {}, chainBody) &&
          chainWorld.addBoxBody(chainC, {}, chainBody),
          "register three overlapping bodies in a collision chain");
    chainWorld.step(chainScene, 1.0f / 60.0f);
    const float gapAB = chainScene.transform(chainB)->value.position.x -
                        chainScene.transform(chainA)->value.position.x;
    const float gapBC = chainScene.transform(chainC)->value.position.x -
                        chainScene.transform(chainB)->value.position.x;
    check(gapAB >= 0.99f && gapBC >= 0.99f,
          "iterative solver separates a chain of simultaneous contacts");
    check(chainWorld.stats().contactsResolved >= 2,
          "iterative solver records multiple contact-resolution passes");

    return failures == 0 ? 0 : 1;
}
