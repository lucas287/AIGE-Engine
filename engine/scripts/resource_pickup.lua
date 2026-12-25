-- Attach this script and an Interactable component to a resource entity.
-- Resource entity names identify the inventory item (for example "Oak Resource"
-- becomes wood and "Stone Resource" becomes stone). Unknown names safely default
-- to wood so existing tree/resource scenes keep their previous behavior.
local RESOURCE_NAME = entity.get_name():lower()
local ITEM_ID = RESOURCE_NAME:find("stone", 1, true) and "stone" or "wood"
local AMOUNT = 1
local collected = false

function OnInteract(interactorId)
    if collected then return end
    if entity.add_item_to(interactorId, ITEM_ID, AMOUNT) then
        collected = true
        -- Disable the native interaction component so this node cannot be harvested again.
        entity.set_interactable_enabled(false)
        print("Collected " .. ITEM_ID .. " x" .. AMOUNT)
    end
end
