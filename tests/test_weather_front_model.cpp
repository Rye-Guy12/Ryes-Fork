#include "../src/Features/WeatherFrontModel.h"

#include <cassert>
#include <limits>

int main()
{
	using namespace WeatherFrontModel;

	const auto coastalClouds = Evaluate(71300, 150000, 0, 5, 11);
	const auto coastalRain = Evaluate(71300, 150000, 0, 12, 16);
	assert(coastalClouds.valid && coastalClouds.conditions == Conditions::Cloudy);
	assert(coastalRain.source == Source::SeaOfGhosts && coastalRain.conditions == Conditions::Rain);

	constexpr float inlandX = 71300.f + .35f * 94400.f;
	constexpr float inlandY = 150000.f - .93675f * 94400.f;
	const auto inlandClouds = Evaluate(inlandX, inlandY, 0, 12, 16);
	const auto inlandRain = Evaluate(inlandX, inlandY, 0, 20, 16);
	assert(inlandClouds.conditions == Conditions::Cloudy && inlandClouds.source == Source::SeaOfGhosts);
	assert(inlandRain.conditions == Conditions::Rain && inlandRain.source == Source::SeaOfGhosts);
	assert(Evaluate(inlandX, inlandY, 160000, 20, 16).conditions == Conditions::Snow);

	const auto riftMorning = Evaluate(173455, -97292, 11104, 11, 11);
	const auto riftAfternoon = Evaluate(173455, -97292, 11104, 16, 16);
	assert(riftMorning.source == Source::Rift && riftMorning.conditions == Conditions::Cloudy);
	assert(riftAfternoon.source == Source::Rift && riftAfternoon.conditions == Conditions::Rain);
	assert(Evaluate(173455, -97292, 11104, 39, 15).source != Source::Rift);
	// The regional field remains active away from both handcrafted landmarks.
	bool sawClouds = false, sawRain = false;
	for (int hour = 0; hour < 144; ++hour) {
		const auto west = Evaluate(-130000, -40000, 0, static_cast<float>(hour), static_cast<float>(hour % 24));
		assert(west.valid);
		sawClouds |= west.source == Source::RegionalFront && west.conditions == Conditions::Cloudy;
		sawRain |= west.source == Source::RegionalFront && west.conditions == Conditions::Rain;
	}
	assert(sawClouds && sawRain);

	const auto nextCycle = Evaluate(71300, 150000, 0, 95, 16);
	assert(nextCycle.cloudCover == coastalRain.cloudCover && nextCycle.precipitation == coastalRain.precipitation);
	const auto invalid = Evaluate(71300, 150000, 0, std::numeric_limits<float>::quiet_NaN(), 16);
	assert(!invalid.valid);
}
