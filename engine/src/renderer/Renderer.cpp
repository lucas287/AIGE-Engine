
#include "aige/renderer/Renderer.hpp"
#include "aige/platform/Window.hpp"
#include "aige/core/Log.hpp"
#include "aige/scene/Scene.hpp"
#include "aige/assets/ObjLoader.hpp"
#include "aige/assets/ImageLoader.hpp"
#include "aige/renderer/MeshPicking.hpp"
#include "aige/terrain/Heightfield.hpp"
#include "imgui.h"

#include <glad/glad.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <vector>
#include <limits>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <cstdint>
#include <utility>
#include <fstream>
#include <iomanip>

namespace aige {

static Window* activeWindow = nullptr;

static glm::mat4 rotationFromEuler(const glm::vec3& rotation) {
    glm::mat4 result(1.0f);
    result = glm::rotate(result, rotation.z, glm::vec3(0.0f, 0.0f, 1.0f));
    result = glm::rotate(result, rotation.y, glm::vec3(0.0f, 1.0f, 0.0f));
    result = glm::rotate(result, rotation.x, glm::vec3(1.0f, 0.0f, 0.0f));
    return result;
}

static void* getOpenGLProcAddress(const char* name) {
    return activeWindow->glProcAddress(name);
}

static unsigned int compileShader(
    unsigned int type,
    const char* source
) {
    unsigned int shader = glCreateShader(type);

    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    int success = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);

    if (!success) {
        log(LogLevel::Error, "Failed to compile OpenGL shader.");
        glDeleteShader(shader);
        return 0;
    }

    return shader;
}

bool Renderer::initialize(Window& window) {
    activeWindow = &window;

    if (!gladLoadGLLoader(getOpenGLProcAddress)) {
        log(LogLevel::Error, "Could not load OpenGL functions.");
        activeWindow = nullptr;
        return false;
    }

    const char* vertexShaderSource = R"(
        #version 330 core

        layout (location = 0) in vec3 aPosition;
        layout (location = 1) in vec3 aColor;
        layout (location = 2) in vec3 aNormal;
        layout (location = 3) in vec2 aTexcoord;

        uniform mat4 uMVP;
        uniform mat4 uModel;
        uniform mat3 uNormalMatrix;

        out vec3 vertexColor;
        out vec3 vertexNormal;
        out vec3 vertexWorldPosition;
        out vec2 vertexTexcoord;

        void main() {
            vec4 worldPosition = uModel * vec4(aPosition, 1.0);
            gl_Position = uMVP * vec4(aPosition, 1.0);
            vertexColor = aColor;
            vertexNormal = normalize(uNormalMatrix * aNormal);
            vertexWorldPosition = worldPosition.xyz;
            vertexTexcoord = aTexcoord;
        }
    )";

    const char* fragmentShaderSource = R"(
        #version 330 core

        in vec3 vertexColor;
        in vec3 vertexNormal;
        in vec3 vertexWorldPosition;
        in vec2 vertexTexcoord;

        uniform float uSelected;
        uniform int uUseLighting;
        uniform vec3 uViewPosition;
        uniform vec3 uLightDirection;
        uniform vec3 uLightColor;
        uniform float uLightIntensity;
        uniform vec3 uMaterialColor;
        uniform float uRoughness;
        uniform float uMetallic;
        uniform sampler2D uAlbedoTexture;
        uniform int uHasTexture;

        out vec4 FragColor;

        void main() {
            vec3 highlight = vec3(1.0, 0.72, 0.12);
            vec3 textureColor = uHasTexture != 0
                ? texture(uAlbedoTexture, vertexTexcoord).rgb
                : vec3(1.0);
            vec3 materialColor = vertexColor * uMaterialColor * textureColor;
            vec3 baseColor = mix(materialColor, highlight, uSelected * 0.65);
            vec3 normal = normalize(vertexNormal);
            vec3 lightDirection = normalize(uLightDirection);
            float diffuse = max(dot(normal, lightDirection), 0.0);
            vec3 viewDirection = normalize(uViewPosition - vertexWorldPosition);
            vec3 halfwayDirection = normalize(lightDirection + viewDirection);
            float specularPower = mix(96.0, 8.0, uRoughness);
            float specularStrength = mix(0.28, 0.75, uMetallic);
            vec3 specularColor = mix(vec3(1.0), materialColor, uMetallic);
            vec3 specular = specularColor *
                pow(max(dot(normal, halfwayDirection), 0.0), specularPower) * specularStrength;
            vec3 illumination = vec3(0.20) +
                uLightColor * (0.68 * diffuse * uLightIntensity);
            vec3 litColor = baseColor * illumination +
                specular * uLightColor * uLightIntensity;
            FragColor = vec4(uUseLighting != 0 ? litColor : baseColor, 1.0);
        }
    )";

    unsigned int vertexShader =
        compileShader(GL_VERTEX_SHADER, vertexShaderSource);

    if (!vertexShader) {
        activeWindow = nullptr;
        return false;
    }

    unsigned int fragmentShader =
        compileShader(GL_FRAGMENT_SHADER, fragmentShaderSource);

    if (!fragmentShader) {
        glDeleteShader(vertexShader);
        activeWindow = nullptr;
        return false;
    }

    shaderProgram_ = glCreateProgram();

    glAttachShader(shaderProgram_, vertexShader);
    glAttachShader(shaderProgram_, fragmentShader);
    glLinkProgram(shaderProgram_);

    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    int success = 0;
    glGetProgramiv(shaderProgram_, GL_LINK_STATUS, &success);

    if (!success) {
        log(LogLevel::Error, "Failed to link OpenGL shader program.");
        glDeleteProgram(shaderProgram_);
        shaderProgram_ = 0;
        activeWindow = nullptr;
        return false;
    }

    mvpLocation_ = glGetUniformLocation(shaderProgram_, "uMVP");
    selectedLocation_ = glGetUniformLocation(shaderProgram_, "uSelected");
    normalMatrixLocation_ = glGetUniformLocation(shaderProgram_, "uNormalMatrix");
    useLightingLocation_ = glGetUniformLocation(shaderProgram_, "uUseLighting");
    glUseProgram(shaderProgram_);
    glUniform1i(glGetUniformLocation(shaderProgram_, "uAlbedoTexture"), 0);
    glUseProgram(0);

    const float vertices[] = {
        // Posição             // Cor
        -1,-1,-1,              1,0,0,
         1,-1,-1,              0,1,0,
         1, 1,-1,              0,0,1,
        -1, 1,-1,              1,1,0,

        -1,-1, 1,              1,0,1,
         1,-1, 1,              0,1,1,
         1, 1, 1,              1,1,1,
        -1, 1, 1,              1,0.5f,0
    };

    const unsigned int indices[] = {
        0,1,2, 2,3,0,
        4,5,6, 6,7,4,
        0,4,7, 7,3,0,
        1,5,6, 6,2,1,
        3,2,6, 6,7,3,
        0,1,5, 5,4,0
    };

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glGenBuffers(1, &ebo_);

    glBindVertexArray(vao_);

    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(
        GL_ARRAY_BUFFER,
        sizeof(vertices),
        vertices,
        GL_STATIC_DRAW
    );

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
    glBufferData(
        GL_ELEMENT_ARRAY_BUFFER,
        sizeof(indices),
        indices,
        GL_STATIC_DRAW
    );

    glVertexAttribPointer(
        0, 3, GL_FLOAT, GL_FALSE,
        6 * sizeof(float), (void*)0
    );
    glEnableVertexAttribArray(0);

    glVertexAttribPointer(
        1, 3, GL_FLOAT, GL_FALSE,
        6 * sizeof(float),
        (void*)(3 * sizeof(float))
    );
    glEnableVertexAttribArray(1);

    glBindVertexArray(0);

    // Shared triangular-prism mesh used to visualize static ramp colliders.
    std::vector<float> rampVertices;
    rampVertices.reserve(24 * 6);
    const auto addRampTriangle = [&rampVertices](const glm::vec3& a,
                                                  const glm::vec3& b,
                                                  const glm::vec3& c,
                                                  const glm::vec3& color) {
        for (const glm::vec3& p : {a, b, c}) {
            rampVertices.insert(rampVertices.end(),
                {p.x, p.y, p.z, color.r, color.g, color.b});
        }
    };
    const auto addRampQuad = [&addRampTriangle](const glm::vec3& a,
                                                 const glm::vec3& b,
                                                 const glm::vec3& c,
                                                 const glm::vec3& d,
                                                 const glm::vec3& color) {
        addRampTriangle(a, b, c, color);
        addRampTriangle(a, c, d, color);
    };
    const glm::vec3 a(-1.0f, -1.0f, -1.0f);
    const glm::vec3 b( 1.0f, -1.0f, -1.0f);
    const glm::vec3 c( 1.0f,  1.0f, -1.0f);
    const glm::vec3 d(-1.0f, -1.0f,  1.0f);
    const glm::vec3 e( 1.0f, -1.0f,  1.0f);
    const glm::vec3 f( 1.0f,  1.0f,  1.0f);
    addRampQuad(a, b, e, d, {0.18f, 0.48f, 0.58f});
    addRampQuad(b, c, f, e, {0.22f, 0.66f, 0.76f});
    addRampQuad(a, c, f, d, {0.30f, 0.82f, 0.90f});
    addRampTriangle(a, b, c, {0.20f, 0.60f, 0.70f});
    addRampTriangle(d, f, e, {0.20f, 0.60f, 0.70f});
    rampVertexCount_ = static_cast<int>(rampVertices.size() / 6);
    glGenVertexArrays(1, &rampVao_);
    glGenBuffers(1, &rampVbo_);
    glBindVertexArray(rampVao_);
    glBindBuffer(GL_ARRAY_BUFFER, rampVbo_);
    glBufferData(GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(rampVertices.size() * sizeof(float)),
        rampVertices.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float),
                          (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glBindVertexArray(0);

    // Build a simple editor floor grid on the XZ plane.
    std::vector<float> gridVertices;
    gridVertices.reserve(21 * 2 * 2 * 6 * 2);

    const auto addGridVertex = [&gridVertices](float x, float y, float z,
                                               float r, float g, float b) {
        gridVertices.insert(gridVertices.end(), { x, y, z, r, g, b });
    };

    for (int i = -10; i <= 10; ++i) {
        const bool axis = (i == 0);
        const float r = axis ? 0.75f : 0.22f;
        const float g = axis ? 0.28f : 0.25f;
        const float b = axis ? 0.28f : 0.30f;

        addGridVertex(static_cast<float>(i), -1.01f, -10.0f, r, g, b);
        addGridVertex(static_cast<float>(i), -1.01f,  10.0f, r, g, b);
        addGridVertex(-10.0f, -1.01f, static_cast<float>(i), r, g, b);
        addGridVertex( 10.0f, -1.01f, static_cast<float>(i), r, g, b);
    }

    gridVertexCount_ = static_cast<int>(gridVertices.size() / 6);

    glGenVertexArrays(1, &gridVao_);
    glGenBuffers(1, &gridVbo_);
    glBindVertexArray(gridVao_);
    glBindBuffer(GL_ARRAY_BUFFER, gridVbo_);
    glBufferData(
        GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(gridVertices.size() * sizeof(float)),
        gridVertices.data(),
        GL_STATIC_DRAW
    );
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(
        1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float),
        (void*)(3 * sizeof(float))
    );
    glEnableVertexAttribArray(1);
    glBindVertexArray(0);

    // Dynamic line geometry used by the transform gizmo.
    glGenVertexArrays(1, &gizmoVao_);
    glGenBuffers(1, &gizmoVbo_);
    glBindVertexArray(gizmoVao_);
    glBindBuffer(GL_ARRAY_BUFFER, gizmoVbo_);
    glBufferData(GL_ARRAY_BUFFER, 36 * sizeof(float), nullptr, GL_DYNAMIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float),
                          (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glBindVertexArray(0);

    glEnable(GL_DEPTH_TEST);

    initialized_ = true;

    log(LogLevel::Info, "AIGE 3D renderer initialized.");

    return true;
}

