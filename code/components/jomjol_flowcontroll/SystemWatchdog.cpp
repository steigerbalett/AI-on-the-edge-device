#include "SystemWatchdog.h"

#include <string>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "sdkconfig.h"

#if CONFIG_ESP_TASK_WDT_EN
#include "esp_task_wdt.h"
#endif

#if CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH
#include "esp_core_dump.h"
#include "esp_flash.h"
#endif

#include "ClassLogFile.h"
#include "server_ota.h"

static const char *TAG = "SYSWD";

#define SYSWD_RTC_MAGIC 0x57445359 // "YSDW"
#define SYSWD_STEP_LEN  64

typedef enum
{
    SYSWD_REASON_NONE = 0,
    SYSWD_REASON_FLOW_HANG = 1,
    SYSWD_REASON_LOW_HEAP = 2,
} syswd_reason_t;

/* Kept in RTC memory: survives software reset, panic and watchdog reset (not power on) */
typedef struct
{
    uint32_t magic;
    uint32_t uptime_s;
    uint32_t round;
    uint32_t reason;
    uint32_t rebootCount;
    syswd_heap_t heap;
    char step[SYSWD_STEP_LEN];
    uint32_t checksum;
} syswd_rtc_t;

static RTC_NOINIT_ATTR syswd_rtc_t s_rtc;

static TaskHandle_t s_task = NULL;
static volatile int64_t s_lastProgress_us = 0; // last round start or end, 0 = no round started yet
static volatile long s_interval_ms = 0;
static volatile bool s_rebootRequested = false;
static volatile bool s_stepLocked = false; // a reboot cause was noted, later steps (shutdown) must not overwrite it
static int s_heapLowRounds = 0;

static uint32_t rtcChecksum(const syswd_rtc_t *rtc)
{
    const uint8_t *p = (const uint8_t *)rtc;
    uint32_t sum = 0x12345678;
    for (size_t i = 0; i < offsetof(syswd_rtc_t, checksum); i++)
        sum = (sum << 5) + sum + p[i];
    return sum;
}

static bool rtcValid(void)
{
    return s_rtc.magic == SYSWD_RTC_MAGIC && s_rtc.checksum == rtcChecksum(&s_rtc);
}

static void rtcSeal(void)
{
    s_rtc.magic = SYSWD_RTC_MAGIC;
    s_rtc.checksum = rtcChecksum(&s_rtc);
}

void SystemWatchdogGetHeap(syswd_heap_t *heap)
{
    heap->intFree = heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    heap->intLargest = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    heap->intMinFree = heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    heap->spiFree = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    heap->spiLargest = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
    heap->spiMinFree = heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM);
}

static std::string heapToString(const syswd_heap_t *h)
{
    char buf[160];
    snprintf(buf, sizeof(buf), "Int free %lu, largest %lu, min %lu | PSRAM free %lu, largest %lu, min %lu",
             (unsigned long)h->intFree, (unsigned long)h->intLargest, (unsigned long)h->intMinFree,
             (unsigned long)h->spiFree, (unsigned long)h->spiLargest, (unsigned long)h->spiMinFree);
    return std::string(buf);
}

static void rtcUpdate(void)
{
    if (!rtcValid())
        return;

    SystemWatchdogGetHeap(&s_rtc.heap);
    s_rtc.uptime_s = (uint32_t)(esp_timer_get_time() / 1000000);
    rtcSeal();
}

/* Crash dump in the "coredump" flash partition: write a short summary (task, PC, backtrace) to the log.
   The full dump stays in flash until it is overwritten by the next crash or deleted via /coredump?erase=1 */
