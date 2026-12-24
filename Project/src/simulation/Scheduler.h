#pragma once

#include "src/simulation/Simulation.h"

namespace capitalist
{
struct Scheduler
{
	bool initialized = false;
	double real_next_day_at_seconds = 0.0;
	double last_game_days_per_real_second = 0.0;
	
	void reset()
	{
		initialized = false;
		real_next_day_at_seconds = 0.0;
		last_game_days_per_real_second = 0.0;
	}

	int tick(Simulation& sim, double real_now_seconds, double game_days_per_real_second)
	{
		if (game_days_per_real_second <= 0.0)
		{
			reset();
			return 0;
		}

		const double real_seconds_per_game_day = 1.0 / game_days_per_real_second;

		if (!initialized || last_game_days_per_real_second != game_days_per_real_second)
		{
			initialized = true;
			last_game_days_per_real_second = game_days_per_real_second;
			real_next_day_at_seconds = real_now_seconds + real_seconds_per_game_day;
			return 0;
		}

		if (real_now_seconds < real_next_day_at_seconds)
		{
			return 0;
		}

		sim.advance_game_day();
		real_next_day_at_seconds += real_seconds_per_game_day;
		return 1;
	}
};
}