void Renderer::focusSelectedEntity(const Scene& scene) {
    const TransformComponent* transform = scene.transform(selectedEntity_);
    if (!transform) return;
    cameraTarget_ = transform->value.position;
    float radius = 1.0f;
    if (const MeshComponent* mesh = scene.mesh(selectedEntity_)) {
        GpuMesh importedMesh;
        if (loadMesh(mesh->assetId, importedMesh)) {
            const glm::vec3 halfExtent = (importedMesh.boundsMax - importedMesh.boundsMin) * 0.5f;
            const float localRadius = glm::length(halfExtent);
            const glm::vec3 scale = glm::abs(transform->value.scale);
            radius = localRadius * glm::max(scale.x, glm::max(scale.y, scale.z));
        }
    }
    cameraDistance_ = glm::clamp(radius * 3.0f, 2.0f, 40.0f);
}

void Renderer::focusScene(const Scene& scene) {
    glm::vec3 boundsMin(std::numeric_limits<float>::max());
    glm::vec3 boundsMax(std::numeric_limits<float>::lowest());
    bool foundRenderable = false;

    for (const EntityId id : scene.entities()) {
        const TransformComponent* transform = scene.transform(id);
        if (!transform) continue;
        if (const TerrainComponent* terrain = scene.terrain(id)) {
            const auto minMax = std::minmax_element(terrain->samples.begin(), terrain->samples.end());
            if (terrain->width >= 2 && terrain->depth >= 2 &&
                terrain->samples.size() == static_cast<std::size_t>(terrain->width) * terrain->depth &&
                minMax.first != terrain->samples.end()) {
                const glm::vec3 localMin(terrain->origin.x, *minMax.first, terrain->origin.y);
                const glm::vec3 localMax(
                    terrain->origin.x + static_cast<float>(terrain->width - 1) * terrain->cellSize,
                    *minMax.second,
                    terrain->origin.y + static_cast<float>(terrain->depth - 1) * terrain->cellSize);
                const glm::mat4 model = transform->value.matrix();
                for (int corner = 0; corner < 8; ++corner) {
                    const glm::vec3 local(
                        (corner & 1) ? localMax.x : localMin.x,
                        (corner & 2) ? localMax.y : localMin.y,
                        (corner & 4) ? localMax.z : localMin.z);
                    const glm::vec3 world = glm::vec3(model * glm::vec4(local, 1.0f));
                    boundsMin = glm::min(boundsMin, world);
                    boundsMax = glm::max(boundsMax, world);
                    foundRenderable = true;
                }
            }
        }
        const MeshComponent* mesh = scene.mesh(id);
        if (!mesh || mesh->assetId.empty() || !mesh->visible) continue;

        GpuMesh importedMesh;
        if (!loadMesh(mesh->assetId, importedMesh)) continue;

        const glm::mat4 model =
            glm::translate(glm::mat4(1.0f), transform->value.position) *
            rotationFromEuler(transform->value.rotationEuler) *
            glm::scale(glm::mat4(1.0f), transform->value.scale);

        for (int corner = 0; corner < 8; ++corner) {
            const glm::vec3 local(
                (corner & 1) ? importedMesh.boundsMax.x : importedMesh.boundsMin.x,
                (corner & 2) ? importedMesh.boundsMax.y : importedMesh.boundsMin.y,
                (corner & 4) ? importedMesh.boundsMax.z : importedMesh.boundsMin.z
            );
            const glm::vec3 world = glm::vec3(model * glm::vec4(local, 1.0f));
            boundsMin = glm::min(boundsMin, world);
            boundsMax = glm::max(boundsMax, world);
            foundRenderable = true;
        }
    }

    if (!foundRenderable) {
        focusSelectedEntity(scene);
        return;
    }

    cameraTarget_ = (boundsMin + boundsMax) * 0.5f;
    const float radius = glm::length(boundsMax - cameraTarget_);
    constexpr float halfFovRadians = glm::radians(22.5f);
    const float fitDistance = radius / std::sin(halfFovRadians) * 1.15f;
    cameraDistance_ = glm::clamp(fitDistance, 2.0f, 100.0f);
}

