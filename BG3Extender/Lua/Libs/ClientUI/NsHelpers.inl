#include <NsCore/Boxing.h>

BEGIN_BARE_NS(Noesis)

Ptr<FrameworkElement> LoadXaml(char const* path);

template <class T>
Symbol StaticSymbol()
{
    return SymbolInfo<T>::Name;
}

TypeClass* ObjectHelpers::GetClassType(BaseObject const* o)
{
    return const_cast<TypeClass*>(o->GetClassType());
}

Symbol ObjectHelpers::GetClassTypeName(BaseObject const* o)
{
    return o->GetClassType()->GetTypeId();
}

bg3se::STDString ObjectHelpers::ToString(BaseObject const* o)
{
    return o->ToString().Str();
}

uint32_t ObjectHelpers::GetNumReferences(BaseRefCounted const* o)
{
    return o->GetNumReferences();
}

PropertyOperationResult ObjectHelpers::FallbackGetProperty(lua_State* L, lua::LifetimeHandle lifetime, BaseObject const* object, bg3se::FixedString const& name)
{
    auto const& cls = gClassCache.GetClass(object->GetClassType());
    auto prop = cls.Names.try_get(name);
    
    if (prop) {
        if (prop->Property) {
            GetProperty(L, object, prop->Property);
            return PropertyOperationResult::Success;
        }
        
        if (prop->DepProperty) {
            DependencyObjectHelpers::GetDependencyProperty(L, static_cast<DependencyObject const*>(object), prop->DepProperty);
            return PropertyOperationResult::Success;
        }
    }

    return PropertyOperationResult::NoSuchProperty;
}

PropertyOperationResult ObjectHelpers::FallbackSetProperty(lua_State* L, BaseObject* object, bg3se::FixedString const& name, int index)
{
    auto const& cls = gClassCache.GetClass(object->GetClassType());
    auto prop = cls.Names.try_get(name);

    if (prop) {
        if (prop->Property) {
            SetProperty(L, object, prop->Property, lua::AnyRef(index));
            return PropertyOperationResult::Success;
        }

        if (prop->DepProperty) {
            DependencyObjectHelpers::SetDependencyProperty(L, static_cast<DependencyObject*>(object), prop->DepProperty, lua::AnyRef(index));
            return PropertyOperationResult::Success;
        }
    }

    return PropertyOperationResult::NoSuchProperty;
}

UserReturn ObjectHelpers::GetNamedProperty(lua_State* L, BaseObject const* o, bg3se::FixedString const& name)
{
    auto result = FallbackGetProperty(L, lua::GetCurrentLifetime(L), o, name);
    if (result != PropertyOperationResult::Success) {
        OsiError("Object " << o->GetClassType()->GetName() << " has no property named '" << name << "'");
        lua::push(L, nullptr);
    }

    return 1;
}

UserReturn ObjectHelpers::GetProperty(lua_State* L, BaseObject const* o, TypeProperty const* prop)
{
    StoredValueHelpers::PushProperty(L, o, o->GetClassType(), prop);
    return 1;
}

void ObjectHelpers::SetNamedProperty(lua_State* L, BaseObject* o, bg3se::FixedString const& name, lua::AnyRef value)
{
    auto result = FallbackSetProperty(L, o, name, value.Index);
    if (result != PropertyOperationResult::Success) {
        OsiError("Object " << o->GetClassType()->GetName() << " has no property named '" << name << "'");
    }
}

void ObjectHelpers::SetProperty(lua_State* L, BaseObject* o, TypeProperty const* prop, lua::AnyRef value)
{
    if (prop->IsReadOnly()) {
        luaL_error(L, "Property %s of %s is read-only", prop->GetName().Str(), o->GetClassType()->GetName());
    }

    auto val = StoredValueHelpers::GetValue(L, prop->GetContentType(), value);
    if (!val) {
        return;
    }

    auto pValue = val->Value;
    if (val->IsIntegral) pValue = &val->Value;

    prop->Set(o, pValue);
}

void ObjectHelpers::DoGetDependencyProperties(lua_State* L, BaseObject const* o)
{
    auto type = o->GetClassType();
    if (TypeHelpers::IsDescendantOf(type, gStaticSymbols.TypeClasses.DependencyObject.Type)) {
        auto dep = static_cast<DependencyObject const*>(o);
        for (auto& prop : dep->mValues) {
            auto name = prop.key->GetName();
            lua::push(L, name);
            StoredValueHelpers::PushValue(L, prop.key->GetType(), prop.value, type, &name);
            lua_settable(L, -3);
        }
    }
}

void ObjectHelpers::DoGetDirectProperties(lua_State* L, BaseObject const* o)
{
    auto nsType = o->GetClassType();
    auto const& cls = gClassCache.GetClass(nsType);
    for (auto prop : cls.Names) {
        if (prop.Value().Property) {
            lua::push(L, prop.Key());
            StoredValueHelpers::PushProperty(L, o, nsType, prop.Value().Property);
            lua_settable(L, -3);
        }
    }
}

UserReturn ObjectHelpers::GetDependencyProperties(lua_State* L, BaseObject const* o)
{
    lua_newtable(L);
    DoGetDependencyProperties(L, o);
    return 1;
}

UserReturn ObjectHelpers::GetDirectProperties(lua_State* L, BaseObject const* o)
{
    lua_newtable(L);
    DoGetDirectProperties(L, o);
    return 1;
}

UserReturn ObjectHelpers::GetAllProperties(lua_State* L, BaseObject const* o)
{
    lua_newtable(L);
    DoGetDependencyProperties(L, o);
    DoGetDirectProperties(L, o);
    return 1;
}


Symbol RoutedEventHelpers::GetName(RoutedEvent const* o)
{
    return o->GetName();
}

TypeClass* RoutedEventHelpers::GetOwnerType(RoutedEvent const* o)
{
    return const_cast<TypeClass*>(o->GetOwnerType());
}


UserReturn DependencyObjectHelpers::GetProperty(lua_State* L, DependencyObject const* o, bg3se::FixedString const& name)
{
    auto prop = TypeHelpers::GetDependencyProperty(o->GetClassType(), name);
    if (prop == nullptr) {
        OsiError("Dependency object " << o->GetClassType()->GetName() << " has no property named '" << name << "'");
        lua::push(L, nullptr);
        return 1;
    }

    return GetDependencyProperty(L, o, prop);
}

