#pragma once

#include <Lua/LuaHelpers.h>
#include <Lua/Shared/Proxies/LuaEvent.h>
#include <Lua/Shared/Proxies/LuaEntityProxy.h>
#include <Lua/Shared/Proxies/LuaPropertyMapHelpers.h>
#include <Lua/Shared/Proxies/LuaEnumValue.h>
#include <Lua/Shared/Proxies/LuaBitfieldValue.h>
#include <Lua/Shared/Proxies/LuaUserVariableHolder.h>
#include <Lua/Shared/Proxies/LuaImguiProxy.h>
#include <Lua/Shared/EntityComponentEvents.h>
#include <Lua/Shared/SystemEvents.h>
#include <Lua/Shared/EntityEventHelpers.h>
#include <Extender/Shared/UserVariables.h>
#include <Lua/Libs/Timer.h>
#include <Lua/Libs/Level.h>
#include <Lua/Libs/Net.h>
#include <Lua/Libs/StaticData.h>
#include <Lua/Shared/SharedEvents.h>

#include <mutex>
#include <unordered_set>
#include <optional>

namespace bg3se::lua
{
    void PushExtFunction(lua_State * L, char const * func);
    void PushInternalFunction(lua_State * L, char const * func);
    void PushModFunction(lua_State* L, char const* mod, char const* func);

    class ExtensionLibrary
    {
    public:
        virtual void Register(lua_State * L);
        virtual void RegisterLib(lua_State * L) = 0;
    };

    class Exception : public std::runtime_error
    {
    public:
        Exception(std::string const& msg)
            : std::runtime_error("Lua error thrown: " + msg)
        {}
    };

    class LuaStateWrapper : Noncopyable<LuaStateWrapper>
    {
    public:
        LuaStateWrapper(ExtensionStateBase& state);
        ~LuaStateWrapper();

        void Close();

        inline operator lua_State* () const
        {
            return L;
        }

        lua_State* L;
        LuaInternalState* Internal;
        std::atomic<int64_t> AllocatedMemory{ 0 };
    };

    class State;

#if USE_OPTICK
    class ProfilerStack
    {
    public:
        void Begin(Optick::EventDescription const* desc);
        void Begin(StringView msg);
        void End();

        inline bool WasEntered() const
        {
            return !stackAtEntry_.empty();
        }

        void EnterVM();
        void ExitVM();

    private:
        Array<Optick::EventData*> stack_;
        Array<uint32_t> stackAtEntry_;
    };

    class ProfilerStackGuard
    {
    public:
        ProfilerStackGuard(State* state);
        ~ProfilerStackGuard();

    private:
        State* state_;
    };
#else
    class ProfilerStackGuard
    {
    public:
        inline ProfilerStackGuard(State* state) {}
        inline ~ProfilerStackGuard() {}
    };
#endif

    class VMCallEntry
    {
    public:
        // L must be the state that the call is performed on (i.e. the coroutine, if called from one)
        explicit VMCallEntry(lua_State* L, int stackDelta = 0);
        ~VMCallEntry();

    private:
        [[no_unique_address]] StackCheck check_;
        LifetimeStackPin lifetime_;
        [[no_unique_address]] ProfilerStackGuard profiler_;
    };

    struct LuaExtraSpace
    {
        State* State;
        LifetimeHandle CurrentLifetime;
    };

    class State : Noncopyable<State>
    {
    public:
        static_assert(LUA_EXTRASPACE >= sizeof(LuaExtraSpace), "Should have enough extra space in Lua for state");

        RestrictionFlag RestrictionFlags{ 0 };
        std::unordered_set<int32_t> OverriddenLevelMaps;

        State(ExtensionStateBase& state, uint32_t generationId, ContextType context);
        ~State();

        State(State const &) = delete;
        State(State &&) = delete;
        State & operator = (State const &) = delete;
        State & operator = (State &&) = delete;
        
