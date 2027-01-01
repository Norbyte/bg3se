#include <stdafx.h>

#include <cmath>

#include <Extender/Client/IMGUI/IMGUI.h>
#include <Extender/Client/IMGUI/Objects.h>
#include <Extender/Client/IMGUI/DrawList.h>
#include <Extender/Client/ExtensionStateClient.h>
#include <CoreLib/Wrappers.h>

// #define IMGUI_DEBUG(msg, ...) DEBUG("[IMGUI] " msg, __VA_ARGS__)
#define IMGUI_DEBUG(msg, ...)

#define IMGUI_FRAME_DEBUG(msg, ...) if ((frameNo_ % 100) == 0) { IMGUI_DEBUG(msg, __VA_ARGS__); }

#include <Extender/Client/IMGUI/Vulkan.inl>
#include <Extender/Client/IMGUI/DX11.inl>
#include <Extender/Client/IMGUI/DrawList.inl>
#include <Lua/Shared/LuaMethodCallHelpers.h>

BEGIN_NS(extui)

void DrawingContext::PushScaling(GuiMeasureScaling scaling)
{
    ScalingStack.push_back(Scaling);
    Scaling = scaling;
}

void DrawingContext::PopScaling()
{
    Scaling = ScalingStack.pop_last();
}

ImageReference::ImageReference()
{}

ImageReference::~ImageReference()
{
    if (TextureHandle) {
        gExtender->IMGUI().UnregisterTexture(TextureHandle, TextureResource);
    }
}

ImageReference::ImageReference(ImageReference&& o)
    : Size(o.Size),
    UV0(o.UV0),
    UV1(o.UV1),
    TextureResource(std::move(o.TextureResource)),
    Icon(std::move(o.Icon)),
    TextureHandle(o.TextureHandle),
    TextureId(o.TextureId)
{
    o.TextureHandle = 0;
    o.TextureId = 0;
}

bool ImageReference::Bind(FixedString const& iconOrTexture)
{
    if (!BindIcon(iconOrTexture) && !BindTexture(iconOrTexture)) {
        WARN("Unable to load icon or texture resource '%s'", iconOrTexture.GetString());
        return false;
    }

    return true;
}

bool ImageReference::BindTexture(FixedString const& textureUuid)
{
    TextureResource = textureUuid;
    auto result = gExtender->IMGUI().RegisterTexture(textureUuid);
    if (result) {
        TextureHandle = result->OpaqueHandle;
        Size = glm::vec2((float)result->Width, (float)result->Height);
        return true;
    } else {
        return false;
    }
}

bool ImageReference::BindIcon(FixedString const& iconName)
{
    auto atlas = (*GetStaticSymbols().ls__gTextureAtlasMap)->IconMap.get_or_default(iconName);
    if (!atlas) {
        return false;
    }

    auto uvs = atlas->Icons.get_or_default(iconName);
    if (!uvs) {
        WARN("Failed to find UVs for icon '%s'", iconName.GetString());
        return false;
    }

    auto texture = gExtender->IMGUI().RegisterTexture(atlas->TextureUuid);
    if (!texture) {
        WARN("Failed to load texture '%s' for icon '%s'", atlas->TextureUuid.GetString(), iconName.GetString());
        return false;
    }

    Size = glm::vec2(
        static_cast<float>(atlas->IconWidth),
        static_cast<float>(atlas->IconHeight)
    );

    UV0 = uvs->UV0;
    UV1 = uvs->UV1;

    TextureResource = atlas->TextureUuid;
    Icon = iconName;
    TextureHandle = texture->OpaqueHandle;
    return true;
}

ImTextureID ImageReference::PrepareRender()
{
    if (TextureId) return TextureId;
    if (!IsValid()) return ImTextureID();

    auto tex = gExtender->IMGUI().BindTexture(TextureHandle);
    if (tex) {
        TextureId = *tex;
    } else {
        // Failed to create render texture, remove binding
        gExtender->IMGUI().UnregisterTexture(TextureHandle, TextureResource);
        TextureHandle = 0;
    }

    return TextureId;
}

template <class T>
T* TreeParent::AddChild()
{
    auto child = Manager->CreateRenderable<T>();
    child->Parent = Handle;
    Children.push_back(child->Handle);
    return child;
}

RenderingBackend::~RenderingBackend() {}

Renderable::~Renderable() {}

void Renderable::Destroy()
{
    if (Parent != InvalidHandle) {
        auto parent = Manager->GetRenderable(Parent);
        if (parent != nullptr) {
            static_cast<TreeParent*>(parent)->RemoveChild(lua::ImguiHandle(Handle));
        }
    } else {
        Manager->DestroyRenderable(Handle);
    }
}

lua::ImguiHandle Renderable::GetParent() const
{
    return lua::ImguiHandle(Parent);
}

bool StyledRenderable::OverridesClickEvent() const
{
    return false;
}

lua::ImguiHandle StyledRenderable::GetDragPreview() const
{
    return lua::ImguiHandle(DragPreview);
}

FixedString StyledRenderable::GetDragDropType() const
{
    return DragDropType;
}

void StyledRenderable::SetDragDropType(lua_State* L, FixedString type)
{
    if (type.GetLength() >= IM_ARRAYSIZE(ImGuiPayload::DataType)) {
        luaL_error(L, "Drag drop type must be at most %d characters", IM_ARRAYSIZE(ImGuiPayload::DataType));
        return;
    }

    DragDropType = type;
}

void StyledRenderable::Render(DrawingContext& context)
{
    if (!Visible) return;

    ImFont* font{ nullptr };
    PushStyleChanges(context);
    PushWindowStyleChanges(context, font);

    StyledRender(context);
    if (!CapturesItemStateEarly()) CaptureItemState();

    PopWindowStyleChanges(font);
    PopStyleChanges();

    DrawTooltip(context);
    HandleDragDrop(context);
}


void StyledRenderable::CaptureItemState()
{
    UpdateStatusFlags();
    FireEvents();
}


void StyledRenderable::FireEvents()
{
    if (OnClick && !OverridesClickEvent() && ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
        Manager->GetEventQueue().Call(OnClick, lua::ImguiHandle(Handle));
    }
    
    if (OnRightClick && ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
        Manager->GetEventQueue().Call(OnRightClick, lua::ImguiHandle(Handle));
    }

    if (OnActivate && ImGui::IsItemActivated()) {
        Manager->GetEventQueue().Call(OnActivate, lua::ImguiHandle(Handle));
    }

    if (OnDeactivate && ImGui::IsItemDeactivated()) {
        Manager->GetEventQueue().Call(OnDeactivate, lua::ImguiHandle(Handle));
    }

    // IsItemHovered() is expensive so we need to make sure we have a handler before doing a hover check
    if (OnHoverEnter || OnHoverLeave) {
        auto hovered = ImGui::IsItemHovered();
        if (WasHovered != hovered) {
            if (hovered && OnHoverEnter) {
                Manager->GetEventQueue().Call(OnHoverEnter, lua::ImguiHandle(Handle));
            }
            if (!hovered && OnHoverLeave) {
                Manager->GetEventQueue().Call(OnHoverLeave, lua::ImguiHandle(Handle));
            }
        }
        WasHovered = hovered;
    }
}


void StyledRenderable::HandleDragDrop(DrawingContext& context)
{
    if (CanDrag && DragDropType) {
        if (ImGui::BeginDragDropSource((ImGuiDragDropFlags)DragFlags)) {
            if (!IsDragging) {
                if (OnDragStart) {
                    DragPreview = Manager->CreateRenderable<Group>()->Handle;
                    Manager->GetEventQueue().Call(OnDragStart, lua::ImguiHandle(Handle), lua::ImguiHandle(DragPreview));
                }
                IsDragging = true;
            }

            ImGui::SetDragDropPayload(DragDropType.GetString(), &Handle, sizeof(Handle));
            if (DragPreview) {
                auto preview = Manager->GetRenderable(DragPreview);
                if (preview) {
                    preview->Render(context);
                }
            }
            ImGui::EndDragDropSource();
        } else if (IsDragging) {
            Manager->GetEventQueue().Call(OnDragEnd, lua::ImguiHandle(Handle));
            if (DragPreview) {
                Manager->DestroyRenderable(DragPreview);
                DragPreview = InvalidHandle;
            }
            IsDragging = false;
        }
    }

    if (DragDropType && OnDragDrop && ImGui::BeginDragDropTarget())
    {
        auto payload = ImGui::AcceptDragDropPayload(DragDropType.GetString(), (ImGuiDragDropFlags)DropFlags);
        if (payload) {
            auto source = *static_cast<HandleType*>(payload->Data);
            Manager->GetEventQueue().Call(OnDragDrop, lua::ImguiHandle(Handle), lua::ImguiHandle(source));
        }
        ImGui::EndDragDropTarget();
    }
}


void StyledRenderable::DrawTooltip(DrawingContext& context)
{
    if (tooltip_) {
        auto tooltip = Manager->GetRenderable(tooltip_.Handle);
        if (tooltip) tooltip->Render(context);
    }
}


void StyledRenderable::UpdateStatusFlags()
{
    auto status = (GuiItemStatusFlags)ImGui::GetItemStatusFlags();
    if (ImGui::IsItemFocused()) status |= GuiItemStatusFlags::Focused;
    if (ImGui::IsItemActive()) status |= GuiItemStatusFlags::Active;
    if (StatusFlags != status) StatusFlags = status;
}


void StyledRenderable::PushStyleChanges(DrawingContext& context)
{
    for (auto const& var : StyleVars) {
        auto varInfo = ImGui::GetStyleVarInfo((ImGuiStyleVar)var.Key);
        if (varInfo->Count == 2) {
            ImGui::PushStyleVar((ImGuiStyleVar)var.Key, ToImVec(var.Value));
        } else {
            ImGui::PushStyleVar((ImGuiStyleVar)var.Key, var.Value.x);
        }
    }

    for (auto const& var : StyleColors) {
        ImGui::PushStyleColor((ImGuiCol)var.Key, ToImVec(var.Value));
    }

    if (ItemFlags != (GuiItemFlags)0) {
        if ((ItemFlags & GuiItemFlags::Disabled) != (GuiItemFlags)0) {
            ImGui::BeginDisabled();
        }

        ImGui::PushItemFlag((ImGuiItemFlags)ItemFlags, true);
    }

    if (ItemWidth) ImGui::SetNextItemWidth(context.Scale(*ItemWidth));
}


void StyledRenderable::PopStyleChanges()
{
    if (ItemFlags != (GuiItemFlags)0) {
        ImGui::PopItemFlag();
        if ((ItemFlags & GuiItemFlags::Disabled) != (GuiItemFlags)0) {
            ImGui::EndDisabled();
        }
    }

    if (!StyleColors.empty()) {
        ImGui::PopStyleColor(StyleColors.size());
    }

    if (!StyleVars.empty()) {
        ImGui::PopStyleVar(StyleVars.size());
    }
}


