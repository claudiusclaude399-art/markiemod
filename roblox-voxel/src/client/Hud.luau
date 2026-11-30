-- Hotbar, inventory grid, crafting list, crosshair and break-progress UI.
local Players = game:GetService("Players")
local UserInputService = game:GetService("UserInputService")
local Workspace = game:GetService("Workspace")

local Hud = {}
Hud.__index = Hud

local SLOT = 52
local GAP = 4
local FONT = Enum.Font.GothamBold

local function corner(parent, r)
	local c = Instance.new("UICorner")
	c.CornerRadius = UDim.new(0, r or 6)
	c.Parent = parent
	return c
end

local function stroke(parent, color, thickness)
	local s = Instance.new("UIStroke")
	s.Color = color
	s.Thickness = thickness
	s.ApplyStrokeMode = Enum.ApplyStrokeMode.Border
	s.Parent = parent
	return s
end

local function label(parent, text, size, props)
	local l = Instance.new("TextLabel")
	l.BackgroundTransparency = 1
	l.Font = FONT
	l.Text = text
	l.TextSize = size
	l.TextColor3 = Color3.new(1, 1, 1)
	l.TextStrokeTransparency = 0.5
	for k, v in pairs(props or {}) do
		l[k] = v
	end
	l.Parent = parent
	return l
end

function Hud.new(Items, Recipes)
	local self = setmetatable({}, Hud)
	self.Items = Items
	self.Recipes = Recipes
	self.slots = {}
	self.selected = 1
	self.open = false
	self.picked = nil
	self.onSwap = nil   -- function(a, b)
	self.onCraft = nil  -- function(recipeIndex, times)
	self.widgets = {}   -- slot index -> list of widgets showing that slot

	local gui = Instance.new("ScreenGui")
	gui.Name = "BlockhavenHud"
	gui.ResetOnSpawn = false
	gui.IgnoreGuiInset = true
	gui.ZIndexBehavior = Enum.ZIndexBehavior.Sibling
	gui.Parent = Players.LocalPlayer:WaitForChild("PlayerGui")
	self.gui = gui

	self.scales = {}

	-- Crosshair
	local cross = Instance.new("Frame")
	cross.Name = "Crosshair"
	cross.AnchorPoint = Vector2.new(0.5, 0.5)
	cross.Position = UDim2.fromScale(0.5, 0.5)
	cross.Size = UDim2.fromOffset(18, 18)
	cross.BackgroundTransparency = 1
	cross.Parent = gui
	for _, size in ipairs({ UDim2.fromOffset(18, 2), UDim2.fromOffset(2, 18) }) do
		local bar = Instance.new("Frame")
		bar.AnchorPoint = Vector2.new(0.5, 0.5)
		bar.Position = UDim2.fromScale(0.5, 0.5)
		bar.Size = size
		bar.BorderSizePixel = 0
		bar.BackgroundColor3 = Color3.new(1, 1, 1)
		bar.BackgroundTransparency = 0.2
		bar.Parent = cross
	end
	self.crosshair = cross

	-- Break progress bar under the crosshair
	local progBack = Instance.new("Frame")
	progBack.AnchorPoint = Vector2.new(0.5, 0)
	progBack.Position = UDim2.new(0.5, 0, 0.5, 18)
	progBack.Size = UDim2.fromOffset(60, 6)
	progBack.BackgroundColor3 = Color3.new(0, 0, 0)
	progBack.BackgroundTransparency = 0.4
	progBack.BorderSizePixel = 0
	progBack.Visible = false
	progBack.Parent = gui
	corner(progBack, 3)
	local progFill = Instance.new("Frame")
	progFill.Size = UDim2.fromScale(0, 1)
	progFill.BackgroundColor3 = Color3.fromRGB(255, 255, 255)
	progFill.BorderSizePixel = 0
	progFill.Parent = progBack
	corner(progFill, 3)
	self.progBack, self.progFill = progBack, progFill

	-- Hotbar
	local hotbar = Instance.new("Frame")
	hotbar.Name = "Hotbar"
	hotbar.AnchorPoint = Vector2.new(0.5, 1)
	hotbar.Position = UDim2.new(0.5, 0, 1, -14)
	hotbar.Size = UDim2.fromOffset(9 * SLOT + 8 * GAP + 12, SLOT + 12)
	hotbar.BackgroundColor3 = Color3.fromRGB(16, 16, 20)
	hotbar.BackgroundTransparency = 0.35
	hotbar.Parent = gui
	corner(hotbar, 8)
	self.hotbarSlots = {}
	for i = 1, 9 do
		local w = self:makeSlot(hotbar, i, UDim2.fromOffset(6 + (i - 1) * (SLOT + GAP), 6), false)
		self.hotbarSlots[i] = w
		label(w.frame, tostring(i), 11, {
			Position = UDim2.fromOffset(4, 2),
			Size = UDim2.fromOffset(10, 12),
			TextXAlignment = Enum.TextXAlignment.Left,
			TextTransparency = 0.4,
			ZIndex = 4,
		})
	end

	self.itemName = label(gui, "", 18, {
		AnchorPoint = Vector2.new(0.5, 1),
		Position = UDim2.new(0.5, 0, 1, -(SLOT + 34)),
		Size = UDim2.fromOffset(400, 24),
		TextTransparency = 1,
		TextStrokeTransparency = 1,
	})

	self:buildInventory(gui)
	self:setSelected(1)

	-- Scale the containers (not the full-screen shade) to the screen size
	for _, obj in ipairs({ hotbar, self.itemName, self.panel }) do
		local sc = Instance.new("UIScale")
		sc.Parent = obj
		table.insert(self.scales, sc)
	end
	local function rescale()
		local v = Workspace.CurrentCamera.ViewportSize
		local value = math.clamp(math.min(v.X / 900, v.Y / 560), 0.55, 1.25)
		for _, sc in ipairs(self.scales) do
			sc.Scale = value
		end
	end
	rescale()
	Workspace.CurrentCamera:GetPropertyChangedSignal("ViewportSize"):Connect(rescale)
	return self