void Renderer::processEvent(const SDL_Event& event, Scene& scene) {
    if (!activeWindow) return;

    if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_HOME &&
        !event.key.repeat && !ImGui::GetIO().WantCaptureKeyboard) {
        cameraTarget_ = glm::vec3(0.0f, 0.0f, 0.0f);
        cameraYaw_ = 0.5404f;
        cameraPitch_ = 0.3303f;
        cameraDistance_ = 6.1644f;
    } else if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_F &&
        !event.key.repeat && !ImGui::GetIO().WantCaptureKeyboard) {
        focusSelectedEntity(scene);
    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
        event.button.button == SDL_BUTTON_LEFT) {
        if (ImGui::GetIO().WantCaptureMouse) return;

        int width = 0;
        int height = 0;
        SDL_GetWindowSize(activeWindow->native(), &width, &height);
        if (width > 0 && height > 0) {
            // Give the selected object's axis handles priority over scene picking.
            const TransformComponent* selectedTransform = scene.transform(selectedEntity_);
            if (selectedTransform) {
                const glm::vec3 cameraOffset(
                    std::cos(cameraPitch_) * std::sin(cameraYaw_),
                    std::sin(cameraPitch_),
                    std::cos(cameraPitch_) * std::cos(cameraYaw_)
                );
                const glm::vec3 cameraPosition = cameraTarget_ + cameraOffset * cameraDistance_;
                const glm::mat4 view = glm::lookAt(
                    cameraPosition, cameraTarget_, glm::vec3(0.0f, 1.0f, 0.0f)
                );
                const glm::mat4 projection = glm::perspective(
                    glm::radians(45.0f), static_cast<float>(width) / static_cast<float>(height),
                    0.1f, 100.0f
                );
                const glm::mat4 viewProjection = projection * view;
                const auto toScreen = [&](const glm::vec3& world, glm::vec2& screen) {
                    const glm::vec4 clip = viewProjection * glm::vec4(world, 1.0f);
                    if (clip.w <= 0.001f) return false;
                    const glm::vec3 ndc = glm::vec3(clip) / clip.w;
                    screen = glm::vec2(
                        (ndc.x + 1.0f) * 0.5f * static_cast<float>(width),
                        (1.0f - ndc.y) * 0.5f * static_cast<float>(height)
                    );
                    return true;
                };
                const glm::vec3 origin = selectedTransform->value.position;
                const glm::vec3 axes[] = {
                    glm::vec3(1.0f, 0.0f, 0.0f),
                    glm::vec3(0.0f, 1.0f, 0.0f),
                    glm::vec3(0.0f, 0.0f, 1.0f)
                };
                const glm::vec2 mouse(event.button.x, event.button.y);
                float closestHandle = 12.0f;
                for (int axis = 0; axis < 3; ++axis) {
                    glm::vec2 a, b;
                    if (!toScreen(origin, a) || !toScreen(origin + axes[axis] * 1.5f, b)) continue;
                    const glm::vec2 segment = b - a;
                    const float lengthSquared = glm::dot(segment, segment);
                    if (lengthSquared < 1.0f) continue;
                    const float t = glm::clamp(glm::dot(mouse - a, segment) / lengthSquared, 0.0f, 1.0f);
                    const float distance = glm::length(mouse - (a + segment * t));
                    if (distance < closestHandle) {
                        closestHandle = distance;
                        draggingAxis_ = axis;
                        gizmoScreenAxis_ = glm::normalize(segment);
                        gizmoWorldUnitsPerPixel_ = 1.5f / std::sqrt(lengthSquared);
                    }
                }
                if (draggingAxis_ >= 0) {
                    gizmoStartMouse_ = mouse;
                    gizmoStartPosition_ = selectedTransform->value.position;
                    gizmoStartRotation_ = selectedTransform->value.rotationEuler;
                    gizmoStartScale_ = selectedTransform->value.scale;
                    return;
                }
            }

            const float ndcX = (2.0f * event.button.x / static_cast<float>(width)) - 1.0f;
            const float ndcY = 1.0f - (2.0f * event.button.y / static_cast<float>(height));
            const glm::vec3 cameraOffset(
                std::cos(cameraPitch_) * std::sin(cameraYaw_),
                std::sin(cameraPitch_),
                std::cos(cameraPitch_) * std::cos(cameraYaw_)
            );
            const glm::vec3 cameraPosition = cameraTarget_ + cameraOffset * cameraDistance_;
            const glm::mat4 view = glm::lookAt(
                cameraPosition, cameraTarget_, glm::vec3(0.0f, 1.0f, 0.0f)
            );
            const glm::mat4 projection = glm::perspective(
                glm::radians(45.0f),
                static_cast<float>(width) / static_cast<float>(height),
                0.1f, 100.0f
            );
            const glm::mat4 inverseViewProjection = glm::inverse(projection * view);
            glm::vec4 nearPoint = inverseViewProjection * glm::vec4(ndcX, ndcY, -1.0f, 1.0f);
            glm::vec4 farPoint = inverseViewProjection * glm::vec4(ndcX, ndcY, 1.0f, 1.0f);
            nearPoint /= nearPoint.w;
            farPoint /= farPoint.w;
            const glm::vec3 rayOrigin(nearPoint);
            const glm::vec3 rayDirection = glm::normalize(glm::vec3(farPoint - nearPoint));

            float closestDistance = std::numeric_limits<float>::max();
            selectedEntity_ = InvalidEntity;
            for (const EntityId id : scene.entities()) {
                const NameComponent* entityName = scene.name(id);
                const TransformComponent* transform = scene.transform(id);
                if (!entityName || !transform || scene.camera(id) ||
                    scene.directionalLight(id) || entityName->value == "Main Camera") continue;

                glm::vec3 boundsMin(-1.0f);
                glm::vec3 boundsMax(1.0f);
                const CpuMesh* cpuMesh = nullptr;
                if (const MeshComponent* mesh = scene.mesh(id)) {
                    GpuMesh importedMesh;
                    if (loadMesh(mesh->assetId, importedMesh)) {
                        boundsMin = importedMesh.boundsMin;
                        boundsMax = importedMesh.boundsMax;
                        const std::filesystem::path meshPath =
                            (std::filesystem::path(assetDirectory_) / mesh->assetId).lexically_normal();
                        const auto cpu = cpuMeshCache_.find(meshPath.string());
                        if (cpu != cpuMeshCache_.end()) cpuMesh = &cpu->second;
                    }
                }

                const glm::mat4 inverseModel = glm::inverse(transform->value.matrix());
                const glm::vec3 localOrigin = glm::vec3(inverseModel * glm::vec4(rayOrigin, 1.0f));
                // Keep the transformed direction unnormalized so t remains a world-ray distance.
                const glm::vec3 localDirection =
                    glm::vec3(inverseModel * glm::vec4(rayDirection, 0.0f));
                float tMin = 0.0f;
                float tMax = std::numeric_limits<float>::max();
                bool hit = true;
                for (int axis = 0; axis < 3; ++axis) {
                    if (std::abs(localDirection[axis]) < 0.00001f) {
                        if (localOrigin[axis] < boundsMin[axis] ||
                            localOrigin[axis] > boundsMax[axis]) hit = false;
                    } else {
                        float t1 = (boundsMin[axis] - localOrigin[axis]) / localDirection[axis];
                        float t2 = (boundsMax[axis] - localOrigin[axis]) / localDirection[axis];
                        if (t1 > t2) std::swap(t1, t2);
                        tMin = glm::max(tMin, t1);
                        tMax = glm::min(tMax, t2);
                        if (tMin > tMax) hit = false;
                    }
                }
                if (hit && tMax >= 0.0f && tMin < closestDistance && cpuMesh) {
                    // The AABB is only a broad-phase test. Confirm the click hits
                    // an actual imported triangle before selecting this entity.
                    float triangleDistance = 0.0f;
                    hit = intersectRayMesh(
                        localOrigin, localDirection,
                        cpuMesh->positions, cpuMesh->indices, triangleDistance
                    );
                    if (hit) tMin = triangleDistance;
                }
                if (hit && tMax >= 0.0f && tMin < closestDistance) {
                    closestDistance = tMin;
                    selectedEntity_ = id;
                }
            }
        }
    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
               event.button.button == SDL_BUTTON_MIDDLE) {
        if (ImGui::GetIO().WantCaptureMouse) return;
        panningCamera_ = true;
        SDL_SetWindowRelativeMouseMode(activeWindow->native(), true);
    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
        event.button.button == SDL_BUTTON_RIGHT) {
        if (ImGui::GetIO().WantCaptureMouse) return;
        rotatingCamera_ = true;
        SDL_SetWindowRelativeMouseMode(activeWindow->native(), true);
    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
               event.button.button == SDL_BUTTON_MIDDLE) {
        panningCamera_ = false;
        SDL_SetWindowRelativeMouseMode(activeWindow->native(), false);
    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
               event.button.button == SDL_BUTTON_RIGHT) {
        rotatingCamera_ = false;
        SDL_SetWindowRelativeMouseMode(activeWindow->native(), false);
    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
               event.button.button == SDL_BUTTON_LEFT) {
        draggingAxis_ = -1;
    } else if (event.type == SDL_EVENT_MOUSE_MOTION && draggingAxis_ >= 0) {
        TransformComponent* transform = scene.transform(selectedEntity_);
        if (transform) {
            const glm::vec2 mouse(event.motion.x, event.motion.y);
            const float pixelDelta = glm::dot(mouse - gizmoStartMouse_, gizmoScreenAxis_);
            const float worldDelta = pixelDelta * gizmoWorldUnitsPerPixel_;
            if (transformMode_ == 0) {
                transform->value.position = gizmoStartPosition_;
                transform->value.position[draggingAxis_] += worldDelta;
            } else if (transformMode_ == 1) {
                transform->value.rotationEuler = gizmoStartRotation_;
                transform->value.rotationEuler[draggingAxis_] += worldDelta;
            } else {
                transform->value.scale = gizmoStartScale_;
                transform->value.scale[draggingAxis_] = glm::clamp(
                    gizmoStartScale_[draggingAxis_] * std::exp(worldDelta), 0.01f, 100.0f
                );
            }
            transformChanged_ = true;
        }
    } else if (event.type == SDL_EVENT_MOUSE_MOTION && panningCamera_) {
        const glm::vec3 right(std::cos(cameraYaw_), 0.0f, -std::sin(cameraYaw_));
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        const float panSpeed = cameraDistance_ * 0.0025f;
        cameraTarget_ += right * (-event.motion.xrel * panSpeed);
        cameraTarget_ += up * (event.motion.yrel * panSpeed);
    } else if (event.type == SDL_EVENT_MOUSE_MOTION && rotatingCamera_) {
        mouseDeltaX_ += event.motion.xrel;
        mouseDeltaY_ += event.motion.yrel;
    } else if (event.type == SDL_EVENT_MOUSE_WHEEL) {
        if (ImGui::GetIO().WantCaptureMouse) return;
        // Scale zoom proportionally to the current distance for predictable
        // navigation both close to and far away from the scene.
        cameraDistance_ *= std::exp(-event.wheel.y * 0.12f);
        cameraDistance_ = glm::clamp(cameraDistance_, 0.5f, 100.0f);
    }
}