void StyledRenderable::PushWindowStyleChanges(DrawingContext& context, ImFont*& font)
{
    float fontSize{ 0.0f };
    if (Font) {
        auto info = gExtender->IMGUI().GetFont(Font);
        if (info) {
            font = info->Font;
            fontSize = info->SizePixels;
        }
    }

    if (font && font->IsLoaded()) ImGui::PushFont(font, fontSize);

    if (!IDContext.empty()) {
        ImGui::PushID(IDContext.data(), IDContext.data() + IDContext.size());
    } else if (Label.empty()) {
        ImGui::PushID((int32_t)Handle | (int32_t)(Handle >> 32));
    }

    if (PositionOffset) {
        auto pos = ImGui::GetCursorPos();
        auto offset = context.Scale(*PositionOffset);
        ImGui::SetCursorPos(ImVec2(pos.x + offset.x, pos.y + offset.y));
    } else if (AbsolutePosition) {
        ImGui::SetCursorPos(ToImVec(*AbsolutePosition));
    }

    if (RequestActivate) {
        ImGui::ActivateItemByID(ImGui::GetCurrentWindow()->GetID(Label.c_str()));
        RequestActivate = false;
    }

    if (SameLine) ImGui::SameLine();
    if (SamePosition) ImGui::SamePosition();
    if (TextWrapPos) ImGui::PushTextWrapPos(context.Scale(*TextWrapPos));
}


void StyledRenderable::PopWindowStyleChanges(ImFont* font)
{
    if (TextWrapPos) ImGui::PopTextWrapPos();

    if (!IDContext.empty() || Label.empty()) {
        ImGui::PopID();
    }

    if (font && font->IsLoaded()) ImGui::PopFont();
}


std::optional<float> StyledRenderable::GetStyleVar(GuiStyleVar var)
{
    for (auto& kv : StyleVars) {
        if (kv.Key == var) {
            return kv.Value.x;
        }
    }

    return {};
}


void StyledRenderable::SetStyleVar(GuiStyleVar var, float value, std::optional<float> value2)
{
    for (auto& kv : StyleVars) {
        if (kv.Key == var) {
            kv.Value = glm::vec2(value, value2 ? *value2 : value);
            return;
        }
    }

    StyleVars.push_back(StyleVar{ var, glm::vec2(value, value2 ? *value2 : value) });
}


std::optional<glm::vec4> StyledRenderable::GetStyleColor(GuiColor color)
{
    for (auto& kv : StyleColors) {
        if (kv.Key == color) {
            return kv.Value;
        }
    }

    return {};
}


void StyledRenderable::SetStyleColor(GuiColor color, glm::vec4 value)
{
    for (auto& kv : StyleColors) {
        if (kv.Key == color) {
            kv.Value = value;
            return;
        }
    }

    StyleColors.push_back(StyleColor{ color, value });
}


lua::ImguiHandle StyledRenderable::Tooltip()
{
    if (tooltip_) return tooltip_;

    tooltip_ = Manager->CreateRenderable<extui::Tooltip>();
    return tooltip_;
}

void StyledRenderable::Activate()
{
    RequestActivate = true;
}

TreeParent::~TreeParent()
{
    RemoveAllChildren();
}


void TreeParent::StyledRender(DrawingContext& context)
{
    if (BeginRender(context)) {
        for (auto childHandle : Children) {
            auto child = Manager->GetRenderable(childHandle);
            if (child) {
                child->Render(context);
            }
        }
    }

    EndRender(context);
}


lua::ImguiHandle TreeParent::AddGroup(char const* label)
{
    auto btn = AddChild<Group>();
    btn->Label = label;
    return btn;
}


lua::ImguiHandle TreeParent::AddCollapsingHeader(char const* label)
{
    auto btn = AddChild<CollapsingHeader>();
    btn->Label = label;
    return btn;
}


lua::ImguiHandle TreeParent::AddTabBar(char const* label)
{
    auto btn = AddChild<TabBar>();
    btn->Label = label;
    return btn;
}


lua::ImguiHandle TreeParent::AddTree(char const* label)
{
    auto e = AddChild<Tree>();
    e->Label = label;
    return e;
}


lua::ImguiHandle TreeParent::AddTable(char const* label, uint32_t columns)
{
    auto tbl = AddChild<Table>();
    tbl->Label = label;
    tbl->Columns = columns;
    return tbl;
}


lua::ImguiHandle TreeParent::AddPopup(char const* label)
{
    auto e = AddChild<Popup>();
    e->Label = label;
    return e;
}


lua::ImguiHandle TreeParent::AddChildWindow(char const* label)
{
    auto e = AddChild<ChildWindow>();
    e->Label = label;
    return e;
}


lua::ImguiHandle TreeParent::AddMenu(char const* label)
{
    auto menu = AddChild<Menu>();
    menu->Label = label;
    return menu;
}


lua::ImguiHandle TreeParent::AddSelectable(char const* label, std::optional<GuiSelectableFlags> flags, std::optional<glm::vec2> size)
{
    auto sel = AddChild<Selectable>();
    sel->Label = label;
    if (flags) sel->Flags = *flags;
    if (size) sel->Size = size;
    return sel;
}


lua::ImguiHandle TreeParent::AddButton(char const* label)
{
    auto btn = AddChild<Button>();
    btn->Label = label;
    return btn;
}


lua::ImguiHandle TreeParent::AddImageButton(char const* label, FixedString iconOrTexture,
    std::optional<glm::vec2> size, std::optional<glm::vec2> uv0, std::optional<glm::vec2> uv1)
{
    auto btn = AddChild<ImageButton>();
    btn->Image.Bind(iconOrTexture);
    if (size) btn->Image.Size = *size;
    if (uv0) btn->Image.UV0 = *uv0;
    if (uv1) btn->Image.UV1 = *uv1;
    btn->Label = label;
    return btn;
}


lua::ImguiHandle TreeParent::AddImage(FixedString iconOrTexture,
    std::optional<glm::vec2> size, std::optional<glm::vec2> uv0, std::optional<glm::vec2> uv1)
{
    auto img = AddChild<Image>();
    img->ImageData.Bind(iconOrTexture);
    if (size) img->ImageData.Size = *size;
    if (uv0) img->ImageData.UV0 = *uv0;
    if (uv1) img->ImageData.UV1 = *uv1;

    return img;
}


lua::ImguiHandle TreeParent::AddIcon(FixedString iconName, std::optional<glm::vec2> size)
{
    WARN("TreeParent::AddIcon() is deprecated; use TreeParent::AddImage() instead");
    return AddImage(iconName, size, {}, {});
}


lua::ImguiHandle TreeParent::AddText(char const* label)
{
    auto txt = AddChild<Text>();
    txt->Label = label;
    return txt;
}


lua::ImguiHandle TreeParent::AddTextLink(char const* label)
{
    auto txt = AddChild<TextLink>();
    txt->Label = label;
    return txt;
}


lua::ImguiHandle TreeParent::AddBulletText(char const* label)
{
    auto txt = AddChild<BulletText>();
    txt->Label = label;
    return txt;
}


lua::ImguiHandle TreeParent::AddSeparatorText(char const* label)
{
    auto txt = AddChild<SeparatorText>();
    txt->Label = label;
    return txt;
}


lua::ImguiHandle TreeParent::AddSpacing()
{
    return AddChild<Spacing>();
}


lua::ImguiHandle TreeParent::AddDummy(float width, float height)
{
    auto txt = AddChild<Dummy>();
    txt->Width = width;
    txt->Height = height;
    return txt;
}


lua::ImguiHandle TreeParent::AddNewLine()
{
    return AddChild<NewLine>();
}


lua::ImguiHandle TreeParent::AddSeparator()
{
    return AddChild<Separator>();
}


lua::ImguiHandle TreeParent::AddCheckbox(char const* label, std::optional<bool> checked)
{
    auto e = AddChild<Checkbox>();
    e->Label = label;
    if (checked) e->Checked = *checked;
    return e;
}


lua::ImguiHandle TreeParent::AddRadioButton(char const* label, std::optional<bool> active)
{
    auto e = AddChild<RadioButton>();
    e->Label = label;
    if (active) e->Active = *active;
    return e;
}


lua::ImguiHandle TreeParent::AddInputText(char const* label, std::optional<STDString> value)
{
    auto e = AddChild<InputText>();
    e->Label = label;
    if (value) {
        e->SetText(*value);
    }

    return e;
}


lua::ImguiHandle TreeParent::AddCombo(char const* label)
{
    auto e = AddChild<Combo>();
    e->Label = label;
    return e;
}


lua::ImguiHandle TreeParent::AddDrag(char const* label, std::optional<float> value, std::optional<float> min, std::optional<float> max)
{
    auto e = AddChild<DragScalar>();
    e->Label = label;
    if (value) e->Value = glm::vec4(*value);
    if (min) e->Min = glm::vec4(*min);
    if (max) e->Max = glm::vec4(*max);
    return e;
}


lua::ImguiHandle TreeParent::AddDragInt(char const* label, std::optional<int> value, std::optional<int> min, std::optional<int> max)
{
    auto e = AddChild<DragInt>();
    e->Label = label;
    if (value) e->Value = glm::ivec4(*value);
    if (min) e->Min = glm::ivec4(*min);
    if (max) e->Max = glm::ivec4(*max);
    return e;
}


lua::ImguiHandle TreeParent::AddSlider(char const* label, std::optional<float> value, std::optional<float> min, std::optional<float> max)
{
    auto e = AddChild<SliderScalar>();
    e->Label = label;
    if (value) e->Value = glm::vec4(*value);
    if (min) e->Min = glm::vec4(*min);
    if (max) e->Max = glm::vec4(*max);
    return e;
}


lua::ImguiHandle TreeParent::AddSliderInt(char const* label, std::optional<int> value, std::optional<int> min, std::optional<int> max)
{
    auto e = AddChild<SliderInt>();
    e->Label = label;
    if (value) e->Value = glm::ivec4(*value);
    if (min) e->Min = glm::ivec4(*min);
    if (max) e->Max = glm::ivec4(*max);
    return e;
}


lua::ImguiHandle TreeParent::AddInputScalar(char const* label, std::optional<float> value)
{
    auto e = AddChild<InputScalar>();
    e->Label = label;
    if (value) e->Value = glm::vec4(*value);
    return e;
}


lua::ImguiHandle TreeParent::AddInputInt(char const* label, std::optional<int> value)
{
    auto e = AddChild<InputInt>();
    e->Label = label;
    if (value) e->Value = glm::ivec4(*value);
    return e;
}


lua::ImguiHandle TreeParent::AddColorEdit(char const* label, std::optional<glm::vec3> value)
{
    auto e = AddChild<ColorEdit>();
    e->Label = label;
    if (value) e->Color = glm::vec4(*value, 1.0f);
    return e;
}


lua::ImguiHandle TreeParent::AddColorPicker(char const* label, std::optional<glm::vec3> value)
{
    auto e = AddChild<ColorPicker>();
    e->Label = label;
    if (value) e->Color = glm::vec4(*value, 1.0f);
    return e;
}


