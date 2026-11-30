#pragma once

#include <Extender/Client/IMGUI/IMGUI.h>
#include <Lua/LuaHelpers.h>
#include <imgui.h>

struct ImRect;

BEGIN_NS(extui)

class DrawListManager;

enum class DrawOp : uint8_t;

struct DrawListData
{
    Array<uint8_t> Buf;
    Array<FixedString> Fonts;
    Array<ImageReference> Textures;
};

struct DrawList
{
public:
    DrawList(DrawListManager&);

    void IncRef();
    void DecRef();
    void Persist();

    void AddSetColor(glm::vec4 color);
    void AddSetThickness(float thickness);
    void AddSetFlags(GuiDrawFlags flags);
    void AddRaiseFlags(GuiDrawFlags flags);
    void AddClearFlags(GuiDrawFlags flags);
    void AddSetFont(FixedString const& font, float size);

    void AddLine(glm::vec2 a, glm::vec2 b);
    void AddLineH(float xmin, float xmax, float y);
    void AddLineV(float x, float ymin, float ymax);
    void AddRect(glm::vec2 topLeft, glm::vec2 bottomRight, std::optional<bool> filled, std::optional<float> rounding);
    void AddQuad(glm::vec2 a, glm::vec2 b, glm::vec2 c, glm::vec2 d, std::optional<bool> filled);
    void AddTriangle(glm::vec2 a, glm::vec2 b, glm::vec2 c, std::optional<bool> filled);
    void AddCircle(glm::vec2 center, float radius, int32_t segments, std::optional<bool> filled);
    void AddNgon(glm::vec2 center, float radius, int32_t segments, std::optional<bool> filled);
    void AddEllipse(glm::vec2 center, glm::vec2 radius, float rotation, int32_t segments, std::optional<bool> filled);
    void AddText(glm::vec2 position, StringView text);
    void AddBezierCubic(glm::vec2 p1, glm::vec2 p2, glm::vec2 p3, glm::vec2 p4, int32_t segments);
    void AddBezierQuadratic(glm::vec2 p1, glm::vec2 p2, glm::vec2 p3, int32_t segments);
    void AddPolyline(Array<glm::vec2> points);
    void AddImage(FixedString const& textureRef, glm::vec2 posMin, glm::vec2 posMax, std::optional<glm::vec2> uvMin, std::optional<glm::vec2> uvMax, std::optional<float> rounding);

    template <class T>
    void AddCommand(DrawOp op, T&& cmd, uint8_t flags = 0);

    void Execute(ImDrawList* drawList, IMGUIManager* manager, float scale, ImRect bbox);

private:
    DrawListData data_;
    std::atomic<uint32_t> refCount_{ 0 };
    bool persistent_{ false };
    DrawListManager& manager_;
};

class DrawListRef
{
public:
    inline DrawListRef() {}
    inline DrawListRef(DrawList* list)
        : list_(list)
    {
        if (list_) {
            list_->IncRef();
        }
    }
    
    inline DrawListRef(DrawListRef const& o)
        : list_(o.list_)
    {
        if (list_) {
            list_->IncRef();
        }
    }
    
    inline DrawListRef(DrawListRef&& o)
        : list_(o.list_)
    {
        o.list_ = nullptr;
    }
    
    inline ~DrawListRef()
    {
        if (list_) {
            list_->DecRef();
        }
    }
    
    inline DrawListRef& operator = (DrawListRef const& o)
    {
        if (list_) {
            list_->DecRef();
        }
        list_ = o.list_;
        if (list_) {
            list_->IncRef();
        }
        return *this;
    }
    
    inline DrawListRef& operator = (DrawListRef&& o)
    {
        if (list_) {
            list_->DecRef();
        }
        list_ = o.list_;
        o.list_ = nullptr;
        return *this;
    }

    inline operator bool() const
    {
        return list_ != nullptr;
    }

    inline bool operator !() const
    {
        return list_ == nullptr;
    }

    inline DrawList& operator *() const
    {
        se_assert(list_);
        return *list_;
    }

    inline DrawList* operator ->() const
    {
        se_assert(list_);
        return list_;
    }

private:
    DrawList* list_{ nullptr };
};

class DrawListManager
{
public:

private:
};

END_NS()

