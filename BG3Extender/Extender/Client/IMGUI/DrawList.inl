BEGIN_NS(extui)

enum class DrawOp : uint8_t
{
	// State mutators
	SetColor,
	SetThickness,
	SetFlags,
	RaiseFlags,
	ClearFlags,
	SetFont,

	// Draw commands
	AddLine,
	AddLineH,
	AddLineV,
	AddRect,

	AddQuad,
	AddTriangle,
	AddCircle,
	AddNgon,
	AddEllipse,
	AddText,
	AddBezierCubic,
	AddBezierQuadratic,
	AddPolyline,
	AddArc,
	AddRectGradient,

	AddImage,
	AddImageQuad,

	// Path building
	PathClear,
	PathLineTo,
	PathArcTo,
	PathEllipticalArcTo,
	PathBezierCubicCurveTo,
	PathBezierQuadraticCurveTo,
	PathRect,
	PathStroke,
	PathFill,

	// Clipping
	PushClipRect,
	PopClipRect
};

struct alignas(4) BaseCommand
{
	DrawOp Op;
	uint8_t Flags;
};

// Commands, their params and variable-length payloads all start on this boundary,
// so params can be read in place from the command buffer
constexpr std::size_t DrawCommandAlignment = alignof(BaseCommand);

constexpr unsigned AlignDrawCommandSize(std::size_t size)
{
	return (unsigned)((size + DrawCommandAlignment - 1) & ~(DrawCommandAlignment - 1));
}

template <class T>
constexpr unsigned DrawCommandSize = AlignDrawCommandSize(sizeof(BaseCommand) + sizeof(T));

struct SetColorCommandParams
{
	ImU32 Color;
};

struct SetThicknessCommandParams
{
	float Thickness;
};

struct SetFlagsCommandParams
{
	ImDrawFlags Flags;
};

struct RaiseFlagsCommandParams
{
	ImDrawFlags Flags;
};

struct ClearFlagsCommandParams
{
	ImDrawFlags Flags;
};

struct SetFontCommandParams
{
	uint32_t Font;
	float Size;
};

struct AddLineCommandParams
{
	ImVec2 A;
	ImVec2 B;
};

struct AddLineHCommandParams
{
	float MinX;
	float MaxX;
	float Y;
};

struct AddLineVCommandParams
{
	float X;
	float MinY;
	float MaxY;
};

struct AddRectCommandParams
{
	ImVec2 Min;
	ImVec2 Max;
	float Rounding;
};

struct AddQuadCommandParams
{
	ImVec2 P1, P2, P3, P4;
};

struct AddTriangleCommandParams
{
	ImVec2 P1, P2, P3;
};

struct AddCircleCommandParams
{
	ImVec2 Center;
	float Radius;
	int32_t Segments;
};

struct AddNgonCommandParams
{
	ImVec2 Center;
	float Radius;
	int32_t Segments;
};

struct AddEllipseCommandParams
{
	ImVec2 Center;
	ImVec2 Radius;
	float Rotation;
	int32_t Segments;
};

struct AddArcCommandParams
{
	ImVec2 Center;
	float Radius;
	float MinAngle;
	float MaxAngle;
	int32_t Segments;
};

struct AddTextCommandParams
{
	ImVec2 Position;
	uint32_t Length;
	float WrapWidth;
};

struct AddBezierCubicCommandParams
{
	ImVec2 P1, P2, P3, P4;
	int32_t Segments;
};

struct AddBezierQuadraticCommandParams
{
	ImVec2 P1, P2, P3;
	int32_t Segments;
};

struct AddPolylineCommandParams
{
	uint32_t Points;
};

struct AddRectGradientCommandParams
{
	ImVec2 Min;
	ImVec2 Max;
	ImU32 TopLeft, TopRight, BottomRight, BottomLeft;
};

struct AddImageCommandParams
{
	ImVec2 PositionMin, PositionMax;
	std::optional<ImVec2> UVMin, UVMax;
	uint32_t TextureIndex;
	float Rounding;
};

struct AddImageQuadCommandParams
{
	ImVec2 P1, P2, P3, P4;
	std::optional<ImVec2> UV1, UV2, UV3, UV4;
	uint32_t TextureIndex;
};

struct PathLineToCommandParams
{
	ImVec2 Position;
};

using PathArcToCommandParams = AddArcCommandParams;

struct PathEllipticalArcToCommandParams
{
	ImVec2 Center;
	ImVec2 Radius;
	float Rotation;
	float MinAngle;
	float MaxAngle;
	int32_t Segments;
};