lua::ImguiHandle TreeParent::AddProgressBar()
{
    return AddChild<ProgressBar>();
}


lua::ImguiHandle TreeParent::AddCustomDraw(std::optional<glm::vec2> size, std::optional<DrawList*> drawList)
{
    auto draw = AddChild<CustomDraw>();

    if (size) {
        draw->Size = *size;
    }

    if (drawList) {
        draw->SetDrawList(*drawList);
    }

    return draw;
}


bool TreeParent::RemoveChild(lua::ImguiHandle child)
{
    auto it = Children.find(child.Handle);
    if (it != Children.end()) {
        Children.erase(it);
        return Manager->DestroyRenderable(child.Handle);
    } else {
        return false;
    }
}

bool TreeParent::DetachChild(lua::ImguiHandle child)
{
    auto it = Children.find(child.Handle);
    if (it != Children.end()) {
        Children.erase(it);
        auto ele = Manager->GetRenderable(child.Handle);
        if (ele != nullptr) {
            ele->Parent = InvalidHandle;
            return true;
        } else {
            return false;
        }
    } else {
        return false;
    }
}

bool TreeParent::AttachChild(lua::ImguiHandle child)
{
    auto ele = Manager->GetRenderable(child.Handle);
    if (ele == nullptr) {
        ERR("Tried to attach nonexistent child UI element");
        return false;
    }
    
    if (ele->Parent != InvalidHandle) {
        ERR("Element is already attached to a parent");
        return false;
    }

    ele->Parent = Handle;
    Children.push_back(ele->Handle);
    return true;
}

void TreeParent::RemoveAllChildren()
{
    for (auto child : Children) {
        auto ele = Manager->GetRenderable(child);
        if (ele) {
            ele->Parent = InvalidHandle;
            Manager->DestroyRenderable(child);
        }
    }

    Children.clear();
}

// Lua helper for making a copy of children without returning a reference to the internal child list.
// Needed until Lua read-only container proxies are added
Array<lua::ImguiHandle> TreeParent::GetChildren() const
{
    Array<lua::ImguiHandle> handles;
    for (auto h : Children) {
        handles.push_back(lua::ImguiHandle(h));
    }
    return handles;
}

void WindowBase::SetPos(glm::vec2 pos, std::optional<GuiCond> cond, std::optional<glm::vec2> pivot)
{
    req_.Pos = WindowRenderRequests::SetPos { 
        ToImVec(pos),
        ToImVec(pivot),
        cond ? (ImGuiCond )*cond : ImGuiCond_Always
    };
}

void WindowBase::SetSize(glm::vec2 size, std::optional<GuiCond> cond)
{
    req_.Size = WindowRenderRequests::SetSize{ ToImVec(size), cond ? (ImGuiCond)*cond : ImGuiCond_Always };
}

void WindowBase::SetSizeConstraints(std::optional<glm::vec2> size_min, std::optional<glm::vec2> size_max)
{
    if (size_min || size_max) {
        req_.SizeConstraints = WindowRenderRequests::SetSizeConstraints{ 
            ToImVec(size_min),
            ToImVec(size_max)
        };
    } else {
        req_.SizeConstraints = {};
    }
}

void WindowBase::SetContentSize(std::optional<glm::vec2> size)
{
    req_.ContentSize = size ? std::optional<ImVec2>(ToImVec(*size)) : std::optional<ImVec2>{};
}

void WindowBase::SetCollapsed(bool collapsed, std::optional<GuiCond> cond)
{
    req_.Collapsed = WindowRenderRequests::SetCollapsed{ collapsed, cond ? (ImGuiCond)*cond : ImGuiCond_Always };
}

void WindowBase::SetFocus()
{
    req_.Focus = true;
}

void WindowBase::SetScroll(std::optional<glm::vec2> scroll)
{
    req_.Scroll = scroll ? std::optional<ImVec2>(ToImVec(*scroll)) : std::optional<ImVec2>{};
}

void WindowBase::SetBgAlpha(std::optional<float> alpha)
{
    req_.BgAlpha = alpha;
}

void WindowBase::BeginDrawingWindow(DrawingContext& context)
{
    // The style push before Begin*() lands on the parent window; push it again here so it
    // applies to this window's contents (upstream issue 472: tooltips ignored TextWrapPos)
    if (TextWrapPos) {
        ImGui::PushTextWrapPos(context.Scale(*TextWrapPos));
        textWrapPushed_ = true;
    }
}

void WindowBase::EndDrawingWindow()
{
    if (textWrapPushed_) {
        ImGui::PopTextWrapPos();
        textWrapPushed_ = false;
    }

    auto size = ImGui::GetWindowSize();
    LastSize = glm::vec2(size.x, size.y);
    auto pos = ImGui::GetWindowPos();
    LastPosition = glm::vec2(pos.x, pos.y);
}

void WindowBase::ProcessRenderSettings(DrawingContext& context)
{
    if (req_.Pos) {
        ImGui::SetNextWindowPos(req_.Pos->Pos, req_.Pos->Cond, req_.Pos->Pivot);
        req_.Pos = {};
    }

    if (req_.Size) {
        ImGui::SetNextWindowSize(context.Scale(req_.Size->Size), req_.Size->Cond);
        req_.Size = {};
    }

    if (req_.SizeConstraints) {
        ImGui::SetNextWindowSizeConstraints(
            context.Scale(req_.SizeConstraints->SizeMin), 
            context.Scale(req_.SizeConstraints->SizeMax));
        req_.SizeConstraints = {};
    }

    if (req_.ContentSize) {
        ImGui::SetNextWindowContentSize(context.Scale(*req_.ContentSize));
        req_.ContentSize = {};
    }

    if (req_.Scroll) {
        ImGui::SetNextWindowScroll(context.Scale(*req_.Scroll));
        req_.Scroll = {};
    }

    if (req_.Collapsed) {
        ImGui::SetNextWindowCollapsed(req_.Collapsed->Collapsed, req_.Collapsed->Cond);
        req_.Collapsed = {};
    }

    if (req_.Focus) {
        ImGui::SetNextWindowFocus();
        req_.Focus = false;
    }

    if (req_.BgAlpha) {
        ImGui::SetNextWindowBgAlpha(*req_.BgAlpha);
        req_.BgAlpha = {};
    }
}

bool Window::BeginRender(DrawingContext& context)
{
    if (!Open || (Label.empty() && IDContext.empty())) return false;

    ProcessRenderSettings(context);

    bool wasOpen = Open;
    context.PushScaling(Scaling);
    bool renderChildren = ImGui::Begin(Label.c_str(), Closeable ? &Open : nullptr, (ImGuiWindowFlags)Flags);

    rendering_ = true;
    if (wasOpen && !Open && OnClose) {
        Manager->GetEventQueue().Call(OnClose, lua::ImguiHandle(Handle));
    }

    BeginDrawingWindow(context);

    return renderChildren;
}

void Window::EndRender(DrawingContext& context)
{
    if (rendering_) {
        auto const notifyResize = Open && OnResize;
        auto const previousSize = notifyResize ? LastSize : glm::vec2{};
        EndDrawingWindow();
        if (notifyResize && (LastSize.x != previousSize.x || LastSize.y != previousSize.y)) {
            Manager->GetEventQueue().Call(OnResize, lua::ImguiHandle(Handle));
        }
        ImGui::End();
        context.PopScaling();
        rendering_ = false;
    }
}

lua::ImguiHandle Window::AddMainMenu()
{
    if (!MainMenu) {
        MainMenu = AddChild<MenuBar>();
        Flags |= GuiWindowFlags::MenuBar;
    }

    return MainMenu;
}

bool MenuBar::BeginRender(DrawingContext& context)
{
    rendering_ = ImGui::BeginMenuBar();
    return rendering_;
}

void MenuBar::EndRender(DrawingContext& context)
{
    if (rendering_) {
        ImGui::EndMenuBar();
        rendering_ = false;
    }
}

bool Menu::BeginRender(DrawingContext& context)
{
    rendering_ = ImGui::BeginMenu(Label.c_str());
    return rendering_;
}

void Menu::EndRender(DrawingContext& context)
{
    if (rendering_) {
        ImGui::EndMenu();
        rendering_ = false;
    }
}

lua::ImguiHandle Menu::AddItem(char const* label, std::optional<char const*> shortcut)
{
    auto menu = AddChild<MenuItem>();
    menu->Label = label;
    if (shortcut) menu->Shortcut = shortcut;
    return menu;
}

void MenuItem::StyledRender(DrawingContext& context)
{
    if (ImGui::MenuItem(Label.c_str(), Shortcut ? Shortcut->c_str() : nullptr, false, Enabled) && OnClick) {
        Manager->GetEventQueue().Call(OnClick, lua::ImguiHandle(Handle));
    }
}

bool MenuItem::OverridesClickEvent() const
{
    return true;
}

bool Group::BeginRender(DrawingContext& context)
{
    ImGui::BeginGroup();
    return true;
}


void Group::EndRender(DrawingContext& context)
{
    ImGui::EndGroup();
}


bool CollapsingHeader::BeginRender(DrawingContext& context)
{
    if (open_) {
        ImGui::SetNextItemOpen(open_->Open, open_->Cond);
        open_ = {};
    }

    Open = ImGui::CollapsingHeader(Label.c_str(), (ImGuiTreeNodeFlags)Flags);

    if (ImGui::IsItemToggledOpen()) {
        if (Open && OnExpand) {
            Manager->GetEventQueue().Call(OnExpand, lua::ImguiHandle(Handle));
        } else if (!Open && OnCollapse) {
            Manager->GetEventQueue().Call(OnCollapse, lua::ImguiHandle(Handle));
        }
    }

    if (!ImGui::GetCurrentWindowRead()->SkipItems) {
        CaptureItemState();
    }

    return Open;
}

void CollapsingHeader::EndRender(DrawingContext& context)
{}

void CollapsingHeader::SetOpen(bool open, std::optional<GuiCond> cond)
{
    open_ = SetOpenRequest{
        .Open = open,
        .Cond = cond ? (ImGuiCond)*cond : ImGuiCond_Always
    };
}


bool TabBar::BeginRender(DrawingContext& context)
{
    rendering_ = ImGui::BeginTabBar(Label.c_str(), (ImGuiTabBarFlags)Flags);
    return rendering_;
}

void TabBar::EndRender(DrawingContext& context)
{
    if (rendering_) ImGui::EndTabBar();
    rendering_ = false;
}

lua::ImguiHandle TabBar::AddTabItem(char const* label)
{
    auto btn = AddChild<TabItem>();
    btn->Label = label;
    return btn;
}


bool TabItem::BeginRender(DrawingContext& context)
{
    rendering_ = ImGui::BeginTabItem(Label.c_str(), nullptr, (ImGuiTabItemFlags)Flags);
    if (!ImGui::GetCurrentWindowRead()->SkipItems && GImGui->CurrentTabBar != nullptr) {
        CaptureItemState();
    }

    return rendering_;
}