static void logCoreDumpSummary(esp_reset_reason_t resetReason)
{
#if CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH
    size_t addr = 0, size = 0;
    if (esp_core_dump_image_get(&addr, &size) != ESP_OK || size == 0)
        return;

    bool crashNow = (resetReason == ESP_RST_PANIC || resetReason == ESP_RST_INT_WDT || resetReason == ESP_RST_TASK_WDT ||
                     resetReason == ESP_RST_WDT);
    if (!crashNow)
    {
        LogFile.WriteToFile(ESP_LOG_INFO, TAG, "An older crash dump is stored in flash (" + std::to_string(size) + " bytes), download: /coredump");
        return;
    }

    esp_core_dump_summary_t *summary = (esp_core_dump_summary_t *)calloc(1, sizeof(esp_core_dump_summary_t));
    if (summary == NULL)
        return;

    if (esp_core_dump_get_summary(summary) == ESP_OK)
    {
        char buf[24];
        summary->exc_task[sizeof(summary->exc_task) - 1] = '\0';
        snprintf(buf, sizeof(buf), "0x%08lx", (unsigned long)summary->exc_pc);
        std::string msg = "Crash dump: task '" + std::string(summary->exc_task) + "', PC " + buf;
#if CONFIG_IDF_TARGET_ARCH_XTENSA
        snprintf(buf, sizeof(buf), ", cause %lu", (unsigned long)summary->ex_info.exc_cause);
        msg += buf;
        snprintf(buf, sizeof(buf), ", vaddr 0x%08lx", (unsigned long)summary->ex_info.exc_vaddr);
        msg += buf;
        msg += ", backtrace";
        for (uint32_t i = 0; i < summary->exc_bt_info.depth && i < 16; i++)
        {
            snprintf(buf, sizeof(buf), " 0x%08lx", (unsigned long)summary->exc_bt_info.bt[i]);
            msg += buf;
        }
        if (summary->exc_bt_info.corrupted)
            msg += " (corrupted)";
#endif
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, msg);
        LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Full crash dump (" + std::to_string(size) + " bytes): download /coredump");
    }
    else
    {
        LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Crash dump in flash, but no summary readable, download: /coredump");
    }
    free(summary);
#endif
}

esp_err_t SystemWatchdogCoreDumpHandler(httpd_req_t *req)
{
#if CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH
    char query[32] = "";
    char value[8] = "";
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK &&
        httpd_query_key_value(query, "erase", value, sizeof(value)) == ESP_OK && strcmp(value, "1") == 0)
    {
        esp_err_t err = esp_core_dump_image_erase();
        LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Crash dump erased via /coredump?erase=1");
        httpd_resp_set_type(req, "text/plain");
        return httpd_resp_sendstr(req, err == ESP_OK ? "Crash dump erased" : "Erase failed");
    }

    size_t addr = 0, size = 0;
    if (esp_core_dump_image_get(&addr, &size) != ESP_OK || size == 0)
    {
        httpd_resp_set_type(req, "text/plain");
        return httpd_resp_sendstr(req, "No crash dump stored");
    }

    char *chunk = (char *)malloc(2048);
    if (chunk == NULL)
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Out of memory");

    httpd_resp_set_type(req, "application/octet-stream");
    httpd_resp_set_hdr(req, "Content-Disposition", "attachment; filename=\"coredump.bin\"");

    esp_err_t err = ESP_OK;
    for (size_t offset = 0; offset < size && err == ESP_OK; offset += 2048)
    {
        size_t len = (size - offset) < 2048 ? (size - offset) : 2048;
        err = esp_flash_read(NULL, chunk, addr + offset, len);
        if (err == ESP_OK)
            err = httpd_resp_send_chunk(req, chunk, len);
    }
    free(chunk);

    if (err != ESP_OK)
        return ESP_FAIL; // connection is closed by the server
    return httpd_resp_send_chunk(req, NULL, 0);
#else
    httpd_resp_set_type(req, "text/plain");
    return httpd_resp_sendstr(req, "Crash dump not enabled in this firmware");
#endif
}

