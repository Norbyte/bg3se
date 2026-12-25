#include <Lua/Shared/Proxies/LuaEntityProxy.h>
#include <Lua/Shared/LuaMethodCallHelpers.h>
#include <GameDefinitions/Character.h>
#include <GameDefinitions/Item.h>
#include <GameDefinitions/Components/All.h>
#include <Extender/ScriptExtender.h>

BEGIN_NS(lua)

HashMap<FixedStringUnhashed, lua_CFunction> EntityProxyMetatable::functions_;
HashMap<FixedStringUnhashed, EntityProxyMetatable::PropertyMapEntry> EntityProxyMetatable::propertyMap_;

ecs::EntitySystemHelpersBase& GetEntitySystem(lua_State* L)
{
    return State::FromLua(L)->GetEntitySystemHelpers();
}

void PushComponent(lua_State* L, ecs::EntitySystemHelpersBase& helpers, EntityHandle const& handle, ExtComponentType componentType,
    LifetimeHandle lifetime)
{
    auto component = helpers.GetRawComponent(handle, componentType);
    if (component) {
        auto meta = helpers.GetComponentMeta(componentType);
        MakeDirectObjectRef(L, *meta.Properties, component, lifetime);
    } else {
        push(L, nullptr);
    }
}

void PushComponent(lua_State* L, void* rawComponent, lua::GenericPropertyMap& pm, LifetimeHandle lifetime)
{
    MakeDirectObjectRef(L, pm, rawComponent, lifetime);
}


void EntityHelper::PushComponentByType(lua_State* L, ExtComponentType componentType) const
{
    StackCheck _(L, 1);
    auto& ecs = GetEntitySystem(L);
    PushComponent(L, ecs, handle_, componentType, GetCurrentLifetime(L));
}

Array<ExtComponentType> EntityHelper::GetAllComponentTypes() const
{
    Array<ExtComponentType> types;

    auto world = ecs_.GetEntityWorld();
    auto storage = world->GetEntityStorage(handle_);
    if (storage != nullptr) {
        for (auto typeInfo : storage->ComponentTypeToIndex) {
            auto extType = ecs_.GetComponentType(typeInfo.Key());
            if (extType) {
                types.push_back(*extType);
            }
        }

        if (storage->HasOneFrameComponents) {
            for (auto pool : storage->OneFrameComponents) {
                auto extType = ecs_.GetComponentType(pool.Key());
                if (extType && pool->Value().find(handle_) != pool->Value().end()) {
                    types.push_back(*extType);
                }
            }
        }
    }

    return types;
}


EntityHandle EntityProxyMetatable::Get(lua_State* L, int index)
{
    auto meta = lua_get_cppvalue(L, index, MetatableTag::Entity);
    return GetHandle(meta);
}

EntityHelper EntityProxyMetatable::GetHelper(lua_State* L, int index)
{
    return EntityHelper(Get(L, index), GetEntitySystem(L));
}

UserReturn EntityProxyMetatable::CreateComponentImmediate(lua_State* L, EntityHandle entity, ExtComponentType component)
{
    auto& ecs = GetEntitySystem(L);
    auto ptr = ecs.CreateComponentImmediateRaw(entity, component);

    if (ptr != nullptr) {
        auto pm = ecs.GetComponentMeta(component).Properties;
        PushComponent(L, ptr, *pm, GetCurrentLifetime(L));
        return 1;
    }

    OsiError("Unable to construct components of this type: " << component);
    push(L, nullptr);
    return 1;
}

UserReturn EntityProxyMetatable::CreateComponent(lua_State* L, EntityHandle entity, ExtComponentType component)
{
    auto& ecs = GetEntitySystem(L);
    auto ptr = ecs.CreateComponentRaw(entity, component);

    if (ptr != nullptr) {
        auto pm = ecs.GetComponentMeta(component).Properties;
        PushComponent(L, ptr, *pm, GetCurrentLifetime(L));
        return 1;
    }

    OsiError("Unable to construct components of this type: " << component);
    push(L, nullptr);
    return 1;
}