void TabItem::EndRender(DrawingContext& context)
{
    if (rendering_) ImGui::EndTabItem();
    rendering_ = false;
}


bool Tree::BeginRender(DrawingContext& context)
{
    if (open_) {
        ImGui::SetNextItemOpen(open_->Open, open_->Cond);
        open_ = {};
    }

    rendering_ = ImGui::TreeNodeEx(Label.c_str(), (ImGuiTreeNodeFlags)Flags);

    if (ImGui::IsItemToggledOpen()) {
        if (rendering_ && OnExpand) {
            Manager->GetEventQueue().Call(OnExpand, lua::ImguiHandle(Handle));
        } else if (!rendering_ && OnCollapse) {
            Manager->GetEventQueue().Call(OnCollapse, lua::ImguiHandle(Handle));
        }
    }

    if (!ImGui::GetCurrentWindowRead()->SkipItems) {
        CaptureItemState();
    }

    return rendering_;
}

void Tree::EndRender(DrawingContext& context)
{
    if (rendering_ && !(Flags & GuiTreeNodeFlags::NoTreePushOnOpen)) {
        ImGui::TreePop();
    }
    rendering_ = false;
}

void Tree::SetOpen(bool open, std::optional<GuiCond> cond)
{
    open_ = SetOpenRequest{
        .Open = open,
        .Cond = cond ? (ImGuiCond)*cond : ImGuiCond_Always
    };
}

void Table::UpdateSorting()
{
    auto sorting = ImGui::TableGetSortSpecs();

    if (!needsSortingUpdate_ && !(sorting && sorting->SpecsDirty)) {
        return;
    }

    Sorting.clear();
    if (sorting) {
        for (int i = 0; i < sorting->SpecsCount; i++) {
            auto const& spec = sorting->Specs[i];
            Sorting.push_back(SortSpec{
                .ColumnIndex = spec.ColumnIndex,
                .Direction = (GuiSortDirection)spec.SortDirection
            });
        }
    }

    if (sorting && sorting->SpecsDirty) {
        sorting->SpecsDirty = false;
        if (OnSortChanged) {
            Manager->GetEventQueue().Call(OnSortChanged, lua::ImguiHandle(Handle));
        }
    }

    needsSortingUpdate_ = false;
}

void Table::StyledRender(DrawingContext& context)
{
    if (OptimizedDraw) {
        if (BeginRender(context)) {
            ImGuiListClipper clipper;
            clipper.Begin(Children.size());
            while (clipper.Step()) {
                for (auto row = clipper.DisplayStart; row < clipper.DisplayEnd; row++) {
                    auto child = Manager->GetRenderable(Children[row]);
                    if (child) {
                        child->Render(context);
                    }
                }
            }
        }

        EndRender(context);
    } else {
        // IMGUI crashes when rendering cells with Columns == 0
        if (std::max(Columns, ColumnDefs.size()) > 0) {
            TreeParent::StyledRender(context);
        }
    }
}

bool Table::BeginRender(DrawingContext& context)
{
    // Handle possible discrepancy between Columns and # of items in ColumnDefs (use whichever is higher).
    // IMGUI will crash if we try to add more columns than the col count in BeginTable().
    auto cols = std::max(Columns, ColumnDefs.size());

    auto flags = (ImGuiTableFlags)Flags;
    auto size = context.Scale(ToImVec(Size));
    auto minColumn = context.Scale(MinAutoColumnWidth);
    auto sizing = flags & ImGuiTableFlags_SizingMask_;
    // Auto-width tables are borderless flow tables of equal stretch columns (no ColumnDefs, header, freeze, scroll, resize, or explicit width).
    constexpr ImGuiTableFlags incompatible = ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY
        | ImGuiTableFlags_Resizable | ImGuiTableFlags_Reorderable | ImGuiTableFlags_Hideable
        | ImGuiTableFlags_Sortable | ImGuiTableFlags_BordersV | ImGuiTableFlags_NoPadInnerX
        | ImGuiTableFlags_PadOuterX | ImGuiTableFlags_NoHostExtendX;
    if (std::isfinite(minColumn) && minColumn > 0.0f && Columns > 0 && size.x == 0.0f && ColumnDefs.empty()
        && (sizing == 0 || sizing == ImGuiTableFlags_SizingStretchSame)
        && !(ImGui::GetCurrentWindow()->Flags & ImGuiWindowFlags_AlwaysAutoResize)
        && !ShowHeader && !FreezeRows && !FreezeCols && !OptimizedDraw && !(flags & incompatible)) {
        auto const& style = ImGui::GetStyle();
        auto width = ImTrunc(ImGui::GetContentRegionAvail().x);
        auto minWidth = std::max(std::ceil(minColumn), std::max(1.0f, style.FramePadding.x));
        // Borderless table: ImGui reserves two CellPadding.x values between adjacent columns.
        auto gap = 2.0f * style.CellPadding.x;
        cols = 1;
        auto maxColumns = std::min<uint32_t>(Columns, IMGUI_TABLE_MAX_COLUMNS - 1);
        while (cols < maxColumns) {
            auto next = cols + 1;
            auto required = next * minWidth + cols * gap;
            // A taller, narrower layout can add a scrollbar. Don't switch back and forth at its edge.
            if (lastAutoColumns_ != 0 && next > lastAutoColumns_) {
                required += style.ScrollbarSize + 1.0f;
            }
            if (!(width >= required)) break;
            cols = next;
        }
        lastAutoColumns_ = cols;
    } else {
        lastAutoColumns_ = 0;
    }

    rendering_ = ImGui::BeginTable(Label.c_str(), (int)cols, flags, size, InnerWidth);

    if (rendering_) {
        for (auto const& def : ColumnDefs) {
            ImGui::TableSetupColumn(def.Name.c_str(), (ImGuiTableColumnFlags)def.Flags, context.Scale(def.Width));
        }

        if (FreezeRows || FreezeCols) ImGui::TableSetupScrollFreeze((int)FreezeCols, (int)FreezeRows);
        if (ShowHeader && AngledHeader) ImGui::TableAngledHeadersRow();
        if (ShowHeader) ImGui::TableHeadersRow();
        UpdateSorting();
    }

    return rendering_;
}

void Table::EndRender(DrawingContext& context)
{
    if (rendering_) ImGui::EndTable();
    rendering_ = false;
}

void Table::AddColumn(char const* name, std::optional<GuiTableColumnFlags> flags, std::optional<float> width)
{
    ColumnDefs.push_back(ColumnDefinition{
        name, flags ? *flags : GuiTableColumnFlags(0), width ? *width : 0.0f
    });
}

lua::ImguiHandle Table::AddRow()
{
    return AddChild<TableRow>();
}


bool TableRow::BeginRender(DrawingContext& context)
{
    ImGui::TableNextRow((ImGuiTableRowFlags)Flags, context.Scale(MinHeight));
    return true;
}

void TableRow::EndRender(DrawingContext& context)
{
    if (GImGui->CurrentTable && GImGui->CurrentTable->IsInsideRow) {
        ImGui::TableEndRow(GImGui->CurrentTable);
    }
}

lua::ImguiHandle TableRow::AddCell()
{
    return AddChild<TableCell>();
}


bool TableCell::BeginRender(DrawingContext& context)
{
    ImGui::TableNextColumn();
    return true;
}

void TableCell::EndRender(DrawingContext& context)
{
}


bool Tooltip::BeginRender(DrawingContext& context)
{
    // BeginItemTooltip() doesn't consume next window settings so we need to set them conditionally
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
        ProcessRenderSettings(context);
        rendering_ = ImGui::BeginTooltipEx(ImGuiTooltipFlags_None, (ImGuiWindowFlags)Flags);
    } else {
        rendering_ = false;
    }

    if (rendering_) {
        BeginDrawingWindow(context);
    }
    
    return rendering_;
}


void Tooltip::EndRender(DrawingContext& context)
{
    if (rendering_) {
        EndDrawingWindow();
        ImGui::EndTooltip();
    }
    rendering_ = false;
}


bool Popup::BeginRender(DrawingContext& context)
{
    if (requestOpen_) {
        ImGui::OpenPopup(Label.c_str(), (ImGuiPopupFlags)openFlags_);
        requestOpen_ = false;
    }

    ProcessRenderSettings(context);
    rendering_ = ImGui::BeginPopup(Label.c_str(), (ImGuiWindowFlags)Flags);

    if (rendering_) {
        BeginDrawingWindow(context);
    }

    return rendering_;
}


void Popup::EndRender(DrawingContext& context)
{
    if (rendering_) {
        EndDrawingWindow();
        ImGui::EndPopup();
    }
    rendering_ = false;
}


void Popup::Open(std::optional<GuiPopupFlags> flags)
{
    requestOpen_ = true;
    openFlags_ = flags.value_or((GuiPopupFlags)0);
}


bool ChildWindow::BeginRender(DrawingContext& context)
{
    ImGuiID id = ImGui::GetCurrentWindow()->GetID(Label.c_str());
    ProcessRenderSettings(context);
    auto rendering = ImGui::BeginChildEx(Label.c_str(), id, context.Scale(ToImVec(Size)), (ImGuiChildFlags)ChildFlags, (ImGuiWindowFlags)Flags);

    if (rendering) {
        BeginDrawingWindow(context);
    }

    return rendering;
}


void ChildWindow::EndRender(DrawingContext& context)
{
    EndDrawingWindow();
    ImGui::EndChild();
}


void Image::StyledRender(DrawingContext& context)
{
    auto texture = ImageData.PrepareRender();
    if (texture) {
        ImGui::ImageWithBg(
            texture,
            context.Scale(ImageData.Size),
            ToImVec(ImageData.UV0),
            ToImVec(ImageData.UV1),
            ImVec4(0, 0, 0, 0),
            ToImVec(Tint)
        );
    }
}


void Text::StyledRender(DrawingContext& context)
{
    ImGui::TextUnformatted(Label.c_str(), Label.c_str() + Label.size());
}


void TextLink::StyledRender(DrawingContext& context)
{
    if (ImGui::TextLink(Label.c_str())) {
        if (OnClick) {
            Manager->GetEventQueue().Call(OnClick, lua::ImguiHandle(Handle));
        }
    }
}

bool TextLink::OverridesClickEvent() const
{
    return true;
}


void BulletText::StyledRender(DrawingContext& context)
{
    ImGui::BulletText("%s", Label.c_str());
}


void SeparatorText::StyledRender(DrawingContext& context)
{
    if (Label.empty()) {
        ImGui::Separator();
    } else {
        ImGui::SeparatorText(Label.c_str());
    }
}


void Spacing::StyledRender(DrawingContext& context)
{
    ImGui::Spacing();
}


void Dummy::StyledRender(DrawingContext& context)
{
    ImGui::Dummy(context.Scale(ImVec2(Width, Height)));
}


void NewLine::StyledRender(DrawingContext& context)
{
    ImGui::NewLine();
}


void Separator::StyledRender(DrawingContext& context)
{
    ImGui::Separator();
}


