#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace WeatherFrontModel
{
	enum class Conditions : std::uint8_t { Clear, Cloudy, Rain, Snow };
	enum class Source : std::uint8_t { None, RegionalFront, SeaOfGhosts, Rift };
	struct Sample
	{
		bool valid = false;
		Conditions conditions = Conditions::Clear;
		Source source = Source::None;
		float cloudCover = 0.f;
		float precipitation = 0.f;
		float temperatureC = 0.f;
	};

	inline float Smooth(float low, float high, float value)
	{
		const float t = std::clamp((value - low) / (high - low), 0.f, 1.f);
		return t * t * (3.f - 2.f * t);
	}

	inline float Phase(float hour, float period)
	{
		return hour - period * std::floor(hour / period);
	}

	inline float HashUnit(std::uint32_t seed)
	{
		seed ^= seed >> 16;
		seed *= 0x7feb352du;
		seed ^= seed >> 15;
		seed *= 0x846ca68bu;
		seed ^= seed >> 16;
		return static_cast<float>(seed >> 8) / 16777216.f;
	}

	inline Sample Evaluate(float x, float y, float z, float gameHours, float clockHour)
	{
		if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
			!std::isfinite(gameHours) || !std::isfinite(clockHour))
			return {};

		// A moving succession of low-pressure systems across Tamriel. The cloud
		// belt leads the narrower precipitation core downwind. A curved front and
		// varying moisture give places on the same front different outcomes.
		const float alongWind = .70f * x - .71414f * y;
		const float acrossWind = .71414f * x + .70f * y;
		const float cross = acrossWind / 66000.f;
		const float frontClock = gameHours - alongWind / 10200.f + 7.f * std::sin(cross) + 3.f * std::sin(2.7f * cross);
		constexpr float frontSpacingHours = 48.f;
		const float frontAge = Phase(frontClock, frontSpacingHours);
		const auto system = static_cast<std::uint32_t>(static_cast<std::int32_t>(std::floor(frontClock / frontSpacingHours)));
		const float systemMoisture = .60f + .40f * HashUnit(system + 37u);
		const float crossBelt = .87f + .13f * std::cos(cross + 6.28318f * HashUnit(system + 61u));
		const float terrainLift = .80f + .20f * Smooth(0.f, 28500.f, z);
		const float regionalCloud = systemMoisture * Smooth(0.f, 6.f, frontAge) * (1.f - Smooth(24.f, 38.f, frontAge));
		const float regionalRain = systemMoisture * crossBelt * terrainLift *
			Smooth(8.f, 13.f, frontAge) * (1.f - Smooth(19.f, 27.f, frontAge));

		// Offshore between Dawnstar and Winterhold. The air mass moves south-southeast,
		// with a broader cloud shield that reaches a location before its rain band.
		const float dx = x - 71300.f;
		const float dy = y - 150000.f;
		const float downwind = .35f * dx - .93675f * dy;
		const float crosswind = std::abs(.93675f * dx + .35f * dy);
		const float oceanReach = (1.f - Smooth(53000.f, 135000.f, crosswind)) *
			(1.f - Smooth(170000.f, 265000.f, downwind)) * Smooth(-70000.f, -18000.f, downwind);
		const float coastalArrival = gameHours - downwind / 11800.f;
		const float oceanAge = Phase(coastalArrival, 83.f);
		const float oceanCloud = oceanReach * Smooth(0.f, 5.f, oceanAge) * (1.f - Smooth(23.f, 40.f, oceanAge));
		const float oceanRain = oceanReach * Smooth(7.f, 11.f, oceanAge) * (1.f - Smooth(18.f, 26.f, oceanAge));

		// Vanilla Riften's location marker in the city's Tamriel child worldspace.
		const float riftX = (x - 173455.f) / 45500.f;
		const float riftY = (y + 97292.f) / 46500.f;
		const float riftReach = 1.f - Smooth(.13f, 1.f, riftX * riftX + riftY * riftY);
		// Local convection develops from morning cloud through afternoon precipitation.
		const float riftAge = Phase(gameHours - (clockHour - 7.f), 48.f) < 24.f ?
			Phase(clockHour - 7.f, 24.f) : 24.f;
		const float riftCloud = riftReach * Smooth(0.f, 4.f, riftAge) * (1.f - Smooth(13.f, 19.f, riftAge));
		const float riftRain = riftReach * Smooth(5.f, 8.f, riftAge) * (1.f - Smooth(11.f, 15.f, riftAge));

		Sample result;
		result.valid = true;
		result.cloudCover = std::max({ regionalCloud, oceanCloud, riftCloud });
		result.precipitation = std::max({ regionalRain, oceanRain, riftRain });
		const float daylight = Smooth(5.f, 13.f, clockHour) * (1.f - Smooth(15.f, 22.f, clockHour));
		const float northernCooling = 4.f * Smooth(-30000.f, 130000.f, y);
		const float season = 2.5f * std::cos(gameHours * (6.28318f / (24.f * 365.f)));
		// Negative coastal heights should not inflate the lowland air temperature.
		result.temperatureC = 7.f + 9.f * daylight + season - northernCooling -
			std::max(0.f, z) * (0.01428f * 0.0065f) - 3.f * oceanCloud;
		auto strongest = [](float regional, float coastal, float local) {
			if (local > regional && local > coastal)
				return Source::Rift;
			return coastal > regional ? Source::SeaOfGhosts : Source::RegionalFront;
		};
		if (result.precipitation > .53f) {
			result.source = strongest(regionalRain, oceanRain, riftRain);
			result.conditions = result.temperatureC <= 0.f ? Conditions::Snow : Conditions::Rain;
		} else if (result.cloudCover > .34f) {
			result.source = strongest(regionalCloud, oceanCloud, riftCloud);
			result.conditions = Conditions::Cloudy;
		}
		return result;
	}
}
