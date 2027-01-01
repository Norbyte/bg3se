#include <Lua/Libs/Timer.h>
#include <chrono>
#include <cmath>
#include <limits>

/// <lua_module>Timer</lua_module>
BEGIN_NS(lua::timer)

void TimerManager::BaseTimer::SavegameVisit(ObjectVisitor* visitor)
{
    visitor->VisitDouble(GFS.strTime, Time, .0);
    visitor->VisitFloat(GFS.strFrozenTime, FrozenTime, .0f);
    visitor->VisitFloat(GFS.strRepeat, Repeat, .0f);
    visitor->VisitBool(GFS.strPaused, Paused, false);
}

void TimerManager::BaseTimer::Start(double time, float repeat)
{
    Time = time;
    FrozenTime = .0f;
    Repeat = repeat;
    Paused = false;
    InvokeId = 0;
}

void TimerManager::BaseTimer::Pause(double time)
{
    se_assert(!Paused);
    FrozenTime = (float)std::max(Time - time, .0);
    Time = .0f;
    Paused = true;
}

void TimerManager::BaseTimer::Resume(double time)
{
    se_assert(Paused);
    Time = time + FrozenTime;
    FrozenTime = .0f;
    Paused = false;
    InvokeId++;
}

void TimerManager::PersistentTimer::SavegameVisit(ObjectVisitor* visitor)
{
    BaseTimer::SavegameVisit(visitor);
    visitor->VisitFixedString(GFS.strHandler, Callback, GFS.strEmpty);
    visitor->VisitSTDString(GFS.strArgs, ArgsJson, STDString{});
}

void TimerManager::PersistentTimer::FreezeBeforeSave(double time)
{
    if (!Paused) {
        FrozenTime = (float)std::max(Time - time, .0);
        Time = .0f;
    }
}

void TimerManager::PersistentTimer::UnfreezeAfterRestore(double time)
{
    if (!Paused) {
        Time = time + FrozenTime;
        FrozenTime = .0f;
    }
}

TimerManager::TimerManager(State& state, lua::DeferredLuaDelegateQueue& queue, uint64_t handleFlags)
    : state_(state), eventQueue_(queue), handleFlags_(handleFlags)
{}

TimerHandle TimerManager::Add(float delta, LuaDelegate<void(TimerHandle)>&& callback, float repeat)
{
    uint32_t id;
    auto timer = ephemeralTimers_.Add(id);
    timer->Start(lastUpdate_ + delta, repeat);
    timer->Callback = std::move(callback);
    timer->Handle = TimerHandle{ (uint64_t)id | handleFlags_ };

    QueueTimer(*timer);
    return timer->Handle;
}

TimerHandle TimerManager::AddPersistent(float delta, FixedString const& callback, StringView argsJson, float repeat)
{
    uint32_t id;
    auto timer = persistentTimers_.Add(id);
    timer->Start(lastUpdate_ + delta, repeat);
    timer->Callback = callback;
    timer->ArgsJson = argsJson;
    timer->Handle = TimerHandle{ (uint64_t)id | handleFlags_ | PersistentFlag };

    QueueTimer(*timer);
    return timer->Handle;
}

TimerHandle TimerManager::RestorePersistent(PersistentTimer const& t)
{
    uint32_t id;
    auto timer = persistentTimers_.Add(id);
    *timer = t;
    timer->Handle = TimerHandle{ (uint64_t)id | handleFlags_ | PersistentFlag };
    timer->UnfreezeAfterRestore(lastUpdate_);

    if (!timer->Paused) {
        QueueTimer(*timer);
    }

    return timer->Handle;
}

void TimerManager::RegisterPersistentCallback(FixedString const& name, LuaDelegate<void(RegistryEntry, TimerHandle)>&& callback)
{
    persistentCallbacks_.set(name, std::move(callback));
}

TimerManager::BaseTimer* TimerManager::Find(TimerHandle handle)
{
    if (handle & PersistentFlag) {
        return persistentTimers_.Find((uint32_t)handle);
    } else {
        return ephemeralTimers_.Find((uint32_t)handle);
    }
}

