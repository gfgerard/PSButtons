-- PromptProbe for Luto (UE 5.5, UE4SS): find how the game picks gamepad prompt art.
-- Dumps the Platform enum, loaded textures that look like button glyphs, the icon DataTables and decorators,
-- and every function whose name hints at platform/gamepad/icon selection. F7 = dump again.

local TAG = "[PromptProbe] "
local function log(msg) print(TAG .. msg .. "\n") end

local TEX_PATTERN = { "xbox", "ps4", "ps5", "playstation", "dualsense", "gamepad", "controller", "button", "/icons/", "key_", "input" }
local FN_PATTERN = { "platform", "gamepad", "controller", "icon", "glyph", "inputdevice", "inputtype", "usinggamepad" }

local function matches(s, patterns)
    s = s:lower()
    for _, p in ipairs(patterns) do
        if s:find(p, 1, true) then return true end
    end
    return false
end

local function dumpEnum()
    local e = StaticFindObject("/Game/Blueprints/Enums/Platform.Platform")
    if not e or not e:IsValid() then log("Platform enum not loaded") return end
    local ok, err = pcall(function()
        e:ForEachName(function(name, value)
            log(string.format("enum Platform %d = %s", value, name:ToString()))
        end)
    end)
    if not ok then log("enum error: " .. tostring(err)) end
    local okD, errD = pcall(function()
        e.DisplayNameMap:ForEach(function(k, v)
            log("enum Platform display " .. k:get():ToString() .. " = " .. v:get():ToString())
        end)
    end)
    if not okD then log("DisplayNameMap error: " .. tostring(errD)) end
end

local function dumpTextures()
    local n = 0
    for _, t in ipairs(FindAllOf("Texture2D") or {}) do
        local full = t:GetFullName()
        if full:find("/Game/", 1, true) and matches(full, TEX_PATTERN) then
            n = n + 1
            log("tex " .. full)
        end
    end
    log("textures matched: " .. n)
end

local function dumpTables()
    for _, path in ipairs({
        "/Game/Misc/Icons/ActionIconsGamepadDataTable.ActionIconsGamepadDataTable",
        "/Game/Misc/Icons/ActionIconsKeyboardMouseDataTable.ActionIconsKeyboardMouseDataTable",
        "/Game/Misc/Icons/IconsDataTable.IconsDataTable",
    }) do
        local dt = StaticFindObject(path)
        log("table " .. path .. " loaded=" .. tostring(dt ~= nil and dt:IsValid()))
        if dt and dt:IsValid() then
            local ok, err = pcall(function()
                dt:ForEachRow(function(rowName, row)
                    local okR, res = pcall(function()
                        local o = row.Brush.ResourceObject
                        return (o and o:IsValid()) and o:GetFullName() or "nil"
                    end)
                    log("  row " .. tostring(rowName) .. " -> " .. tostring(okR and res or ("err " .. tostring(res))))
                end)
            end)
            if not ok then log("  error: " .. tostring(err)) end
        end
    end
    for _, cls in ipairs({ "ActionIconsGamepadDecorator_C", "ActionIconsKeyboardMouseDecorator_C", "RichTextBlockImageDecorator" }) do
        for _, d in ipairs(FindAllOf(cls) or {}) do
            local ok, set = pcall(function() return d.ImageSet end)
            log("decorator " .. d:GetFullName() .. " ImageSet=" ..
                ((ok and set and set:IsValid()) and set:GetFullName() or "?"))
        end
    end
end

local function dumpFunctions()
    local n = 0
    ForEachUObject(function(obj)
        local okC, cname = pcall(function() return obj:GetClass():GetFName():ToString() end)
        if okC and cname == "Function" then
            local full = obj:GetFullName()
            if (full:find("/Game/", 1, true) or full:find("/Script/Luto", 1, true)) and matches(obj:GetFName():ToString(), FN_PATTERN) then
                n = n + 1
                log("fn " .. full)
            end
        end
    end)
    log("functions matched: " .. n)
end

local function dumpGameInstance()
    local gi = FindFirstOf("LutoGameInstance_C")
    if not gi or not gi:IsValid() then log("LutoGameInstance_C not found") return end
    log("gi " .. gi:GetFullName())
    gi:GetClass():ForEachProperty(function(prop)
        local pname = prop:GetFName():ToString()
        local ptype = prop:GetClass():GetFName():ToString()
        local ok, v = pcall(function()
            local val = gi[pname]
            if type(val) == "userdata" then
                local okS, s = pcall(function() return val:ToString() end)
                if okS then return s end
                local okN, n = pcall(function() return val:GetFullName() end)
                return okN and n or tostring(val)
            end
            return tostring(val)
        end)
        log(string.format("  gi.%s (%s) = %s", pname, ptype, ok and v or "?"))
    end)
end

