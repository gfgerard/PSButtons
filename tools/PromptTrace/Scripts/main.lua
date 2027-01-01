-- PromptTrace: debug-only UE4SS mod. Logs which textures and visibility the game applies to prompt widgets,
-- so a test can tell what icon is on screen without reading pixels. Not shipped with any game profile.

local TAG = "[PromptTrace] "
local function log(msg) print(TAG .. msg .. "\n") end

-- Outer-path substrings of widgets worth tracing.
local WATCH = { "FaceButton", "Prompt", "ActionButton" }

local function watched(fullName)
    for _, w in ipairs(WATCH) do
        if fullName:find(w, 1, true) then return true end
    end
    return false
end

local function shortName(obj)
    local ok, n = pcall(function() return obj:GetFullName() end)
    if not ok or not n then return "<?>" end
    return (n:gsub("^%S+ ", ""):gsub("^/Engine/Transient%.GameEngine_%d+:", ""))
end

local last = {}

RegisterHook("/Script/UMG.Image:SetBrushFromTexture", function(self, texture)
    local img = self:get()
    local name = shortName(img)
    if not watched(name) then return end
    local tex = texture:get()
    local texName = (tex and tex:IsValid()) and tex:GetFName():ToString() or "None"
    if last[name] ~= texName then
        last[name] = texName
        log("texture " .. texName .. "  <- " .. name)
    end
end)

RegisterHook("/Script/UMG.Widget:SetVisibility", function(self, visibility)
    local w = self:get()
    local name = shortName(w)
    if not watched(name) then return end
    local key = name .. "#vis"
    local v = tostring(visibility:get())
    if last[key] ~= v then
        last[key] = v
        log("visibility " .. v .. "  <- " .. name)
    end
end)

log("loaded")
