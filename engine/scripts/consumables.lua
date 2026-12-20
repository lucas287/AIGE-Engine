-- Data-driven consumables. Item definitions can be extended by game scripts.
-- Returns true, amount_healed on success; false, reason when nothing is consumed.
consumables = {}

local DEFINITIONS = {
    small_potion = 35.0,
    cooked_meat = 20.0,
    berries = 8.0
}

function consumables.use(itemId, quantity)
    if type(itemId) ~= "string" or DEFINITIONS[itemId] == nil then
        return false, "unknown_item"
    end
    if quantity == nil then quantity = 1 end
    if type(quantity) ~= "number" or quantity < 1 or quantity > 9999 or
       quantity ~= math.floor(quantity) then
        return false, "invalid_quantity"
    end

    local current = entity.get_health()
    local maximum = entity.get_max_health()
    if type(current) ~= "number" or type(maximum) ~= "number" or
       maximum <= 0 or current >= maximum then
        return false, "health_full_or_unavailable"
    end
    if entity.get_item_count(itemId) < quantity then
        return false, "insufficient_items"
    end

    -- Consume only after validating the target and inventory. If healing unexpectedly
    -- fails, restore the item stack so the operation does not silently eat resources.
    if not entity.remove_item(itemId, quantity) then
        return false, "inventory_changed"
    end
    local healed = entity.heal(DEFINITIONS[itemId] * quantity)
    if type(healed) ~= "number" or healed <= 0 then
        entity.add_item(itemId, quantity)
        return false, "healing_failed"
    end
    return true, healed
end
