-- Server-authoritative inventories. Slots 1..9 are the hotbar.
local ReplicatedStorage = game:GetService("ReplicatedStorage")
local Shared = ReplicatedStorage:WaitForChild("Shared")
local Config = require(Shared:WaitForChild("Config"))
local Items = require(Shared:WaitForChild("Items"))

local SLOTS = Config.INVENTORY_SLOTS

local Inventory = {}
local inventories = {} -- player -> slots
local syncRemote = nil

local function stackSize(id)
	local def = Items.get(id)
	return def and def.stack or Config.STACK_SIZE
end

function Inventory.setRemote(remote)
	syncRemote = remote
end

function Inventory.create(player)
	local slots = table.create(SLOTS)
	for i = 1, SLOTS do
		slots[i] = { id = 0, count = 0 }
	end
	inventories[player] = slots
	return slots
end

function Inventory.remove(player)
	inventories[player] = nil
end

function Inventory.get(player)
	return inventories[player]
end

function Inventory.sync(player)
	local slots = inventories[player]
	if slots and syncRemote then
		syncRemote:FireClient(player, slots)
	end
end

function Inventory.slotId(player, slot)
	local slots = inventories[player]
	local s = slots and slots[slot]
	if s and s.count > 0 then
		return s.id
	end
	return nil
end

function Inventory.count(player, id)
	local total = 0
	for _, s in ipairs(inventories[player] or {}) do
		if s.id == id then
			total = total + s.count
		end
	end
	return total
end

function Inventory.capacity(player, id)
	local max = stackSize(id)
	local room = 0
	for _, s in ipairs(inventories[player] or {}) do
		if s.count == 0 then
			room = room + max
		elseif s.id == id then
			room = room + (max - s.count)
		end
	end
	return room
end

-- Adds items, returns how many did not fit.
function Inventory.add(player, id, count)
	local slots = inventories[player]
	if not slots then
		return count
	end
	local max = stackSize(id)
	-- Fill existing stacks first (hotbar first, then the rest)
	for _, s in ipairs(slots) do
		if count <= 0 then
			break
		end
		if s.id == id and s.count > 0 and s.count < max then
			local n = math.min(max - s.count, count)
			s.count = s.count + n
			count = count - n
		end
	end
	for _, s in ipairs(slots) do
		if count <= 0 then
			break
		end
		if s.count == 0 then
			local n = math.min(max, count)
			s.id = id
			s.count = n
			count = count - n
		end
	end
	return count
end

-- Removes count of id from anywhere. Returns false (and changes nothing) if there are not enough.
function Inventory.take(player, id, count)
	if Inventory.count(player, id) < count then
		return false
	end
	local slots = inventories[player]
	for i = #slots, 1, -1 do -- take from the back first so the hotbar is kept
		local s = slots[i]
		if count <= 0 then
			break
		end
		if s.id == id and s.count > 0 then
			local n = math.min(s.count, count)
			s.count = s.count - n
			count = count - n
			if s.count == 0 then
				s.id = 0
			end
		end
	end
	return true
end

function Inventory.takeFromSlot(player, slot, count)
	local slots = inventories[player]
	local s = slots and slots[slot]
	if not s or s.count < count then
		return false
	end
	s.count = s.count - count
	if s.count == 0 then
		s.id = 0
	end
	return true
end

function Inventory.swap(player, a, b)
	local slots = inventories[player]
	if not slots or not slots[a] or not slots[b] or a == b then
		return
	end
	local sa, sb = slots[a], slots[b]
	if sa.id == sb.id and sa.count > 0 and sb.count > 0 then
		-- Merge a into b
		local max = stackSize(sa.id)
		local n = math.min(max - sb.count, sa.count)
		sb.count = sb.count + n
		sa.count = sa.count - n
		if sa.count == 0 then
			sa.id = 0
		end
	else
		slots[a], slots[b] = sb, sa
	end
end

function Inventory.craft(player, recipe)
	for _, ing in ipairs(recipe.ingredients) do
		if Inventory.count(player, ing[1]) < ing[2] then
			return false
		end
	end
	if Inventory.capacity(player, recipe.result) < recipe.count then
		return false
	end
	for _, ing in ipairs(recipe.ingredients) do
		Inventory.take(player, ing[1], ing[2])
	end
	Inventory.add(player, recipe.result, recipe.count)
	return true
end

return Inventory
