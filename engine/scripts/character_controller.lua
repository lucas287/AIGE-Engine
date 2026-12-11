-- AIGE reusable player movement controller.
-- Attach this script to a player entity with a Transform component.
-- Movement is horizontal and uses world axes; jumping and collision-aware
-- character movement will be added with the dedicated character controller.

local WALK_SPEED = 5.0
local SPRINT_SPEED = 8.0
local MAX_FRAME_TIME = 0.1

function OnStart()
    print("AIGE player movement controller ready")
end

function OnUpdate(dt)
    local x, z = 0.0, 0.0

    if input.is_action_down("move_forward") then z = z - 1.0 end
    if input.is_action_down("move_backward") then z = z + 1.0 end
    if input.is_action_down("move_left") then x = x - 1.0 end
    if input.is_action_down("move_right") then x = x + 1.0 end

    local length = math.sqrt(x * x + z * z)
    if length <= 0.0 then return end

    -- Normalize so diagonal movement is not faster than straight movement.
    x, z = x / length, z / length

    local speed = input.is_action_down("sprint") and SPRINT_SPEED or WALK_SPEED
    local frameTime = math.min(math.max(dt, 0.0), MAX_FRAME_TIME)
    entity.translate(x * speed * frameTime, 0.0, z * speed * frameTime)
end