void Renderer::updateCamera(float deltaSeconds) {
    if (!initialized_) return;

    const float dt = glm::clamp(deltaSeconds, 0.0f, 0.1f);
    constexpr float mouseSensitivity = 0.004f;
    constexpr float baseMoveSpeed = 5.0f;

    cameraYaw_ -= mouseDeltaX_ * mouseSensitivity;
    cameraPitch_ -= mouseDeltaY_ * mouseSensitivity;
    mouseDeltaX_ = 0.0f;
    mouseDeltaY_ = 0.0f;
    cameraPitch_ = glm::clamp(cameraPitch_, -1.50f, 1.50f);

    const bool* keys = SDL_GetKeyboardState(nullptr);
    // The editor camera is positioned at target + offset, so its viewing
    // direction is the inverse of that offset. W moves into the scene.
    const glm::vec3 forward(
        -std::sin(cameraYaw_), 0.0f, -std::cos(cameraYaw_)
    );
    const glm::vec3 right(
        std::cos(cameraYaw_), 0.0f, -std::sin(cameraYaw_)
    );

    glm::vec3 movement(0.0f);
    if (keys[SDL_SCANCODE_W]) movement += forward;
    if (keys[SDL_SCANCODE_S]) movement -= forward;
    if (keys[SDL_SCANCODE_D]) movement += right;
    if (keys[SDL_SCANCODE_A]) movement -= right;
    if (keys[SDL_SCANCODE_E]) movement.y += 1.0f;
    if (keys[SDL_SCANCODE_Q]) movement.y -= 1.0f;

    if (ImGui::GetIO().WantCaptureKeyboard) return;

    const bool fastMove = keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT];
    const bool slowMove = keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_RCTRL];
    const float moveSpeed = baseMoveSpeed * (fastMove ? 4.0f : (slowMove ? 0.25f : 1.0f));

    if (glm::dot(movement, movement) > 0.0f) {
        cameraTarget_ += glm::normalize(movement) * moveSpeed * dt;
    }
}



void Renderer::setProjectDirectory(const std::string& directory) {
    const std::string normalized = directory.empty()
        ? std::string{}
        : std::filesystem::path(directory).lexically_normal().string();
    if (projectDirectory_ == normalized) return;

    saveCameraSettings();
    projectDirectory_ = normalized;
    if (!projectDirectory_.empty()) loadCameraSettings();
}

void Renderer::loadCameraSettings() {
    const std::filesystem::path path =
        std::filesystem::path(projectDirectory_) / ".aige" / "editor-camera.cfg";
    std::ifstream file(path);
    if (!file) return;

    std::string signature;
    int version = 0;
    glm::vec3 target(0.0f);
    float yaw = 0.0f;
    float pitch = 0.0f;
    float distance = 0.0f;
    if (!(file >> signature >> version >> target.x >> target.y >> target.z
                >> yaw >> pitch >> distance) ||
        signature != "AIGE_CAMERA" || version != 1) {
        log(LogLevel::Warning, "Camera settings file is invalid; using default view.");
        return;
    }
    file >> std::ws;
    const bool valid = file.eof() &&
        std::isfinite(target.x) && std::isfinite(target.y) && std::isfinite(target.z) &&
        std::abs(target.x) <= 1000000.0f &&
        std::abs(target.y) <= 1000000.0f &&
        std::abs(target.z) <= 1000000.0f &&
        std::isfinite(yaw) && std::abs(yaw) <= 1000000.0f &&
        std::isfinite(pitch) && pitch >= -1.50f && pitch <= 1.50f &&
        std::isfinite(distance) && distance >= 0.5f && distance <= 100.0f;
    if (!valid) {
        log(LogLevel::Warning, "Camera settings contain invalid values; using default view.");
        return;
    }

    cameraTarget_ = target;
    cameraYaw_ = yaw;
    cameraPitch_ = pitch;
    cameraDistance_ = distance;
    log(LogLevel::Info, "Project camera settings loaded.");
}

