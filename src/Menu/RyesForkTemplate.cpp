#include "RyesForkTemplate.h"
#include "Utils/VectorIcons.h"

#include <imgui_internal.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string_view>

namespace RyesForkTemplate
{
	namespace
	{
		constexpr ImU32 brass = IM_COL32(233, 195, 140, 255);
		constexpr ImU32 muted = IM_COL32(181, 192, 185, 255);
		constexpr ImU32 paper = IM_COL32(242, 244, 237, 255);
		constexpr ImU32 hovered = IM_COL32(40, 51, 49, 255);
		constexpr ImU32 selected = IM_COL32(58, 65, 54, 255);

		bool Button(const char* label, ImVec2 size, bool active)
		{
			const auto at = ImGui::GetCursorScreenPos();
			const bool pressed = ImGui::InvisibleButton(label, size, ImGuiButtonFlags_EnableNav);
			const auto end = ImGui::GetItemRectMax();
			const auto text = ImGui::CalcTextSize(label, nullptr, true);
			auto* draw = ImGui::GetWindowDrawList();
			const bool highlight = active || ImGui::IsItemHovered();
			if (highlight)
				draw->AddRectFilled(at, end, ImGui::GetColorU32(active ? selected : hovered), ImGui::GetStyle().FrameRounding);
			draw->PushClipRect(at, end, true);
			const char* textEnd = ImGui::FindRenderedTextEnd(label);
			draw->AddText({ at.x + std::max(0.f, (size.x - text.x) * .5f), at.y + (size.y - text.y) * .5f },
				ImGui::GetColorU32(active ? brass : paper), label, textEnd);
			draw->PopClipRect();
			return pressed;
		}
	}

