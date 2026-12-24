BEGIN_CLS(extui::ImageReference)
P(Size)
P(UV0)
P(UV1)
P_RO(TextureResource)
P_RO(Icon)
END_CLS()


BEGIN_CLS(extui::Renderable)
P_FUN(Destroy, extui::Renderable::Destroy)
P_RO(Handle)
P_RO(Parent)
P_GETTER(ParentElement, GetParent)
P(UserData)
END_CLS()


BEGIN_CLS(extui::StyledRenderable)
INHERIT(extui::Renderable)
P_FUN(GetStyle, extui::StyledRenderable::GetStyleVar)
P_FUN(SetStyle, extui::StyledRenderable::SetStyleVar)
P_FUN(GetColor, extui::StyledRenderable::GetStyleColor)
P_FUN(SetColor, extui::StyledRenderable::SetStyleColor)
P_FUN(Activate, extui::StyledRenderable::Activate)
P_FUN(Tooltip, extui::TreeParent::Tooltip)
P(Label)
P(IDContext)
P(SameLine)
P(SamePosition)
P(Visible)
P(RequestActivate)
P(WasHovered)
P(CanDrag)
P_GETTER(DragPreview, GetDragPreview)
P_GETTER_SETTER(DragDropType, GetDragDropType, SetDragDropType)
P(Font)
P(PositionOffset)
P(AbsolutePosition)
P(ItemWidth)
P(TextWrapPos)
P_BITMASK(ItemFlags)
P(StatusFlags)
P(DragFlags)
P(DropFlags)
P(OnClick)
P(OnRightClick)
P(OnActivate)
P(OnDeactivate)
P(OnHoverEnter)
P(OnHoverLeave)
P(OnDragStart)
P(OnDragEnd)
P(OnDragDrop)
END_CLS()


BEGIN_CLS(extui::TreeParent)
INHERIT(extui::StyledRenderable)
P_GETTER(Children, GetChildren)

P_FUN(AddGroup, extui::TreeParent::AddGroup)
P_FUN(AddCollapsingHeader, extui::TreeParent::AddCollapsingHeader)
P_FUN(AddTabBar, extui::TreeParent::AddTabBar)
P_FUN(AddTree, extui::TreeParent::AddTree)
P_FUN(AddTable, extui::TreeParent::AddTable)
P_FUN(AddPopup, extui::TreeParent::AddPopup)
P_FUN(AddChildWindow, extui::TreeParent::AddChildWindow)
P_FUN(AddMenu, extui::TreeParent::AddMenu)

P_FUN(AddImage, extui::TreeParent::AddImage)
P_FUN(AddIcon, extui::TreeParent::AddIcon)

P_FUN(AddSelectable, extui::TreeParent::AddSelectable)
P_FUN(AddButton, extui::TreeParent::AddButton)
P_FUN(AddImageButton, extui::TreeParent::AddImageButton)
P_FUN(AddText, extui::TreeParent::AddText)
P_FUN(AddTextLink, extui::TreeParent::AddTextLink)
P_FUN(AddBulletText, extui::TreeParent::AddBulletText)
P_FUN(AddSeparatorText, extui::TreeParent::AddSeparatorText)

P_FUN(AddSpacing, extui::TreeParent::AddSpacing)
P_FUN(AddDummy, extui::TreeParent::AddDummy)
P_FUN(AddNewLine, extui::TreeParent::AddNewLine)
P_FUN(AddSeparator, extui::TreeParent::AddSeparator)

P_FUN(AddCheckbox, extui::TreeParent::AddCheckbox)
P_FUN(AddRadioButton, extui::TreeParent::AddRadioButton)
P_FUN(AddInputText, extui::TreeParent::AddInputText)
P_FUN(AddCombo, extui::TreeParent::AddCombo)
P_FUN(AddDrag, extui::TreeParent::AddDrag)
P_FUN(AddDragInt, extui::TreeParent::AddDragInt)
P_FUN(AddSlider, extui::TreeParent::AddSlider)
P_FUN(AddSliderInt, extui::TreeParent::AddSliderInt)
P_FUN(AddInputScalar, extui::TreeParent::AddInputScalar)
P_FUN(AddInputInt, extui::TreeParent::AddInputInt)
P_FUN(AddColorEdit, extui::TreeParent::AddColorEdit)
P_FUN(AddColorPicker, extui::TreeParent::AddColorPicker)

