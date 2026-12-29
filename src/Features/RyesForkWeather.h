#pragma once

#include "Feature.h"
#include "WeatherFrontModel.h"

#include <atomic>

struct RyesForkWeather : Feature
{
	struct Settings
	{
		bool MovingFronts = true;
		bool DirectSkyrimWeather = false;
		bool UseTemperature = true;
		float FrontSpeed = 290.0f;
		float TemperatureOffsetC = 0.0f;
	} settings;

	std::string GetName() override { return "Weather Fronts"; }
	std::string GetShortName() override { return "RyesForkWeather"; }
	std::string GetDisplayName() override { return T("feature.ryes_fork_weather.name", "Weather Director"); }
	std::string_view GetCategory() const override { return FeatureCategories::kSkyAndWeather; }
	std::pair<std::string, std::vector<std::string>> GetFeatureSummary() override;
	void LoadSettings(json& config) override;
	void SaveSettings(json& config) override;
	void RestoreDefaultSettings() override;
	void DrawSettings() override;
	void Reset() override;
	void GameLoaded() override;
	void UpdateWeather(RE::Sky* sky);
	bool IsDirectingHere() const { return directWeather.load(std::memory_order_relaxed) && directorState.load(std::memory_order_relaxed) == DirectorState::Active; }

	float SeaLevelTemperatureC(float rain) const;
	float travel = 0.0f;

private:
	enum class DirectorState { OutsideTamriel, ScriptedWeather, Active, WeatherUnavailable };
	std::atomic_bool directWeather = false;
	std::atomic<DirectorState> directorState = DirectorState::OutsideTamriel;
	std::atomic<WeatherFrontModel::Conditions> predictedConditions = WeatherFrontModel::Conditions::Clear;
	std::atomic<WeatherFrontModel::Source> predictedSource = WeatherFrontModel::Source::None;
	float lastPollHour = -1.f;
	float lastChangeHour = -1.f;
	RE::FormID lastWeatherId = 0;
};
