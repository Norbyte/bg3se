#pragma once

#include <Extender/Shared/ScriptExtenderBase.h>
#include "ExtensionHelpers.h"
#include "Lua/LuaBinding.h"
#include <random>
#include <unordered_set>

namespace Json { class Value; }

namespace bg3se
{
    class FileReaderPin;

    struct ExtensionModConfig
    {
        uint32_t MinimumVersion{ 0 };
        // Name to use in Lua Mods global table (>= v43)
        STDString ModTable;
        std::unordered_set<STDString> FeatureFlags;
    };

    enum class ExtensionStateContext
    {
        Uninitialized,
        // Game context; created when the engine leaves LoadModule state
        // and all static game data is loaded
        Game,
        // Load context; created when the engine enters LoadModule
        Load,
        Max = Load
    };

    char const* ContextToString(ExtensionStateContext ctx);

    class ExtensionStateBase : Noncopyable<ExtensionStateBase>
    {
    public:
        using PostResetCallback = std::function<void()>;
        std::mt19937_64 OsiRng;

        static ExtensionStateBase& FromLua(lua_State* L);

        ExtensionStateBase(ContextType context);
        virtual ~ExtensionStateBase();

        virtual void Reset();
        virtual lua::State * GetLua() const = 0;
        virtual ModManager * GetModManager() const  = 0;
        virtual LevelManager* GetLevelManager() const  = 0;
        virtual char const * GetBootstrapFileName() const  = 0;

        void LoadConfigs();
        bool LoadConfig(Module const & mod, STDString const & configText, ExtensionModConfig & config);
        bool HasFeatureFlag(char const * flag) const;

        inline ExtensionStateContext Context() const
        {
            return context_;
        }

        inline bool WasStatLoadTriggered() const
        {
            return StatLoadTriggered;
        }

        inline DWORD GetOwningThread() const
        {
            return owningThread_;
        }

        inline GameTime const& Time() const
        {
            return time_;
        }

        inline lua::State* GetLuaIfReachable() const
        {
            if (!LuaPendingDelete) {
                return GetLua();
            } else {
                return nullptr;
            }
        }

        virtual void OnGameSessionLoading();
        virtual void OnGameSessionLoaded();
        void OnModuleLoadStarted();
        void OnStatsStructureLoaded();
        void OnStatsLoaded();
        void OnModuleResume();
        void OnResetCompleted();
        virtual void OnUpdate(GameTime const& time);

        inline void EnteredCheck() const
        {
            se_assert(luaRefs_ > 0);
            se_assert(owningThread_ == GetCurrentThreadId());
        }

        void IncLuaRefs();
        void DecLuaRefs(bool releaseVm);
        void RequestLuaReset(ExtensionStateContext nextContext, bool startup);
        void RequestLuaReset(bool startup);
        void AddPostResetCallback(PostResetCallback callback);

        std::optional<STDString> ResolveModScriptPath(StringView modNameGuid, StringView fileName);
        STDString ResolveModScriptPath(Module const& mod, StringView fileName);

        // Scripts are executed on L and their return values are left on its stack
        std::optional<int> LuaLoadGameFile(lua_State* L, FileReaderPin & reader, StringView scriptName, int globalsIdx = 0);
        std::optional<int> LuaLoadGameFile(lua_State* L, StringView path, StringView scriptName,
            bool warnOnError = true, int globalsIdx = 0);
        std::optional<int> LuaLoadModScript(lua_State* L, StringView modNameGuid, StringView fileName,
            bool warnOnError = true, int globalsIdx = 0);
        std::optional<int> LuaLoadBuiltinFile(lua_State* L, StringView fileName, bool warnOnError = true, int globalsIdx = 0);
        std::optional<int> LuaLoadFile(lua_State* L, StringView path, StringView scriptName, bool warnOnError = true, int globalsIdx = 0);

        inline std::unordered_map<FixedString, ExtensionModConfig> const& GetConfigs() const
        {
            return modConfigs_;
        }

        inline std::unordered_map<STDString, STDString> const& GetLoadedFiles() const
        {
            return loadedFiles_;
        }

        inline std::unordered_map<STDString, STDString> const& GetLoadedFileFullPaths() const
        {
            return loadedFileFullPaths_;
        }

        inline ecs::EntitySystemHelpersBase& GetEntitySystemHelpers()
        {
            return entityHelpers_;
        }

        inline UserVariableManager& GetUserVariables()
        {
            return userVariables_;
        }

        inline ModVariableManager& GetModVariables()
        {
            return modVariables_;
        }

