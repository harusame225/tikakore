#include "../system/Timer.h"
#include <cassert>
#include <cstdint>
#include <iostream>
#include <limits>

int main()
{
	Timer timer;
	assert(timer.getRemainingMilliseconds() == 180000);
	assert(timer.getDisplayText() == "03:00");
	timer.update(50000); // Title screen: not started.
	assert(timer.getDisplayText() == "03:00" && !timer.hasExpired());
	timer.start();
	timer.update(1);
	assert(timer.getDisplayText() == "03:00");
	timer.update(999);
	assert(timer.getDisplayText() == "02:59");
	timer.update(178999);
	assert(timer.getDisplayText() == "00:01" && !timer.hasExpired());
	timer.update(1);
	assert(timer.getDisplayText() == "00:00" && timer.hasExpired());
	timer.update(std::numeric_limits<uint64_t>::max());
	assert(timer.getRemainingMilliseconds() == 0 && timer.hasExpired());
	timer.reset();
	assert(timer.getDisplayText() == "03:00" && !timer.hasExpired());
	timer.update(180000);
	assert(!timer.hasExpired());
	timer.start();
	uint64_t elapsed = 0;
	while (elapsed < 180000)
	{
		const uint64_t delta = elapsed % 3 == 0 ? 33 : 16;
		timer.update(delta);
		elapsed += delta;
		assert(timer.hasExpired() == (elapsed >= 180000));
	}
	Timer shortTimer(1500);
	shortTimer.start();
	assert(shortTimer.getDisplayText() == "00:02");
	shortTimer.update(5000);
	assert(shortTimer.hasExpired());
	shortTimer.start();
	assert(shortTimer.getDisplayText() == "00:02" && !shortTimer.hasExpired());
	Timer zero(0);
	assert(!zero.hasExpired());
	zero.start();
	assert(zero.hasExpired() && zero.getDisplayText() == "00:00");
	std::cout << "Timer tests passed: start, expiry, rounding, variable delta, reset and overflow\n";
}
