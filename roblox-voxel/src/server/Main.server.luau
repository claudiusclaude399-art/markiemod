-- Blockhaven server entry point: world setup, streaming, remotes, players, day/night.
local Players = game:GetService("Players")
local Lighting = game:GetService("Lighting")
local RunService = game:GetService("RunService")
local Workspace = game:GetService("Workspace")
local ReplicatedStorage = game:GetService("ReplicatedStorage")

local Shared = ReplicatedStorage:WaitForChild("Shared")
local Config = require(Shared:WaitForChild("Config"))
local Items = require(Shared:WaitForChild("Items"))
local Recipes = require(Shared:WaitForChild("Recipes"))

local WorldGen = require(script.Parent:WaitForChild("WorldGen"))
local World = require(script.Parent:WaitForChild("World"))
local Inventory = require(script.Parent:WaitForChild("Inventory"))
local Mobs = require(script.Parent:WaitForChild("Mobs"))

local S = Config.BLOCK_SIZE
local CS = Config.CHUNK_SIZE
local H = Config.WORLD_HEIGHT
local AIR = Items.AIR
local WATER = Items.WATER

Players.CharacterAutoLoads = false

-- Template cleanup ---------------------------------------------------------
if Config.CLEAR_TEMPLATE then
	for _, child in ipairs(Workspace:GetChildren()) do
		if child.Name == "Baseplate" or child:IsA("SpawnLocation") then
			child:Destroy()
		end
	end
	for _, child in ipairs(Lighting:GetChildren()) do
		if child:IsA("Atmosphere") then
			child:Destroy()
		end
	end
end

-- Remotes ------------------------------------------------------------------
local remoteFolder = Instance.new("Folder")
remoteFolder.Name = "VoxelRemotes"
local function remote(name)
	local r = Instance.new("RemoteEvent")
	r.Name = name
	r.Parent = remoteFolder
	return r
end
local R = {
	BreakBlock = remote("BreakBlock"),
	PlaceBlock = remote("PlaceBlock"),
	SwapSlots = remote("SwapSlots"),
	Craft = remote("Craft"),
	Attack = remote("Attack"),
	FallDamage = remote("FallDamage"),
	RequestSync = remote("RequestSync"),
	InventoryUpdate = remote("InventoryUpdate"),
}
remoteFolder.Parent = ReplicatedStorage
Inventory.setRemote(R.InventoryUpdate)

-- World --------------------------------------------------------------------
local seed = Config.SEED or Random.new():NextInteger(1, 999999)
print(("[Blockhaven] world seed %d"):format(seed))
local gen = WorldGen.new(seed)
local world = World.new(gen)
Workspace:SetAttribute("WorldSeed", seed)

local function findSpawn()
	for radius = 0, 64, 2 do
		for _ = 1, math.max(1, radius * 2) do
			local x = math.random(-radius, radius)
			local z = math.random(-radius, radius)
			local y, id = world:topSolid(x, z)
			if id == Items.ids.Grass or id == Items.ids.Sand or id == Items.ids.Snow then
				return x, y, z
			end
		end
	end
	local y = world:topSolid(0, 0)
	return 0, y, 0
end

local spawnX, spawnY, spawnZ = findSpawn()
local spawnCX, spawnCZ = World.chunkOf(spawnX, spawnZ)
for dx = -1, 1 do
	for dz = -1, 1 do
		world:renderChunk(spawnCX + dx, spawnCZ + dz)
	end
end

local function spawnCFrame()
	local y = world:topSolid(spawnX, spawnZ)
	return CFrame.new((spawnX + 0.5) * S, (y + 1) * S + 4, (spawnZ + 0.5) * S)
end

-- Streaming ----------------------------------------------------------------
local RD = Config.RENDER_DISTANCE
local function streamTargets()
	local want, keep = {}, {}
	local centers = {}
	for _, plr in ipairs(Players:GetPlayers()) do
		local char = plr.Character
		local hrp = char and char:FindFirstChild("HumanoidRootPart")
		local pos = hrp and hrp.Position or World.blockCenter(spawnX, spawnY, spawnZ)
		table.insert(centers, pos)
	end
	if #centers == 0 then
		table.insert(centers, World.blockCenter(spawnX, spawnY, spawnZ))
	end
	for _, pos in ipairs(centers) do
		local pcx = math.floor(pos.X / (S * CS))
		local pcz = math.floor(pos.Z / (S * CS))
		local r = RD + 1
		for dx = -r, r do
			for dz = -r, r do
				local d = dx * dx + dz * dz
				local k = World.key(pcx + dx, pcz + dz)
				if d <= r * r + 1 then
					keep[k] = true
				end
				if d <= RD * RD + 1 then
					local e = want[k]
					if not e or e.d > d then
						want[k] = { cx = pcx + dx, cz = pcz + dz, d = d }
					end
				end
			end
		end
	end
	world:setStreamTargets(want, keep)
