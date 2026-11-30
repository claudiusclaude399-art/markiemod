-- Shapeless crafting: pick a recipe from the list, ingredients are taken from the inventory.
local Items = require(script.Parent:WaitForChild("Items"))
local I = Items.ids

local Recipes = {}

local function r(resultId, count, ingredients)
	table.insert(Recipes, { result = resultId, count = count, ingredients = ingredients })
end

-- Basics
r(I.Planks, 4, { { I.Log, 1 } })
r(I.Stick, 4, { { I.Planks, 2 } })
r(I.Lamp, 4, { { I.Coal, 1 }, { I.Stick, 1 } })

-- Tools: pickaxe, axe, shovel, sword for each material tier
local materials = { I.Planks, I.Cobblestone, I.IronIngot, I.Gem }
for tier, mat in ipairs(materials) do
	r(199 + tier, 1, { { mat, 3 }, { I.Stick, 2 } })
	r(209 + tier, 1, { { mat, 3 }, { I.Stick, 2 } })
	r(219 + tier, 1, { { mat, 1 }, { I.Stick, 2 } })
	r(229 + tier, 1, { { mat, 2 }, { I.Stick, 1 } })
end

-- Smelting (coal is the fuel)
r(I.IronIngot, 1, { { I.IronOre, 1 }, { I.Coal, 1 } })
r(I.GoldIngot, 1, { { I.GoldOre, 1 }, { I.Coal, 1 } })
r(I.Glass, 2, { { I.Sand, 2 }, { I.Coal, 1 } })
r(I.Stone, 2, { { I.Cobblestone, 2 }, { I.Coal, 1 } })
r(I.Bricks, 1, { { I.ClayBall, 4 }, { I.Coal, 1 } })

-- Building blocks
r(I.StoneBricks, 4, { { I.Stone, 4 } })
r(I.ClayBall, 2, { { I.Dirt, 1 }, { I.Sand, 1 } })
r(I.IronBlock, 1, { { I.IronIngot, 9 } })
r(I.GoldBlock, 1, { { I.GoldIngot, 9 } })
r(I.GemBlock, 1, { { I.Gem, 9 } })
r(I.IronIngot, 9, { { I.IronBlock, 1 } })
r(I.GoldIngot, 9, { { I.GoldBlock, 1 } })
r(I.Gem, 9, { { I.GemBlock, 1 } })

for _, recipe in ipairs(Recipes) do
	assert(Items.get(recipe.result), "recipe result missing")
	for _, ing in ipairs(recipe.ingredients) do
		assert(Items.get(ing[1]), "recipe ingredient missing")
	end
end

return Recipes
