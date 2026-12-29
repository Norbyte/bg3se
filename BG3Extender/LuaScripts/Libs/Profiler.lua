--- @class Profiler
local Profiler = {}

function Profiler:ShouldLikelyReport(time)
    -- Either threshold may be lower. Check the game state only in ShouldReport.
    return Ext.Config.PerfMessagesEnabled and (time >= Ext.Config.ProfilerCallbackErrorThreshold
        or time >= Ext.Config.ProfilerLoadCallbackErrorThreshold)
end

function Profiler:ShouldReport(time)
    if self:IsLoading() then
        return Ext.Config.PerfMessagesEnabled and time >= Ext.Config.ProfilerLoadCallbackErrorThreshold
    else
        return Ext.Config.PerfMessagesEnabled and time >= Ext.Config.ProfilerCallbackErrorThreshold
    end
end

function Profiler:IsLoading()
    local state = Ext.Utils.GetGameState()
    return state ~= "Running" and state ~= "Paused"
end

function Profiler:Report(time, desc)
    if self:ShouldReport(time) then
        local msg = desc .. " took " .. (Ext.Math.Round(time) / 1000) .. " ms"
        Ext.Log.PrintWarning(msg)
    end
end

function Profiler:AddUtilsHelpers(utils)
    if Ext.Config.ProfilerEnabled then
        local profBegin = Ext.Utils.ProfileBegin
        local profEnd = Ext.Utils.ProfileEnd
        -- Close the scope even on failure. Keep the error object and exact
        -- result count, including zero returns and trailing nils.
        local function finish(ok, ...)
            profEnd()
            if not ok then error((...), 0) end
            return ...
        end
        utils.Profile = function (fun, ...)
            profBegin(fun)
            return finish(pcall(fun, ...))
        end
        utils.ProfileNamed = function (msg, fun, ...)
            profBegin(msg)
            return finish(pcall(fun, ...))
        end
    else
        utils.Profile = function (fun, ...)
            return fun(...)
        end
        utils.ProfileNamed = function (msg, fun, ...)
            return fun(...)
        end
    end
end

return Profiler
