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