        inline lua::EventSubscriberHints& GetEventHints()
        {
            return eventHints_;
        }

        inline uint32_t GetEnterCount() const
        {
            return luaRefs_;
        }

        inline ContextType GetContextType() const
        {
            return contextType_;
        }

        template <class TEvent>
        lua::EventResult ThrowEvent(typename TEvent::ParamsType& evt, std::optional<bool> canPreventAction = {})
        {
            static_assert(IsEvent<TEvent>, "Event not registered with the event manager");

            if (eventHints_.ShouldThrowEvent(EventID<TEvent>)) {
                LuaVirtualPin lua(this);
                if (lua) {
                    return lua->ThrowEvent<typename TEvent::ParamsType>(EventID<TEvent>, evt, canPreventAction);
                }
            }

            return lua::EventResult::Skipped;
        }

        static std::unordered_set<std::string_view> sAllFeatureFlags;
    protected:
        friend class LuaVirtualPin;

        ExtensionModConfig MergedConfig;
        Module const* HighestVersionMod{ nullptr };
        std::unordered_map<FixedString, ExtensionModConfig> modConfigs_;

        std::recursive_mutex luaMutex_;
        std::atomic<uint32_t> luaRefs_{ 0 };
        DWORD owningThread_{ 0 };
        std::vector<PostResetCallback> luaPostResetCallbacks_;
        bool LuaPendingDelete{ false };
        bool LuaPendingStartup{ false };
        bool StatLoadTriggered{ false };
        ContextType contextType_;
        ExtensionStateContext context_{ ExtensionStateContext::Uninitialized };
        ExtensionStateContext nextContext_{ ExtensionStateContext::Uninitialized };

        // Keep track of the list of loaded files so we can pass them to the debugger
        std::unordered_map<STDString, STDString> loadedFiles_;
        std::unordered_map<STDString, STDString> loadedFileFullPaths_;

        ecs::EntitySystemHelpersBase& entityHelpers_;
        UserVariableManager userVariables_;
        ModVariableManager modVariables_;
        GameTime time_;

        lua::EventSubscriberHints eventHints_;

        void LuaResetInternal();
        virtual void ShutdownLuaState() = 0;
        virtual void InitializeLuaState() = 0;
        virtual void BootstrapLua();
        void LuaLoadGameBootstrap(ExtensionModConfig const& config, Module const& mod);
        void LuaLoadPreinitBootstrap(ExtensionModConfig const& config, Module const& mod);
    };

    ExtensionStateBase* GetCurrentExtensionState();


    class LuaVirtualPin
    {
    public:
        inline LuaVirtualPin(ExtensionStateBase& state)
            : state_(&state)
        {
            if (state_) state_->IncLuaRefs();
        }

        inline LuaVirtualPin(ExtensionStateBase* state)
            : state_(state)
        {
            if (state_) state_->IncLuaRefs();
        }

        inline LuaVirtualPin()
            : state_(GetCurrentExtensionState())
        {
            if (state_) state_->IncLuaRefs();
        }

        inline ~LuaVirtualPin()
        {
            if (state_) state_->DecLuaRefs(true);
        }

        inline operator bool() const
        {
            return state_ 
                && !state_->LuaPendingDelete
                && state_->GetLua();
        }

        inline lua::State & Get() const
        {
            se_assert(*this);
            return *state_->GetLua();
        }

        inline lua::State & operator *() const
        {
            se_assert(*this);
            return *state_->GetLua();
        }

        inline lua::State * operator ->() const
        {
            se_assert(*this);
            return state_->GetLua();
        }

    private:
        ExtensionStateBase* state_;
    };


    template <class T, class TLua>
    class LuaStatePin
    {
    public:
        inline LuaStatePin(T & state)
            : state_(state)
        {
            se_assert(state_.GetContextType() == GetCurrentContextType());
            state_.IncLuaRefs();
        }

        inline ~LuaStatePin()
        {
            state_.DecLuaRefs(true);
            se_assert(state_.GetContextType() == GetCurrentContextType());
        }

        LuaStatePin(LuaStatePin const& state) = delete;
        LuaStatePin& operator =(LuaStatePin const& state) = delete;

        inline operator bool() const
        {
            return !state_.LuaPendingDelete
                && state_.Lua;
        }

        inline TLua & Get() const
        {
            se_assert(*this);
            return *state_.Lua;
        }

        inline TLua & operator *() const
        {
            se_assert(*this);
            return *state_.Lua;
        }

        inline TLua * operator ->() const
        {
            se_assert(*this);
            return state_.Lua.get();
        }

    private:
        T & state_;
    };

}