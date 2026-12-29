/* SPDX-License-Identifier: GPL-2.0-only */
/* Shared by the two power drivers. Called only for opt-in, powered sinks,
 * under the port mutex. No charging, CC writes or VBUS source commands.
 * q10_mtu3_pause_idle() tests live and latched activity under the IRQ lock. */
static bool scan_input(struct q10_power *q)
{
 return !q->cv_fault && !atomic_read(&q->edges) &&
        !direct_block(DIRECT_DOCK,sample_port(q)) && !atomic_read(&q->edges);
}

static bool scan_voltage(struct q10_power *q)
{
 int raw;
 q->scan.mv=-1;
 if (!scan_input(q)) return false;
 raw=adc(q,1);
 if (raw<0) return false;
 q->scan.mv=raw*25;
 return q->scan.mv>=4500 && q->scan.mv<=5500 && scan_input(q);
}

static int scan_set(struct q10_power *q,enum usb_role want)
{
 int rc=usb_role_switch_set_role(q->sw,want);
 if (!rc && usb_role_switch_get_role(q->sw)!=want) rc=-EIO;
 if (rc) q->scan.rc=rc;
 return rc;
}

static void scan_finish(struct q10_power *q,const char *why,bool restore)
{
 struct usb_scan *s=&q->scan;
 enum usb_role role=usb_role_switch_get_role(q->sw);
 s->phase=SCAN_DONE;
 s->status=why;
 if (role==USB_ROLE_HOST && scan_set(q,USB_ROLE_NONE)) {
  s->status="stop-error";
  return;
 }
 if (role!=USB_ROLE_DEVICE && restore && scan_input(q) &&
     scan_set(q,USB_ROLE_DEVICE)) s->status="device-error";
}

static void scan_step(struct q10_power *q)
{
 struct usb_scan *s=&q->scan;
 enum usb_role actual=usb_role_switch_get_role(q->sw);
 bool host=s->phase==SCAN_TRY || s->phase==SCAN_FOUND || s->phase==SCAN_LOST;
 if (s->phase==SCAN_DONE) {
  /* Never probe again on this attachment, even after a failed role call. */
  if (actual!=USB_ROLE_DEVICE)
   scan_finish(q,s->status,scan_voltage(q));
  return;
 }
 if (host) {
  if (actual!=USB_ROLE_HOST || !scan_voltage(q)) {
   scan_finish(q,"input-blocked",false);
   return;
  }
  if (scan_enumerated()) {
   s->phase=SCAN_FOUND;
   s->status="peripheral";
  } else if (s->phase==SCAN_FOUND) {
   s->phase=SCAN_LOST;
   s->status="lost";
   s->due=jiffies+2*HZ;
  } else if (time_after_eq(jiffies,s->due)) {
   scan_finish(q,"fallback",true);
  }
  return;
 }
 if (actual!=USB_ROLE_DEVICE) {
  if (actual!=USB_ROLE_NONE || !scan_voltage(q) || scan_set(q,USB_ROLE_DEVICE)) {
   scan_finish(q,"input-blocked",false);
   return;
  }
 }
 if (s->phase==SCAN_NEW) {
  s->phase=SCAN_LISTEN;
  s->status="listening";
  s->due=jiffies+8*HZ;
  return;
 }
 if (time_before(jiffies,s->due)) return;
 if (!scan_voltage(q)) {
  scan_finish(q,"input-blocked",false);
  return;
 }
 if (s->phase==SCAN_LISTEN) {
  s->phase=SCAN_CHECK;
  s->due=jiffies+msecs_to_jiffies(250);
  return;
 }
 s->rc=q10_mtu3_pause_idle(q->sw);
 if (s->rc || usb_role_switch_get_role(q->sw)!=USB_ROLE_NONE) {
  scan_finish(q,s->rc==-EBUSY?"protected":"pause-error",true);
  return;
 }
 /* Do not carry permission across a disconnect during the role change. */
 if (!scan_input(q) || scan_set(q,USB_ROLE_HOST) || !scan_input(q)) {
  scan_finish(q,"host-error",false);
  return;
 }
 s->phase=SCAN_TRY;
 s->status="probing";
 s->due=jiffies+6*HZ;
}
