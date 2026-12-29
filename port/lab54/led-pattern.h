/* SPDX-License-Identifier: GPL-2.0-only */
/* Q10 DIY board. Values are the existing q10_led frame bits.
 * Do not combine the middle pair or use the unlit GPIO12. */
#ifndef Q10_LED_PATTERN_H
#define Q10_LED_PATTERN_H

#define TOP_GREEN 0x40u  /* ISINK1 */
#define TOP_BLUE  0x20u  /* ISINK2 */
#define MID_GREEN 0x01u  /* GPIO9 */
#define MID_RED   0x02u  /* GPIO116 */
#define LOW_RED   0x08u  /* GPIO19 */
#define LED_TICK_MS 250
#define LED_BOOT_TICKS 9
#define LED_CYCLE_TICKS 10

static inline unsigned int led_boot_frame(unsigned int tick)
{
 /* One pass, 500 ms on and 250 ms dark between positions and at exit. */
 static const unsigned char lamps[] = { TOP_GREEN, MID_GREEN, LOW_RED };

 if (tick >= LED_BOOT_TICKS || tick % 3 == 2)
  return 0;
 return lamps[tick / 3];
}

/* Kernel phase continues across the 3 s userspace polls. */
static inline unsigned int led_status_frame(unsigned int wifi, unsigned int net,
                                            unsigned int bat, unsigned int tick)
{
 unsigned int bits = wifi == 1 ? MID_GREEN : wifi == 2 ? MID_RED : 0;
 unsigned int t = tick % LED_CYCLE_TICKS;
 bool pair = t == 0 || t == 2;

 /* Single red emitter. Keep 3G steady and no service 0.5 s on / 2 s off. */
 if ((net == 0 && t < 2) || net == 3 || (net == 4 && pair) ||
     (net == 5 && (pair || t == 4)))
  bits |= LOW_RED;

 switch (bat) {
 case 1: if (pair) bits |= TOP_BLUE; break;       /* low */
 case 2: bits |= TOP_GREEN; break;                /* high or full */
 case 3:
 case 4: if (t < 2) bits |= TOP_GREEN; break;     /* charging, including fast */
 case 5: if (t < 6) bits |= TOP_BLUE; break;      /* 20 to 60 percent */
 case 6: if (t < 2) bits |= TOP_BLUE; break;      /* low charge current */
 case 7: if (tick % 4 < 2) bits |= TOP_BLUE; break; /* SDP without battery */
 }
 return bits;
}
#endif