UserReturn DependencyObjectHelpers::GetDependencyProperty(lua_State* L, DependencyObject const* o, DependencyProperty const* prop)
{
    auto valIt = o->mValues.Find(prop);
    if (valIt == o->mValues.End()) {
        lua::push(L, nullptr);
        return 1;
    }

    auto name = prop->GetName();
    StoredValueHelpers::PushValue(L, prop->GetType(), valIt->value, o->GetClassType(), &name);
    return 1;
}

void DependencyObjectHelpers::SetProperty(lua_State* L, DependencyObject* o, bg3se::FixedString const& name, lua::AnyRef value)
{
    auto prop = TypeHelpers::GetDependencyProperty(o->GetClassType(), name);
    if (prop == nullptr) {
        OsiError("Dependency object " << o->GetClassType()->GetName() << " has no property named '" << name << "'");
        return;
    }

    SetDependencyProperty(L, o, prop, value);
}

void DependencyObjectHelpers::SetDependencyProperty(lua_State* L, DependencyObject* o, DependencyProperty const* prop, lua::AnyRef value)
{
    auto val = StoredValueHelpers::GetValue(L, prop->GetType(), value);
    if (!val) {
        return;
    }

    auto pValue = val->Value;
    if (val->IsIntegral) pValue = &val->Value;

    prop->GetValueManager()->SetValue(o, prop, pValue, 0, nullptr, nullptr, Value::Destination_BaseValue);
}

Symbol DependencyPropertyHelpers::GetName(DependencyProperty const* o)
{
    return o->GetName();
}

Type* DependencyPropertyHelpers::GetType(DependencyProperty const* o)
{
    return const_cast<Type *>(o->GetType());
}

TypeClass* DependencyPropertyHelpers::GetOwnerType(DependencyProperty const* o)
{
    return const_cast<TypeClass*>(o->GetOwnerType());
}

bool DependencyPropertyHelpers::IsReadOnly(DependencyProperty const* o)
{
    return o->IsReadOnly();
}

template <class T>
void StoredValueHelpers::PushRawValue(lua_State* L, Type const* type, void* val)
{
    lua::push(L, *reinterpret_cast<T*>(&val));
}

template <class T>
void StoredValueHelpers::PushPtrValue(lua_State* L, Type const* type, void* val)
{
    lua::push(L, *static_cast<T*>(val));
}

void StoredValueHelpers::PushValue(lua_State* L, TypeEnum const* type, uint64_t val)
{
    for (auto const& enumEle : type->mValues) {
        if (enumEle.second == val) {
            lua::push(L, enumEle.first);
            return;
        }
    }

    lua::push(L, val);
}

std::optional<int64_t> StoredValueHelpers::TryParseIntegralValue(lua_State* L, Type const* type, void* val)
{
    auto& types = gStaticSymbols.Types;

    if (type == types.Int8.Type) {
        return *reinterpret_cast<int8_t*>(&val);
    } else if (type == types.Int16.Type) {
        return *reinterpret_cast<int16_t*>(&val);
    } else if (type == types.Int32.Type) {
        return *reinterpret_cast<int32_t*>(&val);
    } else if (type == types.Int64.Type) {
        return *reinterpret_cast<int64_t*>(&val);
    } else if (type == types.UInt8.Type) {
        return *reinterpret_cast<uint8_t*>(&val);
    } else if (type == types.UInt16.Type) {
        return *reinterpret_cast<uint16_t*>(&val);
    } else if (type == types.UInt32.Type) {
        return *reinterpret_cast<uint32_t*>(&val);
    } else if (type == types.UInt64.Type) {
        return (int64_t)*reinterpret_cast<uint64_t*>(&val);
    } else {
        return {};
    }
}

// Size of the types PushValue() expects stored inline in the pointer (PushRawValue and enums);
// 0 for types it reads through the pointer
static size_t InlineValueSize(Type const* type)
{
    auto& classes = gStaticSymbols.TypeClasses;
    auto& t = gStaticSymbols.Types;
    if (type == t.Int8.Type || type == t.UInt8.Type || type == t.Bool.Type) return 1;
    if (type == t.Int16.Type || type == t.UInt16.Type) return 2;
    if (type == t.Int32.Type || type == t.UInt32.Type || type == t.Single.Type || type == t.Symbol.Type) return 4;
    if (type == t.Int64.Type || type == t.UInt64.Type || type == t.Double.Type
        || type == t.Vector2.Type || type == t.Point.Type) return 8;
    if (type == t.GridLength.Type && sizeof(GridLengthHelper) <= sizeof(void*)) return sizeof(GridLengthHelper);
    if (TypeHelpers::IsDescendantOf(type->GetClassType(), classes.TypeEnum.Type)) return 4;
    return 0;
}

static bool IsRestrictedCommand(Type const* objectType, Symbol propertyName)
{
    if (objectType == nullptr) return false;

    auto& names = gStaticSymbols.DeferredNames;
    if (objectType->GetTypeId() == names.DCSavegames) {
        return true;
    }

    if (objectType->GetTypeId() == names.DCModBrowser
        && (propertyName == names.EndorseModCommand
            || propertyName == names.ReportModCommand
            || propertyName == names.SubscribeModCommand
            || propertyName == names.UninstallModCommand
            || propertyName == names.UnsubscribeModCommand)) {
        return true;
    }

    return false;
}

