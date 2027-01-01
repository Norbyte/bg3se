#include <stdafx.h>
#include <Extender/ScriptExtender.h>
#include <Extender/Server/ExtensionStateServer.h>
#include <Extender/Client/ExtensionStateClient.h>
#include <Lua/Debugger/LuaDebugger.h>
#include <Lua/Debugger/LuaDebugMessages.h>
#include <GameDefinitions/RootTemplates.h>
#include <GameDefinitions/Ai.h>
#include <Lua/LuaBinding.h>
#include "resource.h"
#include <fstream>
#include <lstate.h>
#include <Lua/Shared/EntityComponentEvents.inl>
#include <Lua/Shared/SystemEvents.inl>
#include <Lua/Shared/EntityEventHelpers.inl>

// Callback from the Lua runtime when a handled (i.e. pcall/xpcall'd) error was thrown.
// This is needed to capture errors for the Lua debugger, as there is no
// built-in mechanism to capture handled errors.
//
// Lua ldebug.c (line ~639) must be patched like this:
//
// void nse_lua_report_handled_error(lua_State* L);
// 
// l_noret luaG_errormsg(lua_State* L) {
//     if (L->errfunc != 0) {  /* is there an error handling function? */
//       nse_lua_report_handled_error(L);
//    StkId errfunc = restorestack(L, L->errfunc);
//
void nse_lua_report_handled_error(lua_State* L)
{
    char const* err = "(Unknown)";
    if (lua_type(L, -1) == LUA_TSTRING) {
        err = lua_tostring(L, -1);
    }

    auto debugger = bg3se::gExtender->GetLuaDebugger();
    if (debugger) {
        debugger->OnLuaError(L, err);
    }
}

BEGIN_NS(lua)

LifetimeHandle GetCurrentLifetime(lua_State* L)
{
    return State::GetExtra(L)->CurrentLifetime;
}

void push(lua_State* L, EntityHandle const& h)
{
    if (h) {
        EntityProxyMetatable::Make(L, h);
    } else {
        push(L, nullptr);
    }
}
    
void push(lua_State* L, ComponentHandle const& h)
{
    if (h) {
        lua_pushinteger(L, (int64_t)h.Handle);
    } else {
        push(L, nullptr);
    }
}

ComponentHandle do_get(lua_State* L, int index, Overload<ComponentHandle>)
{
    if (lua_type(L, index) == LUA_TNIL) {
        return ComponentHandle{ ComponentHandle::NullHandle };
    } else {
        return ComponentHandle{ (uint64_t)lua_tointeger(L, index) };
    }
}

void push(lua_State* L, ecs::EntityRef const& h)
{
    if (h.Handle) {
        EntityProxyMetatable::Make(L, h.Handle);
    } else {
        push(L, nullptr);
    }
}

void push(lua_State* L, TypeInformationRef const& v)
{
    if (v) {
        MakeObjectRef(L, v.GetStatic()->Type);
    } else {
        push(L, nullptr);
    }
}

void push(lua_State* L, bg3se::stats::ConditionId const& h)
{
    auto val = h.Get();
    if (val) {
        push(L, *val);
    } else {
        push(L, "");
    }
}

void push(lua_State* L, StatsExpressionRef const& c)
{
    MakeObjectRef(L, c.Get());
}

void push(lua_State* L, ImguiHandle const& h)
{
    if (h) {
        ImguiObjectProxyMetatable::Make(L, h);
    } else {
        push(L, nullptr);
    }
}

void push(lua_State* L, EntityOrVec3Variant const& v)
{
    if (v.Type) {
        push(L, v.Position);
    } else {
        push(L, v.Entity);
    }
}

void push(lua_State* L, extui::Renderable* o)
{
    if (o) {
        ImguiObjectProxyMetatable::Make(L, o);
    } else {
        push(L, nullptr);
    }
}

