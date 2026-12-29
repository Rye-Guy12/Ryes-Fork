#include "RyesForkWeather.h"

#include "CSEditor/EditorWindow.h"
#include "Globals.h"
#include "SkySync.h"
#include "State.h"
#include "Util.h"
#include "WetnessEffects.h"

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(RyesForkWeather::Settings, MovingFronts, DirectSkyrimWeather, UseTemperature, FrontSpeed, TemperatureOffsetC)

namespace
{
	using WeatherFrontModel::Conditions;
	using WeatherFrontModel::Source;

	constexpr RE::FormID tamrielId = 0x3C;
	constexpr float pollIntervalHours = .10f;
	constexpr float minimumWeatherHours = .75f;

	bool UsesTamrielClimate(const RE::TESWorldSpace* world)
	{
		while (world) {
			if (world->GetFormID() == tamrielId)
				return true;
			if (!world->parentUseFlags.any(RE::TESWorldSpace::ParentUseFlag::kUseClimateData) ||
				world->parentWorld == world)
				break;
			world = world->parentWorld;
		}
		return false;
	}

	bool Matches(const RE::TESWeather& weather, Conditions conditions)
	{
		using Flag = RE::TESWeather::WeatherDataFlag;
		const auto flags = weather.data.flags;
		const bool snow = flags.any(Flag::kSnow);
		const bool rain = flags.any(Flag::kRainy);
		switch (conditions) {
		case Conditions::Snow: return snow;
		case Conditions::Rain: return rain && !snow;
		case Conditions::Cloudy: return flags.any(Flag::kCloudy) && !rain && !snow;
		case Conditions::Clear: return flags.any(Flag::kPleasant) && !rain && !snow && !flags.any(Flag::kCloudy);
		}
		return false;
	}

	RE::BSSimpleList<RE::WeatherType*>* WeatherRecords(const RE::Sky& sky)
	{
		if (sky.region && sky.region->dataList) {
			RE::TESRegionDataWeather* selected = nullptr;
			for (auto* data : sky.region->dataList->regionDataList) {
				if (!data || data->GetType() != RE::TESRegionDataWeather::TYPE || !data->IsLoaded())
					continue;
				if (!selected || data->dataHeader.priority > selected->dataHeader.priority)
					selected = static_cast<RE::TESRegionDataWeather*>(data);
			}
			if (selected)
				return &selected->weatherTypes;
		}
		return sky.currentClimate ? &sky.currentClimate->weatherList : nullptr;
	}

	RE::TESWeather* SelectWeather(const RE::Sky& sky, Conditions conditions, float hour)
	{
		auto* records = WeatherRecords(sky);
		if (!records)
			return nullptr;
		const auto zone = sky.region ? sky.region->GetFormID() : sky.currentClimate->GetFormID();
		const auto day = static_cast<std::uint32_t>(std::max(0.f, hour) / 24.f);
		const auto seed = zone ^ (day * 0x9E3779B9u) ^ static_cast<std::uint32_t>(conditions);
		auto choose = [&](Conditions requested) -> RE::TESWeather* {
			RE::TESWeather* result = nullptr;
			float total = 0.f;
			for (const auto* entry : *records) {
				if (!entry || !entry->weather || entry->weather->IsDeleted() || !Matches(*entry->weather, requested))
					continue;
				const auto chance = entry->global ? entry->global->value : static_cast<float>(entry->chance);
				if (!std::isfinite(chance) || chance <= 0.f)
					continue;
				total += chance;
				if (WeatherFrontModel::HashUnit(seed ^ entry->weather->GetFormID()) * total < chance)
					result = entry->weather;
			}
			return result;
		};
		if (auto* weather = choose(conditions))
			return weather;
		// Prefer the precipitation type supplied by the installed region over
		// pulling a weather record from another climate to satisfy the model.
		if (conditions == Conditions::Rain)
			return choose(Conditions::Snow);
		if (conditions == Conditions::Snow)
			return choose(Conditions::Rain);
		return nullptr;
	}

	const char* ConditionsLabel(Conditions value)
	{
		switch (value) {
		case Conditions::Clear: return T("feature.ryes_fork_weather.clear", "Clear");
		case Conditions::Cloudy: return T("feature.ryes_fork_weather.cloudy", "Cloudy");
		case Conditions::Rain: return T("feature.ryes_fork_weather.rain", "Rain");
		case Conditions::Snow: return T("feature.ryes_fork_weather.snow", "Snow");
		}
		return "";
	}
}

std::pair<std::string, std::vector<std::string>> RyesForkWeather::GetFeatureSummary()
{
	return { T("feature.ryes_fork_weather.description", "Simulates moving weather across Tamriel and selects conditions from your installed weather mods."), {} };
}

void RyesForkWeather::LoadSettings(json& config)
{
	settings = config;
	settings.FrontSpeed = std::clamp(settings.FrontSpeed, 0.0f, 900.0f);
	settings.TemperatureOffsetC = std::clamp(settings.TemperatureOffsetC, -25.0f, 25.0f);
	directWeather.store(settings.DirectSkyrimWeather, std::memory_order_relaxed);
}

