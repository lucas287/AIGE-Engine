-- Reusable survival enemy controller.
-- Attach to an enemy with a mesh, HealthComponent and PhysicsComponent.
-- The enemy detects the nearest mesh, pursues it, and attacks at close range.

local DETECTION_RANGE = 12.0
local ATTACK_RANGE = 1.5
local MOVE_SPEED = 2.0
local ATTACK_DAMAGE = 10.0
local ATTACK_COOLDOWN = 1.0

local attackTimer = 0.0

function OnStart()
    attackTimer = 0.0
    print("AIGE enemy AI ready: detect, pursue and attack")
end

function OnUpdate(dt)
    local frameTime = math.min(math.max(dt, 0.0), 0.1)
    attackTimer = math.max(0.0, attackTimer - frameTime)

    local targetId, targetName, distance = entity.find_nearest_mesh_entity(DETECTION_RANGE)
    if not targetId then
        return
    end

    if distance <= ATTACK_RANGE then
        if attackTimer <= 0.0 then
            local applied = entity.damage_entity(targetId, ATTACK_DAMAGE)
            if applied > 0.0 then
                print("Enemy hit " .. targetName .. " for " .. applied .. " damage")
                attackTimer = ATTACK_COOLDOWN
            end
        end
        return
    end

    local targetX, targetY, targetZ = entity.get_position_by_name(targetName)
    local ownX, ownY, ownZ = entity.get_position()
    local dx = targetX - ownX
    local dz = targetZ - ownZ
    local length = math.sqrt(dx * dx + dz * dz)
    if length <= 0.001 then
        return
    end

    physics.move_character(
        dx / length * MOVE_SPEED * frameTime,
        dz / length * MOVE_SPEED * frameTime
    )
end
