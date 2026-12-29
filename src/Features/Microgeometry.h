#pragma once

#include "Feature.h"

/** Close-range, material-matched relief for Vyrthland. */
struct Microgeometry : Feature
{
	std::string GetName() override { return "Microgeometry"; }
	std::string GetShortName() override { return "Microgeometry"; }
	std::string GetDisplayName() override { return T("feature.microgeometry.name", "Microgeometry"); }
	std::string_view GetCategory() const override { return FeatureCategories::kMaterials; }
	std::string_view GetShaderDefineName() override { return "MICROGEOMETRY"; }
	bool HasShaderDefine(RE::BSShader::Type shaderType) override
	{
		return loaded && shaderType == RE::BSShader::Type::Lighting;
	}
	std::pair<std::string, std::vector<std::string>> GetFeatureSummary() override
	{
		return { T("feature.microgeometry.description", "Adds close-up grain and shallow relief to matching Vyrthland 2K materials."),
			{ T("feature.microgeometry.scope", "Separate controls for stone, earth, woodland and sand"),
			  T("feature.microgeometry.fade", "Fades with distance and viewing angle") } };
	}

	// The three registers match the tail of SharedData::FeatureData.
	struct alignas(16) Settings
	{
		uint32_t Enabled = 1;
		float Strength = 1.0f;
		float FullMetres = 0.60f;
		float EndMetres = 2.15f;
		float Stone = 1.f;
		float Earth = 1.f;
		float Woodland = 1.f;
		float Sand = 1.f;
		uint32_t FineGrain = 1;
		uint32_t Parallax = 1;
		uint32_t ShowMaterials = 0;
		uint32_t padding = 0;
	};
	static_assert(sizeof(Settings) == 48 && offsetof(Settings, Stone) == 16 && offsetof(Settings, FineGrain) == 32);
	Settings settings{};

	void DrawSettings() override;
	bool HasDebugSection() const override { return true; }
	void DrawDebugSection() override;
	void LoadSettings(json& a_json) override;
	void SaveSettings(json& a_json) override;
	void RestoreDefaultSettings() override;
	Settings GetCommonBufferData(bool a_inWorld) const;
};
