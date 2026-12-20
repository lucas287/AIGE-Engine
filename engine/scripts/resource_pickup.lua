-- Attach this script and an Interactable component to a resource entity.
-- The interactor receives the resource in its own persistent inventory.
local ITEM_ID = "wood"
local AMOUNT = 1
local collected = false

function OnInteract(interactorId)
    if collected then return end
    if entity.add_item_to(interactorId, ITEM_ID, AMOUNT) then
        collected = true
        print("Collected " .. ITEM_ID .. " x" .. AMOUNT)
    end
end