void Selectable::StyledRender(DrawingContext& context)
{
    if (ImGui::Selectable(Label.c_str(), &Selected, (ImGuiSelectableFlags)Flags, context.Scale(ToImVec(Size)))) {
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            if (OnDoubleClick) {
                Manager->GetEventQueue().Call(OnDoubleClick, lua::ImguiHandle(Handle));
            }
        } else {
            if (OnClick) {
                Manager->GetEventQueue().Call(OnClick, lua::ImguiHandle(Handle));
            }
        }
    }
}

bool Selectable::OverridesClickEvent() const
{
    return true;
}


void Button::StyledRender(DrawingContext& context)
{
    if (ImGui::ButtonEx(Label.c_str(), context.Scale(ToImVec(Size)), (ImGuiButtonFlags)Flags)) {
        if (OnClick) {
            Manager->GetEventQueue().Call(OnClick, lua::ImguiHandle(Handle));
        }
    }
}

bool Button::OverridesClickEvent() const
{
    return true;
}


void ImageButton::StyledRender(DrawingContext& context)
{
    auto texture = Image.PrepareRender();
    if (!texture) return;

    auto id = ImGui::GetCurrentWindow()->GetID(Label.c_str());
    if (ImGui::ImageButtonEx(id, texture, context.Scale(ToImVec(Image.Size)), ToImVec(Image.UV0), ToImVec(Image.UV1), ToImVec(Background), ToImVec(Tint), (ImGuiButtonFlags)Flags)) {
        if (OnClick) {
            Manager->GetEventQueue().Call(OnClick, lua::ImguiHandle(Handle));
        }
    }
}

bool ImageButton::OverridesClickEvent() const
{
    return true;
}


void Checkbox::StyledRender(DrawingContext& context)
{
    if (ImGui::Checkbox(Label.c_str(), &Checked)) {
        if (OnChange) {
            Manager->GetEventQueue().Call(OnChange, lua::ImguiHandle(Handle), Checked);
        }
    }
}


void RadioButton::StyledRender(DrawingContext& context)
{
    if (ImGui::RadioButton(Label.c_str(), Active)) {
        if (OnChange) {
            Manager->GetEventQueue().Call(OnChange, lua::ImguiHandle(Handle), Active);
        }
    }
}


InputText::InputText()
{}


int InputTextCallback(ImGuiInputTextCallbackData* data)
{
    auto input = static_cast<InputText*>(data->UserData);
    if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        input->Text.resize(std::min(data->BufTextLen, (int)InputText::MaxSize));
        data->Buf = input->Text.data();
        data->BufSize = input->Text.capacity() + 1;
    }

    return 0;
}

void InputText::StyledRender(DrawingContext& context)
{
    if (reloadText_) {
        auto id = ImGui::GetCurrentWindow()->GetID(Label.c_str());
        auto state = ImGui::GetInputTextState(id);
        if (state != nullptr && (state->Flags & ImGuiInputTextFlags_ReadOnly) == 0) {
            state->ReloadUserBufAndKeepSelection();
        }
        reloadText_ = false;
    }

    auto flags = (ImGuiInputTextFlags)Flags | ImGuiInputTextFlags_CallbackResize;
    if (ImGui::InputTextEx(Label.c_str(), Hint ? Hint->c_str() : nullptr, Text.data(), Text.capacity()+1, context.Scale(ToImVec(SizeHint)), 
        flags, &InputTextCallback, this)) {

        if (OnChange) {
            Manager->GetEventQueue().Call(OnChange, lua::ImguiHandle(Handle), Text);
        }
    }
}

STDString InputText::GetText() const
{
    return Text;
}

void InputText::SetText(STDString text)
{
    Text = text;
    reloadText_ = true;
}


void Combo::StyledRender(DrawingContext& context)
{
    char const* preview = nullptr;
    if (SelectedIndex >= 0 && SelectedIndex < (int)Options.size()) {
        preview = Options[SelectedIndex].c_str();
    }

    if (ImGui::BeginCombo(Label.c_str(), preview, (ImGuiComboFlags)Flags)) {
        int selectedIndex = -1;

        int i = 0;
        for (auto const& val : Options) {
            bool selected = (SelectedIndex == i);
            if (ImGui::Selectable(val.c_str(), &selected)) {
                selectedIndex = i;
            }

            if (selected) {
                ImGui::SetItemDefaultFocus();
            }

            i++;
        }

        if (SelectedIndex != selectedIndex && selectedIndex != -1) {
            SelectedIndex = selectedIndex;
            if (OnChange) {
                Manager->GetEventQueue().Call(OnChange, lua::ImguiHandle(Handle), SelectedIndex);
            }
        }

        ImGui::EndCombo();
    }
}


DragScalar::DragScalar()
{
    // Compatibility with old IMGUI v1.32 behavior
    ItemFlags |= GuiItemFlags::LiveEditOnInputScalar;
}

void DragScalar::StyledRender(DrawingContext& context)
{
    if (ImGui::DragScalarN(Label.c_str(), ImGuiDataType_Float, &Value, Components, Speed, &Min, &Max, nullptr, (ImGuiSliderFlags)Flags)) {
        if (OnChange) {
            Manager->GetEventQueue().Call(OnChange, lua::ImguiHandle(Handle), Value);
        }
    }
}


void DragInt::StyledRender(DrawingContext& context)
{
    if (ImGui::DragScalarN(Label.c_str(), ImGuiDataType_S32, &Value, Components, Speed, &Min, &Max, nullptr, (ImGuiSliderFlags)Flags)) {
        if (OnChange) {
            Manager->GetEventQueue().Call(OnChange, lua::ImguiHandle(Handle), Value);
        }
    }
}


SliderScalar::SliderScalar()
{
    // Compatibility with old IMGUI v1.32 behavior
    ItemFlags |= GuiItemFlags::LiveEditOnInputScalar;
}

void SliderScalar::StyledRender(DrawingContext& context)
{
    if (Vertical) {
        if (ImGui::VSliderScalar(Label.c_str(), context.Scale(ToImVec(VerticalSize)), ImGuiDataType_Float, &Value, &Min, &Max, nullptr, (ImGuiSliderFlags)Flags)) {
            if (OnChange) {
                Manager->GetEventQueue().Call(OnChange, lua::ImguiHandle(Handle), Value);
            }
        }
    } else {
        if (ImGui::SliderScalarN(Label.c_str(), ImGuiDataType_Float, &Value, Components, &Min, &Max, nullptr, (ImGuiSliderFlags)Flags)) {
            if (OnChange) {
                Manager->GetEventQueue().Call(OnChange, lua::ImguiHandle(Handle), Value);
            }
        }
    }
}


void SliderInt::StyledRender(DrawingContext& context)
{
    if (Vertical) {
        if (ImGui::VSliderInt(Label.c_str(), context.Scale(ToImVec(VerticalSize)), &Value.x, Min.x, Max.x, nullptr, (ImGuiSliderFlags)Flags)) {
            if (OnChange) {
                Manager->GetEventQueue().Call(OnChange, lua::ImguiHandle(Handle), Value);
            }
        }
    } else {
        if (ImGui::SliderScalarN(Label.c_str(), ImGuiDataType_S32, &Value, Components, &Min, &Max, nullptr, (ImGuiSliderFlags)Flags)) {
            if (OnChange) {
                Manager->GetEventQueue().Call(OnChange, lua::ImguiHandle(Handle), Value);
            }
        }
    }
}


InputScalar::InputScalar()
{
    // Compatibility with old IMGUI v1.32 behavior
    ItemFlags |= GuiItemFlags::LiveEditOnInputScalar;
}

void InputScalar::StyledRender(DrawingContext& context)
{
    auto step = Step.has_value() ? &*Step : nullptr;
    if (ImGui::InputScalarN(Label.c_str(), ImGuiDataType_Float, &Value, Components, step, nullptr, nullptr, (ImGuiInputTextFlags)Flags)) {
        if (OnChange) {
            Manager->GetEventQueue().Call(OnChange, lua::ImguiHandle(Handle), Value);
        }
    }
}


void InputInt::StyledRender(DrawingContext& context)
{
    auto step = Step.has_value() ? &*Step : nullptr;
    if (ImGui::InputScalarN(Label.c_str(), ImGuiDataType_S32, &Value, Components, step, nullptr, nullptr, (ImGuiInputTextFlags)Flags)) {
        if (OnChange) {
            Manager->GetEventQueue().Call(OnChange, lua::ImguiHandle(Handle), Value);
        }
    }
}


void ColorEdit::StyledRender(DrawingContext& context)
{
    if (ImGui::ColorEdit4(Label.c_str(), &Color.x, (ImGuiColorEditFlags)Flags)) {
        if (OnChange) {
            Manager->GetEventQueue().Call(OnChange, lua::ImguiHandle(Handle), Color);
        }
    }
}


void ColorPicker::StyledRender(DrawingContext& context)
{
    if (ImGui::ColorPicker4(Label.c_str(), &Color.x, (ImGuiColorEditFlags)Flags)) {
        if (OnChange) {
            Manager->GetEventQueue().Call(OnChange, lua::ImguiHandle(Handle), Color);
        }
    }
}


void ProgressBar::StyledRender(DrawingContext& context)
{
    ImGui::ProgressBar(Value, context.Scale(ToImVec(Size)), Overlay.empty() ? nullptr : Overlay.c_str());
}


void CustomDraw::StyledRender(DrawingContext& context)
{
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems || !drawList_) {
        return;
    }

    auto avail = ImGui::GetContentRegionAvail();
    ImVec2 size(
        Size.x >= .0f ? context.Scale(Size.x) : avail.x,
        Size.y >= .0f ? context.Scale(Size.y) : avail.y
    );

    ImGuiContext& g = *GImGui;

    ImVec2 pos = window->DC.CursorPos;
    ImRect bb(pos, ImVec2(pos.x + size.x, pos.y + size.y));
    ImGui::ItemSize(size, g.Style.FramePadding.y);
    if (!ImGui::ItemAdd(bb, 0)) {
        return;
    }

    window->DrawList->PushClipRect(bb.GetTL(), bb.GetBR(), true);
    drawList_->Execute(window->DrawList, &gExtender->IMGUI(), gExtender->IMGUI().GetScale(), bb);
    window->DrawList->PopClipRect();
}

DrawList* CustomDraw::CreateDrawList()
{
    if (!drawList_) {
        drawList_ = Manager->GetDrawLists().Create();
    }

    return &*drawList_;
}

DrawList* CustomDraw::GetDrawList()
{
    if (drawList_) {
        return &*drawList_;
    } else {
        return nullptr;
    }
}

void CustomDraw::SetDrawList(DrawList* list)
{
    if (list) {
        drawList_ = DrawListRef(list);
    } else {
        drawList_ = DrawListRef{};
    }
}

IMGUIObjectPoolInterface::~IMGUIObjectPoolInterface() {}

