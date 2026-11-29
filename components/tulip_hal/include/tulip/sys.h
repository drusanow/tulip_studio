// sys.h - app lifecycle under the Tulip launcher.
//
// The launcher lives in the factory partition. To run an app it copies the
// app image into one of four OTA slots (or reuses the slot that already
// holds it) and reboots into it. Every app calls tulip_app_init() first
// thing: that points the next boot back at the launcher, so a reset, a
// crash or a power cycle always lands in the launcher. (If an app dies
// before even getting that far, the bootloader's rollback check sends it
// back to the launcher too.)
#pragma once

#include <stdbool.h>

// Apps: call at the top of app_main(). Harmless when run standalone.
void tulip_app_init(void);

// The Tulip Studio image runs either one app on its own or the Studio:
// the launcher leaves the choice here before it boots the image. "" (or
// "studio") = the Studio; else an app's name ("drumster9"). NVS must be up.
void tulip_boot_mode_set(const char *mode);
void tulip_boot_mode_get(char *out, int len);

// Apps: leave and go back to the launcher. Never returns.
void tulip_exit_to_launcher(void);

// True when this image is running from an app slot (i.e. under the launcher).
bool tulip_under_launcher(void);

// True on a real start (power on, reset button, after flashing); false
// when the board restarted itself: back from an app, a software restart,
// a crash. The launcher's power-on extras (calibration prompt, autostart)
// only happen on a real start.
bool tulip_cold_start(void);

// --- how far an app's start got (for the launcher to see a failed one) ----
//
// An app marks the stages of its start ("init", "ui") and then "ok" once
// it has run a few seconds; the marks are in NVS, so they survive the reset.
// The launcher, at its start, reads the last one with the reason for that
// reset: a crash, a watchdog or a power dip before "ok" means the app failed
// to start. "" clears the record.
void tulip_start_mark(const char *app, const char *stage);
// false if there is none; app / stage as marked
bool tulip_start_last(char *app, int alen, char *stage, int slen);
// The reason for the last reset, when it was a failure ("crash",
// "watchdog", "power dip"); NULL for an ordinary restart or power on.
const char *tulip_reset_failure(void);
// How many times the launcher has started a failed app again (cleared when
// a start reaches "ok").
int tulip_start_retries(void);
void tulip_start_set_retries(int n);