bool EntityProxyMetatable::RemoveComponent(lua_State* L, EntityHandle entity, ExtComponentType component)
{
    return GetEntitySystem(L).RemoveComponent(entity, component);
}

bool EntityProxyMetatable::RemoveComponentImmediate(lua_State* L, EntityHandle entity, ExtComponentType component)
{
    auto& ecs = GetEntitySystem(L);
    auto typeId = ecs.GetComponentIndex(component);
    return typeId 
        && ecs.GetEntityWorld()->Cache->RemoveComponent(entity, *typeId);
}

UserReturn EntityProxyMetatable::GetComponent(lua_State* L, EntityHandle entity, ExtComponentType component)
{
    auto& ecs = GetEntitySystem(L);
    PushComponent(L, ecs, entity, component, GetCurrentLifetime(L));
    return 1;
}

bool EntityProxyMetatable::HasRawComponent(lua_State* L, EntityHandle entity, STDString componentName)
{
    auto& ecs = GetEntitySystem(L);
    auto index = ecs.GetComponentIndex(componentName);
    if (!index) {
        return false;
    } else {
        auto ptr = ecs.GetEntityWorld()->GetRawComponent(entity, *index, 1);
        return ptr != nullptr;
    }
}

template <class F>
void ForEachCommittedComponent(ecs::EntitySystemHelpersBase& ecs, ecs::EntityWorld* world, EntityHandle entity, F f)
{
    auto storage = world->GetEntityStorage(entity);
    if (storage != nullptr) {
        auto storageIndex = storage->InstanceToPageMap.try_get(entity);
        if (storageIndex) {
            for (auto typeInfo : storage->ComponentTypeToIndex) {
                auto meta = ecs.GetComponentMeta(typeInfo.Key());
                if (meta) {
                    void* component = storage->GetComponent(*storageIndex, typeInfo.Value(), meta->InlineSize);
                    if (component && meta->IsProxy) {
                        component = ecs::DereferenceProxyComponent(component);
                    }

                    f(ecs, *meta, component);
                }
            }

            if (storage->HasOneFrameComponents) {
                for (auto pool : storage->OneFrameComponents) {
                    auto meta = ecs.GetComponentMeta(pool.Key());
                    if (meta) {
                        auto component = pool->Value().get_or_default(entity);
                        f(ecs, *meta, component);
                    }
                }
            }
        }
    }
}

template <class F>
void ForEachECBComponent(ecs::EntitySystemHelpersBase& ecs, ecs::EntityWorld* world, EntityHandle entity, F f)
{
    auto ecb = world->Deferred();
    auto change = ecb->Data.GetEntityChange(entity);
    if (change) {
        for (uint32_t i = 0; i < change->Store.size(); i++) {
            auto const& comp = change->Store[i];
            if (comp.Index) {
                auto meta = ecs.GetComponentMeta(comp.ComponentTypeId);
                if (meta) {
                    auto component = ecb->GetComponentChange(comp.ComponentTypeId, comp.Index);
                    if (component) {
                        if (meta->IsProxy) {
                            component = ecs::DereferenceProxyComponent(component);
                        }
                        f(ecs, *meta, component);
                    }
                }
            }
        }
    }
}

UserReturn EntityProxyMetatable::GetAllComponents(lua_State* L, EntityHandle entity, std::optional<bool> warnOnMissing /* DEPRECATED */)
{
    StackCheck _(L, 1);
    lua_newtable(L);

    auto pushComponent = [L] (ecs::EntitySystemHelpersBase& ecs, ecs::EntitySystemHelpersBase::PerComponentData const& meta, void* component) {
        push(L, meta.Type);
        PushComponent(L, component, *meta.Properties, GetCurrentLifetime(L));
        lua_rawset(L, -3);
    };

    auto& ecs = GetEntitySystem(L);
    auto world = ecs.GetEntityWorld();
    ForEachCommittedComponent(ecs, world, entity, pushComponent);
    ForEachECBComponent(ecs, world, entity, pushComponent);

    return 1;
}