IMGUIObjectManager::IMGUIObjectManager(lua::State& state)
    : eventQueue_(state, "IMGUI event")
{
    pools_[(unsigned)IMGUIObjectType::Window] = std::make_unique<IMGUIObjectPool<Window>>();
    pools_[(unsigned)IMGUIObjectType::ChildWindow] = std::make_unique<IMGUIObjectPool<ChildWindow>>();
    pools_[(unsigned)IMGUIObjectType::Group] = std::make_unique<IMGUIObjectPool<Group>>();
    pools_[(unsigned)IMGUIObjectType::CollapsingHeader] = std::make_unique<IMGUIObjectPool<CollapsingHeader>>();
    pools_[(unsigned)IMGUIObjectType::TabBar] = std::make_unique<IMGUIObjectPool<TabBar>>();
    pools_[(unsigned)IMGUIObjectType::TabItem] = std::make_unique<IMGUIObjectPool<TabItem>>();
    pools_[(unsigned)IMGUIObjectType::Tree] = std::make_unique<IMGUIObjectPool<Tree>>();
    pools_[(unsigned)IMGUIObjectType::Table] = std::make_unique<IMGUIObjectPool<Table>>();
    pools_[(unsigned)IMGUIObjectType::TableRow] = std::make_unique<IMGUIObjectPool<TableRow>>();
    pools_[(unsigned)IMGUIObjectType::TableCell] = std::make_unique<IMGUIObjectPool<TableCell>>();
    pools_[(unsigned)IMGUIObjectType::Tooltip] = std::make_unique<IMGUIObjectPool<Tooltip>>();
    pools_[(unsigned)IMGUIObjectType::Popup] = std::make_unique<IMGUIObjectPool<Popup>>();

    pools_[(unsigned)IMGUIObjectType::MenuBar] = std::make_unique<IMGUIObjectPool<MenuBar>>();
    pools_[(unsigned)IMGUIObjectType::Menu] = std::make_unique<IMGUIObjectPool<Menu>>();
    pools_[(unsigned)IMGUIObjectType::MenuItem] = std::make_unique<IMGUIObjectPool<MenuItem>>();

    pools_[(unsigned)IMGUIObjectType::Image] = std::make_unique<IMGUIObjectPool<Image>>();

    pools_[(unsigned)IMGUIObjectType::Text] = std::make_unique<IMGUIObjectPool<Text>>();
    pools_[(unsigned)IMGUIObjectType::TextLink] = std::make_unique<IMGUIObjectPool<TextLink>>();
    pools_[(unsigned)IMGUIObjectType::BulletText] = std::make_unique<IMGUIObjectPool<BulletText>>();
    pools_[(unsigned)IMGUIObjectType::SeparatorText] = std::make_unique<IMGUIObjectPool<SeparatorText>>();

    pools_[(unsigned)IMGUIObjectType::Spacing] = std::make_unique<IMGUIObjectPool<Spacing>>();
    pools_[(unsigned)IMGUIObjectType::Dummy] = std::make_unique<IMGUIObjectPool<Dummy>>();
    pools_[(unsigned)IMGUIObjectType::NewLine] = std::make_unique<IMGUIObjectPool<NewLine>>();
    pools_[(unsigned)IMGUIObjectType::Separator] = std::make_unique<IMGUIObjectPool<Separator>>();

    pools_[(unsigned)IMGUIObjectType::Selectable] = std::make_unique<IMGUIObjectPool<Selectable>>();
    pools_[(unsigned)IMGUIObjectType::Button] = std::make_unique<IMGUIObjectPool<Button>>();
    pools_[(unsigned)IMGUIObjectType::ImageButton] = std::make_unique<IMGUIObjectPool<ImageButton>>();
    pools_[(unsigned)IMGUIObjectType::Checkbox] = std::make_unique<IMGUIObjectPool<Checkbox>>();
    pools_[(unsigned)IMGUIObjectType::RadioButton] = std::make_unique<IMGUIObjectPool<RadioButton>>();
    pools_[(unsigned)IMGUIObjectType::InputText] = std::make_unique<IMGUIObjectPool<InputText>>();
    pools_[(unsigned)IMGUIObjectType::Combo] = std::make_unique<IMGUIObjectPool<Combo>>();

    pools_[(unsigned)IMGUIObjectType::DragScalar] = std::make_unique<IMGUIObjectPool<DragScalar>>();
    pools_[(unsigned)IMGUIObjectType::DragInt] = std::make_unique<IMGUIObjectPool<DragInt>>();
    pools_[(unsigned)IMGUIObjectType::SliderScalar] = std::make_unique<IMGUIObjectPool<SliderScalar>>();
    pools_[(unsigned)IMGUIObjectType::SliderInt] = std::make_unique<IMGUIObjectPool<SliderInt>>();
    pools_[(unsigned)IMGUIObjectType::InputScalar] = std::make_unique<IMGUIObjectPool<InputScalar>>();
    pools_[(unsigned)IMGUIObjectType::InputInt] = std::make_unique<IMGUIObjectPool<InputInt>>();

    pools_[(unsigned)IMGUIObjectType::ColorEdit] = std::make_unique<IMGUIObjectPool<ColorEdit>>();
    pools_[(unsigned)IMGUIObjectType::ColorPicker] = std::make_unique<IMGUIObjectPool<ColorPicker>>();

    pools_[(unsigned)IMGUIObjectType::ProgressBar] = std::make_unique<IMGUIObjectPool<ProgressBar>>();
    pools_[(unsigned)IMGUIObjectType::CustomDraw] = std::make_unique<IMGUIObjectPool<CustomDraw>>();
}

IMGUIObjectManager::~IMGUIObjectManager()
{
    Clear();
}

Renderable* IMGUIObjectManager::CreateRenderable(IMGUIObjectType type)
{
    auto obj = pools_[(unsigned)type]->Create();
    obj->Manager = this;

    if (type == IMGUIObjectType::Window) {
        windows_.push_back(obj->Handle);
    }

    return obj;
}

Renderable* IMGUIObjectManager::GetRenderable(HandleType handle)
{
    auto type = (handle >> 56);
    if (type > (unsigned)IMGUIObjectType::Max) return nullptr;
    return pools_[type]->Get(handle);
}

bool IMGUIObjectManager::DestroyRenderable(HandleType handle)
{
    auto type = (handle >> 56);
    if (type > (unsigned)IMGUIObjectType::Max) return false;
    auto destroyed = pools_[type]->Destroy(handle);
    if (destroyed) {
        if (type == (unsigned)IMGUIObjectType::Window) {
            auto it = windows_.find(handle);
            if (it != windows_.end()) {
                windows_.erase(it);
            }
        }
    }
    return destroyed;
}

void IMGUIObjectManager::Render(DrawingContext& context)
{
    OPTICK_EVENT(Optick::Category::Rendering);

#if defined(_DEBUG)
    GImGui->DebugItemPickerActive = ((debugTools_ & GuiDebugToolFlags::ItemPicker) != (GuiDebugToolFlags)0);
#endif

    if ((debugTools_ & GuiDebugToolFlags::Demo) != (GuiDebugToolFlags)0) {
        ImGui::ShowDemoWindow();
    }

    if ((debugTools_ & GuiDebugToolFlags::Metrics) != (GuiDebugToolFlags)0) {
        ImGui::ShowMetricsWindow();
    }

    if ((debugTools_ & GuiDebugToolFlags::DebugLog) != (GuiDebugToolFlags)0) {
        ImGui::ShowDebugLogWindow();
    }

    if ((debugTools_ & GuiDebugToolFlags::IDStack) != (GuiDebugToolFlags)0) {
        ImGui::ShowIDStackToolWindow();
    }

    if ((debugTools_ & GuiDebugToolFlags::StyleEditor) != (GuiDebugToolFlags)0) {
        ImGui::Begin("Style Editor", nullptr);
        ImGui::ShowStyleEditor();
        ImGui::End();
    }

    for (auto windowHandle : windows_) {
        auto window = GetRenderable(windowHandle);
        if (window) {
            window->Render(context);
        }
    }
}

void IMGUIObjectManager::ToggleDebugTools(GuiDebugToolFlags flags)
{
    debugTools_ = flags;
}

void IMGUIObjectManager::ClientUpdate()
{
    OPTICK_EVENT();
    eventQueue_.Flush();
    drawLists_.Update();
}

void IMGUIObjectManager::Clear()
{
    // Copy to ensure we don't skip any windows since DestroyRenderable() deletes
    // from the windows_ array which can cause the loop to miss items
    Array<HandleType> windows = windows_;
    for (auto window : windows) {
        DestroyRenderable(window);
    }
    
    for (auto& pool : pools_) {
        pool->Clear();
    }
}

IMGUIManager::IMGUIManager(SDLManager& sdl)
    : sdl_(sdl)
{
    if (GetModuleHandleW(L"bg3_dx11.exe") == NULL) {
        renderer_ = std::make_unique<VulkanBackend>(*this);
    } else {
        renderer_ = std::make_unique<DX11Backend>(*this);
    }

    textureLoader_.BindRenderer(renderer_.get());
}

IMGUIManager::~IMGUIManager()
{
    DestroyUI();
}

void IMGUIManager::EnableHooks()
{
    renderer_->EnableHooks();
}

void IMGUIManager::DisableHooks()
{
    renderer_->DisableHooks();
}

void IMGUIManager::InitializeUI()
{
    if (initialized_) return;

    IMGUI_DEBUG("IMGUIManager::InitializeUI()");

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
#if !defined(NDEBUG)
    io.ConfigDebugIsDebuggerPresent = IsDebuggerPresent();
#endif
    io.ConfigDebugHighlightIdConflicts = gExtender->GetConfig().DeveloperMode;
    io.ConfigDebugIniSettings = gExtender->GetConfig().DeveloperMode;

    auto configPath = GetStaticSymbols().ToPath("imgui.ini", PathRootType::UserProfile);
    io.IniFilename = _strdup(configPath.c_str());

    auto getClipboardText = GImGui->PlatformIO.Platform_GetClipboardTextFn;
    auto setClipboardText = GImGui->PlatformIO.Platform_SetClipboardTextFn;

    sdl_.InitializeUI();
    renderer_->InitializeUI();

    // Use native clipboard handler instead of SDL to prevent freezes when copying text
    GImGui->PlatformIO.Platform_GetClipboardTextFn = getClipboardText;
    GImGui->PlatformIO.Platform_SetClipboardTextFn = setClipboardText;

    // Defer IME positioning to the SDL window thread; IMM32 calls from the client update thread silently fail
    GImGui->PlatformIO.Platform_SetImeDataFn = [](ImGuiContext* ctx, ImGuiViewport*, ImGuiPlatformImeData* data) {
        if (ctx == nullptr || data == nullptr || gExtender == nullptr) return;
        gExtender->GetClient().GetSDL().SetImeData(
            data->WantVisible,
            data->InputPos.x,
            data->InputPos.y,
            data->InputLineHeight,
            ctx->IO.DisplaySize.x,
            ctx->IO.DisplaySize.y);
    };

    UpdateStyle();

    LoadFont(GFS.strTiny, "", 24.0f);
    LoadFont(GFS.strSmall, "", 28.0f);
    LoadFont(GFS.strMedium, "", 32.0f);
    LoadFont(GFS.strDefault, "", 36.0f);
    LoadFont(GFS.strLarge, "", 40.0f);
    LoadFont(GFS.strBig, "", 44.0f);

    initialized_ = true;
}

