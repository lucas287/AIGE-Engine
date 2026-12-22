-- AIGE reusable first-/third-person orbit camera.
-- Attach this script to the primary camera entity.
-- The controlled character must be named exactly "Player".
-- Press V during gameplay to switch camera modes.
-- Press Play (F6) to capture the mouse; press Esc to return to the editor.

local PLAYER_NAME = "Player"
local FOLLOW_DISTANCE = 6.0
local MOUSE_SENSITIVITY = 0.004
local MIN_THIRD_PERSON_PITCH = 0.12
local MIN_FIRST_PERSON_PITCH = -1.25
local MAX_PITCH = 1.15
local LOOK_HEIGHT = 1.0
local FIRST_PERSON_HEIGHT = 1.65
local FOLLOW_SMOOTHING = 8.0
local MAX_FRAME_TIME = 0.1

local yaw = 0.0
local pitch = 0.32
local firstPerson = false

function OnStart()
    local _, initialYaw, _ = entity.get_rotation()
    yaw = initialYaw
    entity.set_mesh_visible(PLAYER_NAME, true)
    print("AIGE first-/third-person camera ready (V to switch)")
end

function OnUpdate(dt)
    local frameTime = math.min(math.max(dt, 0.0), MAX_FRAME_TIME)
    if frameTime <= 0.0 then return end

    if input.was_key_pressed("v") then
        firstPerson = not firstPerson
        entity.set_mesh_visible(PLAYER_NAME, not firstPerson)
    end

    local mouseX, mouseY = input.get_mouse_delta()
    yaw = yaw + mouseX * MOUSE_SENSITIVITY
    local minimumPitch = firstPerson and MIN_FIRST_PERSON_PITCH or MIN_THIRD_PERSON_PITCH
    pitch = math.max(minimumPitch, math.min(MAX_PITCH,
        pitch - mouseY * MOUSE_SENSITIVITY))

    local playerX, playerY, playerZ = entity.get_position_by_name(PLAYER_NAME)

    if firstPerson then
        entity.set_position(playerX, playerY + FIRST_PERSON_HEIGHT, playerZ)
        entity.set_rotation(pitch, yaw, 0.0)
        entity.set_rotation_by_name(PLAYER_NAME, 0.0, yaw, 0.0)
        return
    end

    local horizontalDistance = math.cos(pitch) * FOLLOW_DISTANCE
    local offsetX = math.sin(yaw) * horizontalDistance
    local offsetY = math.sin(pitch) * FOLLOW_DISTANCE
    local offsetZ = math.cos(yaw) * horizontalDistance

    local targetX = playerX + offsetX
    local targetY = playerY + offsetY
    local targetZ = playerZ + offsetZ

    local cameraX, cameraY, cameraZ = entity.get_position()
    local alpha = math.min(1.0, frameTime * FOLLOW_SMOOTHING)
    cameraX = cameraX + (targetX - cameraX) * alpha
    cameraY = cameraY + (targetY - cameraY) * alpha
    cameraZ = cameraZ + (targetZ - cameraZ) * alpha
    entity.set_position(cameraX, cameraY, cameraZ)

    local dx = playerX - cameraX
    local dy = playerY + LOOK_HEIGHT - cameraY
    local dz = playerZ - cameraZ
    local lookYaw = math.atan(dx, -dz)
    local lookPitch = math.atan(dy, math.sqrt(dx * dx + dz * dz))
    entity.set_rotation(lookPitch, lookYaw, 0.0)
end
