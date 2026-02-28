# Memfault ESP32 Demo App

ESP32 demo application with Memfault SDK integration for crash reporting,
OTA updates, and device metrics.

## Building

Requires ESP-IDF v5.x and the Memfault SDK.

```bash
idf.py build
idf.py flash monitor
```

## Tasks

| Task              | Purpose                                      |
|-------------------|----------------------------------------------|
| `main`            | Console CLI (linenoise)                      |
| `example_task`    | Periodic work task, monitored by watchdog    |
| `ota`             | Checks for OTA firmware updates hourly       |
| `mflt_periodic_u` | Uploads Memfault data hourly                 |
| `overflow_task`   | Demo task for triggering stack overflow       |

## Task Watchdog

The Memfault task watchdog runs as a FreeRTOS software timer every 10 seconds.
Monitored tasks must call `memfault_task_watchdog_feed()` within their configured
timeout window or the watchdog will trigger a crash capture.
