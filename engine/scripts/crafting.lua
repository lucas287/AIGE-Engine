-- Reusable data-driven crafting helper.
-- A recipe has ingredients={{item_id="wood", quantity=3}, ...}
-- and result={item_id="wooden_axe", quantity=1}.
crafting = {}

function crafting.craft(recipe)
    if type(recipe) ~= "table" or type(recipe.ingredients) ~= "table" or
       type(recipe.result) ~= "table" then
        return false
    end

    local resultId = recipe.result.item_id
    local resultQuantity = recipe.result.quantity
    if type(resultId) ~= "string" or type(resultQuantity) ~= "number" or
       resultQuantity < 1 or resultQuantity > 9999 or
       resultQuantity ~= math.floor(resultQuantity) then
        return false
    end

    local ingredients = recipe.ingredients
    if #ingredients == 0 then return false end
    for _, ingredient in ipairs(ingredients) do
        if type(ingredient) ~= "table" or type(ingredient.item_id) ~= "string" or
           type(ingredient.quantity) ~= "number" or ingredient.quantity < 1 or
           ingredient.quantity > 9999 or ingredient.quantity ~= math.floor(ingredient.quantity) then
            return false
        end
        if entity.get_item_count(ingredient.item_id) < ingredient.quantity then
            return false
        end
    end

    local consumed = {}
    for _, ingredient in ipairs(ingredients) do
        if not entity.remove_item(ingredient.item_id, ingredient.quantity) then
            for _, previous in ipairs(consumed) do
                entity.add_item(previous.item_id, previous.quantity)
            end
            return false
        end
        consumed[#consumed + 1] = ingredient
    end

    if not entity.add_item(resultId, resultQuantity) then
        for _, ingredient in ipairs(consumed) do
            entity.add_item(ingredient.item_id, ingredient.quantity)
        end
        return false
    end
    return true
end

-- Example:
-- local woodenAxe = {
--     ingredients = {
--         { item_id = "wood", quantity = 3 },
--         { item_id = "stone", quantity = 2 }
--     },
--     result = { item_id = "wooden_axe", quantity = 1 }
-- }
-- if crafting.craft(woodenAxe) then print("Wooden axe crafted!") end
