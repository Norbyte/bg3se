#pragma once

#include <GameDefinitions/Base/Base.h>
#include <GameDefinitions/EntitySystem.h>
#include <GameDefinitions/EntitySystemHelpers.h>

BEGIN_NS(lua)

void PushComponent(lua_State* L, ecs::EntitySystemHelpersBase& helpers, EntityHandle const& handle, 
    ExtComponentType componentType, LifetimeHandle lifetime);
void PushComponent(lua_State* L, void* rawComponent, lua::GenericPropertyMap& pm, LifetimeHandle lifetime);

class EntityHelper
{
public:
    inline EntityHelper(EntityHandle const& handle, ecs::EntitySystemHelpersBase& ecs)
        : handle_(handle), ecs_(ecs)
    {}

    template <class T>
    bool HasComponent()
    {
        return ecs_.GetComponent<T>(handle_) != nullptr;
    }

    template <class T>
    T* GetComponent()
    {
        return ecs_.GetComponent<T>(handle_);
    }

    Array<ExtComponentType> GetAllComponentTypes() const;
    void PushComponentByType(lua_State* L, ExtComponentType componentType) const;

    inline EntityHandle const& Handle() const
    {
        return handle_;
    }

private:
    EntityHandle handle_;
    ecs::EntitySystemHelpersBase& ecs_;
};

class EntityProxyMetatable : public LightCppValueMetatable<EntityProxyMetatable>,
    public Indexable, public OpaqueIndexable, public Iterable, public OpaqueIterable,
    public Stringifiable, public EqualityComparable, public LessThanComparable
{
public:
    static constexpr MetatableTag MetaTag = MetatableTag::Entity;

    inline static void Make(lua_State* L, EntityHandle const& handle)
    {
        lua_push_cppvalue(L, MetatableTag::Entity, 0, handle.Handle);
    }

    static EntityHandle Get(lua_State* L, int index);
    static EntityHelper GetHelper(lua_State* L, int index);

    inline static EntityHandle GetHandle(CppObjectMetadata& self)
    {
        return EntityHandle(self.Value);
    }

    static int Index(lua_State* L, CppValueOpaque* self);
    // pairs(entity): the components the entity has, as name -> component (upstream issue 178)
    static int OpaquePairs(lua_State* L, CppValueOpaque* self);
    static int ToString(lua_State* L, CppObjectMetadata& self);
    static bool IsEqual(lua_State* L, CppObjectMetadata& self, int otherIndex);
    static bool IsLessThan(lua_State* L, CppObjectMetadata& self, int otherIndex);
    static bool IsLessThan(lua_State* L, int selfIndex, CppObjectMetadata& other);
    static char const* GetTypeName(lua_State* L, CppObjectMetadata& self);
    static void StaticInitialize();

private:
    static UserReturn CreateComponent(lua_State* L, EntityHandle entity, ExtComponentType component);
    static UserReturn CreateComponentImmediate(lua_State* L, EntityHandle entity, ExtComponentType component);
    static bool RemoveComponent(lua_State* L, EntityHandle entity, ExtComponentType component);
    static bool RemoveComponentImmediate(lua_State* L, EntityHandle entity, ExtComponentType component);
    static UserReturn GetComponent(lua_State* L, EntityHandle entity, ExtComponentType component);
    static bool HasRawComponent(lua_State* L, EntityHandle entity, STDString componentName);
    static UserReturn GetAllComponents(lua_State* L, EntityHandle entity, std::optional<bool> warnOnMissing);
    static UserReturn GetChangedComponents(lua_State* L, EntityHandle entity);
    static UserReturn GetAddedComponentsCurrentFrame(lua_State* L, EntityHandle entity);
    static Array<ExtComponentType> GetRemovedComponentsCurrentFrame(lua_State* L, EntityHandle entity);
    static Array<StringView> GetAllComponentNames(lua_State* L, EntityHandle entity, std::optional<bool> requireMapped);

    static bool IsAlive(lua_State* L, EntityHandle entity);
    static std::optional<NetId> GetNetId(lua_State* L, EntityHandle entity);

    static void Replicate(lua_State* L, EntityHandle entity, ExtComponentType component);
    static bool MarkChanged(lua_State* L, EntityHandle entity, ExtComponentType component);
    static bool WasChanged(lua_State* L, EntityHandle entity, ExtComponentType component);
    static bool WasAdded(lua_State* L, EntityHandle entity, ExtComponentType component);
    static bool WasRemoved(lua_State* L, EntityHandle entity, ExtComponentType component);
    static bool WasEntityAdded(lua_State* L, EntityHandle entity);
    static bool WasEntityRemoved(lua_State* L, EntityHandle entity);
    static void SetReplicationFlags(lua_State* L, EntityHandle entity, ExtComponentType component, uint64_t flags, std::optional<uint32_t> qword);
    static uint64_t GetReplicationFlags(lua_State* L, EntityHandle entity, ExtComponentType component, std::optional<uint32_t> qword);
    
    static LuaEntitySubscriptionId OnCreate(lua_State* L, EntityHandle entity, ExtComponentType component, 
        FunctionRef func, std::optional<bool> deferred, std::optional<bool> once);
    static LuaEntitySubscriptionId OnCreateDeferred(lua_State* L, EntityHandle entity, ExtComponentType component, FunctionRef func);
    static LuaEntitySubscriptionId OnCreateDeferredOnce(lua_State* L, EntityHandle entity, ExtComponentType component, FunctionRef func);
    static LuaEntitySubscriptionId OnCreateOnce(lua_State* L, EntityHandle entity, ExtComponentType component, FunctionRef func);

    static LuaEntitySubscriptionId OnDestroy(lua_State* L, EntityHandle entity, ExtComponentType component, 
        FunctionRef func, std::optional<bool> deferred, std::optional<bool> once);
    static LuaEntitySubscriptionId OnDestroyDeferred(lua_State* L, EntityHandle entity, ExtComponentType component, FunctionRef func);
    static LuaEntitySubscriptionId OnDestroyDeferredOnce(lua_State* L, EntityHandle entity, ExtComponentType component, FunctionRef func);
    static LuaEntitySubscriptionId OnDestroyOnce(lua_State* L, EntityHandle entity, ExtComponentType component, FunctionRef func);

    static std::optional<LuaEntitySubscriptionId> OnChanged(lua_State* L, EntityHandle entity, ExtComponentType component,
        FunctionRef func, std::optional<uint64_t> flags);

    struct PropertyMapEntry
    {
        lua_CFunction Function{ nullptr };
        std::optional<ExtComponentType> Component;
    };

    static HashMap<FixedStringUnhashed, lua_CFunction> functions_;
    static HashMap<FixedStringUnhashed, PropertyMapEntry> propertyMap_;
};

END_NS()