end

task.spawn(function()
	while true do
		local ok, err = pcall(streamTargets)
		if not ok then
			warn("[Blockhaven] streaming error: " .. tostring(err))
		end
		task.wait(0.3)
	end
end)

RunService.Heartbeat:Connect(function()
	world:step(Config.CHUNK_BUILD_BUDGET)
end)

-- Day / night --------------------------------------------------------------
Lighting.ClockTime = Config.START_TIME
Lighting.FogStart = (RD - 0.8) * CS * S
Lighting.FogEnd = (RD + 0.2) * CS * S
local DAY_FOG = Color3.fromRGB(190, 214, 245)
local NIGHT_FOG = Color3.fromRGB(14, 18, 34)
RunService.Heartbeat:Connect(function(dt)
	local t = (Lighting.ClockTime + dt * 24 / Config.DAY_LENGTH) % 24
	Lighting.ClockTime = t
	-- 1 at noon, 0 at night, smooth around sunrise/sunset
	local daylight = math.clamp((math.cos((t - 12) / 12 * math.pi) + 0.35) / 0.9, 0, 1)
	Lighting.FogColor = NIGHT_FOG:Lerp(DAY_FOG, daylight)
	Lighting.OutdoorAmbient = Color3.fromRGB(70, 70, 90):Lerp(Color3.fromRGB(140, 140, 140), daylight)
end)

-- Players ------------------------------------------------------------------
local state = {} -- player -> { lastBreak, lastPlace, lastAttack }
local actionRng = Random.new()

local function rootOf(player)
	local char = player.Character
	local hum = char and char:FindFirstChildOfClass("Humanoid")
	if not hum or hum.Health <= 0 then
		return nil
	end
	return char:FindFirstChild("HumanoidRootPart")
end

local function isInt(n)
	return typeof(n) == "number" and n == n and math.floor(n) == n and math.abs(n) < 1e6
end

local function inReach(player, x, y, z)
	local root = rootOf(player)
	if not root then
		return false
	end
	return (World.blockCenter(x, y, z) - root.Position).Magnitude <= (Config.REACH + 1.5) * S
end

local function setupCharacter(player, char)
	local hum = char:WaitForChild("Humanoid")
	hum.WalkSpeed = Config.WALK_SPEED
	-- Spawn chunks may have been unloaded while nobody was near them
	for dx = -1, 1 do
		for dz = -1, 1 do
			world:renderChunk(spawnCX + dx, spawnCZ + dz)
		end
	end
	char:PivotTo(spawnCFrame())
	hum.Died:Connect(function()
		task.wait(Config.RESPAWN_TIME)
		if player.Parent then
			player:LoadCharacter()
		end
	end)
end

local function onPlayerAdded(player)
	state[player] = { lastBreak = 0, lastPlace = 0, lastAttack = 0 }
	Inventory.create(player)
	player.CharacterAdded:Connect(function(char)
		setupCharacter(player, char)
	end)
	player:LoadCharacter()
end

Players.PlayerAdded:Connect(onPlayerAdded)
for _, player in ipairs(Players:GetPlayers()) do
	task.spawn(onPlayerAdded, player)
end
Players.PlayerRemoving:Connect(function(player)
	state[player] = nil
	Inventory.remove(player)
end)

-- Block interaction --------------------------------------------------------
R.BreakBlock.OnServerEvent:Connect(function(player, x, y, z, slot)
	local st = state[player]
	if not st or not (isInt(x) and isInt(y) and isInt(z)) or y < 0 or y >= H then
		return
	end
	if not inReach(player, x, y, z) then
		return
	end
	local id = world:getBlock(x, y, z)
	local def = Items.get(id)
	if not def or def.kind ~= "block" or def.hardness < 0 then
		return
	end
	local toolId = isInt(slot) and slot >= 1 and slot <= 9 and Inventory.slotId(player, slot) or nil
	local now = os.clock()
	if now - st.lastBreak < Items.breakTime(id, toolId) * 0.6 - 0.15 then
		return -- too fast
	end
	st.lastBreak = now
	world:breakBlock(x, y, z)
	if Items.canHarvest(id, toolId) then
		local dropId, n = Items.getDrop(id, actionRng)
		if dropId then
			Inventory.add(player, dropId, n)
			Inventory.sync(player)
		end
	end
end)