        inline static LuaExtraSpace* GetExtra(lua_State* L)
        {
            return (LuaExtraSpace *)lua_getextraspace(L);
        }

        inline static State* FromLua(lua_State* L)
        {
            return GetExtra(L)->State;
        }

        inline bool IsRestricted(RestrictionFlag flag) const
        {
            return (uint32_t)(RestrictionFlags & flag) != 0;
        }

        inline lua_State * GetState()
        {
            return L;
        }

        inline ContextType GetContextType() const
        {
            return contextType_;
        }

        inline LuaStateWrapper& GetStateWrapper()
        {
            return L;
        }

        inline uint32_t GetGenerationId() const
        {
            return generationId_;
        }

        inline ExtensionStateBase& GetExtensionState() const
        {
            return state_;
        }

        inline LuaInternalState* GetInternalState()
        {
            return L.Internal;
        }

        inline LifetimeStack & GetStack()
        {
            return lifetimeStack_;
        }

        inline bool StartupDone() const
        {
            return startupDone_;
        }

        LifetimeHandle GetCurrentLifetime();

        inline LifetimePool& GetLifetimePool()
        {
            return lifetimePool_;
        }

        inline CppMetatableManager& GetMetatableManager()
        {
            return metatableManager_;
        }

        inline GlobalRefManager& GetGlobals()
        {
            return globals_;
        }

        inline CustomPropertyManager& GetCustomProperties()
        {
            return customProperties_;
        }

#if USE_OPTICK
        inline ProfilerStack& GetProfiler()
        {
            return profilerStack_;
        }
#endif

        inline CachedUserVariableManager& GetVariableManager()
        {
            return variableManager_;
        }

        inline CachedModVariableManager& GetModVariableManager()
        {
            return modVariableManager_;
        }

        inline timer::TimerSystem& GetTimers()
        {
            return timers_;
        }

        inline level::PathfindingSystem& GetPathfinding()
        {
            return pathfinding_;
        }

        inline net::NetworkRequestSystem& GetNetworkRequests()
        {
            return networkRequests_;
        }

        inline res::GuidResourceHelpers& GetGuidResourceHelpers()
        {
            return guidResourceHelpers_;
        }

        // Dialogues held by Ext.StaticData.LoadResource (resource GUID -> UUID of the cached
        // dialogue), released when the state shuts down
        inline HashMap<FixedString, FixedString>& GetHeldDialogs()
        {
            return heldDialogs_;
        }

        inline ecs::EntitySystemHelpersBase& GetEntitySystemHelpers() const
        {
            return entityHelpers_;
        }

        ecs::EntityWorld* GetEntityWorld() const;

        virtual void Initialize();
        virtual void Shutdown();

        virtual EntityReplicationEventHooks* GetReplicationEventHooks() = 0;

        EntityComponentEventHooks& GetComponentEventHooks()
        {
            return entityHooks_;
        }

        SystemEventHooks& GetSystemEventHooks()
        {
            return systemHooks_;
        }

        // Not inline to avoid header dependency on ExtensionState.h
        lua::EventSubscriberHints& GetEventHints();

        void FinishStartup();
        void LoadBootstrap(STDString const& path, STDString const& modTable);
        virtual void OnGameSessionLoading();
        virtual void OnGameSessionLoaded();
        void OnLevelLoading();
        void OnShutdown();
        virtual void OnUpdate(GameTime const& time);
        void OnNetMessageReceived(StringView channel, StringView payload, StringView moduleUuid, int32_t requestId,
            int32_t replyId, UserId userId, bool binary);
        void OnFindPath(AiGrid* self, AiPathId pathId);

        template <class... Ret, class... Args>
        bool CallExtRet(char const * func, RestrictionFlag restrictions, std::tuple<Ret...>& ret, Args... args)
        {
            VMCallEntry _(L);
            auto lifetime = lifetimeStack_.GetCurrent();
            PushInternalFunction(L, func);
            (push(L, args, lifetime), ...);
            return CheckedCall<Ret...>(L, sizeof...(args), ret, func);
        }

