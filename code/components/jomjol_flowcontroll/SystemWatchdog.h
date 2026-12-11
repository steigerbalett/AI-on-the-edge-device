#pragma once

#ifndef SYSTEMWATCHDOG_H
#define SYSTEMWATCHDOG_H

#include <stddef.h>
#include <stdint.h>

/*
 * System watchdog for long running devices
 *
 * - Flow watchdog: reboots the device if the automatic flow does not finish a round
 *   for a long time (hung camera, SD card, network or a deadlock)
 * - Heap guard: reboots the device in a planned way if the internal RAM or the PSRAM
 *   is nearly used up or too fragmented, before an allocation fails and the device crashes
 * - Last state: heap values, uptime, round and flow step are kept in RTC memory.
 *   They survive a crash or watchdog reset and are written to the log after the next boot.
 * - The ESP-IDF task watchdog supervises the watchdog task itself (if the task watchdog
 *   is available in the firmware), so a system that does not schedule tasks anymore is reset, too.
 */

/* Thresholds of the heap guard (bytes). A reboot needs SYSWD_HEAP_LOW_ROUNDS consecutive rounds below a limit */
#define SYSWD_INT_FREE_MIN          (14 * 1024)
#define SYSWD_INT_LARGEST_MIN       (6 * 1024)
#define SYSWD_SPI_LARGEST_MIN       (128 * 1024)
#define SYSWD_HEAP_LOW_ROUNDS       3
/* No heap guard reboot before this uptime: a device that is low on memory right after boot does not end in a reboot loop */
#define SYSWD_HEAP_MIN_UPTIME_S     (6 * 3600)

/* Flow watchdog: reboot if no round finished for 3 x interval + 10 min, at least 30 min */
#define SYSWD_FLOW_TIMEOUT_MIN_S    (30 * 60)
#define SYSWD_FLOW_TIMEOUT_ADD_S    (10 * 60)

/* Check cycle of the watchdog task and timeout of the ESP-IDF task watchdog */
#define SYSWD_CHECK_INTERVAL_S      15
#define SYSWD_TASK_WDT_TIMEOUT_S    120

typedef struct
{
    uint32_t intFree;
    uint32_t intLargest;
    uint32_t intMinFree;
    uint32_t spiFree;
    uint32_t spiLargest;
    uint32_t spiMinFree;
} syswd_heap_t;

/* Write the state saved before the last reset to the log (call once after the log file is available) */
void SystemWatchdogLogLastState(void);

/* Start the watchdog task (call once, before the flow task is created) */
void SystemWatchdogStart(void);

/* Flow task: interval of the automatic flow (ms, 0 = no automatic flow -> no flow watchdog) */
void SystemWatchdogSetFlowInterval(long interval_ms);

/* Flow task: a round started / finished */
void SystemWatchdogRoundStart(int round);
void SystemWatchdogRoundDone(int round);

/* Flow: current flow step (copied into RTC memory, no allocation) */
void SystemWatchdogSetStep(const char *step);

/* A reboot is about to happen: keep the cause in RTC memory, it is logged after the next boot
   (later step changes during the shutdown are ignored) */
void SystemWatchdogNoteReboot(const char *cause);

/* Flow task: check the heap after a round. Triggers a planned reboot if it stays too low. Returns true if a reboot was triggered */
bool SystemWatchdogCheckHeap(void);

/* Current heap values */
void SystemWatchdogGetHeap(syswd_heap_t *heap);

/* Number of reboots triggered by the watchdog since power on (kept in RTC memory) */
uint32_t SystemWatchdogGetRebootCount(void);

/* GET /coredump: download the crash dump from flash (decode with the matching firmware.elf),
   /coredump?erase=1 deletes it */
#include "esp_http_server.h"
esp_err_t SystemWatchdogCoreDumpHandler(httpd_req_t *req);

#endif // SYSTEMWATCHDOG_H
