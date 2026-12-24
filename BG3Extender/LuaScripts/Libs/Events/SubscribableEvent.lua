local _I = Ext._Internal

--- @class SubscriptionData
--- @field Handler fun()
--- @field Index integer
--- @field Priority number
--- @field Once boolean
--- @field Fired boolean|nil One-shot handler that already ran
--- @field Options table
--- @field Prev SubscriptionData
--- @field Next SubscriptionData


--- @class SubscribableEvent
--- @field First SubscriptionData
--- @field NextIndex integer
--- @field IdPrefix integer
--- @field EngineId integer|nil
--- @field Name string
--- @field PendingDeletions integer[]
--- @field PendingAdds SubscriptionData[]
--- @field EnterCount integer
local SubscribableEvent = {}

---@param name string
---@param idPrefix integer|nil
---@param engineId integer|nil
---@return SubscribableEvent
function SubscribableEvent:Instantiate(name, idPrefix, engineId)
    return {
        First = nil,
        NextIndex = 1,
        IdPrefix = idPrefix or Ext.Math.Random(1, 0xfffffff),
        EngineId = engineId,
        Name = name,
        PendingDeletions = {},
        PendingAdds = {},
        EnterCount = 0
    }
end

function SubscribableEvent:Subscribe(handler, opts)
    opts = opts or {}
    local priority = tonumber(opts.Priority or 100)
    if priority == nil then
        error("Event subscription priority must be a number, not " .. type(opts.Priority), 2)
    end

    local index = self.NextIndex
    self.NextIndex = self.NextIndex + 1

    local sub = {
        Handler = handler,
        Index = index,
        Priority = priority,
        Once = opts.Once or false,
        Options = opts
    }

    if self.EnterCount == 0 then
        self:DoSubscribe(sub)
    else
        table.insert(self.PendingAdds, sub)
    end

    return index | (self.IdPrefix << 32)
end

function SubscribableEvent:FirstSubscriberAdded()
    if self.EngineId ~= nil then
        _I.EngineInternals.ActivateEvent(self.EngineId)
    end
end

function SubscribableEvent:LastSubscriberRemoved()
    if self.EngineId ~= nil then
        _I.EngineInternals.DeactivateEvent(self.EngineId)
    end
end

---@param node SubscriptionData
---@param sub SubscriptionData
function SubscribableEvent:DoSubscribeBefore(node, sub)
    sub.Prev = node.Prev
    sub.Next = node
    
    if node.Prev ~= nil then
        node.Prev.Next = sub
    else
        self.First = sub
    end

    node.Prev = sub
end

---@param sub SubscriptionData
function SubscribableEvent:DoSubscribe(sub)
    if self.First == nil then
        self.First = sub
        self:FirstSubscriberAdded()
        return
    end

    local cur = self.First
    local last

    while cur ~= nil do
        last = cur
        if sub.Priority > cur.Priority then
            self:DoSubscribeBefore(cur, sub)
            return
        end

        cur = cur.Next
    end

    last.Next = sub
    sub.Prev = last
end

---@param node SubscriptionData
function SubscribableEvent:RemoveNode(node)
    if node.Prev ~= nil then
        node.Prev.Next = node.Next
    end

    if node.Next ~= nil then
        node.Next.Prev = node.Prev
    end

    if self.First == node then
        self.First = node.Next

        if self.First == nil then
            self:LastSubscriberRemoved()
        end
    end

    node.Prev = nil
    node.Next = nil
end

function SubscribableEvent:Unsubscribe(id)
    if id >> 32 ~= self.IdPrefix then
        local evt = _I.EventManager.EventsById[id >> 32]
        if evt == nil then
            Ext.Log.PrintWarning("Attempted to remove subscriber ID " .. id .. " for event '" .. self.Name .. "', but the subscription is for a different event!")
        else
            Ext.Log.PrintWarning("Attempted to remove subscriber ID " .. id .. " for event '" .. self.Name .. "', but the subscription is for event '" .. evt.Name .. "'!")
        end
        return
    end

    local handlerIndex = id & 0xffffffff
    if self.EnterCount == 0 then
        self:DoUnsubscribe(handlerIndex)
    else
        table.insert(self.PendingDeletions, handlerIndex)
    end
end

function SubscribableEvent:DoUnsubscribe(handlerIndex)
    local cur = self.First
    while cur ~= nil do
        if cur.Index == handlerIndex then
            self:RemoveNode(cur)
            return
        end

        cur = cur.Next
    end
    
    Ext.Log.PrintWarning("Attempted to remove subscriber index " .. handlerIndex .. " for event '" .. self.Name .. "', but no such subscriber exists (maybe it was removed already?)")
end

function SubscribableEvent:ProcessDeferredSubscriptions()
    if #self.PendingAdds > 0 then
        local adds = self.PendingAdds
        self.PendingAdds = {}
        for i,sub in ipairs(adds) do
            self:DoSubscribe(sub)
        end
    end

    if #self.PendingDeletions > 0 then
        local deletions = self.PendingDeletions
        self.PendingDeletions = {}
        for i,handlerIndex in ipairs(deletions) do
            self:DoUnsubscribe(handlerIndex)
        end
    end

    if self.HasFired then
        self.HasFired = false
        local cur = self.First
        while cur ~= nil do
            local next = cur.Next
            if cur.Fired then
                self:RemoveNode(cur)
            end
            cur = next
        end
    end
end

if Ext.Config.PerfMessagesEnabled then

    -- Separate profiler-enabled version for perf reasons
    function SubscribableEvent:Dispatch(event, handler)
        local startTime = Ext.Timer.MicrosecTime()
        local ok, result = xpcall(function (ev) Ext.Utils.Profile(handler, ev) end, debug.traceback, event)
        local took = Ext.Timer.MicrosecTime() - startTime
        if not ok then
            Ext.Log.PrintError("Error while dispatching event " .. self.Name .. ": ", result)
        else
            if _I.Profiler:ShouldLikelyReport(took) and self.Name ~= "DoConsoleCommand" and self.Name ~= "NetMessage" then
                local source, line = Ext.Types.GetFunctionLocation(handler)
                _I.Profiler:Report(took, "Dispatching event " .. self.Name .. " (" .. source .. ":" .. line .. ")")
            end
        end
    end

elseif Ext.Config.ProfilerEnabled then

    function SubscribableEvent:Dispatch(event, handler)
        local ok, result = xpcall(function (ev) Ext.Utils.Profile(handler, ev) end, debug.traceback, event)
        if not ok then
            Ext.Log.PrintError("Error while dispatching event " .. self.Name .. ": ", result)
        end
    end

else

    function SubscribableEvent:Dispatch(event, handler)
        local ok, result = xpcall(handler, debug.traceback, event)
        if not ok then
            Ext.Log.PrintError("Error while dispatching event " .. self.Name .. ": ", result)
        end
    end

end

function SubscribableEvent:Throw(event)
    self.EnterCount = self.EnterCount + 1

    local cur = self.First
    while cur ~= nil do
        if event.Stopped then
            break
        end

        -- One-shot nodes are unlinked after the outermost Throw(), since the handler
        -- may throw the same event again while this loop still needs the node
        if not cur.Fired then
            if cur.Once then
                cur.Fired = true
                self.HasFired = true
            end

            self:Dispatch(event, cur.Handler)
        end

        cur = cur.Next
    end

    self.EnterCount = self.EnterCount - 1

    if self.EnterCount == 0 then
        self:ProcessDeferredSubscriptions()
    end
end

return Class.Create(SubscribableEvent)