void SystemWatchdogLogLastState(void)
{
    esp_reset_reason_t resetReason = esp_reset_reason();
    bool valid = rtcValid() && resetReason != ESP_RST_POWERON;

    if (valid && s_rtc.uptime_s > 0)
    {
        s_rtc.step[SYSWD_STEP_LEN - 1] = '\0';
        std::string msg = "State before last reset: uptime " + std::to_string(s_rtc.uptime_s / 3600) + "h " +
                          std::to_string((s_rtc.uptime_s / 60) % 60) + "min, round " + std::to_string(s_rtc.round) +
                          ", step '" + std::string(s_rtc.step) + "', " + heapToString(&s_rtc.heap);
        esp_log_level_t level = (resetReason == ESP_RST_SW && s_rtc.reason == SYSWD_REASON_NONE) ? ESP_LOG_INFO : ESP_LOG_WARN;
        LogFile.WriteToFile(level, TAG, msg);

        if (s_rtc.reason == SYSWD_REASON_FLOW_HANG)
            LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Last reboot was triggered by the watchdog: flow did not finish a round");
        else if (s_rtc.reason == SYSWD_REASON_LOW_HEAP)
            LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Last reboot was triggered by the watchdog: memory too low or too fragmented");
    }

    logCoreDumpSummary(resetReason);

    uint32_t rebootCount = valid ? s_rtc.rebootCount : 0;
    if (rebootCount > 0)
        LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Watchdog reboots since power on: " + std::to_string(rebootCount));

    memset(&s_rtc, 0, sizeof(s_rtc));
    s_rtc.rebootCount = rebootCount;
    strncpy(s_rtc.step, "Boot", SYSWD_STEP_LEN - 1);
    rtcSeal();
}

uint32_t SystemWatchdogGetRebootCount(void)
{
    return rtcValid() ? s_rtc.rebootCount : 0;
}

void SystemWatchdogSetStep(const char *step)
{
    if (!rtcValid() || step == NULL || s_stepLocked)
        return;

    strncpy(s_rtc.step, step, SYSWD_STEP_LEN - 1);
    s_rtc.step[SYSWD_STEP_LEN - 1] = '\0';
    rtcSeal();
}

void SystemWatchdogNoteReboot(const char *cause)
{
    if (cause == NULL || s_stepLocked)
        return;

    if (rtcValid())
    {
        snprintf(s_rtc.step, SYSWD_STEP_LEN, "Reboot: %s", cause);
        rtcSeal();
    }
    s_stepLocked = true;
    rtcUpdate();
}

void SystemWatchdogSetFlowInterval(long interval_ms)
{
    s_interval_ms = interval_ms;
}

void SystemWatchdogRoundStart(int round)
{
    s_lastProgress_us = esp_timer_get_time();
    if (rtcValid())
    {
        s_rtc.round = (uint32_t)round;
        rtcSeal();
    }
}

void SystemWatchdogRoundDone(int round)
{
    s_lastProgress_us = esp_timer_get_time();
    rtcUpdate();
}

static void requestReboot(syswd_reason_t reason, const std::string &msg)
{
    if (s_rebootRequested)
        return;
    s_rebootRequested = true;

    if (rtcValid())
    {
        s_rtc.reason = reason;
        s_rtc.rebootCount++;
        rtcSeal();
    }
    rtcUpdate();

    LogFile.WriteToFile(ESP_LOG_ERROR, TAG, msg + " -> reboot");
}

static long flowTimeout_s(void)
{
    long timeout = (long)(3 * (s_interval_ms / 1000)) + SYSWD_FLOW_TIMEOUT_ADD_S;
    return (timeout < SYSWD_FLOW_TIMEOUT_MIN_S) ? SYSWD_FLOW_TIMEOUT_MIN_S : timeout;
}

