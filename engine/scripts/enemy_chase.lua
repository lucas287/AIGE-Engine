-- Stateful survival enemy controller.
-- Attach to an enemy with a mesh and PhysicsComponent.
-- Targets only living entities with both a mesh and HealthComponent.

local DETECTION_RANGE = 12.0
local ATTACK_RANGE = 1.5
local MOVE_SPEED = 2.0
local ATTACK_DAMAGE = 10.0
local ATTACK_COOLDOWN = 1.0
local RETURN_TOLERANCE = 0.15

local attackTimer = 0.0
local homeX = 0.0
local homeZ = 0.0
local currentState = "idle"

local function moveToward(x, z, frameTime)
    local ownX, _, ownZ = entity.get_position()
    local dx = x - ownX
    local dz = z - ownZ
    local distance = math.sqrt(dx * dx + dz * dz)
    if distance <= 0.001 then
        return distance
    end

    local step = math.min(MOVE_SPEED * frameTime, distance)
    physics.move_character(dx / distance * step, dz / distance * step)
    return distance
end

function OnStart()
    homeX, _, homeZ = entity.get_position()
    attackTimer = 0.0
    currentState = "idle"
    print("AIGE enemy AI ready: idle, chase, attack and return")
end

function OnUpdate(dt)
    -- Dead enemies must not keep chasing or attacking while their entity/script
    -- remains in the scene awaiting a future death/loot presentation system.
    if entity.has_health() and entity.get_health() <= 0.0 then
        currentState = "dead"
        return
    end

    local frameTime = math.min(math.max(dt, 0.0), 0.1)
    attackTimer = math.max(0.0, attackTimer - frameTime)

    local targetId, targetName, distance =
        entity.find_nearest_health_entity(DETECTION_RANGE)

    if targetId then
        local targetX, _, targetZ = entity.get_position_by_name(targetName)
        if distance <= ATTACK_RANGE then
            currentState = "attack"
            if attackTimer <= 0.0 then
                local applied = entity.damage_entity(targetId, ATTACK_DAMAGE)
                if applied > 0.0 then
                    print("Enemy hit " .. targetName .. " for " .. applied .. " damage")
                    attackTimer = ATTACK_COOLDOWN
                end
            end
        else
            currentState = "chase"
            moveToward(targetX, targetZ, frameTime)
        end
        return
    end

    local homeDistance = moveToward(homeX, homeZ, frameTime)
    if homeDistance > RETURN_TOLERANCE then
        currentState = "return"
    else
        currentState = "idle"
    end
end