bool TimerManager::Cancel(TimerHandle handle)
{
    if (handle & PersistentFlag) {
        return persistentTimers_.Free((uint32_t)handle);
    } else {
        return ephemeralTimers_.Free((uint32_t)handle);
    }
}

bool TimerManager::Pause(TimerHandle handle)
{
    auto timer = Find(handle);

    if (timer) {
        if (!timer->Paused) {
            timer->Pause(lastUpdate_);
        }
        return true;
    } else {
        return false;
    }
}

bool TimerManager::Resume(TimerHandle handle)
{
    auto timer = Find(handle);

    if (timer) {
        if (timer->Paused) {
            timer->Resume(lastUpdate_);
            QueueTimer(*timer);
        }
        return true;
    } else {
        return false;
    }
}

bool TimerManager::IsPaused(TimerHandle handle)
{
    auto timer = Find(handle);
    return timer && timer->Paused;
}

void TimerManager::OffsetTimers(double time)
{
    queue_ = {};

    auto offset = [&](BaseTimer& timer) {
        if (!timer.Paused) {
            timer.Time += time;
            QueueTimer(timer);
        }
    };

    uint32_t index{ 0 };
    while (auto timer = ephemeralTimers_.Next(index)) {
        offset(*timer);
    }

    index = 0;
    while (auto timer = persistentTimers_.Next(index)) {
        offset(*timer);
    }
}

void TimerManager::Update(double time)
{
    if (!updated_) {
        // The current time wasn't known until now, so timers added before this
        // (eg. while loading scripts) were started at time 0
        updated_ = true;
        OffsetTimers(time);
    }

    lastUpdate_ = time;

    for (auto const& timer : pendingRestore_) {
        RestorePersistent(timer);
    }

    pendingRestore_.clear();

    while (!queue_.empty() && queue_.top().Time <= time) {
        TimerQueueEntry entry = queue_.top();
        queue_.pop();

        FireTimer(entry);
    }

    for (auto handle : pendingRepeat_) {
        auto timer = Find(handle);
        if (timer) {
            QueueTimer(*timer);
        }
    }
    pendingRepeat_.clear();
}

void TimerManager::FireTimer(TimerQueueEntry const& entry)
{
    if (entry.Handle & PersistentFlag) {
        auto timer = persistentTimers_.Find((uint32_t)entry.Handle);
        if (timer != nullptr && entry.Matches(*timer)) {
            auto callback = persistentCallbacks_.try_get(timer->Callback);
            if (callback) {
                auto L = state_.GetState();
                if (json::Parse(L, timer->ArgsJson)) {
                    RegistryEntry args(L, -1);
                    lua_pop(L, 1);
                    eventQueue_.CallTagged(entry.Handle, *callback, std::move(args), entry.Handle);
                } else {
                    ERR("Unable to parse persistent timer payload for '%s'!", timer->Callback.GetString());
                }
            } else {
                WARN("Tried to fire persistent timer '%s' but it has no callback registered!", timer->Callback.GetString());
            }
            
            RepeatOrReleaseTimer(*timer);
        }
    } else {
        auto timer = ephemeralTimers_.Find((uint32_t)entry.Handle);
        if (timer != nullptr && entry.Matches(*timer)) {
            eventQueue_.CallTagged(entry.Handle, timer->Callback, entry.Handle);
            RepeatOrReleaseTimer(*timer);
        }
    }
}

void TimerManager::RepeatOrReleaseTimer(BaseTimer& timer)
{
    if (timer.Repeat > 0.0f) {
        timer.Time += timer.Repeat;
        // Keep the original cadence after short stalls, but never queue a
        // repeat for a deadline the current update has already reached.
        if (timer.Time <= lastUpdate_) {
            auto lag = lastUpdate_ - timer.Time;
            if (lag > 2.0 * timer.Repeat) {
                timer.Time = lastUpdate_ + timer.Repeat;
            } else {
                timer.Time += (std::floor(lag / timer.Repeat) + 1.0) * timer.Repeat;
            }

            // A sub-ULP interval can round back to the current timestamp.
            if (timer.Time <= lastUpdate_) {
                timer.Time = std::nextafter(lastUpdate_, std::numeric_limits<double>::infinity());
            }
        }
        pendingRepeat_.push_back(timer.Handle);
    } else {
        if (timer.Handle & PersistentFlag) {
            persistentTimers_.Free((uint32_t)timer.Handle);
        } else {
            ephemeralTimers_.Free((uint32_t)timer.Handle);
        }
    }
}