static void task_systemWatchdog(void *pvParameter)
{
    int64_t rebootDeadline_us = 0;

#if CONFIG_ESP_TASK_WDT_EN
    esp_task_wdt_config_t twdtConfig = {
        .timeout_ms = SYSWD_TASK_WDT_TIMEOUT_S * 1000,
        .idle_core_mask = 0, // idle tasks are not supervised: the flow keeps core 0 busy for a long time
        .trigger_panic = true,
    };
    esp_err_t err = esp_task_wdt_init(&twdtConfig);
    if (err == ESP_ERR_INVALID_STATE) // already initialized
        err = esp_task_wdt_reconfigure(&twdtConfig);
    if (err == ESP_OK)
        err = esp_task_wdt_add(NULL);
    if (err != ESP_OK)
        LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Task watchdog not available (" + std::to_string(err) + ")");
#endif

    LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Started (flow timeout >= " + std::to_string(SYSWD_FLOW_TIMEOUT_MIN_S / 60) + " min, heap guard active)");

    while (true)
    {
        vTaskDelay(pdMS_TO_TICKS(SYSWD_CHECK_INTERVAL_S * 1000));

#if CONFIG_ESP_TASK_WDT_EN
        esp_task_wdt_reset();
#endif
        rtcUpdate();

        int64_t now_us = esp_timer_get_time();

        if (!s_rebootRequested && s_interval_ms > 0 && s_lastProgress_us > 0)
        {
            long sinceProgress_s = (long)((now_us - s_lastProgress_us) / 1000000);
            if (sinceProgress_s > flowTimeout_s())
            {
                requestReboot(SYSWD_REASON_FLOW_HANG, "Flow made no progress for " + std::to_string(sinceProgress_s / 60) +
                                                          " min (step '" + std::string(s_rtc.step) + "')");
            }
        }

        if (s_rebootRequested)
        {
            if (rebootDeadline_us == 0)
            {
                // Planned reboot (reboot task stops camera, MQTT and WIFI). If it hangs, restart hard after 60 s.
                rebootDeadline_us = now_us + 60LL * 1000000;
                BaseType_t ok = xTaskCreate([](void *) { doReboot("watchdog"); vTaskDelete(NULL); }, "syswd_reboot", 4096, NULL, tskIDLE_PRIORITY + 5, NULL);
                if (ok != pdPASS)
                    esp_restart();
            }
            else if (now_us > rebootDeadline_us)
            {
                ESP_LOGE(TAG, "Planned reboot stalled -> esp_restart");
                esp_restart();
            }
        }
    }
}

bool SystemWatchdogCheckHeap(void)
{
    syswd_heap_t heap;
    SystemWatchdogGetHeap(&heap);

    LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "Heap: " + heapToString(&heap));

    bool low = heap.intFree < SYSWD_INT_FREE_MIN || heap.intLargest < SYSWD_INT_LARGEST_MIN || heap.spiLargest < SYSWD_SPI_LARGEST_MIN;

    if (!low)
    {
        s_heapLowRounds = 0;
        return false;
    }

    s_heapLowRounds++;
    LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Memory low (" + std::to_string(s_heapLowRounds) + "/" + std::to_string(SYSWD_HEAP_LOW_ROUNDS) + "): " + heapToString(&heap));

    if (s_heapLowRounds >= SYSWD_HEAP_LOW_ROUNDS && esp_timer_get_time() / 1000000 >= SYSWD_HEAP_MIN_UPTIME_S)
    {
        requestReboot(SYSWD_REASON_LOW_HEAP, "Memory stays too low or too fragmented");
        return true;
    }

    return false;
}

void SystemWatchdogStart(void)
{
    if (s_task != NULL)
        return;

    if (!rtcValid()) // SystemWatchdogLogLastState was not called
    {
        memset(&s_rtc, 0, sizeof(s_rtc));
        rtcSeal();
    }

    BaseType_t ok = xTaskCreate(&task_systemWatchdog, "sys_watchdog", 4096, NULL, tskIDLE_PRIORITY + 4, &s_task);
    if (ok != pdPASS)
    {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Watchdog task not created");
        s_task = NULL;
    }
}
