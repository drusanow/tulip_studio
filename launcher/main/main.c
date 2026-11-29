// main.c - the Tulip CC launcher (factory app).
//
//   core 0  Wi-Fi, lwIP, web server, console, installer
//   core 1  LVGL UI + RGB panel interrupt, touch polling
#include "apps.h"
#include "console.h"
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tulip/sys.h"
#include "esp_netif.h"
#include "lsettings.h"
#include "tulip/display.h"
#include "tulip/fs.h"
#include "tulip/input.h"
#include "tulip/settings.h"
#include "ui/ui.h"
#include "web.h"
#include "wifi.h"

static const char *TAG = "launcher";

char g_start_fail[160];   // shown on the start page (ui.c), then cleared

// The last app start failed - a crash, a watchdog or a power dip before it
// had run a few seconds? Start it once more (most such failures don't
// repeat); a second failure is reported on the start page instead.
static bool check_failed_start(void) {
    const char *why = tulip_reset_failure();
    char app[24], stage[16];
    if (!why || !tulip_start_last(app, sizeof app, stage, sizeof stage) || !strcmp(stage, "ok")) return false;
    char mode[24];
    tulip_boot_mode_get(mode, sizeof mode);
    ESP_LOGW(TAG, "%s didn't start: %s during %s (retries %d)", app, why, stage, tulip_start_retries());
    if (tulip_start_retries() < 1 && g_ls.last_app[0]) {
        tulip_start_set_retries(1);
        char msg[96];
        snprintf(msg, sizeof msg, "%s restarted while starting (%s) - trying once more", app, why);
        boot_status("STARTING AGAIN", msg, -1);
        vTaskDelay(pdMS_TO_TICKS(1200));
        if (apps_launch_as(g_ls.last_app, mode, NULL)) return true;
    }
    tulip_start_set_retries(0);
    tulip_start_mark("", "");
    snprintf(g_start_fail, sizeof g_start_fail,
             "%s restarted twice while starting: %s, during %s.%s Tap it to try again; if it keeps "
             "happening, the CONSOLE page shows the log.",
             app, why, stage, strcmp(why, "power dip") ? "" : " Check the USB power supply.");
    return false;
}

void app_main(void) {
    tulip_settings_load();   // shared: touch calibration, brightness (also inits NVS)
    lsettings_load();        // launcher: Wi-Fi, PIN, autostart
    console_init();          // early, so the screen console sees the boot log
    // The screen first: it shows the progress of what follows (the first
    // start after flashing formats /files and copies the preloaded apps in,
    // which can take a minute) and builds the launcher once g_boot.done.
    tulip_input_start(1, 5);
    tulip_display_start(&(tulip_display_cfg_t){
        .core = 1, .priority = 4, .ui_create = ui_create, .ui_poll = ui_poll});
    boot_status("STARTING", "opening /files", -1);
    if (!tulip_fs_mount(false)) {
        boot_status("PREPARING STORAGE",
                    "first start after flashing: formatting /files (the old Tulip /user area)",
                    -1);
        if (!tulip_fs_mount(true)) ESP_LOGE(TAG, "no /files - check the partition table");
    }
    apps_init();             // slot table; imports the preloaded apps on first boot
    if (check_failed_start()) return;   // starting it again: the Tulip restarts into it
    boot_status("STARTING", "Wi-Fi", -1);
    // The web server first: its task needs 8 KB of internal RAM in one piece,
    // which is gone once Wi-Fi has its buffers - and ESP-IDF's httpd_start()
    // leaves port 80 taken when it fails there, so no later try can work.
    esp_netif_init();   // (wifi_init() calls it too; twice is harmless)
    if (g_ls.web_on) web_start();
    wifi_init();
    g_boot.done = true;
    ESP_LOGI(TAG, "launcher up - web PIN %s", g_ls.pin);
}