UserReturn EntityProxyMetatable::GetChangedComponents(lua_State* L, EntityHandle entity)
{
    StackCheck _(L, 1);
    lua_newtable(L);
    
    auto& ecs = GetEntitySystem(L);
    auto storages = ecs.GetEntityWorld()->Storage;
    auto storageIndex = storages->GetEntityStorageIndex(entity);

    if (storageIndex && storages->IsEntityStorageDirty(*storageIndex)) {
        auto storage = storages->GetEntityStorage(*storageIndex);
        auto storageIndex = storage->InstanceToPageMap.try_get(entity);

        for (auto type : storage->ComponentTypeToIndex) {
            if (storage->ModifiedComponents[type.Value()]
                && storage->WasComponentChanged(*storageIndex, type.Value())) {

                auto meta = ecs.GetComponentMeta(type.Key());
                if (meta) {
                    void* component = storage->GetComponent(*storageIndex, type.Value(), meta->InlineSize);
                    if (component && meta->IsProxy) {
                        component = ecs::DereferenceProxyComponent(component);
                    }

                    push(L, meta->Type);
                    PushComponent(L, component, *meta->Properties, GetCurrentLifetime(L));
                    lua_rawset(L, -3);
                }
            }
        }
    }

    return 1;
}

UserReturn EntityProxyMetatable::GetAddedComponentsCurrentFrame(lua_State* L, EntityHandle entity)
{
    StackCheck _(L, 1);
    lua_newtable(L);

    auto pushComponent = [L] (ecs::EntitySystemHelpersBase& ecs, ecs::EntitySystemHelpersBase::PerComponentData const& meta, void* component) {
        push(L, meta.Type);
        PushComponent(L, component, *meta.Properties, GetCurrentLifetime(L));
        lua_rawset(L, -3);
    };

    auto& ecs = GetEntitySystem(L);
    auto world = ecs.GetEntityWorld();
    ForEachECBComponent(ecs, world, entity, pushComponent);

    return 1;
}

Array<ExtComponentType> EntityProxyMetatable::GetRemovedComponentsCurrentFrame(lua_State* L, EntityHandle entity)
{
    Array<ExtComponentType> deletions;

    auto& ecs = GetEntitySystem(L);
    auto ecb = ecs.GetEntityWorld()->Deferred();
    auto change = ecb->Data.GetEntityChange(entity);
    if (change) {
        for (uint32_t i = 0; i < change->Store.size(); i++) {
            auto const& comp = change->Store[i];
            if (!comp.Index) {
                auto extType = ecs.GetComponentType(comp.ComponentTypeId);
                if (extType) {
                    deletions.push_back(*extType);
                }
            }
        }
    }

    return deletions;
}

Array<StringView> EntityProxyMetatable::GetAllComponentNames(lua_State* L, EntityHandle entity, std::optional<bool> requireMapped)
{
    Array<StringView> names;

    auto& ecs = GetEntitySystem(L);
    auto world = ecs.GetEntityWorld();
    auto storage = world->GetEntityStorage(entity);
    if (storage != nullptr) {
        for (auto componentIdx : storage->ComponentTypeToIndex.keys()) {
            auto name = ecs.GetComponentName(componentIdx);
            if (name) {
                auto mapped = ecs.GetComponentType(componentIdx).has_value();
                if (!requireMapped || *requireMapped == mapped) {
                    names.push_back(*name);
                }
            }
        }

        if (storage->HasOneFrameComponents) {
            for (auto it : storage->OneFrameComponents) {
                if (it->Value().find(entity) != it->Value().end()) {
                    auto name = ecs.GetComponentName(it->Key());
                    if (name) {
                        auto mapped = ecs.GetComponentType(it->Key()).has_value();
                        if (!requireMapped || *requireMapped == mapped) {
                            names.push_back(*name);
                        }
                    }
                }
            }
        }
    }

    return names;
}

