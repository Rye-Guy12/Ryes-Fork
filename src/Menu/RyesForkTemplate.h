#pragma once

#include <array>
#include <imgui.h>
#include <string>
#include <vector>

namespace RyesForkTemplate
{
	enum class Section
	{
		Lighting,
		Sky,
		World,
		PostProcessing,
		Tools,
		Experimental,
		Library
	};
	inline constexpr size_t sectionCount = static_cast<size_t>(Section::Library);
	inline constexpr ImU32 frame = IM_COL32(21, 28, 27, 255);
	inline constexpr ImU32 surface = IM_COL32(29, 38, 37, 255);
	inline constexpr ImU32 border = IM_COL32(82, 96, 90, 255);
	inline constexpr float rounding = 28.f;
	using Labels = std::array<const char*, sectionCount>;
	struct FeatureRow
	{
		std::string id, name, category;
	};

	/** @brief Draw the Workbench tabs and return whether the wordmark was pressed. */
	bool Header(Section& section, const char* wordmark, const Labels& labels,
		const char* commandsHint, const char* compareLabel, bool& compare, float scale);

	/** @brief Draw this section's feature list, keeping keyboard selection visible. */
	void Sidebar(const std::vector<FeatureRow>& rows, std::string& selected, const char* heading,
		const char* title, float scale, bool revealSelection);
}
