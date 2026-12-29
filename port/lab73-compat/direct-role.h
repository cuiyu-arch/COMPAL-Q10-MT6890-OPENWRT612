/* SPDX-License-Identifier: GPL-2.0-only */
/* MTU3 data role only. Never authorize sourcing power on a direct board. */
/* Keep existing UCI host settings strict. Only an explicit dock selection
 * allows a local data host with the Type-C connector in Attached.SNK. */
enum direct_mode { DIRECT_AUTO, DIRECT_DEVICE, DIRECT_HOST, DIRECT_DOCK, USB_SCAN };

/* The boot mode is immutable. The probe budget belongs to one attachment. */
enum scan_phase { SCAN_NEW, SCAN_LISTEN, SCAN_CHECK, SCAN_TRY,
                  SCAN_FOUND, SCAN_LOST, SCAN_DONE };
struct usb_scan {
 enum scan_phase phase;
 unsigned long due;
 const char *status;
 int mv, rc;
};

struct direct_sample {
 int cc, id, pg, ctrl;
};

static const char *direct_block(int mode, struct direct_sample s)
{
 if (s.cc < 0 || s.id < 0 || s.pg < 0 || s.ctrl < 0) return "io-error";
 if (s.ctrl & 5) return "boost-or-hiz";
 if (mode == DIRECT_DOCK) {
  if (s.cc != 2 || s.id != 0) return "dock-mismatch";
 } else if ((mode != DIRECT_HOST && mode != DIRECT_AUTO) ||
            s.cc != 1 || s.id != 1) return "role-mismatch";
 if ((s.pg & 0x90) != 0x80) return "input-not-ready";
 return NULL;
}

static enum usb_role direct_decide(int mode, struct direct_sample first,
                                   struct direct_sample last, int mv,
                                   const char **reason)
{
 *reason = "waiting";
 if ((mode == DIRECT_AUTO || mode == DIRECT_DEVICE) && first.cc == 2 && first.id == 0 &&
     first.pg >= 0 && (first.pg & 0x80)) {
  *reason = "device";
  return USB_ROLE_DEVICE;
 }
 if (mode == DIRECT_DEVICE) return USB_ROLE_NONE;
 *reason = direct_block(mode, first);
 if (*reason) return USB_ROLE_NONE;
 *reason = direct_block(mode, last);
 if (*reason) return USB_ROLE_NONE;
 if (mv < 4500 || mv > 5500) {
  *reason = mv < 0 ? "adc-error" : "input-range";
  return USB_ROLE_NONE;
 }
 *reason = mode == DIRECT_DOCK ? "sink-host" : "external";
 return USB_ROLE_HOST;
}