void IMGUIManager::DestroyUI()
{
    if (!initialized_) return;

    IMGUI_DEBUG("IMGUIManager::DestroyUI()");

    initialized_ = false;
    renderer_->DestroyUI();
    sdl_.DestroyUI();
    GImGui->Viewports.clear();
    ImGui::DestroyContext();
}

void IMGUIManager::EnableUI(bool enabled)
{
    enableUI_ = enabled;
    IMGUI_DEBUG("IMGUIManager::EnableUI: %d", enabled ? 1 : 0);
}

void IMGUIManager::SetObjects(IMGUIObjectManager* objects)
{
    objects_ = objects;

    if (objects_ == nullptr) {
        renderer_->ClearFrame();
    }

    IMGUI_DEBUG("IMGUIManager::SetObjects() - Binding object manager");
}

bool IMGUIManager::LoadFont(FixedString const& name, char const* path, float size)
{
    auto curFont = fonts_.find(name);
    if (curFont != fonts_.end()
        && curFont->Value().Path == path
        && curFont->Value().SizePixels == size) {
        return true;
    }

    FontData font{
        .Key = name,
        .Path = path,
        .SizePixels = size
    };
    if (LoadFont(font)) {
        fonts_.set(name, font);
        return true;
    } else {
        return false;
    }
}

bool IMGUIManager::LoadFont(FontData& request)
{
    // Fonts are sized dynamically, so all sizes of the same font file can share one ImFont
    for (auto const& font : fonts_) {
        if (font.Value().Path == request.Path && font.Value().Font != nullptr) {
            request.Font = font.Value().Font;
            return true;
        }
    }

    auto path = request.Path;
    if (path.empty()) {
        auto const& language = GetStaticSymbols().GetGlobalSwitches()->Language;
        if (language == "Korean") {
            path = "Public/Game/GUI/Assets/Fonts/NotoSerifKR-Regular.otf";
        } else if (language == "Japanese") {
            path = "Public/Game/GUI/Assets/Fonts/NotoSerifSC-Regular.otf";
        } else if (language == "Chinese" || language == "ChineseTraditional") {
            path = "Public/Game/GUI/Assets/Fonts/NotoSerifSC-Regular.otf";
        } else {
            path = "Public/Game/GUI/Assets/Fonts/QuadraatOffcPro/QuadraatOffcPro.ttf";
        }
    }

    auto blob = LoadExternalFile(path, UserPathRootType::Data);
    if (!blob) {
        OsiError("Failed to open font file: " << path);
        return false;
    }

    // Glyphs are loaded lazily, so the atlas must keep the font data alive for the lifetime of the font.
    // Ownership is transferred to the atlas, which also frees it if loading fails.
    auto fontData = IM_ALLOC(blob->size());
    memcpy(fontData, blob->data(), blob->size());

    auto& io = ImGui::GetIO();
    ImFontConfig cfg;
    cfg.SizePixels = request.SizePixels;
    strncpy_s(cfg.Name, request.Key.GetString(), request.Key.GetLength()+1);

    request.Font = io.Fonts->AddFontFromMemoryTTF(fontData, (int)blob->size(), 0.0f, &cfg);
    if (!request.Font) {
        OsiError("Failed to load font file (not a valid TTF font?): " << path);
        return false;
    }

    return true;
}

IMGUIManager::FontData* IMGUIManager::GetFont(FixedString const& name)
{
    return fonts_.try_get(name);
}

// Measures text the same way DrawList Text() draws it; sizes and the result are in unscaled UI units
std::optional<glm::vec2> IMGUIManager::MeasureText(StringView text, FixedString const& fontName, float size, float wrapWidth)
{
    FontData* fontData{ nullptr };
    ImFont* font{ nullptr };
    if (fontName) {
        fontData = GetFont(fontName);
        if (!fontData || !fontData->Font) {
            ERR("Font '%s' is not loaded", fontName.GetString());
            return {};
        }

        font = fontData->Font;
    } else {
        fontData = GetFont(GFS.strMedium);
        if (fontData && fontData->Font) {
            font = fontData->Font;
        } else {
            font = ImGui::GetIO().FontDefault;
            if (!font && !ImGui::GetIO().Fonts->Fonts.empty()) {
                font = ImGui::GetIO().Fonts->Fonts[0];
            }
        }
    }

    if (!font) {
        ERR("No default font available to measure text size!");
        return {};
    }

    float renderSize;
    if (size > 0.0f) {
        renderSize = size * scale_;
    } else {
        auto const& style = ImGui::GetStyle();
        auto baseSize = fontData ? fontData->SizePixels : style.FontSizeBase;
        renderSize = baseSize * style.FontScaleMain * style.FontScaleDpi;
    }

    auto textSize = font->CalcTextSizeA(renderSize, FLT_MAX, std::max(wrapWidth, 0.0f) * scale_, text.data(), text.data() + text.size());
    // Round width up like ImGui::CalcTextSize() does, so the text fits into the measured area
    textSize.x = IM_TRUNC(textSize.x + 0.99999f);
    return glm::vec2(textSize.x / scale_, textSize.y / scale_);
}

void IMGUIManager::SetScale(float scale)
{
    requestedScale_ = scale;
}

void IMGUIManager::SetUIScaleMultiplier(float scale)
{
    requestedUiScaleMultiplier_ = scale;
}

void IMGUIManager::SetFontScaleMultiplier(float scale)
{
    requestedFontScaleMultiplier_ = scale;
}

glm::ivec2 IMGUIManager::GetViewportSize()
{
    return renderer_->GetViewportSize();
}

void IMGUIManager::OnRenderBackendInitialized()
{
    IMGUI_DEBUG("IMGUIManager::OnRenderBackendInitialized()");
    OnViewportUpdated();
    frameNo_ = 0;

    if (!initialized_) {
        InitializeUI();
    }

    IMGUI_DEBUG("READY STATE CHECK - enableUI %d, initialized %d, objects %d, rendererInitialized %d",
        enableUI_ ? 1 : 0, initialized_ ? 1 : 0, objects_ ? 1 : 0, renderer_->IsInitialized() ? 1 : 0);
}

void IMGUIManager::OnViewportUpdated()
{
    auto viewport = renderer_->GetViewportSize();

    requestedScale_ = (float)viewport.y / 1610.0f;
}

#define DEFAULT_COLOR(name, value) style.Colors[ImGuiCol_##name] = value;