int TracebackHandler(lua_State * L)
{
    const char *msg = lua_tostring(L, 1);
    if (msg == NULL) {  /* is error object not a string? */
        if (luaL_callmeta(L, 1, "__tostring") &&  /* does it have a metamethod */
            lua_type(L, -1) == LUA_TSTRING)  /* that produces a string? */
            return 1;  /* that is the message */
        else
            msg = lua_pushfstring(L, "(error object is a %s value)",
                luaL_typename(L, 1));
    }
    luaL_traceback(L, L, msg, 1);  /* append a standard traceback */
    return 1;  /* return the traceback */
}

#if !defined(NDEBUG) || defined(SE_RELEASE_ASSERTS)
ExtensionStateBase* DebugServerState{ nullptr };
global_State* DebugServerVM{ nullptr };
ExtensionStateBase* DebugClientState{ nullptr };
global_State* DebugClientVM{ nullptr };


void EnterVMCheck(lua_State* L)
{
    auto ctx = GetCurrentContextType();
    se_assert(ctx != ContextType::None);

    ExtensionStateBase::FromLua(L).EnteredCheck();
    if (ctx == ContextType::Server) {
        se_assert(DebugServerVM != nullptr && DebugServerVM == L->l_G);
    } else {
        se_assert(DebugClientVM != nullptr && DebugClientVM == L->l_G);
    }
}

#endif

int CallWithTraceback(lua_State * L, int narg, int nres)
{
    EnterVMCheck(L);

    OPTICK_SCRIPT_CALL_EVENT("", L, -narg - 1);

    int base = lua_gettop(L) - narg;  /* function index */
    lua_pushcfunction(L, &TracebackHandler);  /* push message handler */
    lua_insert(L, base);  /* put it under function and args */
    int status = lua_enter_pcallk(L, narg, nres, base);
    lua_remove(L, base);  /* remove message handler from the stack */
    return status;
}

// Calls Lua function.
// Function and arguments must be already pushed to the Lua stack.
// Returns false if call failed, true tuple otherwise.
// Function name only needed for error reporting purposes
bool CheckedCall(lua_State* L, int numArgs, char const* functionName)
{
    if (CallWithTraceback(L, numArgs, 0) != 0) { // stack: errmsg
        ERR("%s Lua call failed: %s", functionName, lua_tostring(L, -1));
        lua_pop(L, 1);
        return false;
    }

    return true;
}

void PushExtFunction(lua_State * L, char const * func)
{
    lua_getglobal(L, "Ext"); // stack: Ext
    lua_getfield(L, -1, func); // stack: Ext, fn
    lua_remove(L, -2); // stack: fn
}


void PushInternalFunction(lua_State* L, char const* func)
{
    lua_getglobal(L, "Ext"); // stack: Ext
    lua_getfield(L, -1, "_Internal"); // stack: Ext, _Internal
    lua_remove(L, -2); // stack: _I
    lua_getfield(L, -1, func); // stack: _I, fn
    lua_remove(L, -2); // stack: fn
}


void PushModFunction(lua_State* L, char const* mod, char const* func)
{
    lua_getglobal(L, "Mods"); // stack: Mods
    lua_getfield(L, -1, mod); // stack: Mods, mod
    lua_remove(L, -2); // stack: mod
    lua_getfield(L, -1, func); // stack: mod, fn
    lua_remove(L, -2); // stack: fn
}

void ExtensionLibrary::Register(lua_State * L)
{
    RegisterLib(L);
}


#if LUA_VERSION_NUM > 501
// Unsafe libs (IO, OS, package, debug) removed
static const luaL_Reg loadedlibs[] = {
    {"_G", luaopen_base},
    {LUA_TABLIBNAME, luaopen_table},
    {LUA_STRLIBNAME, luaopen_string},
    {LUA_MATHLIBNAME, luaopen_math},
    {LUA_COLIBNAME, luaopen_coroutine},
    // debug table is stripped in the sandbox startup script
    {LUA_DBLIBNAME, luaopen_debug},
    {NULL, NULL}
};

#else
// Unsafe libs (IO, OS, package, debug) removed
static const luaL_Reg loadedlibs[] = {
    {"", luaopen_base},
    {LUA_TABLIBNAME, luaopen_table},
    {LUA_STRLIBNAME, luaopen_string},
    {LUA_MATHLIBNAME, luaopen_math},
    {LUA_COLIBNAME, luaopen_coroutine},
    {LUA_BITLIBNAME, luaopen_bit},
    // debug table is stripped in the sandbox startup script
    {LUA_DBLIBNAME, luaopen_debug},
    {NULL, NULL}
};