end

-- A slot widget: background, 3D block preview or item badge, count.
function Hud:makeSlot(parent, index, position, clickable)
	local frame = Instance.new(clickable and "TextButton" or "Frame")
	frame.Size = UDim2.fromOffset(SLOT, SLOT)
	frame.Position = position
	frame.BackgroundColor3 = Color3.fromRGB(44, 44, 52)
	frame.BackgroundTransparency = 0.15
	frame.BorderSizePixel = 0
	if clickable then
		frame.Text = ""
		frame.AutoButtonColor = true
	end
	frame.Parent = parent
	corner(frame, 6)
	local st = stroke(frame, Color3.fromRGB(90, 90, 100), 1.5)

	local vp = Instance.new("ViewportFrame")
	vp.Size = UDim2.new(1, -8, 1, -8)
	vp.Position = UDim2.fromOffset(4, 4)
	vp.BackgroundTransparency = 1
	vp.Ambient = Color3.fromRGB(170, 170, 170)
	vp.LightColor = Color3.new(1, 1, 1)
	vp.LightDirection = Vector3.new(-0.6, -1, -0.4)
	vp.ZIndex = 2
	vp.Parent = frame
	local cam = Instance.new("Camera")
	cam.FieldOfView = 30
	cam.CFrame = CFrame.lookAt(Vector3.new(4.2, 3.4, 4.2), Vector3.zero)
	cam.Parent = vp
	vp.CurrentCamera = cam
	local cube = Instance.new("Part")
	cube.Anchored = true
	cube.Size = Vector3.new(2, 2, 2)
	cube.TopSurface = Enum.SurfaceType.Smooth
	cube.BottomSurface = Enum.SurfaceType.Smooth
	cube.CFrame = CFrame.new()
	cube.Parent = nil

	local badge = Instance.new("Frame")
	badge.AnchorPoint = Vector2.new(0.5, 0.5)
	badge.Position = UDim2.fromScale(0.5, 0.5)
	badge.Size = UDim2.fromScale(0.72, 0.72)
	badge.BorderSizePixel = 0
	badge.Visible = false
	badge.ZIndex = 2
	badge.Parent = frame
	corner(badge, 8)
	local badgeText = label(badge, "", 12, {
		Size = UDim2.fromScale(1, 1),
		TextStrokeTransparency = 0.2,
		ZIndex = 3,
	})

	local count = label(frame, "", 14, {
		AnchorPoint = Vector2.new(1, 1),
		Position = UDim2.new(1, -4, 1, -2),
		Size = UDim2.fromOffset(30, 16),
		TextXAlignment = Enum.TextXAlignment.Right,
		TextStrokeTransparency = 0,
		ZIndex = 4,
	})

	local w = {
		frame = frame, stroke = st, viewport = vp, cube = cube,
		badge = badge, badgeText = badgeText, count = count, index = index,
	}
	self.widgets[index] = self.widgets[index] or {}
	table.insert(self.widgets[index], w)
	return w