P_FUN(AddProgressBar, extui::TreeParent::AddProgressBar)

P_FUN(AddCustomDraw, extui::TreeParent::AddCustomDraw)

P_FUN(RemoveChild, extui::TreeParent::RemoveChild)
P_FUN(RemoveAllChildren, extui::TreeParent::RemoveAllChildren)
P_FUN(DetachChild, extui::TreeParent::DetachChild)
P_FUN(AttachChild, extui::TreeParent::AttachChild)
END_CLS()


BEGIN_CLS(extui::WindowBase)
INHERIT(extui::TreeParent)
P_FUN(SetPos, extui::Window::SetPos)
P_FUN(SetSize, extui::Window::SetSize)
P_FUN(SetSizeConstraints, extui::Window::SetSizeConstraints)
P_FUN(SetContentSize, extui::Window::SetContentSize)
P_FUN(SetCollapsed, extui::Window::SetCollapsed)
P_FUN(SetFocus, extui::Window::SetFocus)
P_FUN(SetScroll, extui::Window::SetScroll)
P_FUN(SetBgAlpha, extui::Window::SetBgAlpha)
P_BITMASK(Flags)
P_RO(LastSize)
P_RO(LastPosition)
END_CLS()


BEGIN_CLS(extui::Window)
INHERIT(extui::WindowBase)
P_FUN(AddMainMenu, extui::Window::AddMainMenu)
P(Open)
P(Closeable)
P(Scaling)
P(OnClose)
P(OnResize)
P_RO(MainMenu)
END_CLS()


BEGIN_CLS(extui::Group)
INHERIT(extui::TreeParent)
END_CLS()


BEGIN_CLS(extui::CollapsingHeader)
INHERIT(extui::TreeParent)
P_FUN(SetOpen, extui::CollapsingHeader::SetOpen)
P_BITMASK(Flags)
P_RO(Open)
P(OnExpand)
P(OnCollapse)
END_CLS()


BEGIN_CLS(extui::TabBar)
INHERIT(extui::TreeParent)
P_FUN(AddTabItem, extui::TabBar::AddTabItem)
P_BITMASK(Flags)
END_CLS()


BEGIN_CLS(extui::TabItem)
INHERIT(extui::TreeParent)
P_BITMASK(Flags)
END_CLS()


BEGIN_CLS(extui::Tree)
INHERIT(extui::TreeParent)
P_FUN(SetOpen, extui::Tree::SetOpen)
P_BITMASK(Flags)
P(OnExpand)
P(OnCollapse)
END_CLS()


BEGIN_CLS(extui::ColumnDefinition)
P(Name)
P_BITMASK(Flags)
P(Width)
END_CLS()


BEGIN_CLS(extui::SortSpec)
P(ColumnIndex)
P(Direction)
END_CLS()


BEGIN_CLS(extui::Table)
INHERIT(extui::TreeParent)
P(Columns)
P(MinAutoColumnWidth)
P_BITMASK(Flags)
P(FreezeRows)
P(FreezeCols)
P(InnerWidth)
P(ShowHeader)
P(AngledHeader)
P(OptimizedDraw)
P(ColumnDefs)
P(Sorting)
P(Size)
P(OnSortChanged)
P_FUN(AddRow, extui::Table::AddRow)
P_FUN(AddColumn, extui::Table::AddColumn)
END_CLS()


BEGIN_CLS(extui::TableRow)
INHERIT(extui::TreeParent)
P_BITMASK(Flags)
P(MinHeight)
P_FUN(AddCell, extui::TableRow::AddCell)
END_CLS()


BEGIN_CLS(extui::TableCell)
INHERIT(extui::TreeParent)
END_CLS()


BEGIN_CLS(extui::Tooltip)
INHERIT(extui::WindowBase)
END_CLS()


