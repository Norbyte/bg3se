#pragma once

// Storage layout of C++ object references in Lua values.
// Depends on Lua internals; since the Lua headers define macros that clash with other libraries
// (eg. "cast"), this file should only be included after every other header.

#include <lobject.h>
#include <lstate.h>

BEGIN_NS(lua)

TValue* lua_index2addr(lua_State* L, int idx);

struct CppObjectUdata
{
    union
    {
        uint64_t _Pad; // Force 8-byte alignment
        struct
        {
            MetatableTag Metatable;
            StructTypeId PropertyMap;
        };
    };
};

#define BIT_SUBFIELD(name, ty, offset, bits) \
    static constexpr unsigned name##Bits = bits; \
    static constexpr unsigned name##Offset = offset; \
    static constexpr uint64_t name##Mask = (1ull << name##Bits) - 1; \
    static_assert(name##Bits + name##Offset <= 64); \
    static_assert(name##Bits <= sizeof(ty)*8); \
    \
    inline static constexpr ty Decode##name(uint64_t val) \
    { \
        return (ty)((val >> name##Offset) & name##Mask); \
    } \
    \
    inline static constexpr uint64_t Encode##name(ty val) \
    { \
        return ((uint64_t)val << name##Offset); \
    }


// Lua C++ objects store an additional lifetime in the Lua value; however, for optimization purposes
// only the lower 48 bits of the pointer are stored.
// (Even though pointers in x64 are 64-bit, it only actually uses 48 bits; upper 16 bits are reserved.)
// HOWEVER, this means that this storage format should not be used for values that use all 64 bits
// (namely, bitfields).
// Note: The type tag and meta tag fields must be kept at the same offset in each layout for cross-format compatibility.
// 
// 0        8        16       24       32       40       48       56       64
// |--------|--------|--------|--------|--------|--------|--------|--------|
// |   Lifetime 1    |                        Pointer                      |
// |--------|--------|--------|--------|--------|--------|--------|--------|
// |             Lifetime 2            |  Property Map   |  Meta  |  Type  |
// |--------|--------|--------|--------|--------|--------|--------|--------|
//
// The heavy-object variant (LUA_TCPPOBJECT) keeps a copy of the C++ object as a Lua userdata.
// This format has no pointer hacks, as Lua dereferences the full 64-bit value (GCobject); in addition,
// all of the metadata needs to be kept behind the udata pointer, we can't just rely on the extra_ field.
// As the object is managed by the Lua GC, there are no lifetime constraints on these objects.
// 
// 0        8        16       24       32       40       48       56       64
// |--------|--------|--------|--------|--------|--------|--------|--------|
// |                                Pointer                                |
// |--------|--------|--------|--------|--------|--------|--------|--------|
// |               Unused              |  Property Map   |  Meta  |  Type  |
// |--------|--------|--------|--------|--------|--------|--------|--------|
struct CppLightObjectVal
{
    BIT_SUBFIELD(RawPointer, uint64_t, 0, 48)
    BIT_SUBFIELD(Lifetime1, uint64_t, 48, 16)
       
    // Note: Extra data starts at offset 8, i.e. Metatype is at 0 here
    BIT_SUBFIELD(MetatableTag, uint8_t, 0, 7)
    BIT_SUBFIELD(ValueClass, uint8_t, 7, 1)
    BIT_SUBFIELD(PropertyMapTag, uint16_t, 8, 16)
    BIT_SUBFIELD(Lifetime2, uint64_t, 24, 32)

    inline CppLightObjectVal(TValue* val)
        : value_(val)
    {}
    
    inline CppLightObjectVal(lua_State* L, int idx)
        : value_(lua_index2addr(L, idx))
    {
        if (!IsCppObject(value_)) {
            luaL_error(L, "Param %d: expected a light C++ object, got %s", idx, GetDebugName(L, idx));
        }
    }

    static inline bool IsCppObject(TValue* val)
    {
        return (ttislightcppobject(val) || ttiscppobject(val))
            && DecodeValueClass(val) == 1;
    }

    static inline LifetimeHandle DecodeLifetime(uint64_t rawValue, uint64_t extra)
    {
        return LifetimeHandle((DecodeLifetime1(rawValue) << 32) | DecodeLifetime2(extra));
    }

    static inline void* DecodeRawPointer(TValue* value)
    {
        return (void*)DecodeRawPointer(lcppvalue(value));
    }

    static inline uint16_t DecodePropertyMapTag(TValue* value)
    {
        return DecodePropertyMapTag(valextra(value));
    }

    static inline LifetimeHandle DecodeLifetime(TValue* value)
    {
        return DecodeLifetime(lcppvalue(value), valextra(value));
    }

    static inline MetatableTag DecodeMetatableTag(TValue* value)
    {
        return (lua::MetatableTag)(DecodeMetatableTag(valextra(value)));
    }

    static inline uint8_t DecodeValueClass(TValue* value)
    {
        return DecodeValueClass(valextra(value));
    }

    static inline uint64_t MakeRaw(void const* ptr, LifetimeHandle lifetime)
    {
        return EncodeRawPointer((uint64_t)ptr) | EncodeLifetime1(lifetime.handle_ >> 32);
    }

    static inline uint64_t MakeExtra(MetatableTag metatableTag, uint16_t propertyMapTag, LifetimeHandle lifetime)
    {
        return EncodeMetatableTag((uint8_t)metatableTag)
            | EncodeValueClass(1)
            | EncodePropertyMapTag(propertyMapTag)
            | EncodeLifetime2(lifetime.handle_ & 0xffffffffull);
    }

    static inline CppObjectUdata* GetUdata(TValue* value)
    {
        auto val = cppvalue(value);
        return (CppObjectUdata*)getcppmem(val);
    }

    static inline void* DecodeObjectPointer(TValue* value)
    {
        if (ttislightcppobject(value)) {
            return DecodeRawPointer(value);
        } else {
            auto udata = GetUdata(value);
            return (void*)(udata + 1);
        }
    }

    inline uint64_t RawValue() const
    {
        return lcppvalue(value_);
    }

    inline uint64_t Extra() const
    {
        return valextra(value_);
    }

    inline void* Ptr() const
    {
        return DecodeObjectPointer(value_);
    }

    inline uint16_t PropertyMapTag() const
    {
        return DecodePropertyMapTag(value_);
    }

    inline LifetimeHandle Lifetime() const
    {
        return DecodeLifetime(value_);
    }

    inline MetatableTag MetatableTag() const
    {
        return DecodeMetatableTag(value_);
    }

    TValue* value_;
};


// Returns the self parameter (#1) of a metamethod; throws if it is not a live object with the expected metatable
__forceinline TValue* lua_get_self_value(lua_State* L, MetatableTag expectedMetatableTag)
{
    auto val = L->ci->func + 1;
    if (val >= L->top
        || !CppLightObjectVal::IsCppObject(val)
        || CppLightObjectVal::DecodeMetatableTag(val) != expectedMetatableTag) [[unlikely]] {
        lua_throw_self_error(L, expectedMetatableTag);
    }

    // Check the common cases here to avoid a function call
    auto lifetime = CppLightObjectVal::DecodeLifetime(val);
    if (lifetime != State::GetExtra(L)->CurrentLifetime && lifetime && !lifetime.IsAlive(L)) [[unlikely]] {
        lua_throw_self_error(L, expectedMetatableTag);
    }

    return val;
}

__forceinline CppObjectMetadata lua_get_self_lightcppobject(lua_State* L, MetatableTag expectedMetatableTag)
{
    auto val = lua_get_self_value(L, expectedMetatableTag);
    return CppObjectMetadata{
        .Ptr = CppLightObjectVal::DecodeObjectPointer(val),
        .MetatableTag = expectedMetatableTag,
        .PropertyMapTag = CppLightObjectVal::DecodePropertyMapTag(val),
        .Lifetime = CppLightObjectVal::DecodeLifetime(val)
    };
}

__forceinline CppObjectOpaque* lua_get_opaque_self_lightcppobject(lua_State* L, MetatableTag expectedMetatableTag)
{
    return (CppObjectOpaque*)lua_get_self_value(L, expectedMetatableTag);
}

END_NS()
