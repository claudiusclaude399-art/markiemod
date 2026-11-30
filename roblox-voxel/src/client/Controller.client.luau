-- Blockhaven client: targeting, mining, placing, hotbar input, camera mode, fall damage.
local Players = game:GetService("Players")
local RunService = game:GetService("RunService")
local UserInputService = game:GetService("UserInputService")
local StarterGui = game:GetService("StarterGui")
local Workspace = game:GetService("Workspace")
local ReplicatedStorage = game:GetService("ReplicatedStorage")

local Shared = ReplicatedStorage:WaitForChild("Shared")
local Config = require(Shared:WaitForChild("Config"))
local Items = require(Shared:WaitForChild("Items"))
local Recipes = require(Shared:WaitForChild("Recipes"))
local Hud = require(script.Parent:WaitForChild("Hud"))

local remoteFolder = ReplicatedStorage:WaitForChild("VoxelRemotes")
local R = {}
for _, name in ipairs({ "BreakBlock", "PlaceBlock", "SwapSlots", "Craft", "Attack", "FallDamage", "RequestSync", "InventoryUpdate" }) do
	R[name] = remoteFolder:WaitForChild(name)
end

local player = Players.LocalPlayer
local worldFolder = Workspace:WaitForChild("World")
local mobsFolder = Workspace:WaitForChild("Mobs")
local S = Config.BLOCK_SIZE

pcall(function()
	StarterGui:SetCoreGuiEnabled(Enum.CoreGuiType.Backpack, false)
end)

-- HUD ------------------------------------------------------------------------
local hud = Hud.new(Items, Recipes)
hud.onSwap = function(a, b)
	R.SwapSlots:FireServer(a, b)
end
hud.onCraft = function(index, times)
	R.Craft:FireServer(index, times)
end
R.InventoryUpdate.OnClientEvent:Connect(function(slots)
	hud:setInventory(slots)
end)
R.RequestSync:FireServer()

-- Camera ---------------------------------------------------------------------
local firstPerson = true
local function applyCamera()
	if firstPerson then
		player.CameraMinZoomDistance = 0.5
		player.CameraMaxZoomDistance = 0.5
		player.CameraMode = Enum.CameraMode.LockFirstPerson
	else
		player.CameraMode = Enum.CameraMode.Classic
		player.CameraMinZoomDistance = 10
		player.CameraMaxZoomDistance = 18
	end
end
applyCamera()

-- Targeting ------------------------------------------------------------------
local rayParams = RaycastParams.new()
rayParams.FilterType = Enum.RaycastFilterType.Include
rayParams.FilterDescendantsInstances = { worldFolder, mobsFolder }
rayParams.IgnoreWater = true

local selection = Instance.new("SelectionBox")
selection.LineThickness = 0.04
selection.Color3 = Color3.fromRGB(20, 20, 20)
selection.SurfaceColor3 = Color3.fromRGB(0, 0, 0)
selection.SurfaceTransparency = 1
selection.Parent = Workspace.CurrentCamera

local function headPosition()
	local char = player.Character
	local head = char and char:FindFirstChild("Head")
	return head and head.Position
end

local function getTarget()
	local head = headPosition()
	if not head then
		return nil
	end
	local cam = Workspace.CurrentCamera
	local mouse = UserInputService:GetMouseLocation()
	local ray = cam:ViewportPointToRay(mouse.X, mouse.Y)
	local result = Workspace:Raycast(ray.Origin, ray.Direction * 250, rayParams)
	if not result or (result.Position - head).Magnitude > Config.REACH * S + 1 then
		return nil
	end
	local inst = result.Instance
	if inst:IsDescendantOf(mobsFolder) then
		local model = inst
		while model.Parent ~= mobsFolder do
			model = model.Parent
		end
		return { kind = "mob", model = model }
	end
	local id = Items.getByName(inst.Name)
	if not id then
		return nil
	end
	local p = inst.Position
	local x, y, z = math.floor(p.X / S), math.floor(p.Y / S), math.floor(p.Z / S)
	local n = result.Normal
	return {
		kind = "block",
		part = inst,
		id = id.id,
		x = x, y = y, z = z,
		px = x + math.round(n.X), py = y + math.round(n.Y), pz = z + math.round(n.Z),
	}
end

-- Input ----------------------------------------------------------------------
local mining = false
local breaking = nil -- { x, y, z, progress }
local cooldown = 0
local rmbDown = nil  -- { time, position }

local NUMBER_KEYS = {
	[Enum.KeyCode.One] = 1, [Enum.KeyCode.Two] = 2, [Enum.KeyCode.Three] = 3,
	[Enum.KeyCode.Four] = 4, [Enum.KeyCode.Five] = 5, [Enum.KeyCode.Six] = 6,
	[Enum.KeyCode.Seven] = 7, [Enum.KeyCode.Eight] = 8, [Enum.KeyCode.Nine] = 9,
}

