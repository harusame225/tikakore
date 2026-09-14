#include "../system/Timer.h"
#include <cassert>
#include <cstdint>
#include <iostream>
#include <limits>

int main()
{
	Timer timer(180000);
	assert(timer.getRemainingMilliseconds() == 180000);
	assert(timer.getDisplayText() == "03:00");
	timer.updateMicroseconds(50000000); // Title screen: not started.
	assert(timer.getDisplayText() == "03:00" && !timer.hasExpired());
	timer.start();

	// FPS::BeginFrame supplies microseconds. 0.2 seconds must not use up 3 minutes.
	timer.updateMicroseconds(200000);
	assert(timer.getRemainingMilliseconds() == 179800);
	assert(timer.getDisplayText() == "03:00" && !timer.hasExpired());
	timer.updateMicroseconds(800000);
	assert(timer.getDisplayText() == "02:59");
	timer.updateMicroseconds(178999999);
	assert(timer.getDisplayText() == "00:01" && !timer.hasExpired());
	timer.updateMicroseconds(1);
	assert(timer.getDisplayText() == "00:00" && timer.hasExpired());
	timer.updateMicroseconds(std::numeric_limits<uint64_t>::max());
	assert(timer.getRemainingMilliseconds() == 0 && timer.hasExpired());

	timer.reset();
	assert(timer.getDisplayText() == "03:00" && !timer.hasExpired());
	timer.updateMicroseconds(180000000);
	assert(!timer.hasExpired());

	// Realistic frame deltas, including fractions of a millisecond, total exactly 180 s.
	timer.start();
	uint64_t elapsed = 0;
	while (elapsed < 180000000)
	{
		uint64_t delta = elapsed % 3 == 0 ? 15384 : 15385;
		if (delta > 180000000 - elapsed) delta = 180000000 - elapsed;
		timer.updateMicroseconds(delta);
		elapsed += delta;
		assert(timer.hasExpired() == (elapsed == 180000000));
	}
	assert(timer.getDisplayText() == "00:00");

	// Reset/start must clear the fractional time left by the previous game.
	Timer fractional(1);
	fractional.start();
	fractional.updateMicroseconds(750);
	assert(!fractional.hasExpired());
	fractional.reset();
	fractional.start();
	fractional.updateMicroseconds(250);
	assert(!fractional.hasExpired());
	fractional.updateMicroseconds(749);
	assert(!fractional.hasExpired());
	fractional.updateMicroseconds(1);
	assert(fractional.hasExpired());

	Timer shortTimer(1500);
	shortTimer.start();
	assert(shortTimer.getDisplayText() == "00:02");
	shortTimer.updateMicroseconds(5000000);
	assert(shortTimer.hasExpired());
	shortTimer.start();
	assert(shortTimer.getDisplayText() == "00:02" && !shortTimer.hasExpired());
	shortTimer.updateMicroseconds(std::numeric_limits<uint64_t>::max());
	assert(shortTimer.hasExpired());
	Timer zero(0);
	assert(!zero.hasExpired());
	zero.start();
	assert(zero.hasExpired() && zero.getDisplayText() == "00:00");
	Timer bonus(1500);
	bonus.addSeconds(10); // Title cannot earn time.
	assert(bonus.getRemainingMilliseconds() == 1500);
	bonus.start();
	bonus.updateMicroseconds(750);
	bonus.addSeconds(10);
	assert(bonus.getRemainingMilliseconds() == 11500);
	bonus.updateMicroseconds(250); // Fractional elapsed time survives the extension.
	assert(bonus.getRemainingMilliseconds() == 11499);
	bonus.addSeconds(0);
	assert(bonus.getRemainingMilliseconds() == 11499);
	bonus.addSeconds(3);
	assert(bonus.getRemainingMilliseconds() == 14499);
	bonus.reset();
	assert(bonus.getRemainingMilliseconds() == 1500);
	bonus.start(); bonus.updateMicroseconds(1500000); bonus.addSeconds(10);
	assert(bonus.hasExpired());
	bonus.start(); bonus.addSeconds(std::numeric_limits<uint64_t>::max());
	assert(bonus.getRemainingMilliseconds() == std::numeric_limits<uint64_t>::max());
	std::cout << "Timer tests passed: microsecond input, 180 s expiry, fractional frames and reset\n";
}
