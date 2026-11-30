-- "Gloomlings": blocky night creatures that chase players and fade away in daylight.
local Players = game:GetService("Players")
local Lighting = game:GetService("Lighting")
local Workspace = game:GetService("Workspace")
local ReplicatedStorage = game:GetService("ReplicatedStorage")
local Shared = ReplicatedStorage:WaitForChild("Shared")
local Config = require(Shared:WaitForChild("Config"))
local Items = require(Shared:WaitForChild("Items"))

local S = Config.BLOCK_SIZE
local Mobs = {}

local folder = Instance.new("Folder")
folder.Name = "Mobs"
folder.Parent = Workspace
Mobs.folder = folder

local BODY = Color3.fromRGB(46, 36, 66)
local SKIN = Color3.fromRGB(78, 58, 110)
local EYES = Color3.fromRGB(170, 255, 120)

local function isDay()
	local t = Lighting.ClockTime
	return t >= 6.3 and t < 18
end
Mobs.isDay = isDay

local function weldPart(root, name, size, offset, color, material)
	local p = Instance.new("Part")
	p.Name = name
	p.Size = size
	p.Color = color
	p.Material = material or Enum.Material.SmoothPlastic
	p.TopSurface = Enum.SurfaceType.Smooth
	p.BottomSurface = Enum.SurfaceType.Smooth
	p.CanCollide = false
	p.Massless = true
	p.CFrame = root.CFrame * offset
	local w = Instance.new("WeldConstraint")
	w.Part0 = root
	w.Part1 = p
	w.Parent = p
	p.Parent = root.Parent
	return p
end

local function buildMob(position)
	local model = Instance.new("Model")
	model.Name = "Gloomling"

	local root = Instance.new("Part")
	root.Name = "HumanoidRootPart"
	root.Size = Vector3.new(2, 2, 1)
	root.Transparency = 1
	root.CFrame = CFrame.new(position)
	root.Parent = model
	model.PrimaryPart = root

	weldPart(root, "Torso", Vector3.new(2, 2, 1.2), CFrame.new(), BODY)
	weldPart(root, "Head", Vector3.new(1.8, 1.8, 1.8), CFrame.new(0, 1.9, 0), SKIN)
	weldPart(root, "LeftLeg", Vector3.new(0.9, 2, 0.9), CFrame.new(-0.5, -2, 0), BODY)
	weldPart(root, "RightLeg", Vector3.new(0.9, 2, 0.9), CFrame.new(0.5, -2, 0), BODY)
	weldPart(root, "LeftArm", Vector3.new(0.8, 2.2, 0.8), CFrame.new(-1.4, 0.1, -0.6) * CFrame.Angles(math.rad(70), 0, 0), SKIN)
	weldPart(root, "RightArm", Vector3.new(0.8, 2.2, 0.8), CFrame.new(1.4, 0.1, -0.6) * CFrame.Angles(math.rad(70), 0, 0), SKIN)
	weldPart(root, "LeftEye", Vector3.new(0.35, 0.35, 0.1), CFrame.new(-0.4, 2.05, -0.92), EYES, Enum.Material.Neon)
	weldPart(root, "RightEye", Vector3.new(0.35, 0.35, 0.1), CFrame.new(0.4, 2.05, -0.92), EYES, Enum.Material.Neon)

	local hum = Instance.new("Humanoid")
	hum.RigType = Enum.HumanoidRigType.R15
	hum.HipHeight = 2
	hum.MaxHealth = Config.MOB_HEALTH
	hum.Health = Config.MOB_HEALTH
	hum.WalkSpeed = Config.MOB_SPEED
	hum.DisplayDistanceType = Enum.HumanoidDisplayDistanceType.None
	hum.BreakJointsOnDeath = false
	hum.Parent = model

	model.Parent = folder
	pcall(function()
		root:SetNetworkOwner(nil)
	end)
	return model
end

local mobs = {} -- model -> state

local function nearestPlayer(pos, maxDist)
	local best, bestDist = nil, maxDist
	for _, plr in ipairs(Players:GetPlayers()) do
		local char = plr.Character
		local hrp = char and char:FindFirstChild("HumanoidRootPart")
		local hum = char and char:FindFirstChildOfClass("Humanoid")
		if hrp and hum and hum.Health > 0 then
			local d = (hrp.Position - pos).Magnitude
			if d < bestDist then
				best, bestDist = char, d
			end
		end
	end
	return best, bestDist
end