void TimerManager::QueueTimer(BaseTimer const& timer)
{
    se_assert(!timer.Paused);
    queue_.push(TimerQueueEntry{
        .Time = timer.Time,
        .Handle = timer.Handle,
        .InvokeId = timer.InvokeId
    });
}

void TimerManager::SavegameVisit(ObjectVisitor* visitor)
{
    if (visitor->IsReading()) {
        uint32_t numVars;
        visitor->VisitCount(GFS.strTimer, &numVars);

        for (uint32_t i = 0; i < numVars; i++) {
            if (visitor->EnterNode(GFS.strTimer, GFS.strEmpty)) {
                PersistentTimer timer;
                timer.SavegameVisit(visitor);
                pendingRestore_.push_back(timer);
                visitor->ExitNode(GFS.strTimer);
            }
        }
    } else {
        uint32_t index{ 0 };
        while (true) {
            auto timer = persistentTimers_.Next(index);
            if (timer == nullptr) break;

            if (visitor->EnterNode(GFS.strTimer, GFS.strEmpty)) {
                auto saveTimer = *timer;
                saveTimer.FreezeBeforeSave(lastUpdate_);
                saveTimer.SavegameVisit(visitor);
                visitor->ExitNode(GFS.strTimer);
            }
        }
    }
}


TimerSystem::TimerSystem(State& state, ContextType context)
    : realtime_(state, eventQueue_, TimerManager::RealtimeFlag),
    game_(state, eventQueue_, 0),
    contextType_(context),
    eventQueue_(state, "Timer event")
{}

void TimerSystem::Update(double time)
{
    OPTICK_EVENT();
    realtime_.Update(time);
    game_.Update(time);
    eventQueue_.Flush();
}

bool TimerSystem::Cancel(TimerHandle handle)
{
    // The timer may have expired in this update without its callback being called yet
    bool cancelled = eventQueue_.Cancel(handle);

    if (handle & TimerManager::RealtimeFlag) {
        return realtime_.Cancel(handle) || cancelled;
    } else {
        return game_.Cancel(handle) || cancelled;
    }
}

bool TimerSystem::Pause(TimerHandle handle)
{
    if (handle & TimerManager::RealtimeFlag) {
        return realtime_.Pause(handle);
    } else {
        return game_.Pause(handle);
    }
}

bool TimerSystem::Resume(TimerHandle handle)
{
    if (handle & TimerManager::RealtimeFlag) {
        return realtime_.Resume(handle);
    } else {
        return game_.Resume(handle);
    }
}

bool TimerSystem::IsPaused(TimerHandle handle)
{
    if (handle & TimerManager::RealtimeFlag) {
        return realtime_.IsPaused(handle);
    } else {
        return game_.IsPaused(handle);
    }
}

void TimerSystem::SavegameVisit(ObjectVisitor* visitor)
{
    if (visitor->EnterNode(GFS.strPersistentTimers, GFS.strEmpty)) {
        if (visitor->EnterNode(GFS.strGameTimers, GFS.strEmpty)) {
            game_.SavegameVisit(visitor);
            visitor->ExitNode(GFS.strGameTimers);
        }
        
        if (visitor->EnterNode(GFS.strRealtimeTimers, GFS.strEmpty)) {
            realtime_.SavegameVisit(visitor);
            visitor->ExitNode(GFS.strRealtimeTimers);
        }

        visitor->ExitNode(GFS.strPersistentTimers);
    }
}


TimerHandle WaitFor(lua_State* L, float delay, Ref callback, std::optional<float> repeat)
{
    auto state = State::FromLua(L);

    if (isnan(delay) || delay < .0f) {
        delay = .0f;
    }

    if (repeat && (isnan(*repeat) || *repeat < .0f)) {
        *repeat = .0f;
    }

    return state->GetTimers().GameTimer().Add(delay / 1000.0f, { L, callback }, repeat ? (*repeat / 1000.0f) : 0.0f);
}