static const luaL_Reg lj_lib_preload[] = {
#if LJ_HASFFI
    { LUA_FFILIBNAME,    luaopen_ffi },
#endif
    { NULL,        NULL }
};

#endif

void RegisterLib(lua_State* L, char const* name, luaL_Reg const * lib)
{
    lua_getglobal(L, "Ext"); // stack: Ext
    lua_createtable(L, 0, 0); // stack: ext, lib
    luaL_setfuncs(L, lib, 0);
    lua_setfield(L, -2, name);
    lua_pop(L, 1);
}

char const* GetDebugName(lua_State* L, int idx)
{
    auto type = lua_type(L, idx);
    if (type == LUA_TCPPOBJECT || type == LUA_TLIGHTCPPOBJECT) {
        auto meta = lua_get_lightcppany(L, idx);
        return GetDebugName(meta);
    }

    return lua_typename(L, type);
}

char const* GetDebugName(MetatableTag tag)
{
    switch (tag) {
    case MetatableTag::ObjectRef: return "CppObject";
    case MetatableTag::Array: return "Array";
    case MetatableTag::Map: return "Map";
    case MetatableTag::Set: return "Set";
    case MetatableTag::EnumValue: return "Enum";
    case MetatableTag::BitfieldValue: return "Bitfield";
    case MetatableTag::UserVariableHolder: return "UserVariableHolder";
    case MetatableTag::ModVariableHolder: return "ModVariableHolder";
    case MetatableTag::Entity: return "Entity";
    case MetatableTag::ImguiObject: return "ImguiObject";
    case MetatableTag::OsiFunctionName: return "OsiFunction";
    case MetatableTag::SystemMap: return "SystemMap";

    default: return "(Unknown C++ type)";
    }
}

char const* GetDebugBaseName(lua_State* L, int idx)
{
    auto type = lua_type(L, idx);
    if (type == LUA_TCPPOBJECT || type == LUA_TLIGHTCPPOBJECT) {
        auto meta = lua_get_lightcppany(L, idx);
        return GetDebugName(meta.MetatableTag);
    }

    return lua_typename(L, type);
}

char const* GetDebugName(MetatableTag tag, int propertyMapIdx)
{
    switch (tag) {
    case MetatableTag::ObjectRef:
        return gStructRegistry.Get(StructTypeId(propertyMapIdx))->Name.GetString();

    case MetatableTag::Array:
        return gExtender->GetPropertyMapManager().GetArrayProxy(propertyMapIdx)->GetContainerType().TypeName.GetString();

    case MetatableTag::Map:
        return gExtender->GetPropertyMapManager().GetMapProxy(propertyMapIdx)->GetContainerType().TypeName.GetString();

    case MetatableTag::Set:
        return gExtender->GetPropertyMapManager().GetSetProxy(propertyMapIdx)->GetContainerType().TypeName.GetString();

    case MetatableTag::EnumValue:
        return EnumRegistry::Get().EnumsById[propertyMapIdx]->LuaName.GetString();

    case MetatableTag::BitfieldValue:
        return BitfieldRegistry::Get().BitfieldsById[propertyMapIdx]->LuaName.GetString();

    default:
        return GetDebugName(tag);
    }
}

char const* GetDebugName(CppObjectMetadata const& meta)
{
    return GetDebugName(meta.MetatableTag, meta.PropertyMapTag);
}

int LuaPanic(lua_State * L)
{
    char const* err = "(Unknown)";
    if (lua_type(L, -1) == LUA_TSTRING) {
        err = lua_tostring(L, -1);
    }

    auto debugger = gExtender->GetLuaDebugger();
    if (debugger) {
        debugger->OnLuaError(L, err);
    }

    throw Exception(err);
}