void StoredValueHelpers::PushValue(lua_State* L, Type const* type, void* val, Type const* objectType, Symbol* propertyName)
{
    auto& classes = gStaticSymbols.TypeClasses;
    auto& types = gStaticSymbols.Types;
    auto typeOfType = type->GetClassType();

    if (typeOfType == types.TypeConst.Type) {
        PushValue(L, static_cast<TypeConst const*>(type)->GetContentType(), val, objectType, propertyName);

    } else if (type == types.Int8.Type) {
        PushRawValue<int8_t>(L, type, val);
    } else if (type == types.Int16.Type) {
        PushRawValue<int16_t>(L, type, val);
    } else if (type == types.Int32.Type) {
        PushRawValue<int32_t>(L, type, val);
    } else if (type == types.Int64.Type) {
        PushRawValue<int64_t>(L, type, val);
    } else if (type == types.UInt8.Type) {
        PushRawValue<uint8_t>(L, type, val);
    } else if (type == types.UInt16.Type) {
        PushRawValue<uint16_t>(L, type, val);
    } else if (type == types.UInt32.Type) {
        PushRawValue<uint32_t>(L, type, val);
    } else if (type == types.UInt64.Type) {
        PushRawValue<uint64_t>(L, type, val);
    } else if (type == types.Single.Type) {
        PushRawValue<float>(L, type, val);
    } else if (type == types.Double.Type) {
        PushRawValue<double>(L, type, val);
    } else if (type == types.Bool.Type) {
        PushRawValue<bool>(L, type, val);
    } else if (type == types.Symbol.Type) {
        PushRawValue<Symbol>(L, type, val);
    } else if (type == types.Color.Type) {
        PushPtrValue<Color>(L, type, val);
    } else if (type == types.Vector2.Type) {
        PushRawValue<Vector2>(L, type, val);
    } else if (type == types.Vector3.Type) {
        PushPtrValue<Vector3>(L, type, val);
    } else if (type == types.Point.Type) {
        PushRawValue<Point>(L, type, val);
    } else if (type == types.Rect.Type) {
        PushPtrValue<Rect>(L, type, val);
    } else if (type == types.Int32Rect.Type) {
        PushPtrValue<Recti>(L, type, val);
    } else if (type == types.Thickness.Type) {
        PushPtrValue<Thickness>(L, type, val);
    } else if (type == types.CornerRadius.Type) {
        PushPtrValue<CornerRadius>(L, type, val);
    } else if (type == types.GridLength.Type) {
        PushRawValue<GridLengthHelper>(L, type, val);
    } else if (type == types.String.Type) {
        PushPtrValue<String>(L, type, val);
    } else if (type == types.ICommand.Type) {
        lua::MakeObjectRef(L, static_cast<ICommand*>(val));
    } else if (type == types.IValueConverter.Type) {
        lua::push(L, nullptr); // IValueConverter unsupported for now
    } else if (type == types.IMultiValueConverter.Type) {
        lua::push(L, nullptr); // IMultiValueConverter unsupported for now
    } else if (type == types.Uri.Type) {
        lua::push(L, static_cast<Uri*>(val)->mUri.Str());

    } else if (TypeHelpers::IsDescendantOf(type, classes.BaseObject.Type)) {
        auto obj = static_cast<BaseObject*>(val);

        if (objectType != nullptr
            && obj != nullptr
            && propertyName != nullptr
            && obj->GetClassType()->GetBase() == classes.BaseCommand.Type
            && IsRestrictedCommand(objectType, *propertyName)) {
            lua::push(L, nullptr);
            return;
        }

        if (obj == nullptr) {
            lua::push(L, nullptr);
        } else if (obj->GetClassType()->GetBase() == classes.BoxedValue.Type) {
            auto boxed = static_cast<BoxedValue*>(val);
            auto valueType = boxed->GetValueType();
            auto valuePtr = const_cast<void*>(boxed->GetValuePtr());
            // The box holds the value itself; numbers, bools etc. are passed inline, not as a pointer
            if (auto size = InlineValueSize(valueType)) {
                void* inlineValue{ nullptr };
                memcpy(&inlineValue, valuePtr, size);
                PushValue(L, valueType, inlineValue, objectType, propertyName);
            } else {
                PushValue(L, valueType, valuePtr, objectType, propertyName);
            }
        } else if (TypeHelpers::IsDescendantOf(type, classes.BaseCollection.Type)) {
            auto coll = static_cast<BaseCollection*>(val);
            lua::ArrayProxyMetatable::Make(L, coll, lua::GetCurrentLifetime(L));
        } else {
            lua::MakeObjectRef(L, obj);
        }

    } else if (TypeHelpers::IsDescendantOf(typeOfType, classes.TypeEnum.Type)) {
        // This can also be an int64, but we have no way to determine for now
        auto enumVal = *reinterpret_cast<int*>(&val);
        auto enumType = static_cast<TypeEnum const*>(type);
        PushValue(L, enumType, enumVal);
    } else {
        if (objectType) {
            auto cn = type->GetClassType()->GetName();
            ERR("Don't know how to fetch property %s:%s of type '%s'", objectType->GetName(),
                propertyName->Str(), type->GetName());
        } else {
            ERR("Don't know how to fetch properties of type '%s'", type->GetName());
        }
        lua::push(L, nullptr);
    }
}

template <class T>
void PushTyped(lua_State* L, TypeProperty const* prop, BaseObject const* obj)
{
    T value;
    prop->GetCopy(obj, &value);
    lua::push(L, value);
}

template <class T>
void PushTypedRef(lua_State* L, TypeProperty const* prop, BaseObject const* obj)
{
    auto value = static_cast<T*>(const_cast<void*>(prop->Get(obj)));
    lua::push(L, *value);
}

