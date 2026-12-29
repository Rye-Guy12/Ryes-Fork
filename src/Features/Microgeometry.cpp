#include "Microgeometry.h"
#include "I18n/I18n.h"
#include "Utils/DebugSection.h"

#define I18N_KEY_PREFIX "feature.microgeometry."

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Microgeometry::Settings,
	Enabled, Strength, FullMetres, EndMetres, Stone, Earth, Woodland, Sand, FineGrain, Parallax)

namespace
{
	void Sanitize(Microgeometry::Settings& a_settings)
	{
		const auto limit = [](float value, float low, float high, float fallback) {
			return std::isfinite(value) ? std::clamp(value, low, high) : fallback;
		};
		a_settings.Enabled = a_settings.Enabled != 0 ? 1u : 0u;
		a_settings.Parallax = a_settings.Parallax != 0 ? 1u : 0u;
		a_settings.FineGrain = a_settings.FineGrain != 0 ? 1u : 0u;
		a_settings.Strength = limit(a_settings.Strength, 0.f, 1.75f, 1.f);
		a_settings.EndMetres = limit(a_settings.EndMetres, .25f, 5.f, 2.15f);
		a_settings.FullMetres = limit(a_settings.FullMetres, 0.f, a_settings.EndMetres - .05f, 0.f);
		for (auto* gain : { &a_settings.Stone, &a_settings.Earth, &a_settings.Woodland, &a_settings.Sand })
			*gain = limit(*gain, 0.f, 1.75f, 1.f);
	}

	void Toggle(const char* a_label, uint32_t& a_value)
	{
		bool enabled = a_value != 0;
		if (ImGui::Checkbox(a_label, &enabled))
			a_value = enabled ? 1u : 0u;
	}
}

void Microgeometry::DrawSettings()
{
	constexpr auto flags = ImGuiSliderFlags_AlwaysClamp;
	ImGui::TextWrapped("%s", T(TKEY("info"), "Vyrthland AIO PBR 2.0 (2K). Only matching stone, earth, woodland and sand surfaces receive detail."));
	Toggle(T(TKEY("enabled"), "Enable Microgeometry"), settings.Enabled);
	ImGui::BeginDisabled(settings.Enabled == 0);
	ImGui::SliderFloat(T(TKEY("strength"), "Strength"), &settings.Strength, 0.f, 1.75f, "%.2f", flags);
	ImGui::SliderFloat(T(TKEY("full"), "Fade Start"), &settings.FullMetres, 0.f, settings.EndMetres - .05f, "%.2f m", flags);
	ImGui::SliderFloat(T(TKEY("end"), "Fade End"), &settings.EndMetres, .25f, 5.f, "%.2f m", flags);
	Toggle(T(TKEY("fine"), "Fine Grain"), settings.FineGrain);
	Toggle(T(TKEY("parallax"), "Micro Parallax"), settings.Parallax);
	ImGui::Spacing();
	ImGui::SliderFloat(T(TKEY("stone"), "Stone"), &settings.Stone, 0.f, 1.75f, "%.2f", flags);
	ImGui::SliderFloat(T(TKEY("earth"), "Earth"), &settings.Earth, 0.f, 1.75f, "%.2f", flags);
	ImGui::SliderFloat(T(TKEY("woodland"), "Woodland"), &settings.Woodland, 0.f, 1.75f, "%.2f", flags);
	ImGui::SliderFloat(T(TKEY("sand"), "Sand"), &settings.Sand, 0.f, 1.75f, "%.2f", flags);
	ImGui::EndDisabled();
	ImGui::Spacing();
	ImGui::TextWrapped("%s", T(TKEY("credit"), "Ryes Fork is based on Bottled Shaders and Community Shaders."));
	Sanitize(settings);
}

void Microgeometry::DrawDebugSection()
{
	Util::DebugSection section;
	if (!section)
		return;

	Toggle(T(TKEY("debug"), "Show Material Colors"), settings.ShowMaterials);
	ImGui::TextWrapped("%s", T(TKEY("legend"), "Blue stone, orange earth, green woodland, yellow sand."));
}

Microgeometry::Settings Microgeometry::GetCommonBufferData(bool a_inWorld) const
{
	auto result = settings;
	Sanitize(result);
	if (!loaded || !a_inWorld)
		result.Enabled = 0;
	return result;
}

void Microgeometry::LoadSettings(json& a_json)
{
	settings = a_json;
	Sanitize(settings);
}

void Microgeometry::SaveSettings(json& a_json)
{
	a_json = settings;
}

void Microgeometry::RestoreDefaultSettings()
{
	settings = {};
}

#undef I18N_KEY_PREFIX