	bool Header(Section& section, const char* wordmark, const Labels& labels, const char* commandsHint,
		const char* compareLabel, bool& compare, float scale)
	{
		const auto origin = ImGui::GetCursorScreenPos();
		const float width = std::max(1.f, ImGui::GetContentRegionAvail().x);
		const float brandWidth = std::min(width, 176.f * scale);
		const float brandHeight = 54.f * scale;
		const float tabHeight = std::max(32.f * scale, ImGui::GetFrameHeight());
		const float gap = 3.f * scale;
		const float compareWidth = ImGui::CalcTextSize(compareLabel).x + 21.f * scale;
		const bool splitCompare = width < brandWidth + compareWidth + 12.f * scale;
		auto* draw = ImGui::GetWindowDrawList();
		const bool commands = ImGui::InvisibleButton("###WorkbenchCommands", { brandWidth, brandHeight }, ImGuiButtonFlags_EnableNav);
		const float mid = origin.y + brandHeight * .5f;
		const float radius = std::min(18.f * scale, brandWidth * .12f);
		const float offset = radius * 2.7f;
		auto* font = ImGui::GetFont();
		const float fontSize = 28.f * scale;
		const float measured = font->CalcTextSizeA(fontSize, FLT_MAX, 0.f, wordmark).x;
		const float fitted = std::max(1.f, std::floor(fontSize * std::min(1.f, (brandWidth - offset - 2.f * scale) / std::max(measured, 1.f))));
		draw->PushClipRect(origin, ImGui::GetItemRectMax(), true);
		Util::Icons::DrawRyesForkSun(draw, { origin.x + radius * 1.1f, mid + radius * .4f }, radius, ImGui::GetColorU32(brass));
		draw->AddText(font, fitted, { std::round(origin.x + offset), std::round(mid - fitted * .5f) },
			ImGui::GetColorU32(ImGui::IsItemHovered() ? brass : paper), wordmark);
		draw->PopClipRect();
		ImGui::SetItemTooltip("%s", commandsHint);

		ImGui::SetCursorScreenPos({ origin.x + std::max(0.f, width - compareWidth),
			origin.y + (splitCompare ? brandHeight : (brandHeight - tabHeight) * .5f) });
		ImGui::PushID("Compare");
		if (Button(compareLabel, { std::min(width, compareWidth), tabHeight }, compare))
			compare = !compare;
		draw->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), ImGui::GetColorU32(border), 8.f * scale);
		ImGui::PopID();

		float minTotal = 0.f;
		for (auto* label : labels)
			minTotal += ImGui::CalcTextSize(label).x + 14.f * scale + gap;
		const size_t columns = width >= minTotal ? sectionCount : width >= 375.f * scale ? 3 :
		                                                                                   2;
		const float tabWidth = std::max(1.f, (width - (columns - 1) * gap) / columns);
		const float tabsY = origin.y + brandHeight + (splitCompare ? tabHeight + gap : 0.f);
		for (size_t i = 0; i < labels.size(); ++i) {
			const auto tab = static_cast<Section>(i);
			const ImVec2 at(origin.x + (i % columns) * (tabWidth + gap), tabsY + (i / columns) * (tabHeight + gap));
			ImGui::SetCursorScreenPos(at);
			ImGui::PushID(static_cast<int>(i));
			if (Button(labels[i], { tabWidth, tabHeight }, section == tab))
				section = tab;
			if (ImGui::CalcTextSize(labels[i]).x > tabWidth)
				ImGui::SetItemTooltip("%s", labels[i]);
			if (section == tab)
				draw->AddRectFilled({ at.x, at.y + tabHeight - 2 * scale }, { at.x + tabWidth, at.y + tabHeight }, ImGui::GetColorU32(brass));
			ImGui::PopID();
		}
		const float bottom = tabsY + ((labels.size() + columns - 1) / columns) * (tabHeight + gap);
		draw->AddLine({ origin.x, bottom }, { origin.x + width, bottom }, ImGui::GetColorU32(border));
		ImGui::SetCursorScreenPos(origin);
		ImGui::Dummy({ width, bottom - origin.y });
		return commands;
	}

	void Sidebar(const std::vector<FeatureRow>& rows, std::string& selection, const char* heading,
		const char* title, float scale, bool revealSelection)
	{
		auto* draw = ImGui::GetWindowDrawList();
		ImGui::TextDisabled("%s", heading);
		ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.3f);
		ImGui::TextUnformatted(title);
		ImGui::PopFont();
		ImGui::Separator();
		const float inset = 9.f * scale;
		const ImVec2 rail = ImGui::GetCursorScreenPos();
		ImGui::Indent(inset);
		std::string_view category;
		for (const auto& row : rows) {
			if (row.category != category && !row.category.empty()) {
				ImGui::Spacing();
				ImGui::TextDisabled("%s", row.category.c_str());
			}
			category = row.category;
			const auto at = ImGui::GetCursorScreenPos();
			const float width = std::max(1.f, ImGui::GetContentRegionAvail().x);
			const float height = std::max(36.f * scale, ImGui::GetTextLineHeightWithSpacing());
			const float mid = at.y + height * .5f;
			ImGui::PushID(row.id.c_str());
			if (ImGui::InvisibleButton(row.name.c_str(), { width, height }, ImGuiButtonFlags_EnableNav))
				selection = row.id;
			const bool active = row.id == selection;
			if (active && revealSelection)
				ImGui::SetScrollHereY();
			const ImVec2 end(at.x + width, at.y + height);
			if (active || ImGui::IsItemHovered())
				draw->AddRectFilled(at, end, ImGui::GetColorU32(active ? selected : hovered), 8.f * scale);
			if (active) {
				draw->AddRect(at, end, ImGui::GetColorU32(border), 8.f * scale);
				const float d = 3.5f * scale;
				draw->AddQuadFilled({ rail.x, mid - d }, { rail.x + d, mid }, { rail.x, mid + d },
					{ rail.x - d, mid }, ImGui::GetColorU32(brass));
			}

			const float seal = at.x + 18 * scale;
			draw->AddCircleFilled({ seal, mid }, 10 * scale, ImGui::GetColorU32(frame));
			draw->AddCircle({ seal, mid }, 10 * scale, ImGui::GetColorU32(border));
			draw->AddQuadFilled({ seal, mid - 3.5f * scale }, { seal + 3 * scale, mid },
				{ seal, mid + 3.5f * scale }, { seal - 3 * scale, mid }, ImGui::GetColorU32(brass));
			draw->PushClipRect(at, end, true);
			draw->AddText({ at.x + 35 * scale, mid - ImGui::GetTextLineHeight() * .5f },
				ImGui::GetColorU32(active ? paper : muted), row.name.c_str());
			draw->PopClipRect();
			ImGui::SetItemTooltip("%s", row.name.c_str());
			ImGui::PopID();
		}
		ImGui::Unindent(inset);
		if (!rows.empty()) {
			const float endY = ImGui::GetItemRectMax().y;
			draw->PathLineTo({ rail.x + inset, rail.y });
			draw->PathLineTo({ rail.x + 3.f * scale, rail.y });
			draw->PathLineTo({ rail.x, rail.y + 3.f * scale });
			draw->PathLineTo({ rail.x, endY - 3.f * scale });
			draw->PathLineTo({ rail.x + 3.f * scale, endY });
			draw->PathLineTo({ rail.x + inset, endY });
			draw->PathStroke(ImGui::GetColorU32(brass), 0, scale);
		}
	}
}