void* LuaAlloc(void* ud, void* ptr, size_t osize, size_t nsize)
{
    auto state = static_cast<LuaStateWrapper*>(ud);
    state->AllocatedMemory += (int64_t)nsize - (int64_t)osize;

    if (nsize == 0) {
        GameFree(ptr);
        return NULL;
    } else {
        auto newBuf = GameAllocRaw(nsize);
        if (ptr != nullptr) {
            if (newBuf != nullptr) {
                memcpy(newBuf, ptr, std::min(nsize, osize));
                GameFree(ptr);
            }
        }

        return newBuf;
    }
}

LuaStateWrapper::LuaStateWrapper(ExtensionStateBase& state)
{
    L = lua_newstate(LuaAlloc, this);
    Internal = lua_new_internal_state();
    lua_setup_cppobjects(L, &LuaCppAlloc, &LuaCppFree, &LuaCppGetLightMetatable, &LuaCppGetMetatable, &LuaCppFinalize, &LuaCppCanonicalize);
    lua_setup_strcache(L, &LuaCacheString, &LuaReleaseString);
#if LUA_VERSION_NUM <= 501
    luaJIT_setmode(L, 0, LUAJIT_MODE_ENGINE | LUAJIT_MODE_ON);
#endif
    lua_atpanic(L, &LuaPanic);

#if !defined(NDEBUG) || defined(SE_RELEASE_ASSERTS)
    auto ctx = GetCurrentContextType();
    se_assert(ctx != ContextType::None);

    if (ctx == ContextType::Server) {
        DebugServerState = &state;
        DebugServerVM = L->l_G;
    } else {
        DebugClientState = &state;
        DebugClientVM = L->l_G;
    }
#endif
}

LuaStateWrapper::~LuaStateWrapper()
{
    Close();
}

void LuaStateWrapper::Close()
{
    if (!L) return;

#if !defined(NDEBUG) || defined(SE_RELEASE_ASSERTS)
    auto ctx = GetCurrentContextType();
    se_assert(ctx != ContextType::None);
    se_assert((ctx == ContextType::Server ? DebugServerVM : DebugClientVM) == L->l_G);
#endif

    lua_close(L);
    L = nullptr;

#if !defined(NDEBUG) || defined(SE_RELEASE_ASSERTS)
    // __gc handlers called by lua_close() can still enter the VM, so EnterVMCheck() must pass until it returns
    if (ctx == ContextType::Server) {
        DebugServerState = nullptr;
        DebugServerVM = nullptr;
    } else {
        DebugClientState = nullptr;
        DebugClientVM = nullptr;
    }
#endif
}

#if USE_OPTICK
void ProfilerStack::Begin(Optick::EventDescription const* desc)
{
    auto evt = Optick::Event::Start(*desc);
    stack_.push_back(evt);
}

void ProfilerStack::Begin(StringView msg)
{
    auto desc = Optick::CreateDescription(msg.data(), "", 0, nullptr, Optick::Category::Script,
        (Optick::EventDescription::COPY_NAME_STRING | Optick::EventDescription::IS_CUSTOM_NAME));
    auto evt = Optick::Event::Start(*desc);
    stack_.push_back(evt);
}

void ProfilerStack::End()
{
    if (stack_.empty()) {
        WARN("No frame to end; mismatched ProfilerStart()/ProfilerEnd() calls? Profiler output might be incorrect");
        return;
    }

    auto evt = stack_.pop_last();
    Optick::Event::Stop(*evt);
}

void ProfilerStack::EnterVM()
{
    stackAtEntry_.push_back(stack_.size());
}

void ProfilerStack::ExitVM()
{
    if (stackAtEntry_.empty()) {
        se_assert(false && "Enter/exit counts don't match?");
        return;
    }

    auto size = stackAtEntry_.pop_last();
    if (stack_.size() > size) {
        WARN("%d frames not properly finished using ProfilerEnd(); profiler output might be incorrect", stack_.size() - size);
    }

    while (stack_.size() > size) {
        End();
    }
}

ProfilerStackGuard::ProfilerStackGuard(State* state)
    : state_(state)
{
    state_->GetProfiler().EnterVM();
}

ProfilerStackGuard::~ProfilerStackGuard()
{
    state_->GetProfiler().ExitVM();
}
#endif

