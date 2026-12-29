--- @class Logger
--- @field EnabledLogLevels table<string, boolean|nil>
--- @field EnabledMods table<string, boolean|nil>
--- @field EnabledTopics table<string, boolean|nil>
local Logger = {
    EnabledLogLevels = {},
    EnabledMods = {},
    EnabledTopics = {},
    DispatchingLogEvent = false
}

local LogLevels = {"Debug", "Info", "Warning", "Error"}

function Logger:Log(moduleUuid, level, topic, ...)
    if self.EnabledLogLevels[level] == false then return end
    if self.EnabledMods[moduleUuid] == false then return end
    if self.EnabledTopics[topic] == false then return end

    local prevented = false
    if not self.DispatchingLogEvent then
        self.DispatchingLogEvent = true
        local evt = {
            Stopped = false,
            ActionPrevented = false,
            Module = moduleUuid,
            Topic = topic,
            Level = level,
            Message = {...}
        }
        local event = Ext.Events.Log
        local ok, err = pcall(event.Throw, event, evt)
        self.DispatchingLogEvent = false
        if not ok then error(err, 0) end
        prevented = evt.ActionPrevented
    end

    if not prevented then
        if level == "Error" then
            Ext.Log.PrintError(...)
        elseif level == "Warning" then
            Ext.Log.PrintWarning(...)
        else
            Ext.Log.Print(...)
        end
    end
end

function Logger:CreateLogModule(moduleUuid)
    local log = {}
    -- Forward compatibility with new functions
    setmetatable(log, {
        __index = Ext.Log,
    })
    log.Log = function (level, topic, ...)
        self:Log(moduleUuid, level, topic, ...)
    end
    log.Debug = function (...)
        self:Log(moduleUuid, "Debug", "", ...)
    end
    log.Print = function (...)
        self:Log(moduleUuid, "Info", "", ...)
    end
    log.PrintWarning = function (...)
        self:Log(moduleUuid, "Warning", "", ...)
    end
    log.PrintError = function (...)
        self:Log(moduleUuid, "Error", "", ...)
    end
    log.MakePrinter = function (level, topic)
        return function (...)
            self:Log(moduleUuid, level, topic, ...)
        end
    end
    log.SetLogLevel = function (level)
        self:SetLogLevel(level)
    end
    log.EnableModLogging = function (modUuid, enable)
        self.EnabledMods[modUuid] = enable
    end
    log.EnableTopic = function (topic, enable)
        self.EnabledTopics[topic] = enable
    end
    return log
end

function Logger:SetLogLevel(level)
    for threshold, name in ipairs(LogLevels) do
        if level == name then
            for i, key in ipairs(LogLevels) do
                self.EnabledLogLevels[key] = i >= threshold
            end
            return
        end
    end
    error("Unknown log level: " .. tostring(level))
end

function Logger:CreateUtilsCompatModule(ext, baseExt)
    local utils = {}
    setmetatable(utils, {
        __index = baseExt.Utils,
    })
    utils.Print = function (...)
        ext.Log.Print(...)
    end
    utils.PrintWarning = function (...)
        ext.Log.PrintWarning(...)
    end
    utils.PrintError = function (...)
        ext.Log.PrintError(...)
    end
    return utils
end

return Logger
