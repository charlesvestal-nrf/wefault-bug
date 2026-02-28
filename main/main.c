/*
 * Memfault ESP32 Demo App
 *
 * An ESP32 application that demonstrates Memfault SDK integration
 * including OTA updates, periodic data upload, and task watchdog monitoring.
 */

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "nvs_flash.h"

#include "memfault/components.h"
#include "memfault/esp_port/core.h"
#include "memfault/esp_port/http_client.h"

static const char *TAG = "app";

// ---------------------------------------------------------------------------
// Configuration
// ---------------------------------------------------------------------------

// Task watchdog checks run every 10 seconds
#define TASK_WATCHDOG_CHECK_PERIOD_MS (10 * 1000)

// The example task watchdog timeout — task must feed within this window
#define EXAMPLE_TASK_WATCHDOG_TIMEOUT_MS (60 * 1000)

// OTA check interval
#define OTA_CHECK_INTERVAL_MS (60 * 60 * 1000)  // 1 hour

// Periodic upload interval
#define PERIODIC_UPLOAD_INTERVAL_MS (60 * 60 * 1000)  // 1 hour

// ---------------------------------------------------------------------------
// Forward declarations
// ---------------------------------------------------------------------------

static void prv_example_task(void *pvParameters);
static void prv_ota_task(void *pvParameters);
static void prv_task_watchdog_timer_callback(TimerHandle_t xTimer);

// ---------------------------------------------------------------------------
// Task watchdog channel for example_task
// ---------------------------------------------------------------------------

static MemfaultTaskWatchdogChannel s_example_task_channel;

// ---------------------------------------------------------------------------
// OTA Task - checks for firmware updates periodically
// ---------------------------------------------------------------------------

static void prv_ota_task(void *pvParameters) {
  while (1) {
    ESP_LOGI(TAG, "Checking for OTA updates...");
    memfault_esp_port_ota_update();
    vTaskDelay(pdMS_TO_TICKS(OTA_CHECK_INTERVAL_MS));
  }
}

// ---------------------------------------------------------------------------
// Poster Task - handles periodic data upload to Memfault
// ---------------------------------------------------------------------------

static void prv_periodic_upload_task(void *pvParameters) {
  while (1) {
    ESP_LOGI(TAG, "Uploading data to Memfault...");
    memfault_esp_port_http_client_post_data();
    vTaskDelay(pdMS_TO_TICKS(PERIODIC_UPLOAD_INTERVAL_MS));
  }
}

// ---------------------------------------------------------------------------
// Example Task
//
// This task is monitored by the Memfault task watchdog. It must call
// memfault_task_watchdog_feed() within EXAMPLE_TASK_WATCHDOG_TIMEOUT_MS
// or the watchdog will trigger a fault.
// ---------------------------------------------------------------------------

static void prv_example_task(void *pvParameters) {
  // Register this task with the Memfault task watchdog
  memfault_task_watchdog_subscribe(&s_example_task_channel,
                                   EXAMPLE_TASK_WATCHDOG_TIMEOUT_MS);

  ESP_LOGI(TAG, "example_task started, watchdog timeout=%dms",
           EXAMPLE_TASK_WATCHDOG_TIMEOUT_MS);

  // Feed the watchdog once at startup
  memfault_task_watchdog_feed(&s_example_task_channel);

  while (1) {
    // BUG: This task sleeps for 120 seconds between iterations, but the
    // task watchdog timeout is only 60 seconds. After the first iteration,
    // the task will be asleep when the watchdog fires, causing a crash.
    //
    // The watchdog feed at the top of the loop won't help because the task
    // spends most of its time in vTaskDelay — well past the 60s timeout.

    // Simulate doing some periodic work
    ESP_LOGI(TAG, "example_task: doing periodic work...");
    // ... (sensor reads, processing, etc.)

    // Feed the watchdog after completing work
    memfault_task_watchdog_feed(&s_example_task_channel);

    // Sleep for 2 minutes before next cycle — this exceeds the 60s watchdog!
    vTaskDelay(pdMS_TO_TICKS(120 * 1000));
  }
}

// ---------------------------------------------------------------------------
// Task Watchdog Timer Callback
//
// Runs from the FreeRTOS Timer Service task ("Tmr Svc") every
// TASK_WATCHDOG_CHECK_PERIOD_MS. Checks if any registered task has
// exceeded its watchdog timeout.
// ---------------------------------------------------------------------------

static void prv_task_watchdog_timer_callback(TimerHandle_t xTimer) {
  // This will assert (crash) if any task hasn't fed its watchdog in time.
  // When example_task is stuck in its 120s vTaskDelay, this check will
  // find the watchdog expired and call MEMFAULT_ASSERT => abort().
  memfault_task_watchdog_check_all();
}

// ---------------------------------------------------------------------------
// Overflow task - used for stack overflow demos
// ---------------------------------------------------------------------------

static TaskHandle_t s_overflow_task_handle;

static void prv_overflow_task(void *pvParameters) {
  // Wait for notification to trigger overflow
  ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

  // Intentional stack overflow for demo purposes
  volatile uint8_t buf[1024];
  memset((void *)buf, 0xEF, sizeof(buf));
  prv_overflow_task(pvParameters);  // recursive call
}

// ---------------------------------------------------------------------------
// WiFi initialization
// ---------------------------------------------------------------------------

static void prv_wifi_init(void) {
  ESP_ERROR_CHECK(esp_netif_init());
  ESP_ERROR_CHECK(esp_event_loop_create_default());
  esp_netif_create_default_wifi_sta();

  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&cfg));
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  ESP_ERROR_CHECK(esp_wifi_start());
}

// ---------------------------------------------------------------------------
// App main
// ---------------------------------------------------------------------------

void app_main(void) {
  // Initialize NVS (required for WiFi)
  esp_err_t ret = nvs_flash_init();
  if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase());
    ret = nvs_flash_init();
  }
  ESP_ERROR_CHECK(ret);

  // Initialize Memfault SDK
  memfault_boot();
  memfault_device_info_dump();

  // Initialize WiFi
  prv_wifi_init();

  // Start the task watchdog timer — runs on the "Tmr Svc" task
  TimerHandle_t watchdog_timer = xTimerCreate(
      "mflt_wdog",
      pdMS_TO_TICKS(TASK_WATCHDOG_CHECK_PERIOD_MS),
      pdTRUE,   // auto-reload
      NULL,
      prv_task_watchdog_timer_callback);
  xTimerStart(watchdog_timer, 0);

  // Create application tasks
  xTaskCreate(prv_ota_task, "ota", 8192, NULL, 5, NULL);
  xTaskCreate(prv_periodic_upload_task, "mflt_periodic_u", 8192, NULL, 5, NULL);
  xTaskCreate(prv_example_task, "example_task", 4096, NULL, 5, NULL);
  xTaskCreate(prv_overflow_task, "overflow_task", 512, NULL, 5, &s_overflow_task_handle);

  ESP_LOGI(TAG, "All tasks started. Entering console loop.");

  // Main task becomes the CLI console
  while (1) {
    char *line = linenoise("esp32> ");
    if (line != NULL) {
      esp_err_t err;
      esp_console_run(line, &err);
      linenoiseFree(line);
    }
  }
}