void Renderer::saveCameraSettings() const {
    if (projectDirectory_.empty()) return;

    std::error_code ec;
    const std::filesystem::path directory =
        std::filesystem::path(projectDirectory_) / ".aige";
    std::filesystem::create_directories(directory, ec);
    if (ec) {
        log(LogLevel::Warning, "Could not create project camera settings directory.");
        return;
    }

    const std::filesystem::path path = directory / "editor-camera.cfg";
    const std::filesystem::path temporary = directory / "editor-camera.cfg.tmp";
    const std::filesystem::path backup = directory / "editor-camera.cfg.bak";
    {
        std::ofstream file(temporary, std::ios::out | std::ios::trunc);
        if (!file) {
            log(LogLevel::Warning, "Could not write project camera settings.");
            return;
        }
        file << std::setprecision(9)
             << "AIGE_CAMERA 1\n"
             << cameraTarget_.x << ' ' << cameraTarget_.y << ' ' << cameraTarget_.z << '\n'
             << cameraYaw_ << ' ' << cameraPitch_ << ' ' << cameraDistance_ << '\n';
        file.flush();
        if (!file.good()) {
            file.close();
            std::filesystem::remove(temporary, ec);
            log(LogLevel::Warning, "Failed while writing project camera settings.");
            return;
        }
    }

    ec.clear();
    const bool hadOriginal = std::filesystem::exists(path, ec);
    if (ec) {
        std::filesystem::remove(temporary, ec);
        log(LogLevel::Warning, "Could not inspect existing project camera settings.");
        return;
    }
    if (hadOriginal) {
        std::filesystem::remove(backup, ec);
        ec.clear();
        std::filesystem::rename(path, backup, ec);
        if (ec) {
            std::filesystem::remove(temporary, ec);
            log(LogLevel::Warning, "Could not back up project camera settings.");
            return;
        }
    }

    ec.clear();
    std::filesystem::rename(temporary, path, ec);
    if (ec) {
        if (hadOriginal) {
            std::error_code restoreError;
            std::filesystem::rename(backup, path, restoreError);
        }
        std::filesystem::remove(temporary, ec);
        log(LogLevel::Warning, "Could not finalize project camera settings.");
        return;
    }
    if (hadOriginal) std::filesystem::remove(backup, ec);
}

void Renderer::setAssetDirectory(const std::string& directory) {
    if (assetDirectory_ == directory) return;
    for (auto& [key, mesh] : meshCache_) {
        (void)key;
        if (mesh.vao) glDeleteVertexArrays(1, &mesh.vao);
        if (mesh.vbo) glDeleteBuffers(1, &mesh.vbo);
        if (mesh.ebo) glDeleteBuffers(1, &mesh.ebo);
    }
    meshCache_.clear();
    cpuMeshCache_.clear();
    failedMeshLoads_.clear();
    for (auto& [id, terrain] : terrainMeshCache_) {
        (void)id;
        if (terrain.mesh.vao) glDeleteVertexArrays(1, &terrain.mesh.vao);
        if (terrain.mesh.vbo) glDeleteBuffers(1, &terrain.mesh.vbo);
        if (terrain.mesh.ebo) glDeleteBuffers(1, &terrain.mesh.ebo);
    }
    terrainMeshCache_.clear();
    for (auto& [key, texture] : textureCache_) {
        (void)key;
        if (texture.id) glDeleteTextures(1, &texture.id);
    }
    textureCache_.clear();
    failedTextureLoads_.clear();
    assetDirectory_ = directory;
}