local function setSprint(on)
	local char = player.Character
	local hum = char and char:FindFirstChildOfClass("Humanoid")
	if hum then
		hum.WalkSpeed = on and Config.SPRINT_SPEED or Config.WALK_SPEED
	end
end

local function placeBlock()
	local t = getTarget()
	if not t or t.kind ~= "block" then
		return
	end
	local id = hud:selectedId()
	if not id or not Items.isPlaceable(id) then
		return
	end
	R.PlaceBlock:FireServer(t.px, t.py, t.pz, hud.selected)
end

UserInputService.InputBegan:Connect(function(input, processed)
	if input.KeyCode == Enum.KeyCode.E and not UserInputService:GetFocusedTextBox() then
		hud:setInventoryOpen(not hud.open)
		mining = false
		return
	end
	if processed or hud.open then
		return
	end
	local key = NUMBER_KEYS[input.KeyCode]
	if key then
		hud:setSelected(key)
	elseif input.KeyCode == Enum.KeyCode.V then
		firstPerson = not firstPerson
		applyCamera()
	elseif input.KeyCode == Enum.KeyCode.LeftControl then
		setSprint(true)
	elseif input.UserInputType == Enum.UserInputType.MouseButton1 then
		mining = true
		local t = getTarget()
		if t and t.kind == "mob" then
			R.Attack:FireServer(t.model, hud.selected)
		end
	elseif input.UserInputType == Enum.UserInputType.MouseButton2 then
		rmbDown = { time = os.clock(), position = UserInputService:GetMouseLocation() }
		if firstPerson then
			placeBlock()
			rmbDown = nil
		end
	end
end)

UserInputService.InputEnded:Connect(function(input)
	if input.UserInputType == Enum.UserInputType.MouseButton1 then
		mining = false
	elseif input.UserInputType == Enum.UserInputType.MouseButton2 and rmbDown then
		-- In third person RMB-drag turns the camera, so only a quick click places
		local moved = (UserInputService:GetMouseLocation() - rmbDown.position).Magnitude
		if os.clock() - rmbDown.time < 0.3 and moved < 6 and not hud.open then
			placeBlock()
		end
		rmbDown = nil
	elseif input.KeyCode == Enum.KeyCode.LeftControl then
		setSprint(false)
	end
end)

UserInputService.InputChanged:Connect(function(input, processed)
	if input.UserInputType == Enum.UserInputType.MouseWheel and firstPerson and not hud.open and not processed then
		local dir = input.Position.Z > 0 and -1 or 1
		hud:setSelected((hud.selected - 1 + dir) % 9 + 1)
	end
end)

-- Per-frame update -------------------------------------------------------------
RunService.RenderStepped:Connect(function(dt)
	hud:setCrosshairVisible(firstPerson and not hud.open)
	cooldown = math.max(0, cooldown - dt)

	local t = (not hud.open) and getTarget() or nil
	if t and t.kind == "block" then
		selection.Adornee = t.part
	else
		selection.Adornee = nil
	end

	if mining and t and t.kind == "block" and cooldown <= 0 then
		if not breaking or breaking.x ~= t.x or breaking.y ~= t.y or breaking.z ~= t.z then
			breaking = { x = t.x, y = t.y, z = t.z, progress = 0 }
		end
		local time = Items.breakTime(t.id, hud:selectedId())
		breaking.progress = breaking.progress + dt / time
		if breaking.progress >= 1 then
			R.BreakBlock:FireServer(t.x, t.y, t.z, hud.selected)
			breaking = nil
			cooldown = 0.15
		end
	else
		breaking = nil
	end

	local p = breaking and breaking.progress or 0
	hud:setProgress(p)
	selection.SurfaceTransparency = 1 - 0.55 * p
end)

-- Fall damage (measured here, applied by the server) ----------------------------
local function watchCharacter(char)
	local hum = char:WaitForChild("Humanoid")
	local root = char:WaitForChild("HumanoidRootPart")
	hum.WalkSpeed = Config.WALK_SPEED
	local peak = nil
	hum.StateChanged:Connect(function(_, new)
		if new == Enum.HumanoidStateType.Freefall then
			peak = root.Position.Y
		elseif new == Enum.HumanoidStateType.Landed and peak then
			local blocks = (peak - root.Position.Y) / S
			peak = nil
			if blocks > Config.FALL_SAFE_BLOCKS then
				R.FallDamage:FireServer(blocks)
			end
		elseif new == Enum.HumanoidStateType.Swimming or new == Enum.HumanoidStateType.Climbing then
			peak = nil
		end
	end)
	local conn
	conn = RunService.Heartbeat:Connect(function()
		if not char.Parent then
			conn:Disconnect()
		elseif peak and root.Position.Y > peak then
			peak = root.Position.Y
		end
	end)
end

if player.Character then
	task.spawn(watchCharacter, player.Character)
end
player.CharacterAdded:Connect(watchCharacter)
