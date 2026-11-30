-- Every block, item and tool in the game.
-- kind = "block" | "item" | "tool" | "fluid"
local Items = {}

local defs = {}
local byName = {}
local ids = {} -- ids.Grass -> 1, used as a readable enum

local function rgb(r, g, b)
	return Color3.fromRGB(r, g, b)
end

local function add(def)
	defs[def.id] = def
	byName[def.name] = def
	ids[(string.gsub(def.name, " ", ""))] = def.id
	def.stack = def.stack or 64
	return def
end

local function block(id, name, color, material, props)
	props = props or {}
	props.id = id
	props.name = name
	props.kind = "block"
	props.color = color
	props.material = material
	props.hardness = props.hardness or 1
	return add(props)
end

local function item(id, name, color, icon)
	return add({ id = id, name = name, kind = "item", color = color, icon = icon })
end

local TIER_COLORS = {
	rgb(170, 128, 74),  -- 1 wood
	rgb(140, 140, 140), -- 2 stone
	rgb(225, 225, 230), -- 3 iron
	rgb(90, 220, 230),  -- 4 gem
}
local TIER_NAMES = { "Wooden", "Stone", "Iron", "Gem" }
local TIER_SPEED = { 2, 4, 6, 9 }

local function tool(id, toolType, tier, label, damage)
	local display = toolType:sub(1, 1):upper() .. toolType:sub(2)
	return add({
		id = id,
		name = TIER_NAMES[tier] .. " " .. display,
		kind = "tool",
		color = TIER_COLORS[tier],
		icon = label,
		toolType = toolType,
		toolTier = tier,
		toolSpeed = TIER_SPEED[tier],
		damage = damage,
		stack = 1,
	})
end

-- Air (0) is the absence of a block and has no definition.
Items.AIR = 0

-- Blocks ------------------------------------------------------------------
block(1, "Grass", rgb(104, 168, 62), Enum.Material.Grass, { hardness = 0.6, tool = "shovel", drop = 2 })
block(2, "Dirt", rgb(130, 94, 64), Enum.Material.Ground, { hardness = 0.5, tool = "shovel" })
block(3, "Stone", rgb(128, 128, 132), Enum.Material.Slate, { hardness = 1.5, tool = "pickaxe", tier = 1, drop = 4 })
block(4, "Cobblestone", rgb(108, 108, 110), Enum.Material.Cobblestone, { hardness = 2, tool = "pickaxe", tier = 1 })
block(5, "Bedrock", rgb(38, 38, 42), Enum.Material.Slate, { hardness = -1 })
block(6, "Sand", rgb(222, 208, 160), Enum.Material.Sand, { hardness = 0.5, tool = "shovel" })
block(7, "Gravel", rgb(134, 124, 122), Enum.Material.Pebble, { hardness = 0.6, tool = "shovel" })
block(8, "Log", rgb(104, 80, 50), Enum.Material.Wood, { hardness = 2, tool = "axe" })
block(9, "Leaves", rgb(56, 120, 42), Enum.Material.LeafyGrass, { hardness = 0.2, drop = 0, dropChance = { id = 100, chance = 0.12 } })
block(10, "Planks", rgb(166, 132, 80), Enum.Material.WoodPlanks, { hardness = 2, tool = "axe" })
block(11, "Coal Ore", rgb(78, 78, 84), Enum.Material.Granite, { hardness = 3, tool = "pickaxe", tier = 1, drop = 101 })
block(12, "Iron Ore", rgb(176, 142, 116), Enum.Material.Granite, { hardness = 3, tool = "pickaxe", tier = 2 })
block(13, "Gold Ore", rgb(214, 180, 64), Enum.Material.Granite, { hardness = 3, tool = "pickaxe", tier = 3 })
block(14, "Gem Ore", rgb(92, 196, 206), Enum.Material.Granite, { hardness = 3, tool = "pickaxe", tier = 3, drop = 104 })
block(15, "Glass", rgb(205, 232, 255), Enum.Material.Glass, { hardness = 0.3, drop = 0, transparent = true, transparency = 0.55 })
block(16, "Stone Bricks", rgb(122, 122, 126), Enum.Material.Brick, { hardness = 1.5, tool = "pickaxe", tier = 1 })
block(17, "Lamp", rgb(255, 214, 140), Enum.Material.Neon, { hardness = 0.3, light = 22 })
block(18, "Iron Block", rgb(222, 222, 226), Enum.Material.Metal, { hardness = 5, tool = "pickaxe", tier = 2 })
block(19, "Gold Block", rgb(250, 208, 64), Enum.Material.Foil, { hardness = 3, tool = "pickaxe", tier = 3 })
block(20, "Gem Block", rgb(100, 228, 230), Enum.Material.DiamondPlate, { hardness = 5, tool = "pickaxe", tier = 3 })
block(21, "Bricks", rgb(160, 78, 62), Enum.Material.Brick, { hardness = 2, tool = "pickaxe", tier = 1 })
block(22, "Snow", rgb(240, 244, 250), Enum.Material.Snow, { hardness = 0.3, tool = "shovel" })