struct PathBezierCubicCurveToCommandParams
{
	ImVec2 P2, P3, P4;
	int32_t Segments;
};

struct PathBezierQuadraticCurveToCommandParams
{
	ImVec2 P2, P3;
	int32_t Segments;
};

struct PathRectCommandParams
{
	ImVec2 Min;
	ImVec2 Max;
	float Rounding;
};

struct PushClipRectCommandParams
{
	ImVec2 Min;
	ImVec2 Max;
};

#define OP_EXEC(op) case DrawOp::op: \
	op(*cmd, pos, *reinterpret_cast<op##CommandParams const*>(p + pos + sizeof(BaseCommand))); \
	pos += DrawCommandSize<op##CommandParams>; \
	break;

// Commands that have no params, only a BaseCommand header
#define OP_EXEC_NOARGS(op) case DrawOp::op: \
	op(*cmd); \
	pos += sizeof(BaseCommand); \
	break;

#define OP_HANDLER(op) inline void op(BaseCommand const& cmd, unsigned& pos, op##CommandParams const& params)
#define OP_HANDLER_NOARGS(op) inline void op(BaseCommand const& cmd)

class DrawExecutor
{
public:
	DrawExecutor(DrawListData& data, float scale, ImRect bbox, ImDrawList* drawList, IMGUIManager* manager)
		: data_(data), scale_(scale), bbox_(bbox), drawList_(drawList), manager_(manager)
	{
		thickness_ = 1.0f * scale_;
	}

	inline ImVec2 ScaledOffset(ImVec2 off) const
	{
		return ImVec2(
			off.x * scale_ + bbox_.Min.x,
			off.y * scale_ + bbox_.Min.y
		);
	}

	inline float ScaledOffsetX(float off) const
	{
		return off * scale_ + bbox_.Min.x;
	}

	inline float ScaledOffsetY(float off) const
	{
		return off * scale_ + bbox_.Min.y;
	}

	inline ImVec2 ScaledSize(ImVec2 off) const
	{
		return ImVec2(
			off.x * scale_,
			off.y * scale_
		);
	}

	inline float ScaledSize(float off) const
	{
		return off * scale_;
	}

	OP_HANDLER(SetColor)
	{
		color_ = params.Color;
	}

	OP_HANDLER(SetThickness)
	{
		thickness_ = ScaledSize(params.Thickness);
	}

	OP_HANDLER(SetFlags)
	{
		flags_ = params.Flags;
	}

	OP_HANDLER(RaiseFlags)
	{
		flags_ |= params.Flags;
	}

	OP_HANDLER(ClearFlags)
	{
		flags_ &= ~params.Flags;
	}

	OP_HANDLER(SetFont)
	{
		auto const& font = data_.Fonts[params.Font];
		auto fontData = manager_->GetFont(font);
		if (fontData && fontData->Font) {
			font_ = fontData->Font;
			fontSize_ = ScaledSize(params.Size);
		} else {
			font_ = nullptr;
			fontSize_ = .0f;
		}
	}

	OP_HANDLER(AddLine)
	{
		drawList_->AddLine(ScaledOffset(params.A), ScaledOffset(params.B), color_, thickness_, flags_);
	}

	OP_HANDLER(AddLineH)
	{
		drawList_->AddLineH(ScaledOffsetX(params.MinX), ScaledOffsetX(params.MaxX), ScaledOffsetY(params.Y), color_, thickness_, flags_);
	}

	OP_HANDLER(AddLineV)
	{
		drawList_->AddLineV(ScaledOffsetX(params.X), ScaledOffsetY(params.MinY), ScaledOffsetY(params.MaxY), color_, thickness_, flags_);
	}

	OP_HANDLER(AddRect)
	{
		if (cmd.Flags == 1) {
			drawList_->AddRectFilled(ScaledOffset(params.Min), ScaledOffset(params.Max), color_, ScaledSize(params.Rounding), flags_);
		} else {
			drawList_->AddRect(ScaledOffset(params.Min), ScaledOffset(params.Max), color_, ScaledSize(params.Rounding), thickness_, flags_);
		}
	}

	OP_HANDLER(AddQuad)
	{
		if (cmd.Flags == 1) {
			drawList_->AddQuadFilled(ScaledOffset(params.P1), ScaledOffset(params.P2), ScaledOffset(params.P3), ScaledOffset(params.P4), color_);
		} else {
			drawList_->AddQuad(ScaledOffset(params.P1), ScaledOffset(params.P2), ScaledOffset(params.P3), ScaledOffset(params.P4), color_, thickness_, flags_);
		}
	}

	OP_HANDLER(AddTriangle)
	{
		if (cmd.Flags == 1) {
			drawList_->AddTriangleFilled(ScaledOffset(params.P1), ScaledOffset(params.P2), ScaledOffset(params.P3), color_);
		} else {
			drawList_->AddTriangle(ScaledOffset(params.P1), ScaledOffset(params.P2), ScaledOffset(params.P3), color_, thickness_, flags_);
		}
	}

	OP_HANDLER(AddCircle)
	{
		if (cmd.Flags == 1) {
			drawList_->AddCircleFilled(ScaledOffset(params.Center), ScaledSize(params.Radius), color_, params.Segments);
		} else {
			drawList_->AddCircle(ScaledOffset(params.Center), ScaledSize(params.Radius), color_, params.Segments, thickness_, flags_);
		}
	}

	OP_HANDLER(AddNgon)
	{
		if (cmd.Flags == 1) {
			drawList_->AddNgonFilled(ScaledOffset(params.Center), ScaledSize(params.Radius), color_, params.Segments);
		} else {
			drawList_->AddNgon(ScaledOffset(params.Center), ScaledSize(params.Radius), color_, params.Segments, thickness_, flags_);
		}
	}

	OP_HANDLER(AddEllipse)
	{
		if (cmd.Flags == 1) {
			drawList_->AddEllipseFilled(ScaledOffset(params.Center), ScaledSize(params.Radius), color_, params.Rotation, params.Segments);
		} else {
			drawList_->AddEllipse(ScaledOffset(params.Center), ScaledSize(params.Radius), color_, params.Rotation, params.Segments, thickness_, flags_);
		}
	}

	OP_HANDLER(AddArc)
	{
		auto& path = drawList_->_Path;
		auto start = path.Size;
		auto center = ScaledOffset(params.Center);

		// Filled arcs are drawn as pie slices
		if (cmd.Flags == 1) {
			path.push_back(center);
		}

		drawList_->PathArcTo(center, ScaledSize(params.Radius), params.MinAngle, params.MaxAngle, params.Segments);
		DrawPathFrom(start, cmd.Flags == 1);
	}

	OP_HANDLER(AddText)
	{
		char const* text = reinterpret_cast<char const*>(&params + 1);
		pos += AlignDrawCommandSize(params.Length);

		// null font = use font inherited from window
		drawList_->AddText(font_, fontSize_, ScaledOffset(params.Position), color_, text, text + params.Length,
			ScaledSize(params.WrapWidth));
	}

	OP_HANDLER(AddBezierCubic)
	{
		drawList_->AddBezierCubic(ScaledOffset(params.P1), ScaledOffset(params.P2), ScaledOffset(params.P3), ScaledOffset(params.P4), color_, thickness_, params.Segments, flags_);
	}

	OP_HANDLER(AddBezierQuadratic)
	{
		drawList_->AddBezierQuadratic(ScaledOffset(params.P1), ScaledOffset(params.P2), ScaledOffset(params.P3), color_, thickness_, params.Segments, flags_);
	}

	OP_HANDLER(AddImage)
	{
		auto& tex = data_.Textures[params.TextureIndex];
		if (tex.IsValid()) {
			auto texture = tex.PrepareRender();
			if (texture) {
				if (params.Rounding > .0f) {
					drawList_->AddImageRounded(texture, 
						ScaledOffset(params.PositionMin), ScaledOffset(params.PositionMax),
						params.UVMin.value_or(ToImVec(tex.UV0)), params.UVMax.value_or(ToImVec(tex.UV1)),
						color_, ScaledSize(params.Rounding), flags_);
				} else {
					drawList_->AddImage(texture,
						ScaledOffset(params.PositionMin), ScaledOffset(params.PositionMax),
						params.UVMin.value_or(ToImVec(tex.UV0)), params.UVMax.value_or(ToImVec(tex.UV1)),
						color_);
				}
			}
		}
	}

	OP_HANDLER(AddImageQuad)
	{
		auto& tex = data_.Textures[params.TextureIndex];
		if (tex.IsValid()) {
			auto texture = tex.PrepareRender();
			if (texture) {
				auto uv0 = ToImVec(tex.UV0);
				auto uv1 = ToImVec(tex.UV1);
				drawList_->AddImageQuad(texture,
					ScaledOffset(params.P1), ScaledOffset(params.P2), ScaledOffset(params.P3), ScaledOffset(params.P4),
					params.UV1.value_or(uv0), params.UV2.value_or(ImVec2(uv1.x, uv0.y)),
					params.UV3.value_or(uv1), params.UV4.value_or(ImVec2(uv0.x, uv1.y)),
					color_);
			}
		}
	}

	OP_HANDLER(AddPolyline)
	{
		ImVec2 const* points = reinterpret_cast<ImVec2 const*>(&params + 1);
		pos += AlignDrawCommandSize(params.Points * sizeof(ImVec2));

		// Write the path buffer directly to avoid allocating a temporary vector
		auto& path = drawList_->_Path;
		auto start = path.Size;
		path.reserve(start + (int)params.Points);
		for (uint32_t i = 0; i < params.Points; i++) {
			path.push_back(ScaledOffset(points[i]));
		}

		DrawPathFrom(start, cmd.Flags == 1);
	}

	OP_HANDLER(AddRectGradient)
	{
		drawList_->AddRectFilledMultiColor(ScaledOffset(params.Min), ScaledOffset(params.Max),
			params.TopLeft, params.TopRight, params.BottomRight, params.BottomLeft);
	}

	OP_HANDLER_NOARGS(PathClear)
	{
		drawList_->PathClear();
	}

	OP_HANDLER(PathLineTo)
	{
		drawList_->PathLineTo(ScaledOffset(params.Position));
	}

	OP_HANDLER(PathArcTo)
	{
		drawList_->PathArcTo(ScaledOffset(params.Center), ScaledSize(params.Radius), params.MinAngle, params.MaxAngle, params.Segments);
	}

	OP_HANDLER(PathEllipticalArcTo)
	{
		drawList_->PathEllipticalArcTo(ScaledOffset(params.Center), ScaledSize(params.Radius), params.Rotation,
			params.MinAngle, params.MaxAngle, params.Segments);
	}

	OP_HANDLER(PathBezierCubicCurveTo)
	{
		// Curves continue from the last point of the path
		if (drawList_->_Path.Size > 0) {
			drawList_->PathBezierCubicCurveTo(ScaledOffset(params.P2), ScaledOffset(params.P3), ScaledOffset(params.P4), params.Segments);
		}
	}

	OP_HANDLER(PathBezierQuadraticCurveTo)
	{
		if (drawList_->_Path.Size > 0) {
			drawList_->PathBezierQuadraticCurveTo(ScaledOffset(params.P2), ScaledOffset(params.P3), params.Segments);
		}
	}

	OP_HANDLER(PathRect)
	{
		drawList_->PathRect(ScaledOffset(params.Min), ScaledOffset(params.Max), ScaledSize(params.Rounding), flags_);
	}

	OP_HANDLER_NOARGS(PathStroke)
	{
		DrawPathFrom(0, false);
	}

	OP_HANDLER_NOARGS(PathFill)
	{
		DrawPathFrom(0, true);
	}

	OP_HANDLER(PushClipRect)
	{
		drawList_->PushClipRect(ScaledOffset(params.Min), ScaledOffset(params.Max), true);
		clipRectDepth_++;
	}

	OP_HANDLER_NOARGS(PopClipRect)
	{
		// Ignore unbalanced pops, so scripts can't pop the clip rect of the widget itself
		if (clipRectDepth_ > 0) {
			drawList_->PopClipRect();
			clipRectDepth_--;
		}
	}

	// Strokes or fills the path points from index 'start' onwards, then removes them from the path
	void DrawPathFrom(int start, bool filled)
	{
		auto& path = drawList_->_Path;
		auto points = path.Data + start;
		auto count = path.Size - start;

		if (filled) {
			FillPolygon(points, count);
		} else {
			drawList_->AddPolyline(points, count, color_, thickness_, flags_);
		}

		path.resize(start);
	}

	// Fills a simple (non self-intersecting) polygon.
	// ImGui fills need clockwise winding for correct triangulation and anti-aliasing,
	// so the winding is fixed up here, and the cheaper convex fill is used when possible.
	void FillPolygon(ImVec2* points, int count)
	{
		if (count < 3) return;

		float area{ 0.0f };
		bool turnsLeft{ false }, turnsRight{ false };
		for (int i = 0; i < count; i++) {
			auto const& a = points[i];
			auto const& b = points[(i + 1) % count];
			auto const& c = points[(i + 2) % count];
			area += a.x * b.y - b.x * a.y;

			auto turn = (b.x - a.x) * (c.y - b.y) - (c.x - b.x) * (b.y - a.y);
			if (turn > 0.0f) {
				turnsRight = true;
			} else if (turn < 0.0f) {
				turnsLeft = true;
			}
		}

		// Positive area means clockwise winding in screen space (Y axis pointing down)
		if (area < 0.0f) {
			std::reverse(points, points + count);
		}

		if (turnsLeft && turnsRight) {
			drawList_->AddConcavePolyFilled(points, count, color_);
		} else {
			drawList_->AddConvexPolyFilled(points, count, color_, flags_);
		}
	}

	void Execute()
	{
		ExecuteCommands();

		// Don't leak state into the rest of the window; ImGui expects the path to be empty when it starts drawing one
		while (clipRectDepth_ > 0) {
			drawList_->PopClipRect();
			clipRectDepth_--;
		}

		drawList_->PathClear();
	}

	void ExecuteCommands()
	{
		unsigned pos{ 0 };
		auto size = data_.Buf.size();
		auto p = data_.Buf.data();

		while (pos < size) {
			auto cmd = reinterpret_cast<BaseCommand const*>(p + pos);

			switch (cmd->Op) {
				OP_EXEC(SetColor)
				OP_EXEC(SetThickness)
				OP_EXEC(SetFlags)
				OP_EXEC(RaiseFlags)
				OP_EXEC(ClearFlags)
				OP_EXEC(SetFont)

				OP_EXEC(AddLine)
				OP_EXEC(AddLineH)
				OP_EXEC(AddLineV)
				OP_EXEC(AddRect)
				OP_EXEC(AddQuad)
				OP_EXEC(AddTriangle)
				OP_EXEC(AddCircle)
				OP_EXEC(AddNgon)
				OP_EXEC(AddEllipse)
				OP_EXEC(AddText)
				OP_EXEC(AddBezierCubic)
				OP_EXEC(AddBezierQuadratic)
				OP_EXEC(AddPolyline)
				OP_EXEC(AddArc)
				OP_EXEC(AddRectGradient)
				OP_EXEC(AddImage)
				OP_EXEC(AddImageQuad)

				OP_EXEC_NOARGS(PathClear)
				OP_EXEC(PathLineTo)
				OP_EXEC(PathArcTo)
				OP_EXEC(PathEllipticalArcTo)
				OP_EXEC(PathBezierCubicCurveTo)
				OP_EXEC(PathBezierQuadraticCurveTo)
				OP_EXEC(PathRect)
				OP_EXEC_NOARGS(PathStroke)
				OP_EXEC_NOARGS(PathFill)

				OP_EXEC(PushClipRect)
				OP_EXEC_NOARGS(PopClipRect)

				default:
					ERR("Unhandled draw list command: %d", (unsigned)cmd->Op);
					return;
			}
		}
	}

private:
	DrawListData& data_;
	ImDrawList* drawList_;
	IMGUIManager* manager_;

	ImU32 color_{ 0xffffffffu };
	float thickness_{ 1.0f };
	ImDrawFlags flags_{ 0 };
	float scale_;
	ImRect bbox_;
	ImFont* font_{ nullptr };
	float fontSize_{ .0f };
	unsigned clipRectDepth_{ 0 };
};

#undef OP_EXEC
#undef OP_EXEC_NOARGS
#undef OP_HANDLER
#undef OP_HANDLER_NOARGS

DrawList::DrawList(DrawListManager& manager, DrawListHandle handle)
	: manager_(manager), handle_(handle)
{}


template <class T>
void DrawList::AddCommand(DrawOp op, T&& cmd, uint8_t flags)
{
	using Params = std::decay_t<T>;
	static_assert(alignof(Params) <= DrawCommandAlignment, "Command params must not need stricter alignment than BaseCommand");
	static_assert(std::is_trivially_copyable_v<Params>, "Command params are moved around as raw bytes");

	auto pos = data_.Buf.size();
	data_.Buf.resize(pos + DrawCommandSize<Params>);
	*reinterpret_cast<BaseCommand*>(data_.Buf.data() + pos) = BaseCommand{
		.Op = op,
		.Flags = flags
	};
	*reinterpret_cast<Params*>(data_.Buf.data() + pos + sizeof(BaseCommand)) = std::forward<T>(cmd);
}

void DrawList::AddEmptyCommand(DrawOp op)
{
	auto pos = data_.Buf.size();
	data_.Buf.resize(pos + sizeof(BaseCommand));
	*reinterpret_cast<BaseCommand*>(data_.Buf.data() + pos) = BaseCommand{
		.Op = op,
		.Flags = 0
	};
}

// Appends variable-length data after the params of the last command, padded so the next command stays aligned
void DrawList::AddPayload(void const* data, std::size_t size)
{
	auto pos = data_.Buf.size();
	data_.Buf.resize(pos + AlignDrawCommandSize(size));
	if (size > 0) {
		std::memcpy(data_.Buf.data() + pos, data, size);
	}
}

bool DrawList::IsInUse() const
{
	return persistent_ || refCount_ > 0;
}

void DrawList::IncRef()
{
	refCount_++;
}

void DrawList::DecRef()
{
	se_assert(refCount_ > 0);
	if (refCount_.fetch_sub(1) == 1 && !persistent_) {
		manager_.MarkForRelease(handle_);
	}
}

void DrawList::MakePersistent()
{
	persistent_ = true;
}

void DrawList::MakeTransient()
{
	persistent_ = false;
}

void DrawList::Clear()
{
	data_.Buf.clear();
	data_.Fonts.clear();
	data_.Textures.clear();
}

void DrawList::AddSetColor(glm::vec4 color)
{
	AddCommand(DrawOp::SetColor, SetColorCommandParams{
		.Color = ImGui::ColorConvertFloat4ToU32(ToImVec(color))
	});
}

void DrawList::AddSetThickness(float thickness)
{
	AddCommand(DrawOp::SetThickness, SetThicknessCommandParams{
		.Thickness = thickness
	});
}

void DrawList::AddSetFlags(GuiDrawFlags flags)
{
	AddCommand(DrawOp::SetFlags, SetFlagsCommandParams{
		.Flags = (ImDrawFlags)flags
	});
}

void DrawList::AddRaiseFlags(GuiDrawFlags flags)
{
	AddCommand(DrawOp::RaiseFlags, RaiseFlagsCommandParams{
		.Flags = (ImDrawFlags)flags
	});
}

void DrawList::AddClearFlags(GuiDrawFlags flags)
{
	AddCommand(DrawOp::ClearFlags, ClearFlagsCommandParams{
		.Flags = (ImDrawFlags)flags
	});
}

void DrawList::AddSetFont(FixedString const& font, float size)
{
	AddCommand(DrawOp::SetFont, SetFontCommandParams{
		.Font = data_.Fonts.size(),
		.Size = size
	});
	data_.Fonts.push_back(font);
}

void DrawList::AddLine(glm::vec2 a, glm::vec2 b)
{
	AddCommand(DrawOp::AddLine, AddLineCommandParams{
		.A = ToImVec(a),
		.B = ToImVec(b),
	});
}

void DrawList::AddLineH(float xmin, float xmax, float y)
{
	AddCommand(DrawOp::AddLineH, AddLineHCommandParams{
		.MinX = xmin,
		.MaxX = xmax,
		.Y = y
	});
}

void DrawList::AddLineV(float x, float ymin, float ymax)
{
	AddCommand(DrawOp::AddLineV, AddLineVCommandParams{
		.X = x,
		.MinY = ymin,
		.MaxY = ymax
	});
}

void DrawList::AddRect(glm::vec2 topLeft, glm::vec2 bottomRight, std::optional<bool> filled, std::optional<float> rounding)
{
	AddCommand(DrawOp::AddRect, AddRectCommandParams{
		.Min = ToImVec(topLeft),
		.Max = ToImVec(bottomRight),
		.Rounding = rounding.value_or(.0f)
	}, filled.value_or(false) ? 1 : 0);
}

void DrawList::AddQuad(glm::vec2 a, glm::vec2 b, glm::vec2 c, glm::vec2 d, std::optional<bool> filled)
{
	AddCommand(DrawOp::AddQuad, AddQuadCommandParams{
		.P1 = ToImVec(a),
		.P2 = ToImVec(b),
		.P3 = ToImVec(c),
		.P4 = ToImVec(d),
	}, filled.value_or(false) ? 1 : 0);
}

void DrawList::AddTriangle(glm::vec2 a, glm::vec2 b, glm::vec2 c, std::optional<bool> filled)
{
	AddCommand(DrawOp::AddTriangle, AddTriangleCommandParams{
		.P1 = ToImVec(a),
		.P2 = ToImVec(b),
		.P3 = ToImVec(c),
	}, filled.value_or(false) ? 1 : 0);
}

void DrawList::AddCircle(glm::vec2 center, float radius, std::optional<int32_t> segments, std::optional<bool> filled)
{
	AddCommand(DrawOp::AddCircle, AddCircleCommandParams{
		.Center = ToImVec(center),
		.Radius = radius,
		.Segments = segments.value_or(0),
	}, filled.value_or(false) ? 1 : 0);
}

void DrawList::AddNgon(glm::vec2 center, float radius, int32_t segments, std::optional<bool> filled)
{
	AddCommand(DrawOp::AddNgon, AddNgonCommandParams{
		.Center = ToImVec(center),
		.Radius = radius,
		.Segments = segments,
	}, filled.value_or(false) ? 1 : 0);
}

void DrawList::AddEllipse(glm::vec2 center, glm::vec2 radius, float rotation, std::optional<int32_t> segments, std::optional<bool> filled)
{
	AddCommand(DrawOp::AddEllipse, AddEllipseCommandParams{
		.Center = ToImVec(center),
		.Radius = ToImVec(radius),
		.Rotation = rotation,
		.Segments = segments.value_or(0),
	}, filled.value_or(false) ? 1 : 0);
}

void DrawList::AddArc(glm::vec2 center, float radius, float minAngle, float maxAngle, std::optional<int32_t> segments, std::optional<bool> filled)
{
	AddCommand(DrawOp::AddArc, AddArcCommandParams{
		.Center = ToImVec(center),
		.Radius = radius,
		.MinAngle = minAngle,
		.MaxAngle = maxAngle,
		.Segments = segments.value_or(0),
	}, filled.value_or(false) ? 1 : 0);
}

void DrawList::AddText(glm::vec2 position, StringView text, std::optional<float> wrapWidth)
{
	AddCommand(DrawOp::AddText, AddTextCommandParams{
		.Position = ToImVec(position),
		.Length = (uint32_t)text.size(),
		.WrapWidth = std::max(wrapWidth.value_or(0.0f), 0.0f)
	});
	AddPayload(text.data(), text.size());
}

void DrawList::AddBezierCubic(glm::vec2 p1, glm::vec2 p2, glm::vec2 p3, glm::vec2 p4, std::optional<int32_t> segments)
{
	AddCommand(DrawOp::AddBezierCubic, AddBezierCubicCommandParams{
		.P1 = ToImVec(p1),
		.P2 = ToImVec(p2),
		.P3 = ToImVec(p3),
		.P4 = ToImVec(p4),
		.Segments = segments.value_or(0),
	});
}

void DrawList::AddBezierQuadratic(glm::vec2 p1, glm::vec2 p2, glm::vec2 p3, std::optional<int32_t> segments)
{
	AddCommand(DrawOp::AddBezierQuadratic, AddBezierQuadraticCommandParams{
		.P1 = ToImVec(p1),
		.P2 = ToImVec(p2),
		.P3 = ToImVec(p3),
		.Segments = segments.value_or(0),
	});
}

void DrawList::AddPolyline(Array<glm::vec2> points, std::optional<bool> filled)
{
	static_assert(sizeof(glm::vec2) == sizeof(ImVec2));

	AddCommand(DrawOp::AddPolyline, AddPolylineCommandParams{
		.Points = (uint32_t)points.size()
	}, filled.value_or(false) ? 1 : 0);
	AddPayload(points.data(), points.size() * sizeof(glm::vec2));
}

void DrawList::AddRectGradient(glm::vec2 topLeft, glm::vec2 bottomRight, glm::vec4 colorTopLeft, glm::vec4 colorTopRight, glm::vec4 colorBottomRight, glm::vec4 colorBottomLeft)
{
	AddCommand(DrawOp::AddRectGradient, AddRectGradientCommandParams{
		.Min = ToImVec(topLeft),
		.Max = ToImVec(bottomRight),
		.TopLeft = ImGui::ColorConvertFloat4ToU32(ToImVec(colorTopLeft)),
		.TopRight = ImGui::ColorConvertFloat4ToU32(ToImVec(colorTopRight)),
		.BottomRight = ImGui::ColorConvertFloat4ToU32(ToImVec(colorBottomRight)),
		.BottomLeft = ImGui::ColorConvertFloat4ToU32(ToImVec(colorBottomLeft)),
	});
}

void DrawList::AddImage(FixedString const& textureRef, glm::vec2 posMin, glm::vec2 posMax, std::optional<glm::vec2> uvMin, std::optional<glm::vec2> uvMax, std::optional<float> rounding)
{
	AddCommand(DrawOp::AddImage, AddImageCommandParams{
		.PositionMin = ToImVec(posMin),
		.PositionMax = ToImVec(posMax),
		.UVMin = ToImVecOpt(uvMin),
		.UVMax = ToImVecOpt(uvMax),
		.TextureIndex = (uint32_t)data_.Textures.size(),
		.Rounding = rounding.value_or(.0f),
	});
	data_.Textures.push_back(ImageReference());
	data_.Textures[data_.Textures.size() - 1].Bind(textureRef);
}

void DrawList::AddImageQuad(FixedString const& textureRef, glm::vec2 p1, glm::vec2 p2, glm::vec2 p3, glm::vec2 p4,
	std::optional<glm::vec2> uv1, std::optional<glm::vec2> uv2, std::optional<glm::vec2> uv3, std::optional<glm::vec2> uv4)
{
	AddCommand(DrawOp::AddImageQuad, AddImageQuadCommandParams{
		.P1 = ToImVec(p1),
		.P2 = ToImVec(p2),
		.P3 = ToImVec(p3),
		.P4 = ToImVec(p4),
		.UV1 = ToImVecOpt(uv1),
		.UV2 = ToImVecOpt(uv2),
		.UV3 = ToImVecOpt(uv3),
		.UV4 = ToImVecOpt(uv4),
		.TextureIndex = (uint32_t)data_.Textures.size(),
	});
	data_.Textures.push_back(ImageReference());
	data_.Textures[data_.Textures.size() - 1].Bind(textureRef);
}

void DrawList::AddPathClear()
{
	AddEmptyCommand(DrawOp::PathClear);
}

void DrawList::AddPathLineTo(glm::vec2 position)
{
	AddCommand(DrawOp::PathLineTo, PathLineToCommandParams{
		.Position = ToImVec(position)
	});
}

void DrawList::AddPathArcTo(glm::vec2 center, float radius, float minAngle, float maxAngle, std::optional<int32_t> segments)
{
	AddCommand(DrawOp::PathArcTo, PathArcToCommandParams{
		.Center = ToImVec(center),
		.Radius = radius,
		.MinAngle = minAngle,
		.MaxAngle = maxAngle,
		.Segments = segments.value_or(0),
	});
}

void DrawList::AddPathEllipticalArcTo(glm::vec2 center, glm::vec2 radius, float rotation, float minAngle, float maxAngle, std::optional<int32_t> segments)
{
	AddCommand(DrawOp::PathEllipticalArcTo, PathEllipticalArcToCommandParams{
		.Center = ToImVec(center),
		.Radius = ToImVec(radius),
		.Rotation = rotation,
		.MinAngle = minAngle,
		.MaxAngle = maxAngle,
		.Segments = segments.value_or(0),
	});
}

void DrawList::AddPathBezierCubicCurveTo(glm::vec2 p2, glm::vec2 p3, glm::vec2 p4, std::optional<int32_t> segments)
{
	AddCommand(DrawOp::PathBezierCubicCurveTo, PathBezierCubicCurveToCommandParams{
		.P2 = ToImVec(p2),
		.P3 = ToImVec(p3),
		.P4 = ToImVec(p4),
		.Segments = segments.value_or(0),
	});
}

void DrawList::AddPathBezierQuadraticCurveTo(glm::vec2 p2, glm::vec2 p3, std::optional<int32_t> segments)
{
	AddCommand(DrawOp::PathBezierQuadraticCurveTo, PathBezierQuadraticCurveToCommandParams{
		.P2 = ToImVec(p2),
		.P3 = ToImVec(p3),
		.Segments = segments.value_or(0),
	});
}

void DrawList::AddPathRect(glm::vec2 topLeft, glm::vec2 bottomRight, std::optional<float> rounding)
{
	AddCommand(DrawOp::PathRect, PathRectCommandParams{
		.Min = ToImVec(topLeft),
		.Max = ToImVec(bottomRight),
		.Rounding = rounding.value_or(.0f)
	});
}

void DrawList::AddPathStroke()
{
	AddEmptyCommand(DrawOp::PathStroke);
}

void DrawList::AddPathFill()
{
	AddEmptyCommand(DrawOp::PathFill);
}

void DrawList::AddPushClipRect(glm::vec2 topLeft, glm::vec2 bottomRight)
{
	AddCommand(DrawOp::PushClipRect, PushClipRectCommandParams{
		.Min = ToImVec(topLeft),
		.Max = ToImVec(bottomRight)
	});
}

void DrawList::AddPopClipRect()
{
	AddEmptyCommand(DrawOp::PopClipRect);
}

void DrawList::Execute(ImDrawList* drawList, IMGUIManager* manager, float scale, ImRect bbox)
{
	DrawExecutor executor(data_, scale, bbox, drawList, manager);
	executor.Execute();
}


DrawListRef DrawListManager::Create()
{
	DrawListHandle handle;
	auto item = pool_.Add(handle);
	*item = GameAlloc<DrawList>(*this, handle);
	return DrawListRef(*item);
}

void DrawListManager::Update()
{
	for (auto handle : markedForRelease_) {
		auto drawList = pool_.Find(handle);
		if (drawList && !(*drawList)->IsInUse()) {
			GameDelete(*drawList);
			pool_.Free(handle);
		}
	}

	markedForRelease_.clear();
}

void DrawListManager::MarkForRelease(DrawListHandle handle)
{
	markedForRelease_.push_back(handle);
}

END_NS()