bool Renderer::loadTerrain(EntityId id, const TerrainComponent& terrain, GpuMesh& output) {
    const auto cached = terrainMeshCache_.find(id);
    if (cached != terrainMeshCache_.end()) {
        const TerrainGpuMesh& source = cached->second;
        if (source.width == terrain.width && source.depth == terrain.depth &&
            source.cellSize == terrain.cellSize && source.origin == terrain.origin &&
            source.samples == terrain.samples) {
            output = source.mesh;
            return true;
        }
        if (cached->second.mesh.vao) glDeleteVertexArrays(1, &cached->second.mesh.vao);
        if (cached->second.mesh.vbo) glDeleteBuffers(1, &cached->second.mesh.vbo);
        if (cached->second.mesh.ebo) glDeleteBuffers(1, &cached->second.mesh.ebo);
        terrainMeshCache_.erase(cached);
    }

    Heightfield heightfield;
    if (!Heightfield::fromSamples(terrain.width, terrain.depth, terrain.cellSize,
                                  terrain.origin, terrain.samples, heightfield)) {
        log(LogLevel::Warning, "Skipping invalid terrain component.");
        return false;
    }
    HeightfieldMesh sourceMesh;
    if (!heightfield.buildMesh(sourceMesh) || sourceMesh.indices.empty() ||
        sourceMesh.indices.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max())) {
        log(LogLevel::Warning, "Could not build terrain render mesh.");
        return false;
    }

    std::vector<float> vertices;
    vertices.reserve(sourceMesh.positions.size() * 11);
    GpuMesh gpu;
    gpu.indexCount = static_cast<int>(sourceMesh.indices.size());
    gpu.boundsMin = glm::vec3(std::numeric_limits<float>::max());
    gpu.boundsMax = glm::vec3(std::numeric_limits<float>::lowest());
    for (std::size_t i = 0; i < sourceMesh.positions.size(); ++i) {
        const glm::vec3& position = sourceMesh.positions[i];
        const glm::vec3& normal = sourceMesh.normals[i];
        gpu.boundsMin = glm::min(gpu.boundsMin, position);
        gpu.boundsMax = glm::max(gpu.boundsMax, position);
        const float u = static_cast<float>(i % terrain.width) /
                        static_cast<float>(terrain.width - 1);
        const float v = static_cast<float>(i / terrain.width) /
                        static_cast<float>(terrain.depth - 1);
        vertices.insert(vertices.end(), {
            position.x, position.y, position.z,
            0.42f, 0.58f, 0.30f,
            normal.x, normal.y, normal.z,
            u, v
        });
    }

    glGenVertexArrays(1, &gpu.vao);
    glGenBuffers(1, &gpu.vbo);
    glGenBuffers(1, &gpu.ebo);
    glBindVertexArray(gpu.vao);
    glBindBuffer(GL_ARRAY_BUFFER, gpu.vbo);
    glBufferData(GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
        vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(sourceMesh.indices.size() * sizeof(std::uint32_t)),
        sourceMesh.indices.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 11 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 11 * sizeof(float),
                          reinterpret_cast<void*>(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 11 * sizeof(float),
                          reinterpret_cast<void*>(6 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 11 * sizeof(float),
                          reinterpret_cast<void*>(9 * sizeof(float)));
    glEnableVertexAttribArray(3);
    glBindVertexArray(0);

    TerrainGpuMesh cachedTerrain;
    cachedTerrain.mesh = gpu;
    cachedTerrain.width = terrain.width;
    cachedTerrain.depth = terrain.depth;
    cachedTerrain.cellSize = terrain.cellSize;
    cachedTerrain.origin = terrain.origin;
    cachedTerrain.samples = terrain.samples;
    terrainMeshCache_.emplace(id, std::move(cachedTerrain));
    output = gpu;
    return true;
}

bool Renderer::loadMesh(const std::string& assetPath, GpuMesh& output) {
    if (assetDirectory_.empty() || assetPath.empty()) return false;

    const std::filesystem::path fullPath =
        (std::filesystem::path(assetDirectory_) / assetPath).lexically_normal();
    const std::string cacheKey = fullPath.string();

    std::error_code timestampError;
    const auto lastWriteTime = std::filesystem::last_write_time(fullPath, timestampError);
    if (timestampError) {
        const auto cached = meshCache_.find(cacheKey);
        if (cached != meshCache_.end()) {
            if (cached->second.vao) glDeleteVertexArrays(1, &cached->second.vao);
            if (cached->second.vbo) glDeleteBuffers(1, &cached->second.vbo);
            if (cached->second.ebo) glDeleteBuffers(1, &cached->second.ebo);
            meshCache_.erase(cached);
            cpuMeshCache_.erase(cacheKey);
        }
        const auto failed = failedMeshLoads_.find(cacheKey);
        if (failed == failedMeshLoads_.end() ||
            failed->second != std::filesystem::file_time_type::min()) {
            failedMeshLoads_[cacheKey] = std::filesystem::file_time_type::min();
            log(LogLevel::Warning, "Mesh asset is unavailable: " + cacheKey);
        }
        return false;
    }

    const auto cached = meshCache_.find(cacheKey);
    if (cached != meshCache_.end()) {
        if (cached->second.lastWriteTime == lastWriteTime) {
            output = cached->second;
            return true;
        }
        // The source OBJ changed. Release the old GPU/CPU copies before reimporting it.
        if (cached->second.vao) glDeleteVertexArrays(1, &cached->second.vao);
        if (cached->second.vbo) glDeleteBuffers(1, &cached->second.vbo);
        if (cached->second.ebo) glDeleteBuffers(1, &cached->second.ebo);
        meshCache_.erase(cached);
        cpuMeshCache_.erase(cacheKey);
    }

    const auto failed = failedMeshLoads_.find(cacheKey);
    if (failed != failedMeshLoads_.end()) {
        if (failed->second == lastWriteTime) return false;
        failedMeshLoads_.erase(failed);
    }

    ObjMeshData data;
    std::string error;
    if (!ObjLoader::load(fullPath, data, &error) || data.positions.empty() ||
        data.indices.empty() ||
        data.indices.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max())) {
        failedMeshLoads_[cacheKey] = lastWriteTime;
        log(LogLevel::Warning, "Could not load OBJ mesh: " + cacheKey +
                               (error.empty() ? std::string{} : " (" + error + ")"));
        return false;
    }

    std::vector<glm::vec3> vertexNormals(data.positions.size() / 3, glm::vec3(0.0f));
    for (std::size_t i = 0; i + 2 < data.indices.size(); i += 3) {
        const std::uint32_t ia = data.indices[i];
        const std::uint32_t ib = data.indices[i + 1];
        const std::uint32_t ic = data.indices[i + 2];
        const auto positionAt = [&data](std::uint32_t index) {
            const std::size_t offset = static_cast<std::size_t>(index) * 3;
            return glm::vec3(data.positions[offset], data.positions[offset + 1],
                             data.positions[offset + 2]);
        };
        const glm::vec3 a = positionAt(ia);
        const glm::vec3 b = positionAt(ib);
        const glm::vec3 c = positionAt(ic);
        const glm::vec3 faceNormal = glm::cross(b - a, c - a);
        if (glm::dot(faceNormal, faceNormal) > 1e-12f) {
            vertexNormals[ia] += faceNormal;
            vertexNormals[ib] += faceNormal;
            vertexNormals[ic] += faceNormal;
        }
    }
    for (glm::vec3& normal : vertexNormals) {
        const float lengthSquared = glm::dot(normal, normal);
        normal = lengthSquared > 1e-12f
            ? normal / std::sqrt(lengthSquared)
            : glm::vec3(0.0f, 1.0f, 0.0f);
    }

    std::vector<float> vertices;
    vertices.reserve((data.positions.size() / 3) * 11);
    for (std::size_t i = 0; i + 2 < data.positions.size(); i += 3) {
        const glm::vec3& normal = vertexNormals[i / 3];
        vertices.insert(vertices.end(), {
            data.positions[i], data.positions[i + 1], data.positions[i + 2],
            0.72f, 0.76f, 0.84f,
            normal.x, normal.y, normal.z,
            data.texcoords[i / 3 * 2], data.texcoords[i / 3 * 2 + 1]
        });
    }

    GpuMesh gpu;
    gpu.indexCount = static_cast<int>(data.indices.size());
    gpu.lastWriteTime = lastWriteTime;
    gpu.boundsMin = glm::vec3(
        std::numeric_limits<float>::max(),
        std::numeric_limits<float>::max(),
        std::numeric_limits<float>::max()
    );
    gpu.boundsMax = glm::vec3(
        std::numeric_limits<float>::lowest(),
        std::numeric_limits<float>::lowest(),
        std::numeric_limits<float>::lowest()
    );
    for (std::size_t i = 0; i + 2 < data.positions.size(); i += 3) {
        const glm::vec3 position(data.positions[i], data.positions[i + 1], data.positions[i + 2]);
        gpu.boundsMin = glm::min(gpu.boundsMin, position);
        gpu.boundsMax = glm::max(gpu.boundsMax, position);
    }
    glGenVertexArrays(1, &gpu.vao);
    glGenBuffers(1, &gpu.vbo);
    glGenBuffers(1, &gpu.ebo);

    glBindVertexArray(gpu.vao);
    glBindBuffer(GL_ARRAY_BUFFER, gpu.vbo);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
                 vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(data.indices.size() * sizeof(std::uint32_t)),
                 data.indices.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 11 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 11 * sizeof(float),
                          reinterpret_cast<void*>(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 11 * sizeof(float),
                          reinterpret_cast<void*>(6 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 11 * sizeof(float),
                          reinterpret_cast<void*>(9 * sizeof(float)));
    glEnableVertexAttribArray(3);
    glBindVertexArray(0);

    CpuMesh cpu;
    cpu.positions.reserve(data.positions.size() / 3);
    for (std::size_t i = 0; i + 2 < data.positions.size(); i += 3) {
        cpu.positions.emplace_back(data.positions[i], data.positions[i + 1], data.positions[i + 2]);
    }
    cpu.indices = data.indices;
    cpuMeshCache_.emplace(cacheKey, std::move(cpu));

    meshCache_.emplace(cacheKey, gpu);
    failedMeshLoads_.erase(cacheKey);
    output = gpu;
    return true;
}

bool Renderer::loadTexture(const std::string& assetPath, unsigned int& output) {
    output = 0;
    if (assetPath.empty() || assetDirectory_.empty()) return false;

    const std::filesystem::path fullPath =
        (std::filesystem::path(assetDirectory_) / assetPath).lexically_normal();
    const std::string cacheKey = fullPath.string();
    std::error_code timestampError;
    const auto lastWriteTime = std::filesystem::last_write_time(fullPath, timestampError);
    if (timestampError) {
        const auto failed = failedTextureLoads_.find(cacheKey);
        if (failed == failedTextureLoads_.end() ||
            failed->second != std::filesystem::file_time_type::min()) {
            failedTextureLoads_[cacheKey] = std::filesystem::file_time_type::min();
            log(LogLevel::Warning, "Texture file is unavailable: " + cacheKey);
        }
        return false;
    }

    const auto cached = textureCache_.find(cacheKey);
    if (cached != textureCache_.end()) {
        if (cached->second.lastWriteTime == lastWriteTime) {
            output = cached->second.id;
            return output != 0;
        }
        if (cached->second.id) glDeleteTextures(1, &cached->second.id);
        textureCache_.erase(cached);
    }

    const auto failed = failedTextureLoads_.find(cacheKey);
    if (failed != failedTextureLoads_.end()) {
        if (failed->second == lastWriteTime) return false;
        failedTextureLoads_.erase(failed);
    }

    ImageData image;
    std::string error;
    if (!ImageLoader::load(fullPath, image, &error)) {
        failedTextureLoads_[cacheKey] = lastWriteTime;
        log(LogLevel::Warning, "Texture load failed: " + cacheKey + " (" + error + ")");
        return false;
    }

    GLint maximumTextureSize = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maximumTextureSize);
    if (maximumTextureSize <= 0 || image.width > maximumTextureSize ||
        image.height > maximumTextureSize) {
        failedTextureLoads_[cacheKey] = lastWriteTime;
        log(LogLevel::Warning, "Texture exceeds the GPU limit: " + cacheKey);
        return false;
    }

    GLuint texture = 0;
    glGenTextures(1, &texture);
    if (texture == 0) {
        failedTextureLoads_[cacheKey] = lastWriteTime;
        log(LogLevel::Error, "OpenGL could not allocate a texture: " + cacheKey);
        return false;
    }

    // Preserve caller state and report only errors produced by this upload.
    GLint previousUnpackAlignment = 4;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousUnpackAlignment);
    while (glGetError() != GL_NO_ERROR) {}

    glBindTexture(GL_TEXTURE_2D, texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, image.width, image.height, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, image.pixels.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    const GLenum uploadError = glGetError();
    glBindTexture(GL_TEXTURE_2D, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, previousUnpackAlignment);

    if (uploadError != GL_NO_ERROR) {
        glDeleteTextures(1, &texture);
        failedTextureLoads_[cacheKey] = lastWriteTime;
        log(LogLevel::Error, "OpenGL texture upload failed: " + cacheKey +
            " (error " + std::to_string(uploadError) + ")");
        return false;
    }

    textureCache_.emplace(cacheKey, GpuTexture{texture, image.width, image.height, lastWriteTime});
    output = texture;
    return true;
}

