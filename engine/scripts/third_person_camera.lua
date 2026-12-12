-- AIGE reusable third-person orbit camera.
-- Attach this script to the primary camera entity.
-- The controlled character must be named exactly "Player".
-- Press Play (F6) to capture the mouse; press Esc to return to the editor.

local PLAYER_NAME = "Player"
local FOLLOW_DISTANCE = 6.0
local MOUSE_SENSITIVITY = 0.004
local MIN_PITCH = 0.12
local MAX_PITCH = 1.15
local LOOK_HEIGHT = 1.0
local FOLLOW_SMOOTHING = 8.0
local MAX_FRAME_TIME = 0.1

local yaw = 0.0
local pitch = 0.32

function OnStart()
    local _, initialYaw, _ = entity.get_rotation()
    yaw = initialYaw
    print("AIGE third-person orbit camera ready")
end

function OnUpdate(dt)
    local frameTime = math.min(math.max(dt, 0.0), MAX_FRAME_TIME)
    if frameTime <= 0.0 then return end

    local mouseX, mouseY = input.get_mouse_delta()
    yaw = yaw + mouseX * MOUSE_SENSITIVITY
    pitch = math.max(MIN_PITCH, math.min(MAX_PITCH,
        pitch - mouseY * MOUSE_SENSITIVITY))

    local playerX, playerY, playerZ = entity.get_position_by_name(PLAYER_NAME)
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