bool EntityProxyMetatable::IsAlive(lua_State* L, EntityHandle entity)
{
    auto world = GetEntitySystem(L).GetEntityWorld();
    auto storage = world->GetEntityStorage(entity);
    return storage != nullptr;
}

std::optional<NetId> EntityProxyMetatable::GetNetId(lua_State* L, EntityHandle entity)
{
    auto& ecs = GetEntitySystem(L);
    return ecs.EntityToNetId(entity);
}

uint64_t EntityProxyMetatable::GetReplicationFlags(lua_State* L, EntityHandle entity, ExtComponentType component, std::optional<uint32_t> qword)
{
    auto& ecs = State::FromLua(L)->GetEntitySystemHelpers();
    auto flagMask = ecs.GetReplicationFlags(entity, component);
    uint64_t flags{ 0 };
    unsigned qw = qword ? *qword : 0;
    if (flagMask && qw < flagMask->NumQwords()) {
        flags = flagMask->GetBuf()[qw];
    }

    return flags;
}

void ReplicateComponent(lua_State* L, EntityHandle entity, ExtComponentType component, uint32_t qword, uint64_t flags)
{
    auto& ecs = State::FromLua(L)->GetEntitySystemHelpers();
    if (!ecs.GetEntityWorld()->Replication) {
        OsiError("Changes can only be replicated from server to client");
        return;
    }

    auto replicationFlags = ecs.GetOrCreateReplicationFlags(entity, component);
    if (replicationFlags) {
        replicationFlags->EnsureSize((qword + 1) * 64);
        bool changed = (replicationFlags->GetBuf()[qword] & flags) != flags;
        replicationFlags->GetBuf()[qword] |= flags;
        if (changed) {
            ecs.NotifyReplicationFlagsDirtied();
        }
    } else {
        OsiError("Unable to replicate; " << component << " type cannot be replicated or the replication ID is not mapped");
    }
}

void EntityProxyMetatable::SetReplicationFlags(lua_State* L, EntityHandle entity, ExtComponentType component, uint64_t flags, std::optional<uint32_t> qword)
{
    unsigned qw = qword ? *qword : 0;
    ReplicateComponent(L, entity, component, qw, flags);
}

void EntityProxyMetatable::Replicate(lua_State* L, EntityHandle entity, ExtComponentType component)
{
    ReplicateComponent(L, entity, component, 0, 0xffffffffffffffffull);
}

bool EntityProxyMetatable::MarkChanged(lua_State* L, EntityHandle entity, ExtComponentType component)
{
    auto& ecs = State::FromLua(L)->GetEntitySystemHelpers();
    return ecs.MarkComponentAsChanged(entity, component);
}

bool EntityProxyMetatable::WasChanged(lua_State* L, EntityHandle entity, ExtComponentType component)
{
    auto& ecs = State::FromLua(L)->GetEntitySystemHelpers();
    return ecs.WasComponentChanged(entity, component);
}

bool EntityProxyMetatable::WasAdded(lua_State* L, EntityHandle entity, ExtComponentType component)
{
    auto& ecs = State::FromLua(L)->GetEntitySystemHelpers();
    auto ecb = ecs.GetEntityWorld()->Deferred();
    auto componentIndex = ecs.GetComponentIndex(component);
    if (!componentIndex) return false;

    auto entityChange = ecb->Data.EntityChanges.find(entity);
    if (entityChange) {
        for (unsigned i = 0; i < entityChange->Store.size(); i++) {
            auto const& change = entityChange->Store[i];
            if (change.ComponentTypeId == *componentIndex) {
                return (bool)change.Index;
            }
        }
    }

    return false;
}

