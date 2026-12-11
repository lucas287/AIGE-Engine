-- AIGE reusable player movement controller.
-- Attach this script to a player entity with a Transform component.
-- Movement follows the entity's horizontal facing direction. Jumping and
-- physics-backed jumping is available when this entity has a Physics component.

local WALK_SPEED = 5.0
local SPRINT_SPEED = 8.0
local MAX_FRAME_TIME = 0.1

function OnStart()
    print("AIGE player movement controller ready")
end

function OnUpdate(dt)
    if input.was_action_pressed("jump") then
        physics.jump(7.0)
    end

    local x, z = 0.0, 0.0

    if input.is_action_down("move_forward") then z = z - 1.0 end
    if input.is_action_down("move_backward") then z = z + 1.0 end
    if input.is_action_down("move_left") then x = x - 1.0 end
    if input.is_action_down("move_right") then x = x + 1.0 end

    local length = math.sqrt(x * x + z * z)
    if length <= 0.0 then return end

    -- Normalize before rotation so diagonal movement is never faster.
    x, z = x / length, z / length

    -- Rotate local movement by the player's world-space yaw (Y axis).
    local _, yaw, _ = entity.get_rotation()
    local cosine = math.cos(yaw)
    local sine = math.sin(yaw)
    local worldX = x * cosine + z * sine
    local worldZ = -x * sine + z * cosine

    local speed = input.is_action_down("sprint") and SPRINT_SPEED or WALK_SPEED
    local frameTime = math.min(math.max(dt, 0.0), MAX_FRAME_TIME)
    physics.move_character(worldX * speed * frameTime, worldZ * speed * frameTime)
end