void RyesForkWeather::RestoreDefaultSettings()
{
	settings = {};
	directWeather.store(settings.DirectSkyrimWeather, std::memory_order_relaxed);
}

void RyesForkWeather::SaveSettings(json& config)
{
	config = settings;
}

void RyesForkWeather::Reset()
{
	if (settings.MovingFronts && globals::game::ui && !globals::game::ui->GameIsPaused()) {
		// A whole wavelength is periodic. Accumulating distance keeps changes of speed continuous.
		travel = std::fmod(travel + settings.FrontSpeed * RE::GetSecondsSinceLastFrame(), 110000.0f);
	}
}

void RyesForkWeather::GameLoaded()
{
	lastPollHour = lastChangeHour = -1.f;
	lastWeatherId = 0;
	directorState.store(DirectorState::OutsideTamriel, std::memory_order_relaxed);
}

void RyesForkWeather::UpdateWeather(RE::Sky* sky)
{
	if (!directWeather.load(std::memory_order_relaxed)) {
		directorState.store(DirectorState::OutsideTamriel, std::memory_order_relaxed);
		lastPollHour = -1.f;
		return;
	}
	const auto* player = RE::PlayerCharacter::GetSingleton();
	const auto* cell = player ? player->GetParentCell() : nullptr;
	auto* ui = RE::UI::GetSingleton();
	if (!sky || !player || !cell || cell->IsInteriorCell() || sky->mode.get() != RE::Sky::Mode::kFull ||
		sky->flags.any(RE::Sky::Flags::kHideSky) || !UsesTamrielClimate(player->GetWorldspace())) {
		directorState.store(DirectorState::OutsideTamriel, std::memory_order_relaxed);
		lastPollHour = -1.f;
		return;
	}
	if (!ui || ui->GameIsPaused() || !sky->currentWeather)
		return;
	if (sky->overrideWeather || sky->flags.any(RE::Sky::Flags::kFastTravel, RE::Sky::Flags::kReleaseWeatherOverride) ||
		EditorWindow::GetSingleton()->open) {
		directorState.store(DirectorState::ScriptedWeather, std::memory_order_relaxed);
		lastPollHour = -1.f;
		return;
	}

	const auto* calendar = RE::Calendar::GetSingleton();
	if (!calendar)
		return;
	const auto hour = calendar->GetHoursPassed();
	const auto clockHour = calendar->GetHour();
	if (!std::isfinite(hour) || !std::isfinite(clockHour))
		return;
	if (hour < lastPollHour || hour < lastChangeHour)
		GameLoaded();
	if (lastPollHour >= 0.f && hour - lastPollHour < pollIntervalHours)
		return;
	lastPollHour = hour;

	const auto position = player->GetPosition();
	const auto sample = WeatherFrontModel::Evaluate(position.x, position.y, position.z, hour, clockHour);
	if (!sample.valid)
		return;
	predictedConditions.store(sample.conditions, std::memory_order_relaxed);
	predictedSource.store(sample.source, std::memory_order_relaxed);
	directorState.store(DirectorState::Active, std::memory_order_relaxed);

	const auto weatherId = sky->currentWeather->GetFormID();
	if (lastWeatherId != weatherId) {
		lastWeatherId = weatherId;
		lastChangeHour = hour;
	}
	if ((sky->lastWeather && sky->currentWeatherPct < .995f) ||
		hour - lastChangeHour < minimumWeatherHours || Matches(*sky->currentWeather, sample.conditions))
		return;

	if (auto* weather = SelectWeather(*sky, sample.conditions, hour)) {
		if (weather == sky->currentWeather)
			return;
		// Let Skyrim blend precipitation, clouds, sound and imagespace using the live weather record.
		// No override is used, so scripted weather can take priority even during a front.
		sky->SetWeather(weather, false, false);
		lastChangeHour = hour;
		logger::debug("[Weather Director] Queued weather {:08X}", weather->GetFormID());
	} else {
		directorState.store(DirectorState::WeatherUnavailable, std::memory_order_relaxed);
	}
}

float RyesForkWeather::SeaLevelTemperatureC(float rain) const
{
	auto* sky = globals::game::sky;
	float sunZ = 0.0f;
	if (sky && sky->sun && sky->sun->root && sky->root)
		sunZ = globals::features::skySync.GetCelestialDirection(sky, SkySync::Caster::Sun).z;
	float daylight = std::clamp((sunZ + 0.07f) / 0.55f, 0.0f, 1.0f);
	daylight *= daylight * (3.0f - 2.0f * daylight);
	return 3.0f + 11.0f * daylight - 3.0f * std::clamp(rain, 0.0f, 1.0f) + settings.TemperatureOffsetC;
}