        template <class... Args>
        bool CallExt(char const * func, RestrictionFlag restrictions, Args... args)
        {
            VMCallEntry _(L);
            auto lifetime = lifetimeStack_.GetCurrent();
            PushInternalFunction(L, func);
            (push(L, args, lifetime), ...);
            return CheckedCall(L, sizeof...(args), func);
        }

        template <class TEvent>
        EventResult ThrowEvent(typename TEvent::ParamsType& evt, std::optional<bool> canPreventAction = {})
        {
            static_assert(IsEvent<TEvent>, "Event not registered with the event manager");

            if (GetEventHints().ShouldThrowEvent(EventID<TEvent>)) {
                return ThrowEvent<typename TEvent::ParamsType>(EventID<TEvent>, evt, canPreventAction);
            } else {
                return lua::EventResult::Skipped;
            }
        }

        template <class TEventParams>
        EventResult ThrowEvent(EventTypeId eventId, TEventParams& evt, std::optional<bool> canPreventAction = {})
        {
            static_assert(std::is_base_of_v<EventBase, TEventParams>, "Event object must be a descendant of EventBase");
            auto meta = gEventRegistry.Get(eventId);

            VMCallEntry _(L);
            PushInternalFunction(L, "_ThrowEvent");
            MakeObjectRef(L, &evt);
            return DispatchEvent(evt, meta->LuaEventName, canPreventAction.value_or(meta->CanPreventAction), meta->Restrictions);
        }

        // Return values of the script are left on the stack of L
        static std::optional<int> LoadScript(lua_State* L, StringView script, StringView name, int globalsIdx = 0);

    protected:
        // Must be destroyed after the Lua state, as the VM references the metatable list until lua_close()
        CppMetatableManager metatableManager_;
        LuaStateWrapper L;
        ContextType contextType_;
        bool startupDone_{ false };
        uint32_t generationId_;
        ExtensionStateBase& state_;
        ecs::EntitySystemHelpersBase& entityHelpers_;

        LifetimePool lifetimePool_;
        LifetimeStack lifetimeStack_;

        GlobalRefManager globals_;
        CustomPropertyManager customProperties_;
#if USE_OPTICK
        ProfilerStack profilerStack_;
#endif

        CachedUserVariableManager variableManager_;
        CachedModVariableManager modVariableManager_;
        EntityComponentEventHooks entityHooks_;
        SystemEventHooks systemHooks_;
        timer::TimerSystem timers_;
        level::PathfindingSystem pathfinding_;
        net::NetworkRequestSystem networkRequests_;
        res::GuidResourceHelpers guidResourceHelpers_;
        HashMap<FixedString, FixedString> heldDialogs_;

        void OpenLibs();
        // Closes the Lua state while everything that __gc handlers can access is still alive.
        // Subclasses must call this at the end of their destructor, before their members are destroyed.
        void CloseState();
        EventResult DispatchEvent(EventBase& evt, FixedString const& eventName, bool canPreventAction, RestrictionFlag restrictions);
    };

    class Restriction
    {
    public:
        inline Restriction(State & state, RestrictionFlag flags)
            : state_(state), oldFlags_(state_.RestrictionFlags)
        {
            state_.RestrictionFlags |= flags;
        }

        inline ~Restriction()
        {
            state_.RestrictionFlags = oldFlags_;
        }

    private:
        State & state_;
        RestrictionFlag oldFlags_;
    };
}

namespace bg3se::lua::stats
{
    PropertyOperationResult LuaStatGetAttribute(lua_State* L, bg3se::stats::Object const* object, FixedString const& attributeName);
    PropertyOperationResult LuaStatSetAttribute(lua_State* L, bg3se::stats::Object* object, FixedString const& attributeName, int valueIdx);
}