bool EntityProxyMetatable::WasRemoved(lua_State* L, EntityHandle entity, ExtComponentType component)
{
    auto& ecs = State::FromLua(L)->GetEntitySystemHelpers();
    auto ecb = ecs.GetEntityWorld()->Deferred();
    auto componentIndex = ecs.GetComponentIndex(component);
    if (!componentIndex) return false;

    auto entityChange = ecb->Data.EntityChanges.find(entity);
    if (entityChange) {
        for (unsigned i = 0; i < entityChange->Store.size(); i++) {
            auto const& change = entityChange->Store[i];
            if (change.ComponentTypeId == *componentIndex) {
                return !(bool)change.Index;
            }
        }
    }

    return false;
}

bool EntityProxyMetatable::WasEntityAdded(lua_State* L, EntityHandle entity)
{
    auto& ecs = State::FromLua(L)->GetEntitySystemHelpers();
    auto ecb = ecs.GetEntityWorld()->Deferred();
    auto entityChange = ecb->Data.EntityChanges.find(entity);
    return entityChange
        && (entityChange->Flags & ecs::EntityChangeFlags::Create) == ecs::EntityChangeFlags::Create;
}

bool EntityProxyMetatable::WasEntityRemoved(lua_State* L, EntityHandle entity)
{
    auto& ecs = State::FromLua(L)->GetEntitySystemHelpers();
    auto ecb = ecs.GetEntityWorld()->Deferred();
    auto entityChange = ecb->Data.EntityChanges.find(entity);
    return entityChange
        && (entityChange->Flags & ecs::EntityChangeFlags::Destroy) == ecs::EntityChangeFlags::Destroy;
}

LuaEntitySubscriptionId EntityProxyMetatable::OnCreate(lua_State* L, EntityHandle entity, ExtComponentType component, 
    FunctionRef func, std::optional<bool> deferred, std::optional<bool> once)
{
    auto flags = ((deferred && *deferred) ? EntityComponentEventFlags::Deferred : (EntityComponentEventFlags)0)
        | ((once && *once) ? EntityComponentEventFlags::Once : (EntityComponentEventFlags)0);
    return EntityEventHelpers::Subscribe(L, entity, component, EntityComponentEvent::Create, flags, func.MakePersistent(L));
}

LuaEntitySubscriptionId EntityProxyMetatable::OnCreateDeferred(lua_State* L, EntityHandle entity, ExtComponentType component, FunctionRef func)
{
    return EntityEventHelpers::Subscribe(L, entity, component, EntityComponentEvent::Create, 
        EntityComponentEventFlags::Deferred, func.MakePersistent(L));
}

LuaEntitySubscriptionId EntityProxyMetatable::OnCreateDeferredOnce(lua_State* L, EntityHandle entity, ExtComponentType component, FunctionRef func)
{
    return EntityEventHelpers::Subscribe(L, entity, component, EntityComponentEvent::Create,
        EntityComponentEventFlags::Deferred | EntityComponentEventFlags::Once, func.MakePersistent(L));
}

LuaEntitySubscriptionId EntityProxyMetatable::OnCreateOnce(lua_State* L, EntityHandle entity, ExtComponentType component, FunctionRef func)
{
    return EntityEventHelpers::Subscribe(L, entity, component, EntityComponentEvent::Create,
        EntityComponentEventFlags::Once, func.MakePersistent(L));
}

LuaEntitySubscriptionId EntityProxyMetatable::OnDestroy(lua_State* L, EntityHandle entity, ExtComponentType component,
    FunctionRef func, std::optional<bool> deferred, std::optional<bool> once)
{
    auto flags = ((deferred && *deferred) ? EntityComponentEventFlags::Deferred : (EntityComponentEventFlags)0)
        | ((once && *once) ? EntityComponentEventFlags::Once : (EntityComponentEventFlags)0);
    return EntityEventHelpers::Subscribe(L, entity, component, EntityComponentEvent::Destroy, flags, func.MakePersistent(L));
}

LuaEntitySubscriptionId EntityProxyMetatable::OnDestroyDeferred(lua_State* L, EntityHandle entity, ExtComponentType component, FunctionRef func)
{
    return EntityEventHelpers::Subscribe(L, entity, component, EntityComponentEvent::Destroy,
        EntityComponentEventFlags::Deferred, func.MakePersistent(L));
}