local function trySpawn(world)
	local plrs = Players:GetPlayers()
	if #plrs == 0 then
		return
	end
	local plr = plrs[math.random(1, #plrs)]
	local hrp = plr.Character and plr.Character:FindFirstChild("HumanoidRootPart")
	if not hrp then
		return
	end
	local angle = math.random() * math.pi * 2
	local dist = (6 + math.random() * 8) * S
	local pos = hrp.Position + Vector3.new(math.cos(angle) * dist, 0, math.sin(angle) * dist)
	local bx, bz = math.floor(pos.X / S), math.floor(pos.Z / S)
	local cx, cz = world.chunkOf(bx, bz)
	if not world:isRendered(cx, cz) then
		return
	end
	local y, id = world:topSolid(bx, bz)
	local def = Items.get(id)
	if not def or def.kind ~= "block" or id == Items.ids.Leaves then
		return
	end
	buildMob(Vector3.new((bx + 0.5) * S, (y + 1) * S + 3.5, (bz + 0.5) * S))
end

local function updateMob(model, state, now)
	local hum = model:FindFirstChildOfClass("Humanoid")
	local root = model.PrimaryPart
	if not hum or not root or hum.Health <= 0 then
		return
	end
	if root.Position.Y < -50 then
		model:Destroy()
		return
	end
	if isDay() then
		hum:TakeDamage(Config.MOB_HEALTH * 0.08)
	end
	local target, dist = nearestPlayer(root.Position, 32 * S)
	if not target then
		if not nearestPlayer(root.Position, 40 * S) then
			model:Destroy()
			return
		end
		if now - state.lastWander > 4 then
			state.lastWander = now
			local offset = Vector3.new(math.random(-6, 6) * S, 0, math.random(-6, 6) * S)
			hum:MoveTo(root.Position + offset)
		end
		return
	end
	local tRoot = target:FindFirstChild("HumanoidRootPart")
	if dist < 12 * S then
		hum:MoveTo(tRoot.Position)
		local flat = root.AssemblyLinearVelocity * Vector3.new(1, 0, 1)
		if flat.Magnitude < 2 and dist > 4 then
			hum.Jump = true
		end
	elseif now - state.lastWander > 3 then
		state.lastWander = now
		hum:MoveTo(root.Position + (tRoot.Position - root.Position).Unit * 4 * S)
	end
	if dist < 5.5 and now - state.lastAttack > 1 then
		state.lastAttack = now
		local tHum = target:FindFirstChildOfClass("Humanoid")
		if tHum then
			tHum:TakeDamage(Config.MOB_DAMAGE)
		end
	end
end

-- Called by the server when a player hits a mob.
function Mobs.hit(model, damage, fromPosition)
	local hum = model:FindFirstChildOfClass("Humanoid")
	local root = model.PrimaryPart
	if not hum or not root or hum.Health <= 0 then
		return
	end
	hum:TakeDamage(damage)
	local away = (root.Position - fromPosition) * Vector3.new(1, 0, 1)
	if away.Magnitude > 0.01 then
		root.AssemblyLinearVelocity = away.Unit * 45 + Vector3.new(0, 28, 0)
	end
	for _, p in ipairs(model:GetChildren()) do
		if p:IsA("BasePart") and p.Name ~= "HumanoidRootPart" and p.Material ~= Enum.Material.Neon then
			local original = p.Color
			p.Color = Color3.fromRGB(200, 60, 60)
			task.delay(0.15, function()
				if p.Parent then
					p.Color = original
				end
			end)
		end
	end
end

function Mobs.start(world)
	if not Config.MOBS_ENABLED then
		return
	end
	folder.ChildAdded:Connect(function(model)
		local hum = model:WaitForChild("Humanoid", 5)
		mobs[model] = { lastAttack = 0, lastWander = 0 }
		if hum then
			hum.Died:Connect(function()
				task.delay(1, function()
					if model.Parent then
						model:Destroy()
					end
				end)
			end)
		end
	end)
	folder.ChildRemoved:Connect(function(model)
		mobs[model] = nil
	end)

	task.spawn(function()
		while true do
			task.wait(3)
			if not isDay() and #folder:GetChildren() < Config.MAX_MOBS then
				local ok, err = pcall(trySpawn, world)
				if not ok then
					warn("Mob spawn failed: " .. tostring(err))
				end
			end
		end
	end)

	task.spawn(function()
		while true do
			task.wait(0.25)
			local now = os.clock()
			for model, state in pairs(mobs) do
				if model.Parent then
					updateMob(model, state, now)
				end
			end
		end
	end)
end

return Mobs