void StoredValueHelpers::PushProperty(lua_State* L, BaseObject const* obj, TypeClass const* objType, TypeProperty const* prop)
{
    auto& types = gStaticSymbols.Types;
    auto& classes = gStaticSymbols.TypeClasses;
    auto type = prop->GetContentType();
    auto typeOfType = type->GetClassType();
    auto typeName = type->GetName();
    auto propertyName = prop->GetName();

    if (type == types.CStringPtr.Type) {
        PushTyped<char const*>(L, prop, obj);

    } else if (type == types.CTypePtr.Type) {
        Type* value;
        prop->GetCopy(obj, &value);
        lua::MakeObjectRef(L, value);

    } else if (typeOfType == types.TypePtr.Type) {
        auto propValue = static_cast<Ptr<BaseRefCounted>*>(const_cast<void*>(prop->Get(obj)));
        PushValue(L, static_cast<TypePtr const*>(type)->GetStaticContentType(), propValue->GetPtr(), objType, &propertyName);

    } else if (typeOfType == types.TypePointer.Type) {
        BaseObject* propValue{ nullptr };
        prop->GetCopy(obj, &propValue);
        PushValue(L, static_cast<TypePointer const*>(type)->GetStaticContentType(), propValue, objType, &propertyName);

    } else if (TypeHelpers::IsDescendantOf(type->GetClassType(), classes.TypeEnum.Type)) {
        auto cn = type->GetClassType()->GetName();
        int64_t enumLabel{ 0 };
        prop->GetCopy(obj, &enumLabel);

        auto enumType = static_cast<TypeEnum const*>(type);
        PushValue(L, enumType, enumLabel);

    } else {
        if (type == types.Int8.Type) {
            PushTyped<int8_t>(L, prop, obj);
        } else if (type == types.Int16.Type) {
            PushTyped<int16_t>(L, prop, obj);
        } else if (type == types.Int32.Type) {
            PushTyped<int32_t>(L, prop, obj);
        } else if (type == types.Int64.Type) {
            PushTyped<int64_t>(L, prop, obj);
        } else if (type == types.UInt8.Type) {
            PushTyped<uint8_t>(L, prop, obj);
        } else if (type == types.UInt16.Type) {
            PushTyped<uint16_t>(L, prop, obj);
        } else if (type == types.UInt32.Type) {
            PushTyped<uint32_t>(L, prop, obj);
        } else if (type == types.UInt64.Type) {
            PushTyped<uint64_t>(L, prop, obj);
        } else if (type == types.Single.Type) {
            PushTyped<float>(L, prop, obj);
        } else if (type == types.Double.Type) {
            PushTyped<double>(L, prop, obj);
        } else if (type == types.Bool.Type) {
            PushTyped<bool>(L, prop, obj);
        } else if (type == types.Symbol.Type) {
            PushTyped<Symbol>(L, prop, obj);
        } else if (type == types.Color.Type) {
            PushTypedRef<Color>(L, prop, obj);
        } else if (type == types.Vector2.Type) {
            PushTypedRef<Vector2>(L, prop, obj);
        } else if (type == types.Vector3.Type) {
            PushTypedRef<Vector3>(L, prop, obj);
        } else if (type == types.Point.Type) {
            PushTypedRef<Point>(L, prop, obj);
        } else if (type == types.Rect.Type) {
            PushTypedRef<Rect>(L, prop, obj);
        } else if (type == types.Int32Rect.Type) {
            PushTypedRef<Recti>(L, prop, obj);
        } else if (type == types.Thickness.Type) {
            PushTypedRef<Thickness>(L, prop, obj);
        } else if (type == types.CornerRadius.Type) {
            PushTypedRef<CornerRadius>(L, prop, obj);
        } else if (type == types.ICommand.Type) {
            lua::MakeObjectRef(L, *static_cast<ICommand**>(const_cast<void*>(prop->Get(obj))));
        } else if (type == types.IValueConverter.Type) {
            lua::push(L, nullptr); // IValueConverter unsupported for now
        } else if (type == types.IMultiValueConverter.Type) {
            lua::push(L, nullptr); // IMultiValueConverter unsupported for now
        } else if (type == types.GridLength.Type) {
            PushTypedRef<GridLengthHelper>(L, prop, obj);
        } else if (type == types.String.Type) {
            auto value = static_cast<String const*>(prop->Get(obj));
            lua::push(L, *value);
            
        } else if (type == types.Uri.Type) {
            auto value = static_cast<Uri const*>(prop->Get(obj));
            lua::push(L, value->mUri.Str());
            
        } else if (type == types.LocaString.Type) {
            auto str = static_cast<TranslatedString const*>(prop->Get(obj));
            lua::push(L, str->Handle.Handle);

        } else {
            auto cn = type->GetClassType()->GetName();
            ERR("Don't know how to fetch property %s:%s of type '%s'", obj->GetClassType()->GetName(), 
                prop->GetName().Str(), type->GetName());
            lua::push(L, nullptr);
        }
    }
}

void StoredValueHelpers::PushValue(lua_State* L, Type const* type, StoredValue const* o, Type const* objectType, Symbol* propertyName)
{
    if (!o->flags.isInitialized) {
        lua::push(L, nullptr);
        return;
    }

    // TODO - complex values not supported yet
    if (o->flags.isComplex) {
        if (o->flags.isExpression) {
            lua::push(L, nullptr);
        } else {
            PushValue(L, type, o->value.complex->base, objectType, propertyName);
        }
    } else {
        PushValue(L, type, o->value.simple, objectType, propertyName);
    }
}

template <class T>
StoredValueHolder StoredValueHelpers::GetRawValue(lua_State* L, Type const* type, lua::AnyRef value)
{
    auto val = lua::get<T>(L, value.Index);
    return StoredValueHolder(val, StoredValueCopy{});
}

// A plain Lua string, boolean or number boxed the way XAML stores a literal (e.g. Tag="Test"),
// for properties that hold any object; null for other Lua types
static Ptr<BoxedValue> BoxPlainLuaValue(lua_State* L, int index)
{
    switch (lua_type(L, index)) {
    case LUA_TSTRING:
        return Boxing::Box(String(lua_tostring(L, index)));

    case LUA_TBOOLEAN:
        return Boxing::Box(lua_toboolean(L, index) != 0);

    case LUA_TNUMBER:
        if (lua_isinteger(L, index)) {
            auto n = lua_tointeger(L, index);
            if (n >= INT32_MIN && n <= INT32_MAX) {
                return Boxing::Box((int32_t)n);
            }
        }
        return Boxing::Box((float)lua_tonumber(L, index));

    default:
        return {};
    }
}