local function dumpWidgets()
    for _, cname in ipairs({ "WB_LutoMenu_C", "WB_PauseMenu_C", "WB_SingleUserInput_C", "WB_UserInputsList_C" }) do
        local cls = StaticFindObject
        local insts = FindAllOf(cname) or {}
        log("class " .. cname .. " instances=" .. #insts)
        if #insts > 0 then
            insts[1]:GetClass():ForEachFunction(function(fn)
                log("  fn " .. fn:GetFName():ToString())
            end)
        end
    end
    local seen = {}
    for _, w in ipairs(FindAllOf("UserWidget") or {}) do
        local full = w:GetFullName()
        local c = w:GetClass():GetFName():ToString()
        if not full:find("WidgetArchetype", 1, true) and not full:find("Default__", 1, true) and not seen[c] then
            seen[c] = true
            local ok, vis = pcall(function() return w.Visibility end)
            log("userwidget " .. c .. " vis=" .. tostring(ok and vis or "?") .. "  " .. full)
        end
    end
    for _, w in ipairs(FindAllOf("Widget") or {}) do
        local full = w:GetFullName()
        if full:find("WB_LutoMenu_C_", 1, true) and (full:sub(-9) == ".Quit_Btn" or full:sub(-12) == ".Credits_Btn") then
            local okS, slot = pcall(function() local sl = w.Slot; return (sl and sl:IsValid()) and sl:GetFullName() or "nil" end)
            local okP, par = pcall(function() local pp = w:GetParent(); return (pp and pp:IsValid()) and pp:GetFName():ToString() or "nil" end)
            log("slotcheck " .. full:match("[^.]+$") .. " slot=" .. tostring(okS and slot or "?") .. " parent=" .. tostring(okP and par or "?"))
        end
    end
    local n = 0
    for _, w in ipairs(FindAllOf("Widget") or {}) do
        local full = w:GetFullName()
        if (full:find("WB_LutoMenu_C_", 1, true) or full:find("WB_PauseMenu_C_", 1, true)) and n < 2000 then
            n = n + 1
            local ok, vis = pcall(function() return w.Visibility end)
            local okI, idx = pcall(function() return w.ActiveWidgetIndex end)
            if okI and idx ~= nil then vis = tostring(vis) .. " idx=" .. tostring(idx) end
            log(string.format("  w %s vis=%s", full:gsub("^.-WidgetTree_%d+%.", ""), tostring(ok and vis or "?")))
        end
    end
end

local function dumpAll()
    log("---- dump ----")
    for _, f in ipairs({ dumpTables }) do
        local ok, err = pcall(f)
        if not ok then log("error: " .. tostring(err)) end
    end
    log("---- end ----")
end

local dumps = 0
LoopAsync(20000, function()
    dumps = dumps + 1
    ExecuteInGameThread(dumpAll)
    return dumps >= 2
end)
local seenTex = {}
for _, fn in ipairs({ "/Script/UMG.Image:SetBrushFromTexture", "/Script/UMG.Image:SetBrushResourceObject", "/Script/UMG.Image:SetBrush", "/Script/UMG.Image:SetBrushFromSoftTexture" }) do
    local okH, errH = pcall(RegisterHook, fn, function(ctx, a)
        local okT, t = pcall(function()
            local v = a:get()
            local okN, n = pcall(function() return v:GetFullName() end)
            if okN then return n end
            local okB, b = pcall(function() return v.ResourceObject:GetFullName() end)
            return okB and b or tostring(v)
        end)
        local key = fn .. tostring(okT and t or "?")
        if not seenTex[key] then
            seenTex[key] = true
            local okW, w = pcall(function() return ctx:get():GetFullName() end)
            log("brush " .. fn:match("[^:]+$") .. " " .. tostring(okT and t or "?") .. " on " .. tostring(okW and w or "?"))
        end
    end, function() end)
    log((okH and "hooked " or "hook failed ") .. fn)
end

local hookedSet = false
local function hookSetPlatform()
    if hookedSet then return true end
    if not StaticFindObject("/Game/Blueprints/LutoGameInstance.LutoGameInstance_C:SetPlatform") then return false end
    hookedSet = true
    local ok, err = pcall(RegisterHook, "/Game/Blueprints/LutoGameInstance.LutoGameInstance_C:SetPlatform", function(ctx, ...)
        local parts = {}
        for i, a in ipairs({ ... }) do
            local okA, v = pcall(function() return a:get() end)
            if okA and type(v) == "userdata" then
                local okS, s = pcall(function() return v:ToString() end)
                v = okS and s or tostring(v)
            end
            parts[#parts + 1] = tostring(okA and v or "?")
        end
        log("SetPlatform(" .. table.concat(parts, ", ") .. ") gi.Platform now? see dump")
        ExecuteInGameThread(dumpGameInstance)
    end)
    log(ok and "hooked SetPlatform" or ("SetPlatform hook failed: " .. tostring(err)))
    return true
end
LoopAsync(500, hookSetPlatform)

RegisterKeyBind(Key.F7, function() ExecuteInGameThread(dumpAll) end)
log("loaded")
