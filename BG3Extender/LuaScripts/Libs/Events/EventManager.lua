local _I = Ext._Internal
local SubscribableEvent = Ext.CoreLib("Events/SubscribableEvent")
local MissingSubscribableEvent = Ext.CoreLib("Events/MissingSubscribableEvent")
local NetworkManager = Ext.CoreLib("NetworkManager")

--- @class EventManager
--- @field Events table<string, SubscribableEvent>
--- @field NetListeners table<string, fun(string, string, number)[]>
--- @field ConsoleCommandListeners table<string, fun(...)[]>
--- @field EventsById SubscribableEvent[]
local EventManager = {}

function EventManager:Instantiate()
    return {
        Events = {},
        NetListeners = {},
        ConsoleCommandListeners = {},
        EventsById = {}
    }
end


function EventManager:ThrowEvent(event)
    self.Events[event.Name]:Throw(event)
end


function EventManager:RegisterEngineEvent(event, id)
    local ev = SubscribableEvent:New(event, #self.EventsById + 1, id)
    self.Events[event] = ev
    table.insert(self.EventsById, ev)
end


function EventManager:RegisterEvents()
    for name,id in pairs(_I.EngineInternals.GetPublishedEvents()) do
        self:RegisterEngineEvent(name, id)
    end
    
    for i,ev in pairs(_I._PublishedLocalEvents) do
        self:RegisterEngineEvent(ev, nil)
    end

    -- Support for Ext.RegisterConsoleCommand()
    self.Events.DoConsoleCommand:Subscribe(function (e)
        self:DoConsoleCommand(e.Command)
    end)

    -- Support for Ext.RegisterNetListener()
    self.Events.NetMessage:Subscribe(function (e)
        self:NetMessageReceived(e.Channel, e.Payload, e.UserID)
    end)

    local oldSubscribe = self.Events.NetMessage.Subscribe
    self.Events.NetMessage.Subscribe = function (self, handler, opts)
        _PW("Ext.Events.NetMessage.Subscribe() is deprecated; consider using Ext.Net.CreateChannel() instead")
        return oldSubscribe(self, handler, opts)
    end

    NetworkManager:RegisterEvents()
end


function EventManager:RegisterNetListener(channel, fn)
    if self.NetListeners[channel] == nil then
        self.NetListeners[channel] = {}
    end

    table.insert(self.NetListeners[channel], fn)
    _PW("Ext.RegisterNetListener(" .. channel .. ") is deprecated; consider using Ext.Net.CreateChannel() instead")
end

-- Bound these dispatch loops to the listeners present at entry.
-- Callbacks registered during a dispatch start with the next message or command.
if Ext.Config.PerfMessagesEnabled then

    -- Separate profiler-enabled version for perf reasons
    function EventManager:NetMessageReceived(channel, payload, userId)
        if self.NetListeners[channel] ~= nil then
            local listeners = self.NetListeners[channel]
            for i = 1, #listeners do
                local callback = listeners[i]
                local startTime = Ext.Timer.MicrosecTime()
                local ok, err = xpcall(callback, debug.traceback, channel, payload, userId)
                local took = Ext.Timer.MicrosecTime() - startTime
                if not ok then
                    _PE("Error during NetMessage dispatch: ", err)
                else
                    if _I.Profiler:ShouldLikelyReport(took) then
                        local source, line = Ext.Types.GetFunctionLocation(callback)
                        _I.Profiler:Report(took, "Dispatching net message on channel " .. channel .. " (" .. source .. ":" .. line .. ")")
                    end
                end
            end
        end
    end

else

    function EventManager:NetMessageReceived(channel, payload, userId)
        if self.NetListeners[channel] ~= nil then
            local listeners = self.NetListeners[channel]
            for i = 1, #listeners do
                local callback = listeners[i]
                local ok, err = xpcall(callback, debug.traceback, channel, payload, userId)
                if not ok then
                    _PE("Error during NetMessage dispatch: ", err)
                end
            end
        end
    end

end

function EventManager:DoConsoleCommand(cmd)
    local params = {}
    for param in string.gmatch(cmd, "%S+") do
        table.insert(params, param)
    end

    if #params == 0 then return end

    local listeners = self.ConsoleCommandListeners[params[1]]
    if listeners ~= nil then
        for i = 1, #listeners do
            local callback = listeners[i]
            local status, result = xpcall(callback, debug.traceback, table.unpack(params))
            if not status then
                _PE("Error during console command callback: ", result)
            end
        end
    else
        _PE("Console command does not exist: " .. params[1])
    end
end


function EventManager:RegisterConsoleCommand(cmd, fn)
    if self.ConsoleCommandListeners[cmd] == nil then
        self.ConsoleCommandListeners[cmd] = {}
    end

    table.insert(self.ConsoleCommandListeners[cmd], fn)
end


function EventManager:Expose()
    Ext.RegisterNetListener = function (channel, fn)
        self:RegisterNetListener(channel, fn)
    end

    Ext.RegisterConsoleCommand = function (cmd, fn)
        self:RegisterConsoleCommand(cmd, fn)
    end
    
    _I._ThrowEvent = function (event)
        self:ThrowEvent(event)
    end

    _I._NetMessageReceived = function (channel, payload, userId)
        self:NetMessageReceived(channel, payload, userId)
    end

    _I.DoConsoleCommand = function (cmd)
        self:DoConsoleCommand(cmd)
    end
end


function EventManager:CreateEventTable()
    local events = {}
    setmetatable(events, {
        __index = function (_, event)
            return self.Events[event] or MissingSubscribableEvent:New(event)
        end,

        __newindex = function (_, k, v)
            error("Cannot write to Ext.Events directly!")
        end
    })
    return events
end


return Class.Create(EventManager)