local overlap = OverlapParams.new()
overlap.FilterType = Enum.RaycastFilterType.Exclude
overlap.FilterDescendantsInstances = { world.folder }

R.PlaceBlock.OnServerEvent:Connect(function(player, x, y, z, slot)
	local st = state[player]
	if not st or not (isInt(x) and isInt(y) and isInt(z) and isInt(slot)) then
		return
	end
	if y < 0 or y >= H or slot < 1 or slot > 9 then
		return
	end
	local now = os.clock()
	if now - st.lastPlace < 0.12 or not inReach(player, x, y, z) then
		return
	end
	local id = Inventory.slotId(player, slot)
	if not id or not Items.isPlaceable(id) then
		return
	end
	local current = world:getBlock(x, y, z)
	if current ~= AIR and current ~= WATER then
		return
	end
	-- Needs a neighbouring block to attach to
	local attached = false
	for _, d in ipairs({ { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } }) do
		local n = world:getBlock(x + d[1], y + d[2], z + d[3])
		if n ~= AIR and n ~= WATER then
			attached = true
			break
		end
	end
	if not attached then
		return
	end
	-- Don't place inside a character or creature
	local cf = CFrame.new(World.blockCenter(x, y, z))
	for _, part in ipairs(Workspace:GetPartBoundsInBox(cf, Vector3.new(S, S, S) * 0.96, overlap)) do
		local model = part:FindFirstAncestorWhichIsA("Model")
		if model and model:FindFirstChildOfClass("Humanoid") then
			return
		end
	end
	st.lastPlace = now
	if Inventory.takeFromSlot(player, slot, 1) then
		world:setBlock(x, y, z, id)
		Inventory.sync(player)
	end
end)

-- Inventory / crafting ------------------------------------------------------
R.RequestSync.OnServerEvent:Connect(function(player)
	Inventory.sync(player)
end)

R.SwapSlots.OnServerEvent:Connect(function(player, a, b)
	if isInt(a) and isInt(b) and a >= 1 and b >= 1 and a <= Config.INVENTORY_SLOTS and b <= Config.INVENTORY_SLOTS then
		Inventory.swap(player, a, b)
		Inventory.sync(player)
	end
end)

R.Craft.OnServerEvent:Connect(function(player, recipeIndex, times)
	if not isInt(recipeIndex) or not Recipes[recipeIndex] then
		return
	end
	times = isInt(times) and math.clamp(times, 1, 64) or 1
	for _ = 1, times do
		if not Inventory.craft(player, Recipes[recipeIndex]) then
			break
		end
	end
	Inventory.sync(player)
end)

-- Combat / damage -----------------------------------------------------------
R.Attack.OnServerEvent:Connect(function(player, model, slot)
	local st = state[player]
	local root = rootOf(player)
	if not st or not root or typeof(model) ~= "Instance" or not model:IsDescendantOf(Mobs.folder) then
		return
	end
	if not model:IsA("Model") or not model.PrimaryPart then
		return
	end
	local now = os.clock()
	if now - st.lastAttack < 0.35 then
		return
	end
	if (model.PrimaryPart.Position - root.Position).Magnitude > (Config.REACH - 1) * S then
		return
	end
	st.lastAttack = now
	local toolId = isInt(slot) and slot >= 1 and slot <= 9 and Inventory.slotId(player, slot) or nil
	Mobs.hit(model, Items.attackDamage(toolId, Config.FIST_DAMAGE), root.Position)
end)

R.FallDamage.OnServerEvent:Connect(function(player, blocks)
	if typeof(blocks) ~= "number" or blocks ~= blocks then
		return
	end
	local char = player.Character
	local hum = char and char:FindFirstChildOfClass("Humanoid")
	local extra = math.clamp(blocks, 0, 80) - Config.FALL_SAFE_BLOCKS
	if hum and extra > 0 then
		hum:TakeDamage(math.floor(extra * Config.FALL_DAMAGE_PER_BLOCK))
	end
end)

Mobs.start(world)
