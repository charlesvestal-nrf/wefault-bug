/*
 * Application-specific CLI commands for the Memfault demo app.
 */

#include <stdio.h>
#include <string.h>

#include "esp_console.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "cmd_app";

// ---------------------------------------------------------------------------
// Overflow task — used to demonstrate stack overflow crash capture
// ---------------------------------------------------------------------------

static TaskHandle_t s_overflow_task_handle;

void prv_overflow_task(void *pvParameters) {
  // Wait until we are signaled to overflow
  ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

  // Intentionally cause a stack overflow via recursion
  volatile uint8_t buf[1024];
  memset((void *)buf, 0xEF, sizeof(buf));
  prv_overflow_task(pvParameters);
}

// ---------------------------------------------------------------------------
// CLI command: trigger_overflow
// ---------------------------------------------------------------------------

static int prv_cmd_trigger_overflow(int argc, char **argv) {
  ESP_LOGW(TAG, "Triggering stack overflow on overflow_task...");
  xTaskNotifyGive(s_overflow_task_handle);
  return 0;
}

// ---------------------------------------------------------------------------
// CLI command: crash
// ---------------------------------------------------------------------------

static int prv_cmd_crash(int argc, char **argv) {
  ESP_LOGW(TAG, "Forcing a crash via MEMFAULT_ASSERT(0)");
  MEMFAULT_ASSERT(0);
  return 0;  // unreachable
}

// ---------------------------------------------------------------------------
// Register commands
// ---------------------------------------------------------------------------

void cmd_app_register(TaskHandle_t overflow_task_handle) {
  s_overflow_task_handle = overflow_task_handle;

  const esp_console_cmd_t cmds[] = {
      {
          .command = "trigger_overflow",
          .help = "Trigger a stack overflow on the overflow task",
          .func = &prv_cmd_trigger_overflow,
      },
      {
          .command = "crash",
          .help = "Force a crash via MEMFAULT_ASSERT",
          .func = &prv_cmd_crash,
      },
  };

  for (int i = 0; i < sizeof(cmds) / sizeof(cmds[0]); i++) {
    ESP_ERROR_CHECK(esp_console_cmd_register(&cmds[i]));
  }
}
