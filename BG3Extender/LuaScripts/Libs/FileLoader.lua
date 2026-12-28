--- @class FileLoader
local FileLoader = {
    LoadedFiles = {}
}

function FileLoader:Require(mod, path)
    local fullName, owner
    if path == nil then
        if mod:sub(1, 10) == "builtin://" then
            fullName = mod
        else
            if ModuleUUID == nil then
                error("Ext.Require() called without a mod, but the current mod UUID is not known!");
            end
        
            owner = ModuleUUID
            fullName = owner .. "/" .. mod
        end
    else
        fullName = mod .. "/" .. path
    end

    local loaded = self.LoadedFiles[fullName]
    if loaded ~= nil then
        return table.unpack(loaded, 1, loaded.n)
    end
    
    local env
    -- LuaJIT workaround
    if getfenv ~= nil then
        env = getfenv(2)
    end

    if path == nil then
        loaded = table.pack(Ext.Utils.Include(owner, mod, env))
    else
        loaded = table.pack(Ext.Utils.Include(mod, path, env))
    end

    self.LoadedFiles[fullName] = loaded
    return table.unpack(loaded, 1, loaded.n)
end

return FileLoader