end

local function drawSlot(Items, w, slot)
	local def = slot and slot.count > 0 and Items.get(slot.id)
	if not def then
		w.cube.Parent = nil
		w.badge.Visible = false
		w.count.Text = ""
		return
	end
	if def.kind == "block" then
		w.badge.Visible = false
		w.cube.Color = def.color
		w.cube.Material = def.material
		w.cube.Transparency = def.transparency and math.min(def.transparency, 0.4) or 0
		w.cube.Parent = w.viewport
	else
		w.cube.Parent = nil
		w.badge.Visible = true
		w.badge.BackgroundColor3 = def.color
		w.badgeText.Text = def.icon or def.name:sub(1, 3):upper()
	end
	w.count.Text = slot.count > 1 and tostring(slot.count) or ""
end

function Hud:buildInventory(gui)
	local Items, Recipes = self.Items, self.Recipes
	local gridW = 9 * SLOT + 8 * GAP
	local panelW = gridW + 24 + 290
	local panelH = 4 * SLOT + 3 * GAP + 14 + 76

	local shade = Instance.new("TextButton") -- Modal frees the mouse in first person
	shade.Name = "InventoryShade"
	shade.Text = ""
	shade.AutoButtonColor = false
	shade.Modal = true
	shade.Size = UDim2.fromScale(1, 1)
	shade.BackgroundColor3 = Color3.new(0, 0, 0)
	shade.BackgroundTransparency = 0.5
	shade.Visible = false
	shade.ZIndex = 1
	shade.Parent = gui
	self.shade = shade
	shade.MouseButton1Click:Connect(function()
		self:clearPick()
	end)

	local panel = Instance.new("Frame")
	panel.AnchorPoint = Vector2.new(0.5, 0.5)
	panel.Position = UDim2.fromScale(0.5, 0.45)
	panel.Size = UDim2.fromOffset(panelW, panelH)
	panel.BackgroundColor3 = Color3.fromRGB(24, 24, 30)
	panel.BorderSizePixel = 0
	panel.Active = true
	panel.Parent = shade
	self.panel = panel
	corner(panel, 10)
	stroke(panel, Color3.fromRGB(80, 80, 96), 2)

	label(panel, "Inventory", 18, {
		Position = UDim2.fromOffset(12, 8),
		Size = UDim2.fromOffset(gridW, 24),
		TextXAlignment = Enum.TextXAlignment.Left,
	})
	label(panel, "Crafting", 18, {
		Position = UDim2.fromOffset(gridW + 24, 8),
		Size = UDim2.fromOffset(270, 24),
		TextXAlignment = Enum.TextXAlignment.Left,
	})
	self.hoverLabel = label(panel, "Click two slots to swap them.  Shift-click a recipe to craft 8.", 13, {
		Position = UDim2.fromOffset(12, panelH - 30),
		Size = UDim2.fromOffset(panelW - 24, 20),
		TextXAlignment = Enum.TextXAlignment.Left,
		TextColor3 = Color3.fromRGB(190, 190, 205),
	})

	-- Slots 10..36 (3 rows), then hotbar 1..9 below a gap
	for i = 1, 36 do
		local row, col
		if i <= 9 then
			row, col = 3, i - 1
		else
			row, col = math.floor((i - 10) / 9), (i - 10) % 9
		end
		local y = 40 + row * (SLOT + GAP) + (row == 3 and 10 or 0)
		local w = self:makeSlot(panel, i, UDim2.fromOffset(12 + col * (SLOT + GAP), y), true)
		w.frame.MouseButton1Click:Connect(function()
			self:clickSlot(i)
		end)
		w.frame.MouseEnter:Connect(function()
			local s = self.slots[i]
			local def = s and s.count > 0 and Items.get(s.id)
			self.hoverLabel.Text = def and def.name or ""
		end)
	end

	local list = Instance.new("ScrollingFrame")
	list.Position = UDim2.fromOffset(gridW + 24, 40)
	list.Size = UDim2.fromOffset(278, panelH - 76)
	list.BackgroundTransparency = 1
	list.BorderSizePixel = 0
	list.ScrollBarThickness = 6
	list.CanvasSize = UDim2.new()
	list.AutomaticCanvasSize = Enum.AutomaticSize.Y
	list.Parent = panel
	local layout = Instance.new("UIListLayout")
	layout.Padding = UDim.new(0, 4)
	layout.SortOrder = Enum.SortOrder.LayoutOrder
	layout.Parent = list

	self.recipeButtons = {}
	for index, recipe in ipairs(Recipes) do
		local result = Items.get(recipe.result)
		local parts = {}
		for _, ing in ipairs(recipe.ingredients) do
			table.insert(parts, ing[2] .. " " .. Items.get(ing[1]).name)
		end
		local b = Instance.new("TextButton")
		b.LayoutOrder = index
		b.Size = UDim2.new(1, -10, 0, 40)
		b.BackgroundColor3 = Color3.fromRGB(50, 50, 60)
		b.BorderSizePixel = 0
		b.AutoButtonColor = true
		b.Font = FONT
		b.RichText = true
		b.TextSize = 13
		b.TextXAlignment = Enum.TextXAlignment.Left
		b.TextColor3 = Color3.new(1, 1, 1)
		b.Text = ("  %d× %s\n  <font color=\"#B4B4C8\" size=\"11\">%s</font>"):format(
			recipe.count, result.name, table.concat(parts, " + "))
		b.Parent = list
		corner(b, 6)
		b.MouseButton1Click:Connect(function()
			if self.onCraft then
				local shift = UserInputService:IsKeyDown(Enum.KeyCode.LeftShift)
					or UserInputService:IsKeyDown(Enum.KeyCode.RightShift)
				self.onCraft(index, shift and 8 or 1)
			end
		end)
		self.recipeButtons[index] = b
	end
