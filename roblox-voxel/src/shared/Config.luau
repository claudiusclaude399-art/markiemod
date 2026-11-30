-- Global tuning values for Blockhaven. Shared by server and client.
local Config = {
	-- World shape
	BLOCK_SIZE = 4,        -- studs per block. Keep at 4: water uses Roblox Terrain, whose grid is 4 studs.
	CHUNK_SIZE = 16,       -- blocks per chunk side
	WORLD_HEIGHT = 64,     -- blocks
	SEA_LEVEL = 24,        -- blocks
	SEED = nil,            -- set a number for a fixed world, nil = random each server

	-- Streaming
	RENDER_DISTANCE = 3,   -- chunks around each player that are built
	CHUNK_BUILD_BUDGET = 0.008, -- seconds per frame the server may spend building chunks

	-- Player
	REACH = 5,             -- blocks
	STACK_SIZE = 64,
	INVENTORY_SLOTS = 36,  -- slots 1..9 are the hotbar
	WALK_SPEED = 16,
	SPRINT_SPEED = 24,
	RESPAWN_TIME = 3,
	FALL_SAFE_BLOCKS = 3,  -- falls up to this many blocks are free
	FALL_DAMAGE_PER_BLOCK = 6,
	FIST_DAMAGE = 8,

	-- Time
	DAY_LENGTH = 900,      -- seconds for a full day/night cycle
	START_TIME = 8,        -- ClockTime at server start

	-- Night creatures
	MOBS_ENABLED = true,
	MAX_MOBS = 8,
	MOB_HEALTH = 60,
	MOB_DAMAGE = 10,
	MOB_SPEED = 11,

	-- Remove the default Baseplate / SpawnLocation / Atmosphere from a new Studio template
	CLEAR_TEMPLATE = true,
}

return Config
