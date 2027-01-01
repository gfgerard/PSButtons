-- DualSensePrompts for Terminator: Resistance (UE 4.25, UE4SS)
-- The game picks prompt art in C++: TerminatorGameInstance.GamepadIconsMapping maps each gamepad FKey to
-- FGamepadImagePair { PSIcon, XBoxIcon } and GetGamepadIcon returns one side by platform. Instead of hooking
-- that, overwrite the Xbox side with the PS side, so every reader gets the PS5 art and nothing else about
-- the platform changes. Back/View keeps the game's own PS choice (PS5_Touch_Pad).

local TAG = "[DualSensePrompts] "
local function log(msg) print(TAG .. msg .. "\n") end

local APPLY = true   -- false: only dump what the game has
local DEBUG = false  -- true: dump the map, trace the first lookups, F7 probe
local GI_CLASS = "TerminatorGameInstance"

local function name(obj)
    if not obj or not obj:IsValid() then return "nil" end
    return obj:GetFullName()
end

local function forEachPair(gi, fn)
    local map = gi.GamepadIconsMapping
    local count = 0
    map:ForEach(function(key, value)
        count = count + 1
        fn(key:get(), value:get())
    end)
    return count
end

local function dump(gi, label)
    local n = forEachPair(gi, function(key, pair)
        log(string.format("%s %-28s PS=%s  XB=%s", label, key.KeyName:ToString(), name(pair.PSIcon), name(pair.XBoxIcon)))
    end)
    log(label .. " " .. n .. " entries, bAlwaysGamepadIcons=" .. tostring(gi.bAlwaysGamepadIcons))
end

local function swap(gi)
    local n = 0
    forEachPair(gi, function(_, pair)
        local ps = pair.PSIcon
        if ps and ps:IsValid() then
            pair.XBoxIcon = ps
            n = n + 1
        end
    end)
    log("swapped " .. n .. " Xbox icons for PS icons")
end

local done = {}
local function tryPatch()
    local gi = FindFirstOf(GI_CLASS)
    if not gi or not gi:IsValid() then return false end
    local addr = gi:GetAddress()
    if done[addr] then return false end
    done[addr] = true
    log("found " .. name(gi))
    local ok, err = pcall(function()
        if DEBUG then dump(gi, "before") end
        if APPLY then
            swap(gi)
            if DEBUG then dump(gi, "after ") end
        end
    end)
    if not ok then log("error: " .. tostring(err)) end
    return false
end

-- Keep checking: the GameInstance lives for the whole session, but don't assume it's ready when UE4SS starts.
LoopAsync(2000, function()
    tryPatch()
    return false
end)

-- Patch before the first icon lookup: the main-menu widgets ask for icons before the LoopAsync tick runs.
local traced = 0
local okH, errH = pcall(RegisterHook, "/Script/Terminator.TerminatorGameInstance:GetGamepadIcon",
    function(ctx, inKey)
        pcall(function()
            local gi = ctx:get()
            if not done[gi:GetAddress()] then tryPatch() end
        end)
        if DEBUG and traced < 5 then
            traced = traced + 1
            local ok, k = pcall(function() return inKey:get().KeyName:ToString() end)
            log("GetGamepadIcon(" .. (ok and k or "?") .. ")")
        end
    end)
log(okH and "hooked GetGamepadIcon" or ("GetGamepadIcon hook failed: " .. tostring(errH)))

-- Probe: what the game's own functions return now, and what the action-button widgets display.
local function probe()
    local gi = FindFirstOf(GI_CLASS)
    if not gi or not gi:IsValid() then return end
    for _, k in ipairs({ "Gamepad_FaceButton_Bottom", "Gamepad_LeftShoulder", "Gamepad_Special_Right" }) do
        local ok, res = pcall(function()
            local icon = gi:GetGamepadIcon({ KeyName = FName(k) })
            return name(icon)
        end)
        log("GetGamepadIcon(" .. k .. ") = " .. tostring(res) .. (ok and "" or " (error)"))
        local okN, resN = pcall(function()
            return gi:GetGamepadIconName({ KeyName = FName(k) }):ToString()
        end)
        log("GetGamepadIconName(" .. k .. ") = " .. tostring(resN) .. (okN and "" or " (error)"))
    end
    local live = 0
    for _, b in ipairs(FindAllOf("WB_ActionButton_C") or {}) do
        local full = b:GetFullName()
        if not full:find("WidgetArchetype", 1, true) and live < 15 then
            live = live + 1
            local okB, res = pcall(function() return name(b.Image_Button.Brush.ResourceObject) end)
            log("  " .. full .. " -> " .. tostring(res))
        end
    end
end
if DEBUG then
    RegisterKeyBind(Key.F7, function() ExecuteInGameThread(probe) end)
end

log("loaded")