void IMGUIManager::UpdateStyle()
{
    OPTICK_EVENT();
    IMGUI_DEBUG("Recalculating IMGUI style");
    auto& style = ImGui::GetStyle();
    style = ImGuiStyle();

    style.WindowPadding = ImVec2(10.0f, 8.0f);
    style.WindowRounding = 4.0f;
    style.ChildRounding = 4.0f;
    style.PopupRounding = 2.0f;
    style.FrameRounding = 3.0f;
    style.ScrollbarSize = 20.0f;
    style.ScrollbarRounding = 9.0f;
    style.GrabMinSize = 16.0f;
    style.GrabRounding = 4.0f;
    style.TabRounding = 6.0f;
    style.TabBarBorderSize = 1.0f;
    style.SeparatorTextBorderSize = 4.0f;
    style.SeparatorTextPadding = ImVec2(5.0f, 3.f);

    auto BoxColor = ImVec4(0.18f, 0.15f, 0.15f, 0.78f);
    auto BoxHoverColor = ImVec4(0.38f, 0.26f, 0.21f, 0.78f);
    auto BoxActiveColor = ImVec4(0.32f, 0.24f, 0.16f, 0.78f);
    auto AccentColor = ImVec4(0.95f, 0.82f, 0.60f, 0.78f);

    DEFAULT_COLOR(Text, ImVec4(0.86f, 0.79f, 0.68f, 0.78f));
    DEFAULT_COLOR(TextDisabled, ImVec4(0.86f, 0.79f, 0.68f, 0.28f));
    DEFAULT_COLOR(WindowBg, ImVec4(0.07f, 0.07f, 0.07f, 0.90f));
    DEFAULT_COLOR(ChildBg, ImVec4(0.12f, 0.11f, 0.11f, 0.4f));
    DEFAULT_COLOR(PopupBg, ImVec4(0.18f, 0.15f, 0.15f, 0.90f));
    DEFAULT_COLOR(Border, ImVec4(0.24f, 0.15f, 0.08f, 0.00f));
    DEFAULT_COLOR(BorderShadow, ImVec4(0.07f, 0.07f, 0.07f, 0.78f));
    DEFAULT_COLOR(FrameBg, BoxColor);
    DEFAULT_COLOR(FrameBgHovered, BoxHoverColor);
    DEFAULT_COLOR(FrameBgActive, BoxActiveColor);
    DEFAULT_COLOR(TitleBg, ImVec4(0.07f, 0.07f, 0.07f, 1.00f));
    DEFAULT_COLOR(TitleBgActive, BoxActiveColor);
    DEFAULT_COLOR(TitleBgCollapsed, ImVec4(0.05f, 0.05f, 0.05f, 0.75f));
    DEFAULT_COLOR(MenuBarBg, ImVec4(0.07f, 0.07f, 0.07f, 0.47f));
    DEFAULT_COLOR(ScrollbarBg, BoxColor);
    DEFAULT_COLOR(ScrollbarGrab, ImVec4(0.36f, 0.30f, 0.27f, 0.76f));
    DEFAULT_COLOR(ScrollbarGrabHovered, ImVec4(0.47f, 0.35f, 0.28f, 0.86f));
    DEFAULT_COLOR(ScrollbarGrabActive, BoxActiveColor);
    DEFAULT_COLOR(CheckMark, ImVec4(0.86f, 0.79f, 0.68f, 0.78f));
    DEFAULT_COLOR(CheckboxSelectedBg, ImLerp(BoxColor, BoxHoverColor, 0.65f));
    DEFAULT_COLOR(SliderGrab, ImVec4(0.95f, 0.82f, 0.60f, 0.14f));
    DEFAULT_COLOR(SliderGrabActive, ImVec4(0.52f, 0.52f, 0.25f, 0.3f));
    DEFAULT_COLOR(Button, ImVec4(0.46f, 0.40f, 0.29f, 0.5f));
    DEFAULT_COLOR(ButtonHovered, ImVec4(0.64f, 0.40f, 0.28f, 0.5f));
    DEFAULT_COLOR(ButtonActive, ImVec4(0.60f, 0.48f, 0.29f, 0.5f));
    DEFAULT_COLOR(Header, ImVec4(0.36f, 0.30f, 0.27f, 0.76f));
    DEFAULT_COLOR(HeaderHovered, ImVec4(0.41f, 0.28f, 0.22f, 0.86f));
    DEFAULT_COLOR(HeaderActive, BoxActiveColor);
    DEFAULT_COLOR(Separator, BoxColor);
    DEFAULT_COLOR(SeparatorHovered, BoxHoverColor);
    DEFAULT_COLOR(SeparatorActive, BoxActiveColor);
    DEFAULT_COLOR(ResizeGrip, ImVec4(0.95f, 0.82f, 0.60f, 0.15f));
    DEFAULT_COLOR(ResizeGripHovered, BoxHoverColor);
    DEFAULT_COLOR(ResizeGripActive, BoxActiveColor);
    DEFAULT_COLOR(InputTextCursor, style.Colors[ImGuiCol_Text]);
    DEFAULT_COLOR(Tab, BoxColor);
    DEFAULT_COLOR(TabHovered, BoxHoverColor);
    DEFAULT_COLOR(TabSelected, BoxActiveColor);
    DEFAULT_COLOR(TabSelectedOverline, AccentColor);
    DEFAULT_COLOR(TabDimmed, ImVec4(0.05f, 0.05f, 0.05f, 0.78f));
    DEFAULT_COLOR(TabDimmedSelected, ImVec4(0.05f, 0.05f, 0.05f, 0.78f));
    DEFAULT_COLOR(TabDimmedSelectedOverline, ImVec4(0.00f, 0.00f, 0.00f, 0.00f));
    DEFAULT_COLOR(PlotLines, ImVec4(0.86f, 0.79f, 0.68f, 0.63f));
    DEFAULT_COLOR(PlotLinesHovered, ImVec4(0.41f, 0.28f, 0.22f, 1.00f));
    DEFAULT_COLOR(PlotHistogram, ImVec4(0.86f, 0.79f, 0.68f, 0.63f));
    DEFAULT_COLOR(PlotHistogramHovered, ImVec4(0.41f, 0.28f, 0.22f, 1.00f));
    DEFAULT_COLOR(TableHeaderBg, ImVec4(0.72f, 0.62f, 0.43f, 0.47f));
    DEFAULT_COLOR(TableBorderStrong, ImVec4(0.66f, 0.37f, 0.09f, 0.78f));
    DEFAULT_COLOR(TableBorderLight, ImVec4(0.56f, 0.46f, 0.26f, 0.78f));
    DEFAULT_COLOR(TableRowBg, ImVec4(0.63f, 0.69f, 0.34f, 0.43f));
    DEFAULT_COLOR(TableRowBgAlt, ImVec4(0.52f, 0.29f, 0.15f, 0.43f));
    DEFAULT_COLOR(TextLink, AccentColor);
    DEFAULT_COLOR(TextSelectedBg, ImVec4(0.57f, 0.21f, 0.21f, 0.43f));
    DEFAULT_COLOR(TreeLines, style.Colors[ImGuiCol_Separator]);
    DEFAULT_COLOR(DragDropTarget, ImVec4(0.6f, 0.45f, 0.3f, 1.0f));
    DEFAULT_COLOR(DragDropTargetBg, ImVec4(0.00f, 0.00f, 0.00f, 0.00f));
    DEFAULT_COLOR(UnsavedMarker, style.Colors[ImGuiCol_Text]);
    DEFAULT_COLOR(NavCursor, ImVec4(0.55f, 0.00f, 0.00f, 0.78f));
    DEFAULT_COLOR(NavWindowingHighlight, ImVec4(0.55f, 0.00f, 0.00f, 0.78f));
    DEFAULT_COLOR(NavWindowingDimBg, ImVec4(0.07f, 0.07f, 0.07f, 0.78f));
    DEFAULT_COLOR(ModalWindowDimBg, ImVec4(0.18f, 0.15f, 0.15f, 0.73f));

    auto unscaledStyle = style;
    style.ScaleAllSizes(requestedScale_ * requestedUiScaleMultiplier_);

    // IMGUI VANILLA BUG WORKAROUND - REMOVE WHEN ITS FIXED!
    // ScaleAllSizes() truncates every value (including borders), so 1px borders disappear when scaling below 1.0
    for (auto size : { &ImGuiStyle::WindowBorderSize, &ImGuiStyle::ChildBorderSize, &ImGuiStyle::PopupBorderSize,
        &ImGuiStyle::FrameBorderSize, &ImGuiStyle::ImageBorderSize, &ImGuiStyle::TabBorderSize, &ImGuiStyle::TabBarBorderSize,
        &ImGuiStyle::TabBarOverlineSize, &ImGuiStyle::TreeLinesSize, &ImGuiStyle::DragDropTargetBorderSize,
        &ImGuiStyle::InputTextCursorSize, &ImGuiStyle::SeparatorSize, &ImGuiStyle::SeparatorTextBorderSize }) {
        if (unscaledStyle.*size > 0.0f) {
            style.*size = std::max(style.*size, 1.0f);
        }
    }

    // ScaleAllSizes() truncates MouseCursorScale to 0 below combined scale 1.0, collapsing tooltip/drag-drop cursor offset.
    style.MouseCursorScale = std::max(1.0f,
        unscaledStyle.MouseCursorScale * requestedScale_ * requestedUiScaleMultiplier_);

    style.FontScaleMain = requestedScale_ * requestedFontScaleMultiplier_;
    scale_ = requestedScale_;
    uiScaleMultiplier_ = requestedUiScaleMultiplier_;
    fontScaleMultiplier_ = requestedFontScaleMultiplier_;
}

void IMGUIManager::Update()
{
    if (!enableUI_
        || !initialized_
        || !objects_
        || !renderer_->IsInitialized()) {

        IMGUI_FRAME_DEBUG("Skip drawing - enableUI %d, initialized %d, objects %d, rendererInitialized %d",
            enableUI_ ? 1 : 0, initialized_ ? 1 : 0, objects_ ? 1 : 0, renderer_->IsInitialized() ? 1 : 0);
        frameNo_++;
        return;
    }

    OPTICK_EVENT("IMGUI Update");
    if (scale_ != requestedScale_ 
        || uiScaleMultiplier_ != requestedUiScaleMultiplier_
        || fontScaleMultiplier_ != requestedFontScaleMultiplier_) {
        UpdateStyle();
    }

    // The SDL backend shows the OS cursor on every frame, which kept it visible over the game's
    // controller UI (upstream issues 570, 408). Let it manage the cursor only while the mouse
    // is over our UI (as of the last frame); otherwise the game keeps control of it.
    {
        auto& io = ImGui::GetIO();
        if (io.WantCaptureMouse) {
            io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
        } else {
            io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
        }
    }

    {
        OPTICK_EVENT("SDL New Frame", Optick::Category::Rendering);
        std::lock_guard _(sdl_.GetSDLMutex());
        sdl_.NewFrame();
    }

    auto defaultFont = GetFont(GFS.strMedium);
    if (defaultFont != nullptr && defaultFont->Font != nullptr) {
        ImGui::GetIO().FontDefault = defaultFont->Font;
        // Font may be shared with other sizes, so its LegacySize isn't necessarily the size we want
        ImGui::GetStyle().FontSizeBase = defaultFont->SizePixels;
    }

    if (frameNo_ == 0) {
        IMGUI_DEBUG("Draw initial frame");
    }

    frameNo_++;

    textureLoader_.Update();
    renderer_->NewFrame();
    ImGui::NewFrame();

    DrawingContext dc{
        .UIScale = scale_
    };
    objects_->Render(dc);
    se_assert(dc.ScalingStack.empty());

    {
        OPTICK_EVENT("IMGUI Render", Optick::Category::Rendering);
        ImGui::Render();
    }

    renderer_->FinishFrame();

    objects_->ClientUpdate();
}

void IMGUITextureLoader::BindRenderer(RenderingBackend* renderer)
{
    renderer_ = renderer;
}

void IMGUITextureLoader::Update()
{
    Array<FixedString> unloaded;
    for (auto const& it : pendingUnloads_) {
        if (--it.Value().WaitForFrames == 0) {
            renderer_->UnregisterTexture(it.Value().Id);

            auto textureManager = (*GetStaticSymbols().ls__gGlobalResourceManager)->TextureManager;
            (*GetStaticSymbols().ls__TextureManager__UnloadTexture)(textureManager, it.Key());

            unloaded.push_back(it.Key());
        }
    }

    for (auto const& tex : unloaded) {
        pendingUnloads_.remove(tex);
    }
}

std::optional<TextureLoadResult> IMGUITextureLoader::IncTextureRef(FixedString const& textureGuid)
{
    if (!renderer_) {
        ERR("Loading texture with no rendering backend?");
        return {};
    }

    auto refs = refCounts_.try_get(textureGuid);
    if (refs) {
        refs->RefCount++;
        return refs->LoadResult;
    }

    auto tex = (resource::TextureResource*)GetStaticSymbols().GetCurrentResourceBank()->GetResource(ResourceBankType::Texture, textureGuid);
    if (!tex) {
        return {};
    }
    
    if (tex->Type != TextureType::T1D // shouldn't be here, but tex type is set incorrectly for some atlases
        && tex->Type != TextureType::T2D) {
        ERR("Cannot render texture '%s': expected 2D texture, got %d", textureGuid.GetString(), tex->Type);
        return {};
    }

    auto descriptor = (*GetStaticSymbols().ls__AppliedMaterial__LoadTexture)(nullptr, textureGuid);
    if (!descriptor) {
        return {};
    }

    auto loadResult = renderer_->RegisterTexture(descriptor);
    if (!loadResult) {
        auto textureManager = (*GetStaticSymbols().ls__gGlobalResourceManager)->TextureManager;
        (*GetStaticSymbols().ls__TextureManager__UnloadTexture)(textureManager, textureGuid);
        return {};
    }

    refCounts_.set(textureGuid, TextureRefCount{ descriptor, *loadResult, 1 });
    pendingUnloads_.remove(textureGuid);
    return *loadResult;
}


bool IMGUITextureLoader::DecTextureRef(TextureOpaqueHandle id, FixedString const& textureGuid)
{
    if (!renderer_) {
        ERR("Unloading texture with no rendering backend?");
        return false;
    }

    auto refs = refCounts_.try_get(textureGuid);
    if (!refs) {
        ERR("Trying to release reference to texture '%s' but it has no references?", textureGuid.GetString());
        return false;
    }
    
    if (--refs->RefCount == 0) {
        refCounts_.remove(textureGuid);
        pendingUnloads_.set(textureGuid, TextureUnloadRequest{ id, DeleteAfterFrames });
    }

    return true;
}

std::optional<TextureLoadResult> IMGUIManager::RegisterTexture(FixedString const& textureGuid)
{
    return textureLoader_.IncTextureRef(textureGuid);
}

void IMGUIManager::UnregisterTexture(TextureOpaqueHandle id, FixedString const& textureGuid)
{
    textureLoader_.DecTextureRef(id, textureGuid);
}

std::optional<ImTextureID> IMGUIManager::BindTexture(TextureOpaqueHandle opaqueHandle)
{
    return renderer_->BindTexture(opaqueHandle);
}

END_NS()
