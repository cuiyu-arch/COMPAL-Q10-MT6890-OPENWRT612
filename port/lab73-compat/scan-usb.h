/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/usb.h>
#include "usb-board.h"

/* xHCI is bound at boot. Its two root hubs do not prove any cable is
 * connected. Only a configured external device on this port counts.
 * A hub counts even before a NIC is plugged into its downstream port. */
static int scan_child(struct usb_device *udev, void *unused)
{
 struct device *hc=udev->bus->controller;
 enum usb_device_state state=READ_ONCE(udev->state);
 if (!hc || !udev->parent || !of_node_name_eq(hc->of_node,"xhci0") ||
     !of_device_is_compatible(hc->of_node,"mediatek,mtk-xhci")) return 0;
 return state==USB_STATE_CONFIGURED || state==USB_STATE_SUSPENDED;
}
static bool scan_enumerated(void)
{
 return usb_for_each_dev(NULL,scan_child)==1;
}
