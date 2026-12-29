#pragma once

#include <GameDefinitions/Base/Base.h>
#include <Extender/Shared/ExtenderNet.h>

BEGIN_SE()

enum class UserVariableType
{
    Null = 0,
    Int64 = 1,
    Double = 2,
    String = 3,
    Composite = 4,
    Boolean = 5,
    CompositeBinary = 6
};

struct UserVariable
{
    UserVariable() : Type(UserVariableType::Null) {}
    UserVariable(bool v) : Type(UserVariableType::Boolean), Value(v) {}
    UserVariable(int64_t v) : Type(UserVariableType::Int64), Value(v) {}
    UserVariable(double v) : Type(UserVariableType::Double), Value(v) {}
    UserVariable(FixedString const& v) : Type(UserVariableType::String), Value(v) {}
    UserVariable(STDString const& v) : Type(UserVariableType::Composite), Value(v) {}
    UserVariable(ScratchBuffer const& v) : Type(UserVariableType::CompositeBinary), Value(STDString((char const*)v.Buffer.Buffer, (uint32_t)v.Size)) {}

    void SavegameVisit(ObjectVisitor* visitor);
    void ToNetMessage(net::UserVar& var) const;
    void FromNetMessage(net::UserVar const& var);
    size_t Budget() const;

    UserVariableType Type{ UserVariableType::Null };
    bool Dirty{ false };
    std::variant<bool, int64_t, double, FixedString, STDString> Value;
};

enum class UserVariableFlags
{
    IsOnServer = 1 << 0,
    IsOnClient = 1 << 1,
    SyncServerToClient = 1 << 2,
    SyncClientToServer = 1 << 3,
    SyncOnWrite = 1 << 4,
    DontCache = 1 << 5,
    WriteableOnServer = 1 << 6,
    WriteableOnClient = 1 << 7,
    SyncOnTick = 1 << 8,
    Persistent = 1 << 9
};

struct UserVariablePrototype
{
    UserVariableFlags Flags{ (UserVariableFlags)0 };

    inline bool Has(UserVariableFlags flag) const
    {
        return (Flags & flag) == flag;
    }

    inline bool NeedsSyncFor(ContextType context) const
    {
        return Has((context == ContextType::Server) ? UserVariableFlags::SyncServerToClient : UserVariableFlags::SyncClientToServer);
    }

    inline bool IsAvailableFor(ContextType context) const
    {
        return Has((context == ContextType::Server) ? UserVariableFlags::IsOnServer : UserVariableFlags::IsOnClient);
    }

    inline bool IsWriteableFor(ContextType context) const
    {
        return Has((context == ContextType::Server) ? UserVariableFlags::WriteableOnServer : UserVariableFlags::WriteableOnClient);
    }

    bool NeedsRebroadcast(ContextType context) const;

    void SanityCheckFlags(FixedString const& name);
};

class UserVariableInterface
{
public:
    virtual UserVariable* Get(Guid const& entity, FixedString const& key) = 0;
    virtual UserVariablePrototype const* GetPrototype(Guid const& entity, FixedString const& key) const = 0;
};

enum class UserVarClass
{
    EntityVar,
    ModuleVar
};

class UserVariableSyncWriter
{
public:
    inline UserVariableSyncWriter(UserVariableInterface* vars, ContextType context, UserVarClass varClass)
        : vars_(vars), contextType_(context), varClass_(varClass)
    {}

    void Flush(bool force);
    void Clear();
    void Sync(Guid const& entity, FixedString const& key, UserVariablePrototype const& proto, UserVariable const* value);
    void DeferredSync(Guid const& entity, FixedString const& key);

private:
    // Max (approximate) size of sync message we're allowed to send
    static constexpr size_t SyncMessageBudget = 300000;

    struct SyncRequest
    {
        Guid Entity;
        FixedString Variable;
    };

    UserVariableInterface* vars_;
    Array<SyncRequest> deferredSyncs_;
    Array<SyncRequest> nextTickSyncs_;
    net::ExtenderMessage* syncMsg_{ nullptr };
    size_t syncMsgBudget_{ 0 };
    ContextType contextType_;
    UserVarClass varClass_;

    void AppendToSyncMessage(Guid const& entity, FixedString const& key, UserVariable const& value);
    void FlushSyncQueue(Array<SyncRequest>& queue);
    bool MakeSyncMessage();
    void SendSyncs();
};

class UserVariableManager : public UserVariableInterface
{
public:
    struct EntityVariables
    {
        HashMap<FixedString, UserVariable> Vars;
    };

    inline UserVariableManager(ContextType context, ecs::EntitySystemHelpersBase& entityHelpers)
        : sync_(this, context, UserVarClass::EntityVar),
        contextType_(context),
        entityHelpers_(entityHelpers)
    {}

    inline ecs::EntitySystemHelpersBase& GetEntityHelpers() const
    {
        return entityHelpers_;
    }

    inline bool HasCache() const
    {
        return cache_ != nullptr;
    }

