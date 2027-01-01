-- DualSensePrompts for Life is Strange Remastered (UE 4.23, UE4SS)
-- Makes D9BFL.GetPlatform report PlayStation to prompt widgets only, so the game uses the PlayStation
-- prompt art it already ships while menus and gameplay still see PC.
--
-- Platforms enum (/Game/D9Resources/Platforms), read from the asset's DisplayNameMap:
--   0 PC, 1 PlayStation4, 2 PlayStation5, 3 XboxOne, 4 XboxSeriesX, 5 Switch, 6 Stadia, 7 UNIMPLEMENTED
-- In this UE4SS build the post callback of a blueprint-function hook never fires; the single callback
-- runs after the BP body, so the out param already holds the result and can be overwritten there.
-- GetPlatform's WorldContext is the calling object, which is what the allowlist filters on.
-- Spoofing every caller hides "Quit" in BP_LiS_Main_Menu_Widget (consoles have no quit).

local TAG = "[DualSensePrompts] "
local function log(msg) print(TAG .. msg .. "\n") end

local BFL_CLASS = "/Game/D9Resources/D9BFL.D9BFL_C"
local GET_PLATFORM = BFL_CLASS .. ":GetPlatform"
local FORCED_PLATFORM = 1 -- PlayStation4

-- Caller classes (substring of the class full name) that only use GetPlatform to pick prompt art.
local PROMPT_CALLERS = {
    "/Game/Packages/Widgets/FaceButtonAnimated.",
}

local hooked = false
local decisions = {} -- caller class -> true (spoofed) / false (left alone), cached per class

local function isPromptCaller(caller)
    for _, pattern in ipairs(PROMPT_CALLERS) do
        if caller:find(pattern, 1, true) then return true end
    end
    return false
end

local function tryHook()
    if hooked then return true end
    local cls = StaticFindObject(BFL_CLASS)
    if not cls or not cls:IsValid() then return false end
    hooked = true
    local ok, err = pcall(RegisterHook, GET_PLATFORM, function(ctx, worldContext, currentPlatform)
        local okC, caller = pcall(function() return worldContext:get():GetClass():GetFullName() end)
        caller = okC and caller or "<unknown>"
        local spoof = decisions[caller]
        if spoof == nil then
            spoof = isPromptCaller(caller)
            decisions[caller] = spoof
            log((spoof and "spoofing  " or "leaving   ") .. caller)
        end
        if spoof then currentPlatform:set(FORCED_PLATFORM) end
    end)
    log((ok and "hooked " or "hook failed ") .. GET_PLATFORM .. (ok and "" or (": " .. tostring(err))))
    return true
end

-- D9BFL is a blueprint, so it isn't loaded when UE4SS starts. Retry until it is.
LoopAsync(1000, function()
    return tryHook()
end)

log("loaded")