TimerHandle WaitForPersistent(lua_State* L, float delay, FixedString callback, Ref args, std::optional<float> repeat)
{
    auto state = State::FromLua(L);

    if (!state->GetTimers().SupportsPersistence()) {
        luaL_error(L, "Persistent timers are only supported on the server");
    }

    if (isnan(delay) || delay < .0f) {
        delay = .0f;
    }

    if (repeat && (isnan(*repeat) || *repeat < .0f)) {
        *repeat = .0f;
    }

    json::StringifyContext ctx;
    ctx.Beautify = false;
    // Stringify throws on values it can't save (functions, deep or cyclic tables); a C++
    // exception escaping here reached Lua's catch(...) without an error message.
    STDString str;
    try {
        str = json::Stringify(L, ctx, args.Index());
    } catch (std::runtime_error& e) {
        luaL_error(L, "%s", e.what());
    }
    return state->GetTimers().GameTimer().AddPersistent(delay / 1000.0f, callback, str, repeat ? (*repeat / 1000.0f) : 0.0f);
}

TimerHandle WaitForRealtime(lua_State* L, float delay, Ref callback, std::optional<float> repeat)
{
    auto state = State::FromLua(L);

    if (isnan(delay) || delay < .0f) {
        delay = .0f;
    }

    if (repeat && (isnan(*repeat) || *repeat < .0f)) {
        *repeat = .0f;
    }

    return state->GetTimers().RealtimeTimer().Add(delay / 1000.0f, { L, callback }, repeat ? (*repeat / 1000.0f) : 0.0f);
}

void RegisterPersistentHandler(lua_State* L, FixedString name, Ref callback)
{
    return State::FromLua(L)->GetTimers().GameTimer().RegisterPersistentCallback(name, { L, callback });
}

bool Pause(lua_State* L, TimerHandle handle)
{
    return State::FromLua(L)->GetTimers().Pause(handle);
}

bool Resume(lua_State* L, TimerHandle handle)
{
    return State::FromLua(L)->GetTimers().Resume(handle);
}

bool IsPaused(lua_State* L, TimerHandle handle)
{
    return State::FromLua(L)->GetTimers().IsPaused(handle);
}

bool Cancel(lua_State* L, TimerHandle handle)
{
    return State::FromLua(L)->GetTimers().Cancel(handle);
}

int64_t MonotonicTime()
{
    using namespace std::chrono;
    return (int64_t)time_point_cast<milliseconds>(steady_clock::now()).time_since_epoch().count();
}

// Keep a reference for game start to reduce precision loss caused by casting an uint64 to double
LARGE_INTEGER AppStartCounter;

double MicrosecTime()
{
    LARGE_INTEGER perf, freq;
    QueryPerformanceCounter(&perf);
    QueryPerformanceFrequency(&freq);

    return (perf.QuadPart - AppStartCounter.QuadPart) / (double(freq.QuadPart) / 1000000.0);
}

double GameTime(lua_State* L)
{
    return ExtensionStateBase::FromLua(L).Time().Time;
}

int64_t ClockEpoch(lua_State* L)
{
    using namespace std::chrono;
    auto now = system_clock::now().time_since_epoch();
    return duration_cast<std::chrono::seconds>(now).count();
}

STDString ClockTime(lua_State* L)
{
    using namespace std::chrono;
    auto now = system_clock::now();
    return std::format("{0:%F} {0:%T}", now).c_str();
}

void RegisterTimerLib()
{
    QueryPerformanceCounter(&AppStartCounter);

    DECLARE_MODULE(Timer, Both)
    BEGIN_MODULE()
    MODULE_FUNCTION(MonotonicTime)
    MODULE_FUNCTION(MicrosecTime)
    MODULE_FUNCTION(GameTime)
    MODULE_FUNCTION(ClockEpoch)
    MODULE_FUNCTION(ClockTime)

    MODULE_FUNCTION(WaitFor)
    MODULE_FUNCTION(WaitForPersistent)
    MODULE_FUNCTION(WaitForRealtime)
    MODULE_FUNCTION(RegisterPersistentHandler)
    MODULE_FUNCTION(Pause)
    MODULE_FUNCTION(Resume)
    MODULE_FUNCTION(IsPaused)
    MODULE_FUNCTION(Cancel)
    END_MODULE()
}

END_NS()