    Guid EntityToGuid(EntityHandle const& entity) const;
    EntityHandle GuidToEntity(Guid const& guid) const;
    UserVariable* Get(Guid const& entity, FixedString const& key) override;

    HashMap<FixedString, UserVariable>* GetAll(Guid const& entity);
    HashMap<Guid, EntityVariables>& GetAll();
    EntityVariables* Set(Guid const& entity, FixedString const& key, UserVariablePrototype const& proto, UserVariable&& value);
    void MarkDirty(Guid const& entity, FixedString const& key, UserVariable& value);
    UserVariablePrototype const* GetPrototype(FixedString const& key) const;
    UserVariablePrototype const* GetPrototype(Guid const&, FixedString const& key) const override
    {
        return GetPrototype(key);
    }
    void RegisterPrototype(FixedString const& key, UserVariablePrototype const& proto);

    void BindCache(lua::CachedUserVariableManager* cache);
    void Update();
    void Flush(bool force);
    void SavegameVisit(ObjectVisitor* visitor);
    void NetworkSync(net::UserVar const& var);

private:
    HashMap<Guid, EntityVariables> vars_;
    HashMap<FixedString, UserVariablePrototype> prototypes_;
    UserVariableSyncWriter sync_;
    ContextType contextType_;
    lua::CachedUserVariableManager* cache_{ nullptr };
    ecs::EntitySystemHelpersBase& entityHelpers_;
};

class ModVariableMap
{
public:
    using VariableMap = HashMap<FixedString, UserVariable>;

    inline ModVariableMap()
    {}

    inline ModVariableMap(Guid moduleUuid, ContextType context)
        : moduleUuid_(moduleUuid),
        contextType_(context)
    {}

    inline Guid const& ModuleUuid() const
    {
        return moduleUuid_;
    }

    UserVariable* Get(FixedString const& key);
    VariableMap& GetAll();
    UserVariable* Set(FixedString const& key, UserVariablePrototype const& proto, UserVariable&& value);
    void ClearVars();
    UserVariablePrototype const* GetPrototype(FixedString const& key) const;
    void RegisterPrototype(FixedString const& key, UserVariablePrototype const& proto);
    void SavegameVisit(ObjectVisitor* visitor);

private:
    Guid moduleUuid_;
    VariableMap vars_;
    HashMap<FixedString, UserVariablePrototype> prototypes_;
    ContextType contextType_{ ContextType::None };
};

class ModVariableManager : public UserVariableInterface
{
public:
    inline ModVariableManager(ContextType context)
        : sync_(this, context, UserVarClass::ModuleVar),
        contextType_(context)
    {}

    std::optional<int32_t> GuidToModId(Guid const& uuid) const;
    UserVariable* Get(Guid const& modUuid, FixedString const& key) override;

    ModVariableMap::VariableMap* GetAll(Guid const& modUuid);
    HashMap<Guid, ModVariableMap>& GetAll();
    ModVariableMap* GetMod(Guid const& modUuid);
    ModVariableMap* GetOrCreateMod(Guid const& modUuid);
    UserVariablePrototype const* GetPrototype(Guid const& modUuid, FixedString const& key) const override;
    void RegisterPrototype(Guid const& modUuid, FixedString const& key, UserVariablePrototype const& proto);
    ModVariableMap* Set(Guid const& modUuid, FixedString const& key, UserVariablePrototype const& proto, UserVariable&& value);
    void Set(ModVariableMap& mod, FixedString const& key, UserVariablePrototype const& proto, UserVariable&& value);
    void MarkDirty(Guid const& modUuid, FixedString const& key, UserVariable& value);

    void OnSessionLoading();
    void BindCache(lua::CachedModVariableManager* cache);
    void Update();
    void Flush(bool force);
    void SavegameVisit(ObjectVisitor* visitor);
    void NetworkSync(net::UserVar const& var);

private:
    HashMap<Guid, uint32_t> modIndices_;
    HashMap<Guid, ModVariableMap> vars_;
    UserVariableSyncWriter sync_;
    ContextType contextType_;
    lua::CachedModVariableManager* cache_{ nullptr };
};

END_SE()

BEGIN_NS(lua)

enum class CachedUserVariableType
{
    Null,
    Boolean,
    Int64,
    Double,
    String,
    Reference
};

struct CachedUserVariable
{
    CachedUserVariable() : Type(CachedUserVariableType::Null) {}
    CachedUserVariable(bool v) : Type(CachedUserVariableType::Boolean), Value(v) {}
    CachedUserVariable(int64_t v) : Type(CachedUserVariableType::Int64), Value(v) {}
    CachedUserVariable(double v) : Type(CachedUserVariableType::Double), Value(v) {}
    CachedUserVariable(FixedString const& v) : Type(CachedUserVariableType::String), Value(v) {}
    CachedUserVariable(lua_State* L, Ref const& v);
    CachedUserVariable(lua_State* L, UserVariable const& v);
    CachedUserVariable(CachedUserVariable&& o) noexcept;