std::optional<StoredValueHolder> StoredValueHelpers::GetValue(lua_State* L, Type const* type, lua::AnyRef value)
{
    auto& classes = gStaticSymbols.TypeClasses;
    auto& types = gStaticSymbols.Types;

    if (type == types.Int8.Type) {
        return GetRawValue<int8_t>(L, type, value);
    } else if (type == types.Int16.Type) {
        return GetRawValue<int16_t>(L, type, value);
    } else if (type == types.Int32.Type) {
        return GetRawValue<int32_t>(L, type, value);
    } else if (type == types.Int64.Type) {
        return GetRawValue<int64_t>(L, type, value);
    } else if (type == types.UInt8.Type) {
        return GetRawValue<uint8_t>(L, type, value);
    } else if (type == types.UInt16.Type) {
        return GetRawValue<uint16_t>(L, type, value);
    } else if (type == types.UInt32.Type) {
        return GetRawValue<uint32_t>(L, type, value);
    } else if (type == types.UInt64.Type) {
        return GetRawValue<uint64_t>(L, type, value);
    } else if (type == types.Single.Type) {
        return GetRawValue<float>(L, type, value);
    } else if (type == types.Double.Type) {
        return GetRawValue<double>(L, type, value);
    } else if (type == types.Bool.Type) {
        return GetRawValue<bool>(L, type, value);
    } else if (type == types.Symbol.Type) {
        return GetRawValue<Symbol>(L, type, value);
    } else if (type == types.Color.Type) {
        return GetRawValue<glm::vec4>(L, type, value);
    } else if (type == types.Vector2.Type) {
        return GetRawValue<glm::vec2>(L, type, value);
    } else if (type == types.Vector3.Type) {
        return GetRawValue<glm::vec3>(L, type, value);
    } else if (type == types.Point.Type) {
        return GetRawValue<glm::vec2>(L, type, value);
    } else if (type == types.Rect.Type) {
        return GetRawValue<glm::vec4>(L, type, value);
    } else if (type == types.Int32Rect.Type) {
        return GetRawValue<glm::ivec4>(L, type, value);
    } else if (type == types.Thickness.Type) {
        return GetRawValue<glm::vec4>(L, type, value);
    } else if (type == types.CornerRadius.Type) {
        return GetRawValue<glm::vec4>(L, type, value);
    } else if (type == types.GridLength.Type) {
        return GetRawValue<GridLengthHelper>(L, type, value);
    } else if (type == types.ICommand.Type) {
        return GetRawValue<ICommand*>(L, type, value);
    } else if (type == types.IValueConverter.Type) {
        // IValueConverter unsupported for now
    } else if (type == types.IMultiValueConverter.Type) {
        // IMultiValueConverter unsupported for now
        return {};
    } else if (type == types.String.Type) {
        return StoredValueHolder(String(lua::get<char const*>(L, value.Index)), StoredValueCopy{});

    } else if (TypeHelpers::IsDescendantOf(type->GetClassType(), classes.TypeEnum.Type)) {
        auto enumVal = lua::get<char const*>(L, value.Index);
        auto enumType = static_cast<TypeEnum const*>(type);
        
        auto label = TypeHelpers::StringToEnum(enumType, enumVal);
        if (!label) {
            OsiError("Invalid enum value '" << enumVal << "' for enumeration '" << type->GetName() << "'");
            return {};
        }

        return StoredValueHolder(*label, StoredValueCopy{});

    } else if (TypeHelpers::IsDescendantOf(type, classes.BaseObject.Type)) {
        // A plain value goes into a box when the property takes one (e.g. widget.Tag = "Text")
        auto boxed = BoxPlainLuaValue(L, value.Index);
        if (boxed && TypeHelpers::IsDescendantOf(boxed->GetClassType(), static_cast<TypeClass const*>(type))) {
            // Kept alive like Ext.UI.Box() values; the property takes its own reference
            auto ptr = boxed.GetPtr();
            ecl::lua::ClientState::FromLua(L)->GetBoxedValues().push_back(Ptr<BaseComponent>(ptr));
            return static_cast<BaseObject*>(ptr);
        }

        return lua::get<BaseObject*>(L, value.Index);

    } else {
        auto typeOfType = type->GetClassType();

        if (typeOfType == types.TypePtr.Type) {
            auto contentType = static_cast<TypePtr const*>(type)->GetStaticContentType();
            // Ptr only supports refcounted types, i.e. at least BaseComponent
            // A plain value goes into a box when the property takes one (e.g. widget.Tag = "Text")
            auto boxed = BoxPlainLuaValue(L, value.Index);
            if (boxed && TypeHelpers::IsDescendantOf(boxed->GetClassType(), static_cast<TypeClass const*>(contentType))) {
                // Simulate 'returning' a Ptr<BaseComponent>; the local Ptr drops its own reference
                boxed->AddReference();
                return static_cast<BaseComponent*>(boxed.GetPtr());
            }

            auto obj = lua::get<BaseComponent*>(L, value.Index);
            if (TypeHelpers::IsDescendantOf(obj->GetClassType(), static_cast<TypeClass const*>(contentType))) {
                // Simulate 'returning' a Ptr<BaseComponent>
                obj->AddReference();
                return obj;
            } else {
                ERR("Expected object of type '%s', got '%s'", type->GetName(), obj->GetClassType()->GetName());
                return {};
            }

        } else if (typeOfType == types.TypePointer.Type) {
            auto contentType = static_cast<TypePointer const*>(type)->GetStaticContentType();
            if (contentType->GetClassType() == classes.TypeClass.Type) {
                auto obj = lua::get<BaseObject*>(L, value.Index);
                if (TypeHelpers::IsDescendantOf(obj->GetClassType(), static_cast<TypeClass const*>(contentType))) {
                    return obj;
                } else {
                    ERR("Expected object of type '%s', got '%s'", type->GetName(), obj->GetClassType()->GetName());
                    return {};
                }
            } else {
                ERR("Pointer to non-object '%s' not supported", type->GetName());
                return {};
            }
        }
    }

    ERR("Don't know how to parse type '%s'", type->GetName());
    return {};
}

bool CommandHelpers::CanExecute(lua_State* L, BaseCommand const* o, std::optional<BaseComponent*> arg)
{
    return o->CanExecute(arg ? * arg : nullptr);
}

void CommandHelpers::Execute(lua_State* L, BaseCommand const* o, std::optional<BaseComponent*> arg)
{
    o->Execute(arg ? *arg : nullptr);
}

bool CommandHelpers::InterfaceCanExecute(lua_State* L, ICommand const* o, std::optional<BaseComponent*> arg)
{
    return o->CanExecute(arg ? * arg : nullptr);
}

void CommandHelpers::InterfaceExecute(lua_State* L, ICommand const* o, std::optional<BaseComponent*> arg)
{
    o->Execute(arg ? *arg : nullptr);
}

Visual* VisualHelpers::GetVisualParent(Visual const* o)
{
    return o->mVisualParent;
}

uint32_t VisualHelpers::GetVisualChildrenCount(lua_State* L, Visual const* o)
{
    auto cls = o->GetClassType();
    if (!TypeHelpers::IsDescendantOf(cls, gStaticSymbols.TypeClasses.Visual.Type)) {
        luaL_error(L, "Trying to get visual child count of type %s?", cls->GetName());
        return 0;
    }

    return o->GetVisualChildrenCount();
}

Visual* VisualHelpers::GetVisualChild(Visual const* o, uint32_t index)
{
    if (index > 0 && index <= o->GetVisualChildrenCount()) {
        return o->GetVisualChild(index - 1);
    } else {
        return nullptr;
    }
}

void* RequireNoesisMapping(lua_State* L, void* address, char const* symbol)
{
    if (address == nullptr) {
        luaL_error(L, "%s mapping is unavailable for the current game version", symbol);
        return nullptr;
    }

    return address;
}

Point InvokeVisualPointConversion(Visual const* visual, Point const& point, void* address)
{
    Point rval;
    auto proc = static_cast<Visual__PointConversionProc*>(address);
    return proc(visual, rval, point);
}

Point VisualHelpers::PointFromScreen(lua_State* L, Visual const* o, Point const& point)
{
    auto address = RequireNoesisMapping(L,
        GetStaticSymbols().Noesis__Visual__PointFromScreen,
        "Noesis::Visual::PointFromScreen");
    return InvokeVisualPointConversion(o, point, address);
}