void Renderer::beginFrame(const Scene& scene, bool runtimeView) {
    if (!initialized_ || !activeWindow) return;

    int viewportWidth = 0;
    int viewportHeight = 0;
    SDL_GetWindowSizeInPixels(activeWindow->native(), &viewportWidth, &viewportHeight);
    if (viewportWidth <= 0 || viewportHeight <= 0) return;

    glViewport(0, 0, viewportWidth, viewportHeight);
    glClearColor(0.055f, 0.060f, 0.085f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    const glm::vec3 editorCameraOffset(
        std::cos(cameraPitch_) * std::sin(cameraYaw_),
        std::sin(cameraPitch_),
        std::cos(cameraPitch_) * std::cos(cameraYaw_)
    );
    glm::vec3 cameraPosition = cameraTarget_ + editorCameraOffset * cameraDistance_;
    glm::vec3 cameraForward = glm::normalize(cameraTarget_ - cameraPosition);
    glm::vec3 cameraUp(0.0f, 1.0f, 0.0f);
    float cameraFov = 45.0f;
    float cameraNear = 0.1f;
    float cameraFar = 100.0f;

    if (runtimeView) {
        EntityId fallbackCamera = InvalidEntity;
        EntityId primaryCamera = InvalidEntity;
        for (const EntityId id : scene.entities()) {
            const CameraComponent* camera = scene.camera(id);
            if (!camera || !scene.transform(id)) continue;
            if (fallbackCamera == InvalidEntity) fallbackCamera = id;
            if (camera->primary) {
                primaryCamera = id;
                break;
            }
        }
        const EntityId cameraId = primaryCamera != InvalidEntity
            ? primaryCamera : fallbackCamera;
        if (cameraId != InvalidEntity) {
            const CameraComponent* camera = scene.camera(cameraId);
            const TransformComponent* transform = scene.transform(cameraId);
            if (camera && transform) {
                const glm::mat4 rotation = rotationFromEuler(transform->value.rotationEuler);
                const glm::vec3 forward = glm::vec3(
                    rotation * glm::vec4(0.0f, 0.0f, -1.0f, 0.0f));
                const glm::vec3 up = glm::vec3(
                    rotation * glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
                if (glm::length(forward) > 0.0001f && glm::length(up) > 0.0001f) {
                    cameraPosition = transform->value.position;
                    cameraForward = glm::normalize(forward);
                    cameraUp = glm::normalize(up);
                    cameraFov = camera->verticalFovDegrees;
                    cameraNear = camera->nearPlane;
                    cameraFar = camera->farPlane;
                }
            }
        }
    }

    const glm::mat4 view = glm::lookAt(
        cameraPosition, cameraPosition + cameraForward, cameraUp);
    const glm::mat4 projection = glm::perspective(
        glm::radians(cameraFov),
        static_cast<float>(viewportWidth) / static_cast<float>(viewportHeight),
        cameraNear, cameraFar);

    // The first directional light drives the current forward renderer.
    glm::vec3 sceneLightDirection = glm::normalize(glm::vec3(-0.4f, 0.8f, 0.5f));
    glm::vec3 sceneLightColor(1.0f);
    float sceneLightIntensity = 1.0f;
    for (const EntityId id : scene.entities()) {
        const DirectionalLightComponent* light = scene.directionalLight(id);
        const TransformComponent* transform = scene.transform(id);
        if (!light || !transform) continue;
        const glm::mat4 rotation = rotationFromEuler(transform->value.rotationEuler);
        const glm::vec3 emittedDirection = glm::vec3(
            rotation * glm::vec4(0.0f, 0.0f, -1.0f, 0.0f));
        if (glm::length(emittedDirection) > 0.0001f) {
            sceneLightDirection = -glm::normalize(emittedDirection);
            sceneLightColor = light->color;
            sceneLightIntensity = light->intensity;
            break;
        }
    }

    glUseProgram(shaderProgram_);
    const int modelLocation = glGetUniformLocation(shaderProgram_, "uModel");
    const int viewPositionLocation = glGetUniformLocation(shaderProgram_, "uViewPosition");
    const int lightDirectionLocation = glGetUniformLocation(shaderProgram_, "uLightDirection");
    const int lightColorLocation = glGetUniformLocation(shaderProgram_, "uLightColor");
    const int lightIntensityLocation = glGetUniformLocation(shaderProgram_, "uLightIntensity");
    const int materialColorLocation = glGetUniformLocation(shaderProgram_, "uMaterialColor");
    const int roughnessLocation = glGetUniformLocation(shaderProgram_, "uRoughness");
    const int metallicLocation = glGetUniformLocation(shaderProgram_, "uMetallic");
    glUniform3f(materialColorLocation, 1.0f, 1.0f, 1.0f);
    glUniform1f(roughnessLocation, 0.5f);
    glUniform1f(metallicLocation, 0.0f);
    glUniformMatrix4fv(modelLocation, 1, GL_FALSE, glm::value_ptr(glm::mat4(1.0f)));
    glUniform3fv(viewPositionLocation, 1, glm::value_ptr(cameraPosition));
    glUniform3fv(lightDirectionLocation, 1, glm::value_ptr(sceneLightDirection));
    glUniform3fv(lightColorLocation, 1, glm::value_ptr(sceneLightColor));
    glUniform1f(lightIntensityLocation, sceneLightIntensity);

    // The editor grid is hidden during gameplay.
    if (!runtimeView) {
        const glm::mat4 gridMvp = projection * view;
        glUniformMatrix4fv(mvpLocation_, 1, GL_FALSE, glm::value_ptr(gridMvp));
        glUniform1f(selectedLocation_, 0.0f);
        glUniform1i(useLightingLocation_, 0);
        glBindVertexArray(gridVao_);
        glDrawArrays(GL_LINES, 0, gridVertexCount_);
    }

    glBindVertexArray(vao_);

    for (const EntityId id : scene.entities()) {
        const NameComponent* entityName = scene.name(id);
        const TransformComponent* transform = scene.transform(id);
        if (!entityName || !transform) continue;

        // Camera and light entities are scene components, not visible geometry.
        if (scene.camera(id) || scene.directionalLight(id) ||
            entityName->value == "Main Camera") continue;

        const glm::mat4 mvp = projection * view * transform->value.matrix();
        glUniformMatrix4fv(
            mvpLocation_,
            1,
            GL_FALSE,
            glm::value_ptr(mvp)
        );
        glUniform1f(selectedLocation_, !runtimeView && id == selectedEntity_ ? 1.0f : 0.0f);

        const PhysicsComponent* physics = scene.physics(id);
        if (physics && physics->isRamp) {
            const glm::vec3 entityScale = glm::abs(transform->value.scale);
            const glm::vec3 extents = physics->collider.halfExtents * entityScale;
            const bool alongZ = physics->rampRiseAxis == RampAxis::Z;
            const float orientationAngle = alongZ
                ? (physics->rampRisesTowardPositive ? -glm::half_pi<float>() : glm::half_pi<float>())
                : (physics->rampRisesTowardPositive ? 0.0f : glm::pi<float>());
            glm::mat4 model(1.0f);
            model = glm::translate(model, transform->value.position);
            // Ramp physics currently uses world-aligned X/Z support surfaces.
            // Keep the viewport preview aligned with that collision model;
            // the ramp axis and direction are configured in the Physics inspector.
            model = glm::rotate(model, orientationAngle, {0.0f, 1.0f, 0.0f});
            const glm::vec3 localExtents = alongZ
                ? glm::vec3(extents.z, extents.y, extents.x)
                : extents;
            model = glm::scale(model, localExtents);
            const glm::mat4 rampMvp = projection * view * model;
            glUniformMatrix4fv(mvpLocation_, 1, GL_FALSE, glm::value_ptr(rampMvp));
            glUniformMatrix4fv(modelLocation, 1, GL_FALSE, glm::value_ptr(model));
            const glm::mat3 identityNormal(1.0f);
            glUniformMatrix3fv(normalMatrixLocation_, 1, GL_FALSE,
                               glm::value_ptr(identityNormal));
            glUniform1f(selectedLocation_, !runtimeView && id == selectedEntity_ ? 1.0f : 0.0f);
            glUniform1i(useLightingLocation_, 0);
            glUniform3f(materialColorLocation, 1.0f, 1.0f, 1.0f);
            glUniform1f(roughnessLocation, 0.5f);
            glUniform1f(metallicLocation, 0.0f);
            glUniform1i(glGetUniformLocation(shaderProgram_, "uHasTexture"), 0);
            glBindVertexArray(rampVao_);
            glDrawArrays(GL_TRIANGLES, 0, rampVertexCount_);
            glBindVertexArray(vao_);
            continue;
        }

        if (const TerrainComponent* terrain = scene.terrain(id)) {
            GpuMesh terrainMesh;
            if (loadTerrain(id, *terrain, terrainMesh)) {
                const glm::mat4 modelMatrix = transform->value.matrix();
                const glm::mat4 terrainMvp = projection * view * modelMatrix;
                const glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(modelMatrix)));
                const MaterialComponent* terrainMaterial = scene.material(id);
                const glm::vec3 color = terrainMaterial
                    ? terrainMaterial->baseColor : glm::vec3(0.42f, 0.58f, 0.30f);
                glUniformMatrix4fv(mvpLocation_, 1, GL_FALSE, glm::value_ptr(terrainMvp));
                glUniformMatrix4fv(modelLocation, 1, GL_FALSE, glm::value_ptr(modelMatrix));
                glUniformMatrix3fv(normalMatrixLocation_, 1, GL_FALSE, glm::value_ptr(normalMatrix));
                glUniform3fv(materialColorLocation, 1, glm::value_ptr(color));
                glUniform1f(roughnessLocation, terrainMaterial ? terrainMaterial->roughness : 0.9f);
                glUniform1f(metallicLocation, terrainMaterial ? terrainMaterial->metallic : 0.0f);
                glUniform1i(glGetUniformLocation(shaderProgram_, "uHasTexture"), 0);
                glUniform1i(useLightingLocation_, 1);
                glBindVertexArray(terrainMesh.vao);
                glDrawElements(GL_TRIANGLES, terrainMesh.indexCount, GL_UNSIGNED_INT, nullptr);
                glBindVertexArray(vao_);
                glUniform1i(useLightingLocation_, 0);
                glUniform3f(materialColorLocation, 1.0f, 1.0f, 1.0f);
                glUniform1f(roughnessLocation, 0.5f);
                glUniform1f(metallicLocation, 0.0f);
            }
        }

        const MeshComponent* mesh = scene.mesh(id);
        GpuMesh importedMesh;
        if (mesh && mesh->visible && loadMesh(mesh->assetId, importedMesh)) {
            const glm::mat4 modelMatrix = transform->value.matrix();
            glUniformMatrix4fv(modelLocation, 1, GL_FALSE, glm::value_ptr(modelMatrix));
            const glm::mat3 normalMatrix = glm::transpose(glm::inverse(
                glm::mat3(modelMatrix)));
            glUniformMatrix3fv(normalMatrixLocation_, 1, GL_FALSE,
                               glm::value_ptr(normalMatrix));
            const MaterialComponent* material = scene.material(id);
            const glm::vec3 materialColor = material ? material->baseColor : glm::vec3(1.0f);
            glUniform3fv(materialColorLocation, 1, glm::value_ptr(materialColor));
            glUniform1f(roughnessLocation, material ? material->roughness : 0.5f);
            glUniform1f(metallicLocation, material ? material->metallic : 0.0f);
            unsigned int materialTexture = 0;
            const bool hasTexture = material &&
                loadTexture(material->texturePath, materialTexture);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, hasTexture ? materialTexture : 0);
            glUniform1i(glGetUniformLocation(shaderProgram_, "uHasTexture"), hasTexture ? 1 : 0);
            glUniform1i(useLightingLocation_, 1);
            glBindVertexArray(importedMesh.vao);
            glDrawElements(GL_TRIANGLES, importedMesh.indexCount, GL_UNSIGNED_INT, nullptr);
            glBindVertexArray(vao_);
            glBindTexture(GL_TEXTURE_2D, 0);
            glUniform1i(glGetUniformLocation(shaderProgram_, "uHasTexture"), 0);
            glUniform1i(useLightingLocation_, 0);
            glUniform3f(materialColorLocation, 1.0f, 1.0f, 1.0f);
            glUniform1f(roughnessLocation, 0.5f);
            glUniform1f(metallicLocation, 0.0f);
        } else if (!scene.terrain(id)) {
            glUniform1i(useLightingLocation_, 0);
            glDrawElements(GL_TRIANGLES, 36, GL_UNSIGNED_INT, nullptr);
        }
    }

    // Draw editor transform handles only outside gameplay.
    const TransformComponent* selectedTransform = runtimeView ? nullptr : scene.transform(selectedEntity_);
    if (selectedTransform) {
        const glm::vec3 p = selectedTransform->value.position;
        const float gizmoLength = 1.5f;
        const float gizmoVertices[] = {
            p.x, p.y, p.z, 1.0f, 0.18f, 0.18f,
            p.x + gizmoLength, p.y, p.z, 1.0f, 0.18f, 0.18f,
            p.x, p.y, p.z, 0.20f, 1.0f, 0.25f,
            p.x, p.y + gizmoLength, p.z, 0.20f, 1.0f, 0.25f,
            p.x, p.y, p.z, 0.20f, 0.48f, 1.0f,
            p.x, p.y, p.z + gizmoLength, 0.20f, 0.48f, 1.0f
        };
        const glm::mat4 gizmoMvp = projection * view;
        glUniformMatrix4fv(mvpLocation_, 1, GL_FALSE, glm::value_ptr(gizmoMvp));
        glUniform1f(selectedLocation_, 0.0f);
        glBindVertexArray(gizmoVao_);
        glBindBuffer(GL_ARRAY_BUFFER, gizmoVbo_);
        glBufferData(GL_ARRAY_BUFFER, sizeof(gizmoVertices), gizmoVertices, GL_DYNAMIC_DRAW);
        glLineWidth(4.0f);
        glDrawArrays(GL_LINES, 0, 6);
        glLineWidth(1.0f);
    }

    glBindVertexArray(0);
}
void Renderer::endFrame() {
}