-- Water lives in the voxel data but is drawn with Roblox Terrain water.
add({ id = 30, name = "Water", kind = "fluid", color = rgb(60, 110, 200), hardness = -1, transparent = true })

-- Items -------------------------------------------------------------------
item(100, "Stick", rgb(150, 112, 64), "STK")
item(101, "Coal", rgb(44, 44, 48), "COAL")
item(102, "Iron Ingot", rgb(214, 214, 220), "IRON")
item(103, "Gold Ingot", rgb(240, 198, 52), "GOLD")
item(104, "Gem", rgb(90, 220, 230), "GEM")
item(105, "Clay Ball", rgb(168, 150, 140), "CLAY")

-- Tools -------------------------------------------------------------------
for tier = 1, 4 do
	tool(199 + tier, "pickaxe", tier, "PICK", 4 + tier)
	tool(209 + tier, "axe", tier, "AXE", 5 + tier * 2)
	tool(219 + tier, "shovel", tier, "SHVL", 3 + tier)
	tool(229 + tier, "sword", tier, "SWRD", 12 + tier * 6)
end

Items.ids = ids
Items.WATER = ids.Water

-- Queries -----------------------------------------------------------------
function Items.get(id)
	return defs[id]
end

function Items.getByName(name)
	return byName[name]
end

function Items.all()
	local list = {}
	for _, def in pairs(defs) do
		table.insert(list, def)
	end
	table.sort(list, function(a, b)
		return a.id < b.id
	end)
	return list
end

function Items.isPlaceable(id)
	local def = defs[id]
	return def ~= nil and def.kind == "block"
end

-- True if a block hides the faces of its neighbours (used for culling).
function Items.isOpaque(id)
	local def = defs[id]
	return def ~= nil and def.kind == "block" and not def.transparent
end

function Items.isSolid(id)
	local def = defs[id]
	return def ~= nil and def.kind == "block"
end

local function usableTool(toolId)
	local t = toolId and defs[toolId]
	if t and t.kind == "tool" then
		return t
	end
	return nil
end

-- Seconds needed to break blockId while holding toolId (toolId may be nil or a non-tool).
function Items.breakTime(blockId, toolId)
	local b = defs[blockId]
	if not b or b.kind ~= "block" or b.hardness < 0 then
		return math.huge
	end
	local t = usableTool(toolId)
	local correct = t ~= nil and b.tool ~= nil and t.toolType == b.tool
	local time = b.hardness * 1.5
	if correct then
		time = time / t.toolSpeed
	end
	if b.tier and not (correct and t.toolTier >= b.tier) then
		time = time * 3.3
	end
	return math.max(time, 0.05)
end

-- True if breaking the block with this tool yields a drop.
function Items.canHarvest(blockId, toolId)
	local b = defs[blockId]
	if not b or b.kind ~= "block" then
		return false
	end
	if not b.tier then
		return true
	end
	local t = usableTool(toolId)
	return t ~= nil and t.toolType == b.tool and t.toolTier >= b.tier
end

-- Returns dropId, count (dropId nil = nothing)
function Items.getDrop(blockId, rng)
	local b = defs[blockId]
	if not b then
		return nil, 0
	end
	if b.dropChance and rng:NextNumber() < b.dropChance.chance then
		return b.dropChance.id, 1
	end
	local drop = b.drop
	if drop == nil then
		drop = blockId
	end
	if drop == 0 then
		return nil, 0
	end
	return drop, 1
end

function Items.attackDamage(toolId, fistDamage)
	local t = usableTool(toolId)
	if t and t.damage then
		return t.damage
	end
	return fistDamage
end

return Items
