#ifndef RYES_FORK_WEATHER_HLSLI
#define RYES_FORK_WEATHER_HLSLI
#include "Common/SharedData.hlsli"

namespace RyesForkWeather
{
	static const float FrontSpacing = 110000.0;

	bool Outdoors()
	{
		return !SharedData::InInterior && !SharedData::HideSky && !SharedData::InMapMenu;
	}

	bool FrontsEnabled()
	{
#ifdef RYES_FORK_NATIVE_WEATHER
		return (SharedData::wetnessEffectsSettings.WeatherFlags & 1u) != 0;
#else
		return true;
#endif
	}

	bool TemperatureEnabled()
	{
#ifdef RYES_FORK_NATIVE_WEATHER
		return (SharedData::wetnessEffectsSettings.WeatherFlags & 2u) != 0;
#else
		return true;
#endif
	}

	float AirTemperatureC(float worldZ)
	{
#ifdef RYES_FORK_NATIVE_WEATHER
		float base = SharedData::wetnessEffectsSettings.SeaLevelTemperatureC;
		if (!isfinite(base)) base = 8.0;
#else
		float daylight = smoothstep(-0.07, 0.48, SharedData::SunDirection.z);
		float base = 3.0 + 11.0 * daylight - 3.0 * saturate(SharedData::wetnessEffectsSettings.Raining);
#endif
		return clamp(base - worldZ * (0.01428 * 0.0065), -80.0, 60.0);
	}

	// One world-space field for rain, wet surfaces, particles and atmospheric extinction.
	// The leading edge is sharper than the trailing edge; the wet wake remains behind it.
	// Keep native spacing, direction and speed controls intact. Wrap travel before
	// subtracting it so long sessions do not subtract two unnecessarily large values.
	float FrontPhase(float2 worldXY)
	{
#ifdef RYES_FORK_NATIVE_WEATHER
		float travel = SharedData::wetnessEffectsSettings.FrontTravel;
#else
		float travel = SharedData::Timer * 290.0;
#endif
		if (!isfinite(travel)) travel = 0.0;
		bool valid = all(isfinite(worldXY));
		worldXY = valid ? worldXY : 0.0;
		const float2 wind = float2(0.8, 0.6);
		float downwind = dot(worldXY, wind) / FrontSpacing;
		float crosswind = dot(worldXY, float2(-wind.y, wind.x));
		float bend = 0.14 * sin(crosswind / 24500.0) + 0.035 * sin(crosswind / 7100.0);
		float phase = frac(frac(downwind) - frac(travel / FrontSpacing) + bend + 0.5) - 0.5;
		return valid ? phase : 0.0;
	}

	float RainFromPhase(float phase)
	{
		return smoothstep(-0.34, -0.12, phase) * (1.0 - smoothstep(0.17, 0.29, phase));
	}

	float FilmFromPhase(float phase, float rainCoverage)
	{
		// Soft, continuous dry gap at the periodic seam; no wetness ahead of the front.
		float wake = smoothstep(-0.49, -0.30, phase) * (1.0 - smoothstep(-0.14, 0.04, phase));
		return saturate(max(rainCoverage, 0.84 * wake));
	}

	float RainCoverage(float2 worldXY)
	{
		if (!FrontsEnabled() || !Outdoors()) return 1.0;
		return RainFromPhase(FrontPhase(worldXY));
	}

	// Evaluate the phase only once in material shaders that need both fields.
	void SurfaceState(float2 worldXY, out float rainCoverage, out float filmCoverage)
	{
		rainCoverage = 1.0;
		filmCoverage = 1.0;
		if (!FrontsEnabled() || !Outdoors()) return;
		float phase = FrontPhase(worldXY);
		rainCoverage = RainFromPhase(phase);
		filmCoverage = FilmFromPhase(phase, rainCoverage);
	}

	float LocalRainAmount(float2 worldXY)
	{
		return saturate(SharedData::wetnessEffectsSettings.Raining) * RainCoverage(worldXY);
	}

	// Endpoints stay dry and fully soaked. Cool surfaces retain more of a partial film.
	float RetainedWetness(float wet, float warmth)
	{
		float w = saturate(wet);
		return wet + w * (1.0 - w) * clamp(warmth, -0.6, 0.9);
	}

	float RetentionBias(float worldZ)
	{
		float bias = lerp(0.9, -0.6, smoothstep(-3.0, 15.0, AirTemperatureC(worldZ)));
		return TemperatureEnabled() && Outdoors() ? bias : 0.0;
	}

	float RainCurtainDensity(float3 world)
	{
		float rain = saturate(SharedData::wetnessEffectsSettings.Raining);
		if (rain <= 0.0 || !FrontsEnabled() || !Outdoors()) return 0.0;
		float coverage = RainFromPhase(FrontPhase(world.xy));
		// A broad, softly tapered column. The existing fog renderer owns its lighting.
		return 0.000019 * rain * coverage * (1.0 - smoothstep(18000.0, 37000.0, world.z));
	}
}
#endif
