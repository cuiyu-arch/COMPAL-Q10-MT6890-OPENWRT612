/* Test the actual timer masks without touching GPIO or PMIC registers. */
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include "led-pattern.h"

int main(void)
{
 const unsigned expected[]={0x40,0x40,0,1,1,0,8,8,0};
 const unsigned nets[]={0,3,4,5};
 const unsigned cellular[]={0x003,0x3ff,0x005,0x015};
 const unsigned power[]={0,0x005,0x3ff,0x003,0x003,0x03f,0x003};
 assert(LED_TICK_MS==250 && LED_BOOT_TICKS==sizeof(expected)/sizeof(*expected));
 for(unsigned i=0;i<LED_BOOT_TICKS;i++) assert(led_boot_frame(i)==expected[i]);
 assert(!led_boot_frame(LED_BOOT_TICKS));
 for(unsigned w=0;w<3;w++)
  for(unsigned n=0;n<4;n++)
   for(unsigned b=0;b<8;b++)
    for(unsigned t=0;t<160;t++) {
     unsigned frame=led_status_frame(w,nets[n],b,t%20);
     unsigned step=1u<<(t%10);
     unsigned wanted=w;
     if(step&cellular[n]) wanted|=8;
     if(b==7) {
      if(t%4<2) wanted|=32;
     } else if(step&power[b]) wanted|=(b==1 || b==5 || b==6) ? 32 : 64;
     assert(frame==wanted);
    }
 puts("PASS LED boot sequence and 96 state combinations over 40 seconds");
}
