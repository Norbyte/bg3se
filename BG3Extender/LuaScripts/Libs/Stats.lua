Ext.Stats.LoadStatsFile = function (path, debug)
    local file = Ext.IO.LoadFile(path, "data")
    if file == nil then
        error("Couldn't load stats file: " .. tostring(path), 2)
    end

    local object = nil
    local entry = nil

    -- Only a directive at the start of a line is active. Comments and
    -- unrelated lines must not discard a pending name before its type.
    if string.sub(file, 1, 3) == "\239\187\191" then file = string.sub(file, 4) end
    for line in string.gmatch(file, "[^\r\n]+") do
        local key, value = string.match(line, '^%s*data%s+"([^"]+)"%s+"([^"]*)"')
        local name = not key and string.match(line, '^%s*new%s+entry%s+"([^"]+)"')
        if key then
            if object then
                if debug then print("\027[0;90m  Set: " .. key .. " = " .. value) end
                object:SetRawAttribute(key, value)
            end
        elseif name or string.find(line, "^%s*new%s+entry%f[%W]") then
            -- A malformed header still ends the prior block. Ignore its
            -- attributes until the next valid name instead of editing the old entry.
            if object then Ext.Stats.Sync(object.Name) end
            entry = name
            object = name and Ext.Stats.Get(name, -1, false) or nil
            if not name and debug then Ext.Utils.PrintWarning("Invalid entry header: " .. line) end
            if object and debug then print("\027[0;37mUpdate existing entry: " .. entry) end
        else
            local kind = string.match(line, '^%s*type%s+"([^"]+)"')
            local base = string.match(line, '^%s*using%s+"([^"]+)"')
            if kind then
                if not object and entry then
                    if debug then print("\027[0;33mCreate new entry: " .. entry .. ", type " .. kind) end
                    object = Ext.Stats.Create(entry, kind)
                end
            elseif base then
                if object then
                    if debug then print("\027[0;90m  Inherit from: " .. base) end
                    object:CopyFrom(base)
                end
            elseif debug and string.find(line, "%S") and not string.find(line, "^%s*//") then
                Ext.Utils.PrintWarning("Unrecognized line: " .. line)
            end
        end
    end

    if object ~= nil then
        Ext.Stats.Sync(object.Name)
    end
end
