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

	AddImage
};

struct alignas(4) BaseCommand
{
	DrawOp Op;
	uint8_t Flags;
};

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

struct AddTextCommandParams
{
	ImVec2 Position;
	uint32_t Length;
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

struct AddImageCommandParams
{
	ImVec2 PositionMin, PositionMax;
	std::optional<ImVec2> UVMin, UVMax;
	uint32_t TextureIndex;
	float Rounding;
};

#define OP_EXEC(op) case DrawOp::op: \
	op(*cmd, pos, *reinterpret_cast<op##CommandParams const*>(p + pos + sizeof(BaseCommand))); \
	pos += sizeof(BaseCommand) + sizeof(op##CommandParams); \
	break;

#define OP_HANDLER(op) inline void op(BaseCommand const& cmd, unsigned& pos, op##CommandParams const& params)

class DrawExecutor
{
public:
	DrawExecutor(DrawListData& data, float scale, ImRect bbox, ImDrawList* drawList, IMGUIManager* manager)
		: data_(data), scale_(scale), bbox_(bbox), drawList_(drawList), manager_(manager)
	{
		thickness_ = 1.0f * scale_;
	}

	inline ImVec2 ScaledOffset(ImVec2 off)
	{
		return ImVec2(
			off.x * scale_ + bbox_.Min.x,
			off.y * scale_ + bbox_.Min.y
		);
	}

	inline float ScaledOffsetX(float off)
	{
		return off * scale_ + bbox_.Min.x;
	}

	inline float ScaledOffsetY(float off)
	{
		return off * scale_ + bbox_.Min.y;
	}

	inline ImVec2 ScaledSize(ImVec2 off)
	{
		return ImVec2(
			off.x * scale_,
			off.y * scale_
		);
	}

	inline float ScaledSize(float off)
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

	OP_HANDLER(AddText)
	{
		char const* text = reinterpret_cast<char const*>(&params + 1);
		pos += params.Length;

		if (font_) {
			drawList_->AddText(font_, fontSize_, ScaledOffset(params.Position), color_, text, text + params.Length);
		} else {
			drawList_->AddText(ScaledOffset(params.Position), color_, text, text + params.Length);
		}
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

	OP_HANDLER(AddPolyline)
	{
		ImVec2 const* points = reinterpret_cast<ImVec2 const*>(&params + 1);
		pos += params.Points * sizeof(ImVec2);

		drawList_->AddPolyline(points, (int32_t)params.Points, color_,thickness_, flags_);
	}

	void Execute()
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
				OP_EXEC(AddImage)
				OP_EXEC(AddPolyline)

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
};

#undef OP_EXEC
#undef OP_HANDLER

DrawList::DrawList(DrawListManager& manager)
	: manager_(manager)
{}


template <class T>
void DrawList::AddCommand(DrawOp op, T&& cmd, uint8_t flags)
{
	auto pos = data_.Buf.size();
	data_.Buf.resize(pos + sizeof(BaseCommand) + sizeof(T));
	*reinterpret_cast<BaseCommand*>(data_.Buf.data() + pos) = BaseCommand{
		.Op = op,
		.Flags = flags
	};
	*reinterpret_cast<T*>(data_.Buf.data() + pos + sizeof(BaseCommand)) = std::move(cmd);
}

void DrawList::IncRef()
{
	// FIXMEse_assert(persistent_ || refCount_ > 0);
	refCount_++;
}

void DrawList::DecRef()
{
	se_assert(refCount_ > 0);
	if (refCount_.fetch_sub(1) == 1 && !persistent_) {
		//manager_.ReleaseDrawList(this);
	}
}

void DrawList::Persist()
{
	persistent_ = true;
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

void DrawList::AddCircle(glm::vec2 center, float radius, int32_t segments, std::optional<bool> filled)
{
	AddCommand(DrawOp::AddCircle, AddCircleCommandParams{
		.Center = ToImVec(center),
		.Radius = radius,
		.Segments = segments,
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

void DrawList::AddEllipse(glm::vec2 center, glm::vec2 radius, float rotation, int32_t segments, std::optional<bool> filled)
{
	AddCommand(DrawOp::AddEllipse, AddEllipseCommandParams{
		.Center = ToImVec(center),
		.Radius = ToImVec(radius),
		.Rotation = rotation,
		.Segments = segments,
	}, filled.value_or(false) ? 1 : 0);
}

void DrawList::AddText(glm::vec2 position, StringView text)
{
	AddCommand(DrawOp::AddText, AddTextCommandParams{
		.Position = ToImVec(position),
		.Length = (uint32_t)text.size()
	});

	auto off = data_.Buf.size();
	data_.Buf.resize(data_.Buf.size() + (uint32_t)text.size());
	auto str = (char*)data_.Buf.data() + off;
	std::copy(text.begin(), text.end(), str);
}

void DrawList::AddBezierCubic(glm::vec2 p1, glm::vec2 p2, glm::vec2 p3, glm::vec2 p4, int32_t segments)
{
	AddCommand(DrawOp::AddBezierCubic, AddBezierCubicCommandParams{
		.P1 = ToImVec(p1),
		.P2 = ToImVec(p2),
		.P3 = ToImVec(p3),
		.P4 = ToImVec(p4),
		.Segments = segments,
	});
}

void DrawList::AddBezierQuadratic(glm::vec2 p1, glm::vec2 p2, glm::vec2 p3, int32_t segments)
{
	AddCommand(DrawOp::AddBezierQuadratic, AddBezierQuadraticCommandParams{
		.P1 = ToImVec(p1),
		.P2 = ToImVec(p2),
		.P3 = ToImVec(p3),
		.Segments = segments,
	});
}

void DrawList::AddPolyline(Array<glm::vec2> points)
{
	AddCommand(DrawOp::AddPolyline, AddPolylineCommandParams{
		.Points = (uint32_t)points.size()
	});

	auto off = data_.Buf.size();
	data_.Buf.resize(data_.Buf.size() + points.size() * sizeof(glm::vec2));
	auto dst = (glm::vec2*)(data_.Buf.data() + off);
	std::copy(points.begin(), points.end(), dst);
}

void DrawList::AddImage(FixedString const& textureRef, glm::vec2 posMin, glm::vec2 posMax, std::optional<glm::vec2> uvMin, std::optional<glm::vec2> uvMax, std::optional<float> rounding)
{
	AddCommand(DrawOp::AddImage, AddImageCommandParams{
		.PositionMin = ToImVec(posMin),
		.PositionMax = ToImVec(posMax),
		.UVMin = uvMin ? ToImVec(*uvMin) : std::optional<ImVec2>{},
		.UVMax = uvMax ? ToImVec(*uvMax) : std::optional<ImVec2>{},
		.TextureIndex = (uint32_t)data_.Textures.size(),
		.Rounding = rounding.value_or(.0f),
	});
	data_.Textures.push_back(ImageReference());
	data_.Textures[data_.Textures.size() - 1].Bind(textureRef);
}

void DrawList::Execute(ImDrawList* drawList, IMGUIManager* manager, float scale, ImRect bbox)
{
	DrawExecutor executor(data_, scale, bbox, drawList, manager);
	executor.Execute();
}

END_NS()