Point VisualHelpers::PointToScreen(lua_State* L, Visual const* o, Point const& point)
{
    auto address = RequireNoesisMapping(L,
        GetStaticSymbols().Noesis__Visual__PointToScreen,
        "Noesis::Visual::PointToScreen");
    return InvokeVisualPointConversion(o, point, address);
}

Visual* VisualHelpers::HitTest(lua_State* L, Visual* o, Point const& point)
{
    auto address = RequireNoesisMapping(L,
        GetStaticSymbols().Noesis__VisualTreeHelper__HitTest,
        "Noesis::VisualTreeHelper::HitTest");
    auto proc = reinterpret_cast<Visual__TreeHelperHitTestProc*>(address);
    return proc(o, point).visualHit;
}

RoutedEvent* UIElementDataHelpers::GetEvent(UIElementData const* o, Symbol evt)
{
    auto it = o->mEvents.Find(evt);
    if (it == o->mEvents.End()) {
        return nullptr;
    } else {
        return const_cast<RoutedEvent*>(it->GetPtr());
    }
}

Array<RoutedEvent*> UIElementDataHelpers::GetAllEvents(UIElementData const* o)
{
    Array<RoutedEvent*> events;
    for (auto evt : o->mEvents) {
        events.push_back(const_cast<RoutedEvent*>(evt.GetPtr()));
    }

    return events;
}

uint64_t UIElementHelpers::Subscribe(lua_State* L, UIElement* target, bg3se::FixedString const& evt, lua::FunctionRef func)
{
    auto routedEvent = TypeHelpers::GetRoutedEvent(target->GetClassType(), evt);
    if (routedEvent == nullptr) {
        OsiError("UI element " << target->GetClassType()->GetName() << " has no event named '" << evt << "'");
        return 0;
    }

    auto state = static_cast<ecl::lua::ClientState*>(lua::State::FromLua(L));
    return state->GetUIEvents().Subscribe(target, routedEvent, evt, lua::RegistryEntry(L, func.Index));
}

bool UIElementHelpers::Unsubscribe(lua_State* L, UIElement* o, uint64_t index)
{
    auto state = static_cast<ecl::lua::ClientState*>(lua::State::FromLua(L));
    return state->GetUIEvents().Unsubscribe((ecl::lua::UIEventHooks::SubscriptionIndex)index);
}

static bool ResolveCommandParameterRaw(UIElement const* o, TypeClass const* cls,
    Type const*& outType, Symbol& outName, void*& outRaw, Ptr<BaseComponent>& outKeepAlive)
{
    auto prop = TypeHelpers::GetDependencyProperty(cls, bg3se::FixedString("CommandParameter"));
    if (prop == nullptr) {
        return false;
    }

    auto valIt = o->mValues.Find(prop);
    if (valIt == o->mValues.End() || valIt->value == nullptr || !valIt->value->flags.isInitialized) {
        return false;
    }

    auto sv = valIt->value;
    outType = prop->GetType();
    outName = prop->GetName();

    if (sv->flags.isComplex) {
        auto complex = sv->value.complex;
        if (complex == nullptr) {
            return false;
        }

        outRaw = complex->base;
        if (outRaw == nullptr && sv->flags.isExpression && complex->expression) {
            outKeepAlive = complex->expression->Evaluate();
            outRaw = outKeepAlive.GetPtr();
        }
    } else {
        outRaw = sv->value.simple;
    }

    return true;
}

static ICommand* TryReadCommandFromProperty(BaseObject const* obj, TypeProperty const* prop)
{
    auto& types = gStaticSymbols.Types;
    auto& classes = gStaticSymbols.TypeClasses;
    auto propType = prop->GetContentType();
    if (propType == types.ICommand.Type) {
        return *static_cast<ICommand**>(const_cast<void*>(prop->Get(obj)));
    }

    auto typeOfType = propType->GetClassType();
    if (typeOfType == types.TypePointer.Type) {
        auto inner = static_cast<TypePointer const*>(propType)->GetStaticContentType();
        if (inner == types.ICommand.Type) {
            ICommand* cmd{ nullptr };
            prop->GetCopy(obj, &cmd);
            return cmd;
        }
        if (TypeHelpers::IsDescendantOf(inner, classes.BaseCommand.Type)) {
            BaseObject* raw{ nullptr };
            prop->GetCopy(obj, &raw);
            return raw ? static_cast<ICommand*>(static_cast<BaseCommand*>(raw)) : nullptr;
        }
    } else if (typeOfType == types.TypePtr.Type) {
        auto inner = static_cast<TypePtr const*>(propType)->GetStaticContentType();
        auto ptr = static_cast<Ptr<BaseRefCounted>*>(const_cast<void*>(prop->Get(obj)));
        auto raw = ptr->GetPtr();
        if (raw == nullptr) return nullptr;
        if (inner == types.ICommand.Type) {
            return static_cast<ICommand*>(static_cast<void*>(raw));
        }
        if (TypeHelpers::IsDescendantOf(inner, classes.BaseCommand.Type)) {
            return static_cast<ICommand*>(static_cast<BaseCommand*>(raw));
        }
    }

    return nullptr;
}

static bool IsElementCommandRestricted(UIElement const* o, ICommand const* cmd)
{
    if (o == nullptr || cmd == nullptr) return false;

    auto& names = gStaticSymbols.DeferredNames;
    auto& classes = gStaticSymbols.TypeClasses;

    auto matchesRestrictedOnDataContext = [&](BaseObject const* dc) -> bool {
        if (dc == nullptr) return false;
        auto dcType = dc->GetClassType();
        if (dcType == nullptr) return false;
        auto dcTypeId = dcType->GetTypeId();
        if (dcTypeId != names.DCSavegames && dcTypeId != names.DCModBrowser) {
            return false;
        }

        auto const& cached = gClassCache.GetClass(dcType);
        for (auto const& entry : cached.Names) {
            auto prop = entry.Value().Property;
            if (prop == nullptr) continue;
            if (!IsRestrictedCommand(dcType, prop->GetName())) continue;
            auto candidate = TryReadCommandFromProperty(dc, prop);
            if (candidate == cmd) {
                return true;
            }
        }
        return false;
    };

    auto checkElement = [&](Visual const* vis) -> bool {
        if (vis == nullptr) return false;
        auto visType = vis->GetClassType();
        if (visType == nullptr) return false;
        auto dcProp = TypeHelpers::GetDependencyProperty(visType, bg3se::FixedString("DataContext"));
        if (dcProp == nullptr) return false;
        auto it = vis->mValues.Find(dcProp);
        if (it == vis->mValues.End() || it->value == nullptr || !it->value->flags.isInitialized) {
            return false;
        }
        auto sv = it->value;
        void* raw = sv->flags.isComplex
            ? (sv->value.complex ? sv->value.complex->base : nullptr)
            : sv->value.simple;
        if (raw == nullptr) return false;
        auto dc = static_cast<BaseObject*>(raw);
        return TypeHelpers::IsDescendantOf(dc->GetClassType(), classes.BaseObject.Type)
            && matchesRestrictedOnDataContext(dc);
    };

    // Walk visual ancestors and TemplatedParent (for DataTemplate buttons) to catch inherited DataContexts
    Visual const* cur = o;
    for (int depth = 0; cur != nullptr && depth < 64; ++depth) {
        if (checkElement(cur)) return true;
        if (TypeHelpers::IsDescendantOf(cur->GetClassType(), classes.FrameworkElement.Type)) {
            auto tp = static_cast<FrameworkElement const*>(cur)->mTemplatedParent;
            if (tp != nullptr && checkElement(tp)) return true;
        }
        cur = cur->mVisualParent;
    }

    return false;
}

