-- Voxel storage, part rendering with hidden-block culling, Terrain water, and chunk streaming.
local ReplicatedStorage = game:GetService("ReplicatedStorage")
local Workspace = game:GetService("Workspace")
local Shared = ReplicatedStorage:WaitForChild("Shared")
local Config = require(Shared:WaitForChild("Config"))
local Items = require(Shared:WaitForChild("Items"))

local CS = Config.CHUNK_SIZE
local H = Config.WORLD_HEIGHT
local S = Config.BLOCK_SIZE
local SEA = Config.SEA_LEVEL
local AIR = Items.AIR
local WATER = Items.WATER
local BEDROCK = Items.ids.Bedrock
local USE_TERRAIN_WATER = (S == 4)

local floor = math.floor
local readu8 = buffer.readu8
local writeu8 = buffer.writeu8

-- Lookup tables indexed by block id (0..255)
local OPAQUE = {}
local RENDERED = {}
for id = 0, 255 do
	OPAQUE[id] = Items.isOpaque(id)
	RENDERED[id] = Items.isSolid(id)
end

local NEIGHBOURS = {
	{ 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 },
}

local function key(cx, cz)
	return cx * 100000 + cz
end

local function index(lx, y, lz)
	return (y * CS + lz) * CS + lx
end

local World = {}
World.__index = World

function World.new(gen)
	local self = setmetatable({}, World)
	self.gen = gen
	self.chunks = {}   -- key -> buffer
	self.rendered = {} -- key -> { folder, parts = {[index] = Part}, cx, cz, water }
	self.queue = {}
	self.folder = Instance.new("Folder")
	self.folder.Name = "World"
	self.folder.Parent = Workspace
	self.terrain = Workspace.Terrain
	return self
end

function World.toBlock(pos)
	return floor(pos.X / S), floor(pos.Y / S), floor(pos.Z / S)
end

function World.blockCenter(x, y, z)
	return Vector3.new((x + 0.5) * S, (y + 0.5) * S, (z + 0.5) * S)
end

function World.chunkOf(x, z)
	return floor(x / CS), floor(z / CS)
end

function World:getChunkData(cx, cz)
	local k = key(cx, cz)
	local data = self.chunks[k]
	if not data then
		data = self.gen:generateChunk(cx, cz)
		self.chunks[k] = data
	end
	return data
end

function World:getBlock(x, y, z)
	if y < 0 then
		return BEDROCK
	elseif y >= H then
		return AIR
	end
	local cx, cz = floor(x / CS), floor(z / CS)
	return readu8(self:getChunkData(cx, cz), index(x - cx * CS, y, z - cz * CS))
end

function World:isExposed(x, y, z)
	for _, d in ipairs(NEIGHBOURS) do
		if not OPAQUE[self:getBlock(x + d[1], y + d[2], z + d[3])] then
			return true
		end
	end
	return false
end

local function makePart(id, x, y, z)
	local def = Items.get(id)
	local p = Instance.new("Part")
	p.Name = def.name
	p.Anchored = true
	p.CanTouch = false
	p.TopSurface = Enum.SurfaceType.Smooth
	p.BottomSurface = Enum.SurfaceType.Smooth
	p.Size = Vector3.new(S, S, S)
	p.CFrame = CFrame.new((x + 0.5) * S, (y + 0.5) * S, (z + 0.5) * S)
	p.Color = def.color
	p.Material = def.material
	if def.transparency then
		p.Transparency = def.transparency
		p.CastShadow = false
	end
	if def.light then
		local light = Instance.new("PointLight")
		light.Range = def.light
		light.Brightness = 1.6
		light.Color = def.color
		light.Shadows = true
		light.Parent = p
	end
	return p
end

-- Writes Terrain water for every WATER cell of a chunk (or clears it).
function World:writeWater(cx, cz, data, fill)
	if not USE_TERRAIN_WATER then
		return false
	end
	local ny = SEA + 1
	local mats, occ = table.create(CS), table.create(CS)
	local any = false
	for x = 1, CS do
		local mx, ox = table.create(ny), table.create(ny)
		for y = 1, ny do
			local my, oy = table.create(CS), table.create(CS)
			for z = 1, CS do
				if fill and readu8(data, index(x - 1, y - 1, z - 1)) == WATER then
					my[z] = Enum.Material.Water
					oy[z] = 1
					any = true
				else
					my[z] = Enum.Material.Air
					oy[z] = 0
				end
			end
			mx[y], ox[y] = my, oy
		end
		mats[x], occ[x] = mx, ox
	end
	if any or not fill then
		local min = Vector3.new(cx * CS * S, 0, cz * CS * S)
		local max = Vector3.new((cx + 1) * CS * S, ny * S, (cz + 1) * CS * S)
		self.terrain:WriteVoxels(Region3.new(min, max), 4, mats, occ)
	end
	return any
end

function World:isRendered(cx, cz)
	return self.rendered[key(cx, cz)] ~= nil
end