    CachedUserVariable& operator = (CachedUserVariable&& o) noexcept;

    CachedUserVariableType Type{ CachedUserVariableType::Null };
    bool Dirty{ false };
    std::variant<bool, int64_t, double, FixedString, RegistryEntry> Value;

    void Push(lua_State* L) const;
    bool LikelyChanged(CachedUserVariable const& o) const;
    // Returns an empty value if the variable can't be saved (eg. a table with unsupported values)
    std::optional<UserVariable> ToUserVariable(lua_State* L, bool binary = true) const;
    STDString StringifyReference(lua_State* L, bool binary) const;
    void ParseReference(lua_State* L, StringView json, bool binary);
};

class CachedUserVariableManager
{
public:
    CachedUserVariableManager(lua::State& state, UserVariableManager& global, ContextType context);
    ~CachedUserVariableManager();

    inline UserVariableManager& GetGlobal() const
    {
        return global_;
    }

    inline ContextType GetContextType() const
    {
        return contextType_;
    }

    void Push(lua_State* L, EntityHandle entity, FixedString const& key);
    void Push(lua_State* L, EntityHandle entity, FixedString const& key, UserVariablePrototype const& proto);
    void Set(lua_State* L, EntityHandle entity, FixedString const& key, CachedUserVariable && var);
    void Set(lua_State* L, EntityHandle entity, FixedString const& key, UserVariablePrototype const& proto, CachedUserVariable && var);
    void Invalidate();
    void Invalidate(EntityHandle entity, FixedString const& key);
    void Flush();

private:
    struct FlushRequest
    {
        EntityHandle Entity;
        FixedString Variable;
        // By value: the prototype map may be reallocated before the flush
        UserVariablePrototype Proto;
    };
    
    struct EntityVariables
    {
        Guid CachedGuid;
        HashMap<FixedString, CachedUserVariable> Vars;
    };

    lua::State& state_;
    UserVariableManager& global_;
    ContextType contextType_;
    HashMap<EntityHandle, EntityVariables> vars_;
    Array<FlushRequest> flushQueue_;

    CachedUserVariable* GetFromCache(EntityHandle entity, FixedString const& key, Guid& entityGuid);
    CachedUserVariable* GetFromCache(EntityHandle entity, FixedString const& key);
    CachedUserVariable* PutCache(lua_State* L, EntityHandle entity, FixedString const& key, Guid const& entityGuid, UserVariablePrototype const& proto, UserVariable const& value);
    CachedUserVariable* PutCache(EntityHandle entity, FixedString const& key, Guid const& entityGuid, UserVariablePrototype const& proto, CachedUserVariable && value, bool isWrite);
    void MoveToGlobal(lua_State* L, EntityHandle entity, FixedString const& key, UserVariablePrototype const& proto, CachedUserVariable& var);
};

class CachedModVariableManager
{
public:
    CachedModVariableManager(lua::State& state, ModVariableManager& global, ContextType context);
    ~CachedModVariableManager();

    inline ModVariableManager& GetGlobal() const
    {
        return global_;
    }

    inline ContextType GetContextType() const
    {
        return contextType_;
    }

    Guid ModIndexToGuid(uint32_t modIndex);
    void Push(lua_State* L, uint32_t modIndex, FixedString const& key);
    void Push(lua_State* L, uint32_t modIndex, FixedString const& key, UserVariablePrototype const& proto);
    void Set(lua_State* L, uint32_t modIndex, FixedString const& key, CachedUserVariable && var);
    void Set(lua_State* L, uint32_t modIndex, FixedString const& key, UserVariablePrototype const& proto, CachedUserVariable && var);
    void Invalidate();
    void Invalidate(uint32_t modIndex, FixedString const& key);
    void Flush();

private:
    struct FlushRequest
    {
        uint32_t ModIndex;
        FixedString Variable;
        // By value: the prototype map may be reallocated before the flush
        UserVariablePrototype Proto;
    };
    
    struct ModVariables
    {
        Guid CachedGuid;
        HashMap<FixedString, CachedUserVariable> Vars;
    };

    lua::State& state_;
    ModVariableManager& global_;
    ContextType contextType_;
    HashMap<uint32_t, ModVariables> vars_;
    Array<FlushRequest> flushQueue_;

    CachedUserVariable* GetFromCache(uint32_t modIndex, FixedString const& key, Guid& modUuid);
    CachedUserVariable* GetFromCache(uint32_t modIndex, FixedString const& key);
    CachedUserVariable* PutCache(lua_State* L, uint32_t modIndex, FixedString const& key, Guid const& modUuid, UserVariablePrototype const& proto, UserVariable const& value);
    CachedUserVariable* PutCache(uint32_t modIndex, FixedString const& key, Guid const& modUuid, UserVariablePrototype const& proto, CachedUserVariable && value, bool isWrite);
    void MoveToGlobal(lua_State* L, uint32_t modIndex, FixedString const& key, UserVariablePrototype const& proto, CachedUserVariable& var);
};

END_NS()