static ICommand* ResolveElementCommand(UIElement const* o, TypeClass const* cls)
{
    auto& types = gStaticSymbols.Types;
    if (auto prop = TypeHelpers::GetProperty(cls, bg3se::FixedString("Command"))) {
        if (auto cmd = TryReadCommandFromProperty(o, prop)) {
            return cmd;
        }
    }

    if (auto dp = TypeHelpers::GetDependencyProperty(cls, bg3se::FixedString("Command"))) {
        auto valIt = o->mValues.Find(dp);
        if (valIt != o->mValues.End() && valIt->value != nullptr && valIt->value->flags.isInitialized) {
            auto sv = valIt->value;
            void* raw = sv->flags.isComplex
                ? (sv->value.complex ? sv->value.complex->base : nullptr)
                : sv->value.simple;
            if (dp->GetType() == types.ICommand.Type) {
                return static_cast<ICommand*>(raw);
            }
        }
    }

    return nullptr;
}

bool UIElementHelpers::Press(lua_State* L, UIElement* o)
{
    if (o == nullptr) return false;

    if (!ecl::lua::ClientState::FromLua(L)->GetDeferredUIEvents().IsDispatchingOnRenderThread()) {
        WARN_ONCE(
            "Calling UIElement:Press() outside Ext.UI.Defer(...) carries a risk of crashing; "
            "invoke it from a deferred UI context."
        );
    }

    auto cls = o->GetClassType();
    if (cls == nullptr) return false;

    // Refuse disabled controls when IsEnabled is explicitly stored as false
    if (auto isEnabledProp = TypeHelpers::GetDependencyProperty(cls, bg3se::FixedString("IsEnabled"))) {
        auto it = o->mValues.Find(isEnabledProp);
        if (it != o->mValues.End() && it->value != nullptr && it->value->flags.isInitialized
            && isEnabledProp->GetType() == gStaticSymbols.Types.Bool.Type) {
            auto raw = it->value->flags.isComplex
                ? (it->value->value.complex ? it->value->value.complex->base : nullptr)
                : it->value->value.simple;
            if ((reinterpret_cast<uintptr_t>(raw) & 0xFF) == 0) {
                return false;
            }
        }
    }

    auto cmd = ResolveElementCommand(o, cls);
    if (cmd == nullptr) return false;
    if (IsElementCommandRestricted(o, cmd)) return false;

    // Resolve CommandParameter (including MultiBinding / Binding expressions such as ls.LSMultiBindingData)
    Type const* paramType{ nullptr };
    Symbol paramName;
    void* paramRaw{ nullptr };
    Ptr<BaseComponent> keepAlive;
    BaseComponent* param{ nullptr };
    if (ResolveCommandParameterRaw(o, cls, paramType, paramName, paramRaw, keepAlive) && paramRaw != nullptr) {
        if (paramType == nullptr || TypeHelpers::IsDescendantOf(paramType, gStaticSymbols.TypeClasses.BaseComponent.Type)) {
            param = static_cast<BaseComponent*>(paramRaw);
        }
    }

    if (!cmd->CanExecute(param)) return false;

    cmd->Execute(param);
    return true;
}

UserReturn UIElementHelpers::GetCommandParameter(lua_State* L, UIElement const* o)
{
    if (o == nullptr) {
        lua::push(L, nullptr);
        return 1;
    }

    auto cls = o->GetClassType();
    if (cls == nullptr) {
        lua::push(L, nullptr);
        return 1;
    }

    Type const* propType{ nullptr };
    Symbol propName;
    void* raw{ nullptr };
    Ptr<BaseComponent> keepAlive;
    if (!ResolveCommandParameterRaw(o, cls, propType, propName, raw, keepAlive)) {
        lua::push(L, nullptr);
        return 1;
    }

    if (keepAlive) {
        // Keep freshly evaluated value alive until the end of the frame (same as Ext.UI.Box)
        ecl::lua::ClientState::FromLua(L)->GetBoxedValues().push_back(keepAlive);
    }

    StoredValueHelpers::PushValue(L, propType, raw, cls, &propName);
    return 1;
}

FrameworkElement* FrameworkElementHelpers::GetLogicalParent(FrameworkElement const* o)
{
    return o->mParent;
}

uint32_t FrameworkElementHelpers::GetLogicalChildrenCount(FrameworkElement const* o)
{
    return o->GetLogicalChildrenCount();
}

BaseComponent* FrameworkElementHelpers::GetLogicalChild(FrameworkElement const* o, uint32_t index)
{
    if (index > 0 && index <= o->GetLogicalChildrenCount()) {
        return o->GetLogicalChild(index - 1).GetPtr();
    } else {
        return nullptr;
    }
}

BaseComponent* FrameworkElementHelpers::FindNodeName(FrameworkElement const* o, char const* name)
{
    return o->FindNodeName(name);
}

BaseComponent* FrameworkElementHelpers::GetResource(FrameworkElement const* o, char const* key, std::optional<bool> fullElementSearch)
{
    return o->FindNodeResource(key, fullElementSearch ? *fullElementSearch : false);
}

BaseObject* FrameworkElementHelpers::GetTreeParent(FrameworkElement const* o)
{
    auto parent = o->GetNodeParent();
    if (parent) {
        return parent->GetBaseObject();
    } else {
        return nullptr;
    }
}