LuaEntitySubscriptionId EntityProxyMetatable::OnDestroyDeferredOnce(lua_State* L, EntityHandle entity, ExtComponentType component, FunctionRef func)
{
    return EntityEventHelpers::Subscribe(L, entity, component, EntityComponentEvent::Destroy,
        EntityComponentEventFlags::Deferred | EntityComponentEventFlags::Once, func.MakePersistent(L));
}

LuaEntitySubscriptionId EntityProxyMetatable::OnDestroyOnce(lua_State* L, EntityHandle entity, ExtComponentType component, FunctionRef func)
{
    return EntityEventHelpers::Subscribe(L, entity, component, EntityComponentEvent::Destroy,
        EntityComponentEventFlags::Once, func.MakePersistent(L));
}

std::optional<LuaEntitySubscriptionId> EntityProxyMetatable::OnChanged(lua_State* L, EntityHandle entity, ExtComponentType component,
    FunctionRef func, std::optional<uint64_t> flags)
{
    return EntityEventHelpers::SubscribeReplication(L, entity, component, func.MakePersistent(L), flags);
}

#define ADD_FUNC(fun) \
    functions_.set( \
        FixedString(#fun), \
        [](lua_State* L) -> int { return CallFunction(L, &fun); })

void EntityProxyMetatable::StaticInitialize()
{
    ADD_FUNC(CreateComponent);
    ADD_FUNC(CreateComponentImmediate);
    ADD_FUNC(RemoveComponent);
    ADD_FUNC(RemoveComponentImmediate);
    ADD_FUNC(GetComponent);
    ADD_FUNC(HasRawComponent);
    ADD_FUNC(GetAllComponents);
    ADD_FUNC(GetChangedComponents);
    ADD_FUNC(GetAddedComponentsCurrentFrame);
    ADD_FUNC(GetRemovedComponentsCurrentFrame);
    ADD_FUNC(GetAllComponentNames);

    ADD_FUNC(IsAlive);
    ADD_FUNC(GetNetId);

    ADD_FUNC(GetReplicationFlags);
    ADD_FUNC(SetReplicationFlags);
    ADD_FUNC(Replicate);
    ADD_FUNC(MarkChanged);
    ADD_FUNC(WasChanged);
    ADD_FUNC(WasAdded);
    ADD_FUNC(WasRemoved);
    ADD_FUNC(WasEntityAdded);
    ADD_FUNC(WasEntityRemoved);

    ADD_FUNC(OnCreate);
    ADD_FUNC(OnCreateDeferred);
    ADD_FUNC(OnCreateDeferredOnce);
    ADD_FUNC(OnCreateOnce);

    ADD_FUNC(OnDestroy);
    ADD_FUNC(OnDestroyDeferred);
    ADD_FUNC(OnDestroyDeferredOnce);
    ADD_FUNC(OnDestroyOnce);

    ADD_FUNC(OnChanged);

    auto const& components = EnumInfo<ExtComponentType>::GetStore();
    for (auto const& component : components.Values) {
        propertyMap_.set(component.Key, PropertyMapEntry{
            .Function = nullptr,
            .Component = (ExtComponentType)component.Value
        });
    }

    for (auto const& func : functions_) {
        propertyMap_.set(func.Key(), PropertyMapEntry{
            .Function = func.Value(),
            .Component = {}
        });
    }
}

int EntityProxyMetatable::Index(lua_State* L, CppValueOpaque* self)
{
    StackCheck _(L, 1);
    EntityHandle handle(lua_get_opaque_value(self));
    auto key = get<FixedStringNoRef>(L, 2);
    auto& keyAH = reinterpret_cast<FixedStringUnhashed&>(key);

    auto entry = propertyMap_.try_get(keyAH);
    if (entry) {
        if (entry->Function) {
            push(L, entry->Function);
            return 1;
        } else {
            auto& ecs = GetEntitySystem(L);
            auto rawComponent = ecs.GetRawComponent(handle, *entry->Component);
            if (rawComponent != nullptr) {
                auto meta = ecs.GetComponentMeta(*entry->Component);
                PushComponent(L, rawComponent, *meta.Properties, GetCurrentLifetime(L));
            } else {
                push(L, nullptr);
            }
            return 1;
        }
    }

    if (key == GFS.strVars) {
        UserVariableHolderMetatable::Make(L, handle);
        return 1;
    }

    auto componentTypeName = get<char const*>(L, 2);
    return luaL_error(L, "Not a valid EntityProxy method or component type: %s", componentTypeName);
}

namespace
{
    // Iterates the plain table of components made by OpaquePairs
    int EntityComponentsNext(lua_State* L)
    {
        luaL_checktype(L, 1, LUA_TTABLE);
        lua_settop(L, 2);
        if (lua_next(L, 1)) {
            return 2;
        }

        lua_pushnil(L);
        return 1;
    }
}

int EntityProxyMetatable::OpaquePairs(lua_State* L, CppValueOpaque* self)
{
    StackCheck _(L, 3);
    EntityHandle handle(lua_get_opaque_value(self));
    lua_pushcfunction(L, &EntityComponentsNext);
    GetAllComponents(L, handle, {});
    push(L, nullptr);
    return 3;
}

bool EntityProxyMetatable::IsEqual(lua_State* L, CppObjectMetadata& self, int otherIndex)
{
    CppObjectMetadata other;
    return lua_try_get_cppvalue(L, otherIndex, MetatableTag::Entity, other)
        && GetHandle(other) == GetHandle(self);
}

bool EntityProxyMetatable::IsLessThan(lua_State* L, CppObjectMetadata& self, int otherIndex)
{
    CppObjectMetadata other;
    return lua_try_get_cppvalue(L, otherIndex, MetatableTag::Entity, other)
        && GetHandle(self).Handle < GetHandle(other).Handle;
}

bool EntityProxyMetatable::IsLessThan(lua_State* L, int selfIndex, CppObjectMetadata& other)
{
    CppObjectMetadata self;
    return lua_try_get_cppvalue(L, selfIndex, MetatableTag::Entity, self)
        && GetHandle(self).Handle < GetHandle(other).Handle;
}

char const* EntityProxyMetatable::GetTypeName(lua_State* L, CppObjectMetadata& self)
{
    return "EntityProxy";
}

int EntityProxyMetatable::ToString(lua_State* L, CppObjectMetadata& self)
{
    StackCheck _(L, 1);
    char entityName[100];
    auto handle = GetHandle(self);
    if (IsAlive(L, handle)) {
        sprintf_s(entityName, "Entity (%016llx)", handle.Handle);
    } else {
        sprintf_s(entityName, "Entity (%016llx) [DEAD]", handle.Handle);
    }
    push(L, entityName);
    return 1;
}

EntityHandle do_get(lua_State* L, int index, Overload<EntityHandle>)
{
    if (lua_type(L, index) == LUA_TNIL) {
        return NullEntityHandle;
    } else {
        return EntityProxyMetatable::Get(L, index);
    }
}

ecs::EntityRef do_get(lua_State* L, int index, Overload<ecs::EntityRef>)
{
    if (lua_type(L, index) == LUA_TNIL) {
        return ecs::EntityRef{ NullEntityHandle, State::FromLua(L)->GetEntityWorld() };
    } else {
        return ecs::EntityRef{ EntityProxyMetatable::Get(L, index), State::FromLua(L)->GetEntityWorld() };
    }
}

TypeInformationRef do_get(lua_State* L, int index, Overload<TypeInformationRef>)
{
    luaL_error(L, "TypeInformationRef is an engine-only type");
    return {};
}

EntityHelper do_get(lua_State* L, int index, Overload<EntityHelper>)
{
    return EntityProxyMetatable::GetHelper(L, index);
}

END_NS()
