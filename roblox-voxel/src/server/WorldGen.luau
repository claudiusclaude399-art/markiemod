-- Deterministic terrain generator: hills, mountains, beaches, lakes, caves, ore veins and trees.
local ReplicatedStorage = game:GetService("ReplicatedStorage")
local Shared = ReplicatedStorage:WaitForChild("Shared")
local Config = require(Shared:WaitForChild("Config"))
local Items = require(Shared:WaitForChild("Items"))

local I = Items.ids
local CS = Config.CHUNK_SIZE
local H = Config.WORLD_HEIGHT
local SEA = Config.SEA_LEVEL
local AIR = Items.AIR
local WATER = Items.WATER

local noise = math.noise
local floor = math.floor
local writeu8 = buffer.writeu8
local readu8 = buffer.readu8

local WorldGen = {}
WorldGen.__index = WorldGen

function WorldGen.new(seed)
	local self = setmetatable({}, WorldGen)
	self.seed = seed
	-- Offsets keep math.noise away from integer lattice points (where it returns 0)
	self.ox = (seed % 1000) + 0.371
	self.oz = (floor(seed / 1000) % 1000) + 0.713
	return self
end

local function index(lx, y, lz)
	return (y * CS + lz) * CS + lx
end
WorldGen.index = index

-- Surface height (top solid block y) for a world column.
function WorldGen:heightAt(wx, wz)
	local ox, oz = self.ox, self.oz
	local hills = noise(wx / 96 + ox, wz / 96 + oz, 1.5)
	local bumps = noise(wx / 32 + ox, wz / 32 + oz, 7.5)
	local detail = noise(wx / 12 + ox, wz / 12 + oz, 13.5)
	local mountain = math.max(0, noise(wx / 170 + ox, wz / 170 + oz, 21.5))
	local h = SEA + 3 + hills * 14 + bumps * 5 + detail * 1.5 + mountain * mountain * 70
	return math.clamp(floor(h), 3, H - 10)
end

function WorldGen:isCave(wx, y, wz)
	local ox, oz = self.ox, self.oz
	-- Two thin noise "sheets" intersect into winding tunnels
	local a = noise(wx / 22 + ox, y / 14 + 0.33, wz / 22 + oz)
	if a > 0.08 or a < -0.08 then
		return false
	end
	local b = noise(wx / 22 + oz + 31.7, y / 14 + 5.17, wz / 22 + ox + 11.3)
	return b < 0.08 and b > -0.08
end

local function chunkRng(seed, cx, cz)
	return Random.new((seed * 7919 + cx * 92837111 + cz * 689287499) % 2147483647)
end

local function oreVeins(data, rng, oreId, attempts, maxY, size)
	local STONE = I.Stone
	for _ = 1, attempts do
		local x = rng:NextInteger(0, CS - 1)
		local y = rng:NextInteger(2, maxY)
		local z = rng:NextInteger(0, CS - 1)
		for _ = 1, rng:NextInteger(2, size) do
			if x >= 0 and x < CS and z >= 0 and z < CS and y > 1 and y < H then
				local i = index(x, y, z)
				if readu8(data, i) == STONE then
					writeu8(data, i, oreId)
				end
			end
			local axis = rng:NextInteger(1, 3)
			local step = rng:NextInteger(0, 1) * 2 - 1
			if axis == 1 then
				x = x + step
			elseif axis == 2 then
				y = y + step
			else
				z = z + step
			end
		end
	end
end

local function placeTree(data, rng, lx, base, lz)
	local LOG, LEAVES = I.Log, I.Leaves
	local trunk = rng:NextInteger(4, 6)
	if base + trunk + 2 >= H then
		return
	end
	local top = base + trunk -- y of highest log
	for dy = -2, 1 do
		local y = top + dy
		local radius = (dy <= -1) and 2 or 1
		for dx = -radius, radius do
			for dz = -radius, radius do
				local corner = math.abs(dx) == radius and math.abs(dz) == radius
				if not corner or (radius == 2 and rng:NextNumber() < 0.4) or (dy == -2 and rng:NextNumber() < 0.5) then
					local i = index(lx + dx, y, lz + dz)
					if readu8(data, i) == AIR then
						writeu8(data, i, LEAVES)
					end
				end
			end
		end
	end
	for y = base + 1, top do
		writeu8(data, index(lx, y, lz), LOG)
	end
end

-- Returns a buffer of CS*CS*H block ids for chunk (cx, cz).
function WorldGen:generateChunk(cx, cz)
	local data = buffer.create(CS * CS * H)
	local rng = chunkRng(self.seed, cx, cz)
	local heights = table.create(CS * CS)

	local BEDROCK, STONE, DIRT, GRASS, SAND, GRAVEL, SNOW =
		I.Bedrock, I.Stone, I.Dirt, I.Grass, I.Sand, I.Gravel, I.Snow

	for lx = 0, CS - 1 do
		for lz = 0, CS - 1 do
			local wx, wz = cx * CS + lx, cz * CS + lz
			local h = self:heightAt(wx, wz)
			heights[lz * CS + lx + 1] = h
			local beach = h <= SEA + 1
			local snowy = h >= SEA + 22
			local soil = 3 + rng:NextInteger(0, 1)
			for y = 0, h do
				local id
				if y == 0 or (y <= 2 and rng:NextNumber() < 0.45) then
					id = BEDROCK
				elseif y == h then
					if h < SEA then
						id = (rng:NextNumber() < 0.4) and GRAVEL or SAND
					elseif beach then
						id = SAND
					elseif snowy then
						id = SNOW
					else
						id = GRASS
					end
				elseif y > h - soil then
					id = beach and SAND or DIRT
				else
					id = STONE
				end
				-- Caves (never break through the sea floor, may open on dry land)
				if id ~= BEDROCK and y > 3 and (y < h or h > SEA + 2) and self:isCave(wx, y, wz) then
					id = AIR
				end
				writeu8(data, index(lx, y, lz), id)
			end
			for y = h + 1, SEA do
				writeu8(data, index(lx, y, lz), WATER)
			end
		end
	end

	oreVeins(data, rng, I.CoalOre, 10, 50, 8)
	oreVeins(data, rng, I.IronOre, 7, 22, 6)
	oreVeins(data, rng, I.GoldOre, 3, 12, 5)
	oreVeins(data, rng, I.GemOre, 2, 8, 4)
	oreVeins(data, rng, I.Gravel, 3, 40, 10)

	for lx = 2, CS - 3 do
		for lz = 2, CS - 3 do
			local h = heights[lz * CS + lx + 1]
			if h > SEA + 1 and readu8(data, index(lx, h, lz)) == GRASS and rng:NextNumber() < 0.014 then
				placeTree(data, rng, lx, h, lz)
			end
		end
	end

	return data
end

return WorldGen