void Renderer::shutdown() {
    saveCameraSettings();
    projectDirectory_.clear();
    for (auto& [key, mesh] : meshCache_) {
        (void)key;
        if (mesh.vao) glDeleteVertexArrays(1, &mesh.vao);
        if (mesh.vbo) glDeleteBuffers(1, &mesh.vbo);
        if (mesh.ebo) glDeleteBuffers(1, &mesh.ebo);
    }
    meshCache_.clear();
    cpuMeshCache_.clear();
    failedMeshLoads_.clear();
    for (auto& [id, terrain] : terrainMeshCache_) {
        (void)id;
        if (terrain.mesh.vao) glDeleteVertexArrays(1, &terrain.mesh.vao);
        if (terrain.mesh.vbo) glDeleteBuffers(1, &terrain.mesh.vbo);
        if (terrain.mesh.ebo) glDeleteBuffers(1, &terrain.mesh.ebo);
    }
    terrainMeshCache_.clear();
    for (auto& [key, texture] : textureCache_) {
        (void)key;
        if (texture.id) glDeleteTextures(1, &texture.id);
    }
    textureCache_.clear();
    failedTextureLoads_.clear();
    assetDirectory_.clear();
    if (vao_) glDeleteVertexArrays(1, &vao_);
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (ebo_) glDeleteBuffers(1, &ebo_);
    if (gridVao_) glDeleteVertexArrays(1, &gridVao_);
    if (gridVbo_) glDeleteBuffers(1, &gridVbo_);
    if (rampVao_) glDeleteVertexArrays(1, &rampVao_);
    if (rampVbo_) glDeleteBuffers(1, &rampVbo_);
    if (gizmoVao_) glDeleteVertexArrays(1, &gizmoVao_);
    if (gizmoVbo_) glDeleteBuffers(1, &gizmoVbo_);
    if (shaderProgram_) glDeleteProgram(shaderProgram_);

    vao_ = 0;
    vbo_ = 0;
    ebo_ = 0;
    gridVao_ = 0;
    gridVbo_ = 0;
    rampVao_ = 0;
    rampVbo_ = 0;
    rampVertexCount_ = 0;
    gizmoVao_ = 0;
    gizmoVbo_ = 0;
    gridVertexCount_ = 0;
    shaderProgram_ = 0;

    initialized_ = false;
    activeWindow = nullptr;
}

}