VMCallEntry::VMCallEntry(lua_State* L, int stackDelta)
    : check_(L, stackDelta),
    lifetime_(L),
    profiler_(State::FromLua(L))
{}

VMCallEntry::~VMCallEntry()
{}

State::State(ExtensionStateBase& state, uint32_t generationId, ContextType context)
    : L(state),
    contextType_(context),
    generationId_(generationId),
    state_(state),
    entityHelpers_(state.GetEntitySystemHelpers()),
    lifetimeStack_(lifetimePool_),
    globals_(L.L),
    variableManager_(*this, state.GetUserVariables(), context),
    modVariableManager_(*this, state.GetModVariables(), context),
    entityHooks_(*this),
    systemHooks_(*this),
    timers_(*this, context),
    pathfinding_(*this, *state_.GetLevelManager()),
    networkRequests_(*this),
    guidResourceHelpers_(*this)
{
    GetExtra(L.L)->State = this;
    GetExtra(L.L)->CurrentLifetime = LifetimeHandle{};
    metatableManager_.BindToState(L.L);
    OpenLibs();
}

State::~State()
{
    CloseState();
}

void State::CloseState()
{
    globals_.OnStateClosing();
    L.Close();
}


lua::EventSubscriberHints& State::GetEventHints()
{
    return state_.GetEventHints();
}

ecs::EntityWorld* State::GetEntityWorld() const
{
    return entityHelpers_.GetEntityWorld();
}

void State::Initialize()
{
    entityHooks_.BindECS();
    systemHooks_.BindECS();
}

void State::Shutdown()
{
    res::ReleaseHeldDialogs(L);

    variableManager_.Invalidate();
    modVariableManager_.Invalidate();

    GetEntitySystemHelpers().GetTracer().StopTracing();
    GetEntitySystemHelpers().GetTracer().GetLog().Clear();

    state_.GetEventHints().DeactivateAll();
}

LifetimeHandle State::GetCurrentLifetime()
{
#if defined(_DEBUG)
    if (lifetimeStack_.IsEmpty()) {
        OsiErrorS("Attempted to construct Lua object proxy while lifetime stack is empty");
        return LifetimeHandle{};
    }
#endif

    return GetExtra(L.L)->CurrentLifetime;
}

void State::LoadBootstrap(STDString const& path, STDString const& modTable)
{
    OPTICK_EVENT(Optick::Category::IO);
    CallExt("_LoadBootstrap", RestrictionFlag::All, path, modTable);
}

void State::FinishStartup()
{
    se_assert(!startupDone_);
    startupDone_ = true;

    auto debugger = gExtender->GetLuaDebugMessageHandler();
    if (debugger && debugger->IsDebuggerReady()) {
        debugger->SendModInfo();
    }
}
        
void State::OpenLibs()
{
#if LUA_VERSION_NUM > 501
    const luaL_Reg *lib;
    /* "require" functions from 'loadedlibs' and set results to global table */
    for (lib = loadedlibs; lib->func; lib++) {
        luaL_requiref(L, lib->name, lib->func, 1);
        lua_pop(L, 1);  /* remove lib */
    }
#else
    const luaL_Reg* lib;
    for (lib = loadedlibs; lib->func; lib++) {
        lua_pushcfunction(L, lib->func);
        lua_pushstring(L, lib->name);
        lua_call(L, 1, 0);
    }
    luaL_findtable(L, LUA_REGISTRYINDEX, "_PRELOAD",
        sizeof(lj_lib_preload) / sizeof(lj_lib_preload[0]) - 1);
    for (lib = lj_lib_preload; lib->func; lib++) {
        lua_pushcfunction(L, lib->func);
        lua_setfield(L, -2, lib->name);
    }
    lua_pop(L, 1);
#endif
}