BEGIN_CLS(extui::Popup)
INHERIT(extui::WindowBase)
P_FUN(Open, extui::Popup::Open)
END_CLS()


BEGIN_CLS(extui::ChildWindow)
INHERIT(extui::WindowBase)
P_BITMASK(ChildFlags)
P(Size)
END_CLS()


BEGIN_CLS(extui::MenuBar)
INHERIT(extui::TreeParent)
END_CLS()


BEGIN_CLS(extui::Menu)
INHERIT(extui::TreeParent)
P_FUN(AddItem, extui::Menu::AddItem)
END_CLS()


BEGIN_CLS(extui::MenuItem)
INHERIT(extui::StyledRenderable)
P(Enabled)
P(Shortcut)
END_CLS()


BEGIN_CLS(extui::Image)
INHERIT(extui::StyledRenderable)
P(ImageData)
P(Border)
P(Tint)
END_CLS()


BEGIN_CLS(extui::Text)
INHERIT(extui::StyledRenderable)
END_CLS()


BEGIN_CLS(extui::TextLink)
INHERIT(extui::StyledRenderable)
END_CLS()


BEGIN_CLS(extui::BulletText)
INHERIT(extui::StyledRenderable)
END_CLS()


BEGIN_CLS(extui::SeparatorText)
INHERIT(extui::StyledRenderable)
END_CLS()


BEGIN_CLS(extui::Spacing)
INHERIT(extui::StyledRenderable)
END_CLS()


BEGIN_CLS(extui::Dummy)
INHERIT(extui::StyledRenderable)
P(Width)
P(Height)
END_CLS()


BEGIN_CLS(extui::NewLine)
INHERIT(extui::StyledRenderable)
END_CLS()


BEGIN_CLS(extui::Separator)
INHERIT(extui::StyledRenderable)
END_CLS()


BEGIN_CLS(extui::Selectable)
INHERIT(extui::StyledRenderable)
P(Size)
P_BITMASK(Flags)
P(Selected)
P(OnDoubleClick)
END_CLS()


BEGIN_CLS(extui::Button)
INHERIT(extui::StyledRenderable)
P(Size)
P_BITMASK(Flags)
END_CLS()


BEGIN_CLS(extui::ImageButton)
INHERIT(extui::StyledRenderable)
P(Image)
P(Background)
P(Tint)
P_BITMASK(Flags)
END_CLS()


BEGIN_CLS(extui::Checkbox)
INHERIT(extui::StyledRenderable)
P(Checked)
P(OnChange)
END_CLS()


BEGIN_CLS(extui::RadioButton)
INHERIT(extui::StyledRenderable)
P(Active)
P(OnChange)
END_CLS()


BEGIN_CLS(extui::InputText)
INHERIT(extui::StyledRenderable)
P_GETTER_SETTER(Text, GetText, SetText)
P(Hint)
P(SizeHint)
P_BITMASK(Flags)
P(OnChange)
END_CLS()


BEGIN_CLS(extui::Combo)
INHERIT(extui::StyledRenderable)
P(Options)
P(SelectedIndex)
P_BITMASK(Flags)
P(OnChange)
END_CLS()


BEGIN_CLS(extui::DragScalar)
INHERIT(extui::StyledRenderable)
P(Value)
P(Min)
P(Max)
P(Speed)
P(Components)
P_BITMASK(Flags)
P(OnChange)
END_CLS()


BEGIN_CLS(extui::DragInt)
INHERIT(extui::StyledRenderable)
P(Value)
P(Min)
P(Max)
P(Speed)
P(Components)
P_BITMASK(Flags)
P(OnChange)
END_CLS()


BEGIN_CLS(extui::SliderScalar)
INHERIT(extui::StyledRenderable)
P(Value)
P(Min)
P(Max)
P(Components)
P_BITMASK(Flags)
P(Vertical)
P(VerticalSize)
P(OnChange)
END_CLS()


BEGIN_CLS(extui::SliderInt)
INHERIT(extui::StyledRenderable)
P(Value)
P(Min)
P(Max)
P(Components)
P_BITMASK(Flags)
P(Vertical)
P(VerticalSize)
P(OnChange)
END_CLS()