end

function Hud:countOf(id)
	local n = 0
	for _, s in ipairs(self.slots) do
		if s.id == id then
			n = n + s.count
		end
	end
	return n
end

function Hud:refreshRecipes()
	for index, recipe in ipairs(self.Recipes) do
		local ok = true
		for _, ing in ipairs(recipe.ingredients) do
			if self:countOf(ing[1]) < ing[2] then
				ok = false
				break
			end
		end
		local b = self.recipeButtons[index]
		b.BackgroundColor3 = ok and Color3.fromRGB(46, 110, 64) or Color3.fromRGB(46, 46, 54)
		b.TextTransparency = ok and 0 or 0.45
		b.LayoutOrder = ok and index or index + 1000 -- craftable recipes float to the top
	end
end

function Hud:setInventory(slots)
	self.slots = slots
	for index, widgets in pairs(self.widgets) do
		for _, w in ipairs(widgets) do
			drawSlot(self.Items, w, slots[index])
		end
	end
	self:refreshRecipes()
	self:setSelected(self.selected, true)
end

function Hud:selectedId()
	local s = self.slots[self.selected]
	if s and s.count > 0 then
		return s.id
	end
	return nil
end

function Hud:setSelected(i, quiet)
	local changed = i ~= self.selected
	self.selected = i
	for n, w in ipairs(self.hotbarSlots) do
		w.stroke.Color = (n == i) and Color3.new(1, 1, 1) or Color3.fromRGB(90, 90, 100)
		w.stroke.Thickness = (n == i) and 3 or 1.5
	end
	if quiet and not changed then
		return
	end
	local id = self:selectedId()
	local def = id and self.Items.get(id)
	self.itemName.Text = def and def.name or ""
	self.itemName.TextTransparency = 0
	self.itemName.TextStrokeTransparency = 0.5
	local token = {}
	self.nameToken = token
	task.delay(2, function()
		if self.nameToken == token then
			self.itemName.TextTransparency = 1
			self.itemName.TextStrokeTransparency = 1
		end
	end)
end

function Hud:clearPick()
	if self.picked then
		for _, w in ipairs(self.widgets[self.picked] or {}) do
			w.stroke.Color = Color3.fromRGB(90, 90, 100)
		end
	end
	self.picked = nil
	self:setSelected(self.selected, true)
end

function Hud:clickSlot(i)
	if self.picked == nil then
		local s = self.slots[i]
		if s and s.count > 0 then
			self.picked = i
			for _, w in ipairs(self.widgets[i]) do
				w.stroke.Color = Color3.fromRGB(255, 210, 80)
			end
		end
	else
		local a = self.picked
		self:clearPick()
		if a ~= i and self.onSwap then
			self.onSwap(a, i)
		end
	end
end

function Hud:setInventoryOpen(open)
	self.open = open
	self.shade.Visible = open
	if not open then
		self:clearPick()
	end
end

function Hud:setProgress(p)
	if p and p > 0 then
		self.progBack.Visible = true
		self.progFill.Size = UDim2.fromScale(math.clamp(p, 0, 1), 1)
	else
		self.progBack.Visible = false
	end
end

function Hud:setCrosshairVisible(v)
	self.crosshair.Visible = v
end

return Hud