std::optional<int> State::LoadScript(lua_State* L, StringView script, StringView name, int globalsIdx)
{
    int top = lua_gettop(L);

    /* Load the file containing the script we are going to run */
    int status = luaL_loadbufferx(L, script.data(), script.size(), name.data(), "text");
    if (status != LUA_OK) {
        LuaError("Failed to parse script: " << bg3se::lua::ErrorString(L));
        lua_pop(L, 1);  /* pop error message from the stack */
        return {};
    }

#if LUA_VERSION_NUM <= 501
    if (globalsIdx != 0) {
        lua_pushvalue(L, globalsIdx);
        lua_setfenv(L, -2);
    }
#endif

    /* Ask Lua to run our little script */
    LifetimeStackPin _(L);
    ProfilerStackGuard _p(FromLua(L));
    status = CallWithTraceback(L, 0, LUA_MULTRET);
    if (status != LUA_OK) {
        LuaError("Failed to execute script: " << bg3se::lua::ErrorString(L));
        lua_pop(L, 1); // pop error message from the stack
        return {};
    }

    return lua_gettop(L) - top;
}

void State::OnGameSessionLoading()
{
    lua::EmptyEventParams params;
    ThrowEvent<SessionLoadingEvent>(params);
}

void State::OnGameSessionLoaded()
{
    lua::EmptyEventParams params;
    ThrowEvent<SessionLoadedEvent>(params);
}

void State::OnLevelLoading()
{
    variableManager_.Invalidate();
    modVariableManager_.Invalidate();
    // Path requests belong to the previous level's grid; their callbacks can't fire anymore
    pathfinding_.Clear();
}

void State::OnShutdown()
{
    EmptyEventParams params;
    ThrowEvent<ShutdownEvent>(params);
}

void State::OnUpdate(GameTime const& time)
{
    timers_.Update(time.Time);
    pathfinding_.Update();
    networkRequests_.Update();

    TickEventParams params{ .Time = time };
    ThrowEvent<TickEvent>(params);

    {
        OPTICK_EVENT("GC");
        lua_gc(L, LUA_GCSTEP, 10);
    }

    {
        OPTICK_EVENT("Flush variable managers");
        variableManager_.Flush();
        modVariableManager_.Flush();
    }
}

void State::OnNetMessageReceived(StringView channel, StringView payload, StringView moduleUuid, int32_t requestId,
    int32_t replyId, UserId userId, bool binary)
{
    if (replyId != 0) {
        networkRequests_.HandleReply(replyId, payload, binary);
        return;
    }

    NetMessageEventParams params {
        .Channel = channel,
        .Payload = payload,
        .Module = !moduleUuid.empty() ? Guid::Parse(moduleUuid) : std::optional<Guid>{},
        .RequestId = (requestId != 0) ? requestId : std::optional<net::RequestId>{},
        .UserID = userId,
        .Binary = binary
    };
    if (!params.RequestId && !params.Module) {
        // Only dispatch legacy network messages through the old NetMessage event
        ThrowEvent<NetMessageEvent>(params);
    } else {
        ThrowEvent<NetModMessageEvent>(params);
    }
}

void State::OnFindPath(AiGrid* self, AiPathId pathId)
{
    auto path = self->PathMap.get_or_default(pathId);
    if (!path || path->SearchStarted) return;

    FindPathEventParams params{
        .Path = path
    };
    ThrowEvent<FindPathEvent>(params);
}

EventResult State::DispatchEvent(EventBase& evt, FixedString const& eventName, bool canPreventAction, RestrictionFlag restrictions)
{
    OPTICK_SCRIPT_EVENT(eventName.GetString(), "", 0);
    auto stackSize = lua_gettop(L) - 2;

    try {
        Restriction restriction(*this, restrictions);
        evt.Name = eventName;
        evt.CanPreventAction = canPreventAction;

        if (!CheckedCall(L, 1, "_ThrowEvent")) {
            return EventResult::Failed;
        }

        if (evt.ActionPrevented) {
            return EventResult::ActionPrevented;
        } else {
            return EventResult::Successful;
        }
    } catch (Exception&) {
        auto stackRemaining = lua_gettop(L) - stackSize;
        if (stackRemaining > 0) {
            LuaError("Failed to dispatch event '" << eventName << "': " << bg3se::lua::ErrorString(L));
            lua_pop(L, stackRemaining);
        }
        else {
            LuaError("Internal error while dispatching event '" << eventName << "'");
        }

        return EventResult::Failed;
    }
}

END_NS()