BEGIN_CLS(extui::InputScalar)
INHERIT(extui::StyledRenderable)
P(Value)
P(Components)
P(Step)
P_BITMASK(Flags)
P(OnChange)
END_CLS()


BEGIN_CLS(extui::InputInt)
INHERIT(extui::StyledRenderable)
P(Value)
P(Components)
P(Step)
P_BITMASK(Flags)
P(OnChange)
END_CLS()


BEGIN_CLS(extui::ColorEdit)
INHERIT(extui::StyledRenderable)
P(Color)
P_BITMASK(Flags)
P(OnChange)
END_CLS()


BEGIN_CLS(extui::ColorPicker)
INHERIT(extui::StyledRenderable)
P(Color)
P_BITMASK(Flags)
P(OnChange)
END_CLS()


BEGIN_CLS(extui::ProgressBar)
INHERIT(extui::StyledRenderable)
P(Value)
P(Size)
P(Overlay)
END_CLS()


BEGIN_CLS(extui::CustomDraw)
INHERIT(extui::StyledRenderable)
P(Size)
P_FUN(CreateDrawList, extui::CustomDraw::CreateDrawList)
END_CLS()


BEGIN_CLS(extui::DrawList)
P_FUN(MakePersistent, extui::DrawList::MakePersistent)
P_FUN(MakeTransient, extui::DrawList::MakeTransient)
P_FUN(Clear, extui::DrawList::Clear)

P_FUN(SetColor, extui::DrawList::AddSetColor)
P_FUN(SetThickness, extui::DrawList::AddSetThickness)
P_FUN(SetFlags, extui::DrawList::AddSetFlags)
P_FUN(RaiseFlags, extui::DrawList::AddRaiseFlags)
P_FUN(ClearFlags, extui::DrawList::AddClearFlags)
P_FUN(SetFont, extui::DrawList::AddSetFont)

P_FUN(Line, extui::DrawList::AddLine)
P_FUN(LineH, extui::DrawList::AddLineH)
P_FUN(LineV, extui::DrawList::AddLineV)
P_FUN(Rect, extui::DrawList::AddRect)
P_FUN(Quad, extui::DrawList::AddQuad)
P_FUN(Triangle, extui::DrawList::AddTriangle)
P_FUN(Circle, extui::DrawList::AddCircle)
P_FUN(Ngon, extui::DrawList::AddNgon)
P_FUN(Ellipse, extui::DrawList::AddEllipse)
P_FUN(Arc, extui::DrawList::AddArc)
P_FUN(Text, extui::DrawList::AddText)
P_FUN(BezierCubic, extui::DrawList::AddBezierCubic)
P_FUN(BezierQuadratic, extui::DrawList::AddBezierQuadratic)
P_FUN(Polyline, extui::DrawList::AddPolyline)
P_FUN(RectGradient, extui::DrawList::AddRectGradient)
P_FUN(Image, extui::DrawList::AddImage)
P_FUN(ImageQuad, extui::DrawList::AddImageQuad)

P_FUN(PathClear, extui::DrawList::AddPathClear)
P_FUN(PathLineTo, extui::DrawList::AddPathLineTo)
P_FUN(PathArcTo, extui::DrawList::AddPathArcTo)
P_FUN(PathEllipticalArcTo, extui::DrawList::AddPathEllipticalArcTo)
P_FUN(PathBezierCubicCurveTo, extui::DrawList::AddPathBezierCubicCurveTo)
P_FUN(PathBezierQuadraticCurveTo, extui::DrawList::AddPathBezierQuadraticCurveTo)
P_FUN(PathRect, extui::DrawList::AddPathRect)
P_FUN(PathStroke, extui::DrawList::AddPathStroke)
P_FUN(PathFill, extui::DrawList::AddPathFill)

P_FUN(PushClipRect, extui::DrawList::AddPushClipRect)
P_FUN(PopClipRect, extui::DrawList::AddPopClipRect)
END_CLS()