FrameworkElement* FrameworkElementHelpers::AttachXamlChild(FrameworkElement* o, char const* path)
{
    auto element = LoadXaml(path);
    if (!element) return nullptr;

    o->AddVisualChild(element.GetPtr());
    // TODO: do we need AddLogicalChild?

    return element.GetPtr();
}

FrameworkElement* FrameworkElementHelpers::SetXamlProperty(FrameworkElement* o, bg3se::FixedString const& prop, char const* path)
{
    auto dependencyProp = TypeHelpers::GetDependencyProperty(o->GetClassType(), prop);
    if (dependencyProp == nullptr) {
        OsiError("FrameworkElement " << o->GetClassType()->GetName() << " has no property named '" << prop << "'");
        return nullptr;
    }

    if (!TypeHelpers::IsDescendantOf(dependencyProp->GetType(), gStaticSymbols.TypeClasses.BaseObject.Type)) {
        OsiError("XAML attach error: Cannot bind objects to property '" << prop << "'");
        return nullptr;
    }

    auto element = LoadXaml(path);
    if (!element) return nullptr;

    dependencyProp->GetValueManager()->SetValue(o, dependencyProp, (void*)element.GetPtr(), 0, nullptr, nullptr, Value::Destination_BaseValue);

    return element.GetPtr();
}

Symbol TypePropertyHelpers::GetName(TypeProperty const* o)
{
    return o->mName;
}

Type* TypePropertyHelpers::GetContentType(TypeProperty const* o)
{
    return const_cast<Type*>(o->GetContentType());
}

Vector<TypeMetaData*> const* TypePropertyHelpers::GetMeta(TypeProperty const* o)
{
    return &o->mMetaData;
}

Array<TypeMetaData*> TypePropertyHelpers::GetMetaLua(TypeProperty const* o)
{
    Array<TypeMetaData*> meta;
    std::copy(o->mMetaData.Begin(), o->mMetaData.End(), std::back_inserter(meta));
    return meta;
}

bool TypePropertyHelpers::IsReadOnly(TypeProperty const* o)
{
    return o->IsReadOnly();
}


bg3se::STDString TypeHelpers::GetName(Type const* o)
{
    return o->GetName();
}

bool TypeHelpers::IsDescendantOf(Type const* type, TypeClass const* cls)
{
    auto& types = gStaticSymbols.TypeClasses;

    if (type->GetClassType() == types.TypeClass.Type) {
        auto base = static_cast<TypeClass const*>(type);
        return IsDescendantOf(base, cls);
    }

    return false;
}

bool TypeHelpers::IsDescendantOf(TypeClass const* type, TypeClass const* base)
{
    do {
        if (type == base) {
            return true;
        }

        type = type->GetBase();
    } while (type != nullptr);

    return false;
}

TypeClass* TypeHelpers::GetBase(TypeClass const* o)
{
    return const_cast<TypeClass *>(o->GetBase());
}

bool TypeHelpers::IsInterface(TypeClass const* o)
{
    return o->IsInterface();
}

template <class Fun>
void TypeHelpers::ForEachMeta(TypeClass const* cls, const TypeClass* metaDataType, Fun fun)
{
    do {
        auto meta = FindMetaOrDescendant(cls, metaDataType);
        if (meta != nullptr) {
            fun(meta);
        }

        cls = cls->GetBase();
    } while (cls != nullptr);
}

std::optional<uint64_t> TypeHelpers::StringToEnum(TypeEnum const* e, char const* value)
{
    auto sym = SymbolManager::FindString(value);
    if (!sym) {
        return {};
    }

    return StringToEnum(e, Symbol(sym));
}

std::optional<uint64_t> TypeHelpers::StringToEnum(TypeEnum const* e, Symbol value)
{
    for (auto const& label : e->mValues) {
        if (label.first == value) {
            return label.second;
        }
    }

    return {};
}

TypeClass::AncestorVector const* TypeHelpers::GetInterfaces(TypeClass const* o)
{
    return &o->mInterfaces;
}

Array<TypeProperty const*> const* TypeHelpers::GetProperties(TypeClass const* o)
{
    auto const& cls = gClassCache.GetClass(o);
    return &cls.Properties;
}

Array<DependencyProperty const*> const* TypeHelpers::GetDependencyProperties(TypeClass const* o)
{
    auto const& cls = gClassCache.GetClass(o);
    return &cls.DependencyProperties;
}

Array<RoutedEvent const*> const* TypeHelpers::GetRoutedEvents(TypeClass const* o)
{
    auto const& cls = gClassCache.GetClass(o);
    return &cls.Events;
}

TypeProperty const* TypeHelpers::GetProperty(TypeClass const* o, bg3se::FixedString const& name)
{
    auto const& cls = gClassCache.GetClass(o);
    auto prop = cls.Names.try_get(name);
    return prop ? prop->Property : nullptr;
}

DependencyProperty const* TypeHelpers::GetDependencyProperty(TypeClass const* o, bg3se::FixedString const& name)
{
    auto const& cls = gClassCache.GetClass(o);
    auto prop = cls.Names.try_get(name);
    return prop ? prop->DepProperty : nullptr;
}

RoutedEvent const* TypeHelpers::GetRoutedEvent(TypeClass const* o, bg3se::FixedString const& name)
{
    auto const& cls = gClassCache.GetClass(o);
    auto prop = cls.Names.try_get(name);
    return prop ? prop->Event : nullptr;
}

TypeMetaData* TypeHelpers::FindMetaOrDescendant(TypeClass const* o, const TypeClass* metaDataType)
{
    for (auto const& meta : o->mMetaData) {
        auto m = meta->GetClassType();
        if (IsDescendantOf(m, metaDataType)) {
            return meta;
        }
    }

    return nullptr;
}

Ptr<FrameworkElement> LoadXaml(char const* path)
{
    auto loadProc = (LoadXamlProc*)GetStaticSymbols().Noesis__GUI__LoadXaml;
    if (!loadProc) {
        ERR("XAML loader binding not found");
        return nullptr;
    }

    Ptr<BaseComponent> widget;
    loadProc(widget, path);

    if (!widget) {
        ERR("Unable to instantiate UI from XAML: %s", path);
        return nullptr;
    }

    if (!TypeHelpers::IsDescendantOf(widget->GetClassType(), gStaticSymbols.TypeClasses.FrameworkElement.Type)) {
        ERR("Instantiated UI is not a FrameworkElement, but a %s", widget->GetClassType()->GetName());
        return nullptr;
    }

    return Ptr(static_cast<FrameworkElement*>(widget.GetPtr()));
}

END_BARE_NS()
