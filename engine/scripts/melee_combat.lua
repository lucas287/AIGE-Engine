-- Basic first-person/third-person melee attack controller.
-- Attach to the player entity. The nearest mesh inside ATTACK_RANGE is hit
-- when the configured attack input is pressed.
local ATTACK_RANGE = 2.5
local ATTACK_DAMAGE = 25.0

function OnStart()
    input.clear_action("attack")
    input.bind_action("attack", "mouse:left")
    print("AIGE melee combat ready: left mouse to attack")
end

function OnUpdate(dt)
    -- A defeated player cannot continue attacking.
    if entity.has_health() and entity.get_health() <= 0.0 then
        return
    end

    if not input.was_action_pressed("attack") then
        return
    end

    local targetId, targetName, distance = entity.find_nearest_mesh_entity(ATTACK_RANGE)
    if not targetId then
        return
    end

    local appliedDamage = entity.damage_entity(targetId, ATTACK_DAMAGE)
    if appliedDamage > 0 then
        print("Hit " .. targetName .. " for " .. appliedDamage .. " damage")
    end
end