function World:renderChunk(cx, cz)
	local k = key(cx, cz)
	if self.rendered[k] then
		return
	end
	local data = self:getChunkData(cx, cz)
	-- Neighbour data is needed to cull faces on chunk borders
	self:getChunkData(cx + 1, cz)
	self:getChunkData(cx - 1, cz)
	self:getChunkData(cx, cz + 1)
	self:getChunkData(cx, cz - 1)

	local folder = Instance.new("Folder")
	folder.Name = cx .. "," .. cz
	local parts = {}
	local bx, bz = cx * CS, cz * CS
	local LAYER = CS * CS

	for y = 0, H - 1 do
		for lz = 0, CS - 1 do
			for lx = 0, CS - 1 do
				local i = index(lx, y, lz)
				local id = readu8(data, i)
				if RENDERED[id] then
					local exposed
					if lx > 0 and lx < CS - 1 and lz > 0 and lz < CS - 1 and y > 0 and y < H - 1 then
						exposed = not (
							OPAQUE[readu8(data, i - 1)]
							and OPAQUE[readu8(data, i + 1)]
							and OPAQUE[readu8(data, i - CS)]
							and OPAQUE[readu8(data, i + CS)]
							and OPAQUE[readu8(data, i - LAYER)]
							and OPAQUE[readu8(data, i + LAYER)]
						)
					else
						exposed = self:isExposed(bx + lx, y, bz + lz)
					end
					if exposed then
						local p = makePart(id, bx + lx, y, bz + lz)
						p.Parent = folder
						parts[i] = p
					end
				end
			end
		end
	end

	local water = self:writeWater(cx, cz, data, true)
	folder.Parent = self.folder -- parent last so the whole chunk replicates in one go
	self.rendered[k] = { folder = folder, parts = parts, cx = cx, cz = cz, water = water }
end

function World:unloadChunk(cx, cz)
	local k = key(cx, cz)
	local r = self.rendered[k]
	if not r then
		return
	end
	self.rendered[k] = nil
	r.folder:Destroy()
	if r.water then
		self:writeWater(cx, cz, self.chunks[k], false)
	end
end

-- Re-check whether a single block should have a part.
function World:refresh(x, y, z)
	if y < 0 or y >= H then
		return
	end
	local cx, cz = floor(x / CS), floor(z / CS)
	local r = self.rendered[key(cx, cz)]
	if not r then
		return
	end
	local i = index(x - cx * CS, y, z - cz * CS)
	local id = self:getBlock(x, y, z)
	local want = RENDERED[id] and self:isExposed(x, y, z)
	local have = r.parts[i]
	if have and (not want or have.Name ~= Items.get(id).name) then
		have:Destroy()
		r.parts[i] = nil
		have = nil
	end
	if want and not have then
		local p = makePart(id, x, y, z)
		p.Parent = r.folder
		r.parts[i] = p
	end
end

function World:setBlock(x, y, z, id)
	if y < 0 or y >= H then
		return false
	end
	local cx, cz = floor(x / CS), floor(z / CS)
	local data = self:getChunkData(cx, cz)
	local i = index(x - cx * CS, y, z - cz * CS)
	local old = readu8(data, i)
	if old == id then
		return false
	end
	writeu8(data, i, id)

	if USE_TERRAIN_WATER and self.rendered[key(cx, cz)] then
		local cf = CFrame.new(World.blockCenter(x, y, z))
		if id == WATER then
			self.terrain:FillBlock(cf, Vector3.new(S, S, S), Enum.Material.Water)
			self.rendered[key(cx, cz)].water = true
		elseif old == WATER then
			self.terrain:FillBlock(cf, Vector3.new(S, S, S), Enum.Material.Air)
		end
	end

	self:refresh(x, y, z)
	for _, d in ipairs(NEIGHBOURS) do
		self:refresh(x + d[1], y + d[2], z + d[3])
	end
	return true
end

-- Breaking next to water lets it flow one block in.
function World:breakBlock(x, y, z)
	local newId = AIR
	if y <= SEA then
		for _, d in ipairs(NEIGHBOURS) do
			if d[2] >= 0 and self:getBlock(x + d[1], y + d[2], z + d[3]) == WATER then
				newId = WATER
				break
			end
		end
	end
	return self:setBlock(x, y, z, newId)
end

-- Highest block that is solid (not air / water). Returns y and id.
function World:topSolid(x, z)
	for y = H - 1, 0, -1 do
		local id = self:getBlock(x, y, z)
		if id ~= AIR and id ~= WATER then
			return y, id
		end
	end
	return 0, BEDROCK
end

-- want / keep: maps key -> {cx, cz, d}. Chunks in want get queued, chunks outside keep are unloaded.
function World:setStreamTargets(want, keep)
	local queue = {}
	for k, entry in pairs(want) do
		if not self.rendered[k] then
			table.insert(queue, entry)
		end
	end
	table.sort(queue, function(a, b)
		return a.d < b.d
	end)
	self.queue = queue
	for k, r in pairs(self.rendered) do
		if not keep[k] then
			self:unloadChunk(r.cx, r.cz)
		end
	end
end

function World:step(budget)
	local start = os.clock()
	while #self.queue > 0 do
		local entry = table.remove(self.queue, 1)
		self:renderChunk(entry.cx, entry.cz)
		if os.clock() - start > budget then
			break
		end
	end
end

World.key = key
return World
