-- DualSensePrompts for Luto (UE 5.5, UE4SS)
-- Gamepad prompts are rich-text images from /Game/Misc/Icons/ActionIconsGamepadDataTable (RichImageRow).
-- Every action has an Xbox row "<Action>.Gamepad" and a PS5 row "<Action>.GamepadPS5" (the PS5 port's art).
-- The PC build shows the ".Gamepad" rows, so copy each PS5 row's texture into its Xbox row.
-- LutoGameInstance_C.Platform is left alone: setting it to PS5 also switches menus to console mode
-- (no "Salir al escritorio", console graphics options).

local TAG = "[DualSensePrompts] "
local function log(msg) print(TAG .. msg .. "\n") end

local TABLE = "/Game/Misc/Icons/ActionIconsGamepadDataTable.ActionIconsGamepadDataTable"
local XBOX_SUFFIX, PS5_SUFFIX = ".Gamepad", ".GamepadPS5"

local function objName(o)
    return (o and o:IsValid()) and o:GetFName():ToString() or "nil"
end

local patched = {}

local function patchTable(dt)
    local ps5 = {}
    dt:ForEachRow(function(rowName, row)
        local name = tostring(rowName)
        if name:sub(-#PS5_SUFFIX) == PS5_SUFFIX then
            ps5[name:sub(1, -#PS5_SUFFIX - 1)] = row.Brush.ResourceObject
        end
    end)
    local n, kept = 0, 0
    dt:ForEachRow(function(rowName, row)
        local name = tostring(rowName)
        if name:sub(-#XBOX_SUFFIX) == XBOX_SUFFIX then
            local tex = ps5[name:sub(1, -#XBOX_SUFFIX - 1)]
            if tex and tex:IsValid() then
                if objName(row.Brush.ResourceObject) ~= objName(tex) then
                    row.Brush.ResourceObject = tex
                    n = n + 1
                else
                    kept = kept + 1 -- sticks: the PS5 rows reuse the Xbox art
                end
            end
        end
    end)
    log("patched " .. n .. " rows (" .. kept .. " already shared) in " .. dt:GetFName():ToString())
end

local function tryPatch()
    local dt = StaticFindObject(TABLE)
    if not dt or not dt:IsValid() then return false end
    local addr = dt:GetAddress()
    if patched[addr] then return false end
    patched[addr] = true
    local ok, err = pcall(patchTable, dt)
    if not ok then log("error: " .. tostring(err)) end
    return false
end

-- The table loads with the first widget that uses it; patch as soon as it exists (and again if it's reloaded).
LoopAsync(100, function()
    ExecuteInGameThread(tryPatch)
    return false
end)

log("loaded")