void RyesForkWeather::DrawSettings()
{
	if (ImGui::Checkbox(T("feature.ryes_fork_weather.direct", "Direct Skyrim weather"), &settings.DirectSkyrimWeather))
		directWeather.store(settings.DirectSkyrimWeather, std::memory_order_relaxed);
	if (settings.DirectSkyrimWeather) {
		switch (directorState.load(std::memory_order_relaxed)) {
		case DirectorState::OutsideTamriel:
			ImGui::TextDisabled("%s", T("feature.ryes_fork_weather.tamriel", "Active outdoors in Tamriel."));
			break;
	case DirectorState::ScriptedWeather:
			ImGui::TextDisabled("%s", T("feature.ryes_fork_weather.paused", "Paused for scripted weather or the scene editor."));
			break;
		case DirectorState::WeatherUnavailable:
			ImGui::TextDisabled("%s", T("feature.ryes_fork_weather.unavailable", "The local weather list has no match. Skyrim is keeping control."));
			break;
		case DirectorState::Active: {
			const char* conditions = ConditionsLabel(predictedConditions.load(std::memory_order_relaxed));
			const auto source = predictedSource.load(std::memory_order_relaxed);
			ImGui::Text(T("feature.ryes_fork_weather.target", "Target conditions: %s"), conditions);
			const char* sourceText = nullptr;
			switch (source) {
			case Source::Rift: sourceText = T("feature.ryes_fork_weather.rift_source", "Local cloud buildup in the Rift"); break;
			case Source::SeaOfGhosts: sourceText = T("feature.ryes_fork_weather.ocean_source", "Front from the Sea of Ghosts"); break;
			case Source::RegionalFront: sourceText = T("feature.ryes_fork_weather.regional_source", "Passing weather front"); break;
			case Source::None: break;
			}
			if (sourceText)
				ImGui::TextDisabled("%s", sourceText);
			break;
		}
		}
	}
	ImGui::Spacing();
	const bool sideBySide = ImGui::GetContentRegionAvail().x >= ImGui::GetFontSize() * 29;
	const bool table = sideBySide && ImGui::BeginTable("##WeatherDirector", 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_BordersInnerV);
	if (table)
		ImGui::TableNextColumn();
	ImGui::SeparatorText(T("feature.ryes_fork_weather.rain_group", "Rain fronts"));
	ImGui::BeginDisabled(IsDirectingHere());
	ImGui::Checkbox(T("feature.ryes_fork_weather.fronts", "Visual rain bands"), &settings.MovingFronts);
	ImGui::BeginDisabled(!settings.MovingFronts);
	ImGui::TextUnformatted(T("feature.ryes_fork_weather.speed", "Front speed"));
	ImGui::SetNextItemWidth(-FLT_MIN);
	ImGui::SliderFloat("##FrontSpeed", &settings.FrontSpeed, 0.0f, 900.0f, "%.0f u/s", ImGuiSliderFlags_AlwaysClamp);
	ImGui::EndDisabled();
	ImGui::EndDisabled();

	if (table)
		ImGui::TableNextColumn();
	else
		ImGui::Spacing();
	ImGui::SeparatorText(T("feature.ryes_fork_weather.drying_group", "Surface drying"));
	ImGui::Checkbox(T("feature.ryes_fork_weather.temperature", "Temperature affects surface drying"), &settings.UseTemperature);
	ImGui::BeginDisabled(!settings.UseTemperature);
	ImGui::TextUnformatted(T("feature.ryes_fork_weather.offset", "Temperature offset"));
	ImGui::SetNextItemWidth(-FLT_MIN);
	ImGui::SliderFloat("##TemperatureOffset", &settings.TemperatureOffsetC, -25.0f, 25.0f, "%+.1f °C", ImGuiSliderFlags_AlwaysClamp);
	const auto* sky = globals::game::sky;
	const bool outdoors = sky && sky->mode.get() == RE::Sky::Mode::kFull && !sky->flags.any(RE::Sky::Flags::kHideSky) && !Util::IsInterior() && !globals::state->isMapMenuOpen;
	if (settings.UseTemperature && outdoors) {
		const float airC = globals::features::wetnessEffects.lastPerFrame.seaLevelTemperatureC - Util::GetEyePosition().z * (0.01428f * 0.0065f);
		ImGui::Text(T("feature.ryes_fork_weather.local", "Estimated outdoor air  %.1f °C"), airC);
	}
	ImGui::EndDisabled();
	if (table)
		ImGui::EndTable();

	if (settings.MovingFronts && !IsDirectingHere()) {
		if (settings.FrontSpeed >= 0.5f) {
			const int seconds = static_cast<int>(std::lround(110000.0f / settings.FrontSpeed));
			ImGui::TextDisabled(T("feature.ryes_fork_weather.interval", "Time between bands at one spot  %dm %02ds"),
				seconds / 60, seconds % 60);
		} else if (settings.FrontSpeed == 0.f) {
			ImGui::TextDisabled("%s", T("feature.ryes_fork_weather.stationary", "Rain front held in place."));
		}
	}
}
