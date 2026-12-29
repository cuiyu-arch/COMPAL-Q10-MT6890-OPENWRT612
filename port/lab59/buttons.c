/* SPDX-License-Identifier: GPL-2.0-only */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <stdio.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>

#include "button-policy.h"

#define STATE_PATH "/sys/bus/platform/devices/q10-buttons/state"
#define UPDATE_LOCK "/tmp/q10-update/lock"

static uint64_t monotonic_ms(void)
{
	struct timespec now;

	if (clock_gettime(CLOCK_BOOTTIME, &now))
		return 0;
	return (uint64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static void read_buttons(int *reset, int *power)
{
	FILE *state = fopen(STATE_PATH, "r");

	*reset = *power = -1;
	if (!state)
		return;
	if (fscanf(state, "%d %d", reset, power) != 2)
		*reset = *power = -1;
	fclose(state);
	if (*reset != 0 && *reset != 1)
		*reset = -1;
	if (*power != 0 && *power != 1)
		*power = -1;
}

static bool update_in_progress(void)
{
	return access(UPDATE_LOCK, F_OK) == 0 || errno != ENOENT;
}

int main(void)
{
	struct button reset = {0}, power = {0};
	uint64_t last = 0;

	openlog("q10-buttons", LOG_PID, LOG_DAEMON);
	for (;;) {
		struct timespec delay = { .tv_nsec = BUTTON_POLL_MS * 1000000 };
		int reset_raw, power_raw;
		uint64_t now;
		bool reboot, shutdown;
		const char *command;

		read_buttons(&reset_raw, &power_raw);
		now = monotonic_ms();
		if (!now || now < last || now - last > BUTTON_MAX_GAP_MS ||
		    (reset_raw == 1 && power_raw == 1) || update_in_progress()) {
			reset = power = (struct button){0};
		} else {
			reboot = button_update(&reset, reset_raw, now, BUTTON_RESET_MS);
			shutdown = button_update(&power, power_raw, now, BUTTON_POWER_MS);
			if (reboot != shutdown && !update_in_progress()) {
				command = reboot ? "/sbin/reboot" : "/sbin/poweroff";
				syslog(LOG_NOTICE, "%s button requested %s",
				       reboot ? "reset" : "power", command);
				execl(command, command, (char *)NULL);
				syslog(LOG_ERR, "failed to run %s: %m", command);
				return 1;
			}
		}
		last = now;
		nanosleep(&delay, NULL);
	}
}
