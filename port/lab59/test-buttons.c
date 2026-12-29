/* Exercise the shipped action policy without opening a device. */
#include <assert.h>
#include "button-policy.h"

static int sample(struct button *key, int value, uint64_t start,
		  uint64_t end, uint64_t hold)
{
	int count = 0;

	for (uint64_t t = start; t <= end; t += BUTTON_POLL_MS)
		count += button_update(key, value, t, hold);
	return count;
}

int main(void)
{
	struct button key = {0};

	assert(sample(&key, 1, 0, 2000, BUTTON_POWER_MS) == 0);
	assert(sample(&key, 0, 2050, 3150, BUTTON_POWER_MS) == 0);
	assert(sample(&key, 1, 3200, 3500, BUTTON_POWER_MS) == 0);
	assert(sample(&key, 0, 3550, 4000, BUTTON_POWER_MS) == 0);
	assert(sample(&key, 1, 4050, 4850, BUTTON_POWER_MS) == 0);
	assert(sample(&key, 0, 4900, 5100, BUTTON_POWER_MS) == 1);
	assert(sample(&key, 1, 5200, 6000, BUTTON_RESET_MS) == 0);
	assert(sample(&key, 0, 6050, 6400, BUTTON_RESET_MS) == 0);
	assert(sample(&key, 1, 6500, 7600, BUTTON_RESET_MS) == 0);
	assert(sample(&key, 0, 7650, 7950, BUTTON_RESET_MS) == 1);
	assert(sample(&key, 1, 8000, 9250, BUTTON_RESET_MS) == 0);
	assert(sample(&key, -1, 9300, 9300, BUTTON_RESET_MS) == 0);
	assert(sample(&key, 0, 9350, 11000, BUTTON_RESET_MS) == 0);
	assert(sample(&key, 1, 11050, 11100, BUTTON_RESET_MS) == 0);
	assert(sample(&key, 0, 11150, 11500, BUTTON_RESET_MS) == 0);
	return 0;
}
