/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef Q10_BUTTON_POLICY_H
#define Q10_BUTTON_POLICY_H

#include <stdbool.h>
#include <stdint.h>

enum { BUTTON_POLL_MS = 50, BUTTON_DEBOUNCE_MS = 80, BUTTON_ARM_MS = 1000,
       BUTTON_MAX_GAP_MS = 300, BUTTON_RESET_MS = 1000, BUTTON_POWER_MS = 800 };

struct button {
	int initialized;
	int raw;
	int pressed;
	int armed;
	uint64_t change;
	uint64_t pressed_at;
};

static bool button_update(struct button *button, int raw, uint64_t now,
			  uint64_t hold_ms)
{
	if (raw < 0) {
		*button = (struct button){0};
		return false;
	}
	if (!button->initialized || raw != button->raw) {
		button->initialized = 1;
		button->raw = raw;
		button->change = now;
		return false;
	}
	if (!button->armed) {
		if (raw == 0 && now - button->change >= BUTTON_ARM_MS)
			button->armed = 1;
		return false;
	}
	if (now - button->change < BUTTON_DEBOUNCE_MS || raw == button->pressed)
		return false;

	button->pressed = raw;
	if (raw == 1) {
		button->pressed_at = button->change;
		return false;
	}
	return button->change - button->pressed_at >= hold_ms;
}

#endif
