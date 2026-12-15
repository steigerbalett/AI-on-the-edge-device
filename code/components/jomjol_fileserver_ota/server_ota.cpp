#include "server_ota.h"
#include <dirent.h>

#include <string>
#include "string.h"

#include "esp_private/esp_int_wdt.h"

#include <esp_task_wdt.h>

#include <string.h>
#include <ctype.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_log.h"
#include <esp_ota_ops.h>
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_flash_partitions.h"
#include "esp_partition.h"
#include <nvs.h>
#include "esp_app_format.h"
#include "nvs_flash.h"
#include "driver/gpio.h"
#include "errno.h"

#include <sys/stat.h>

#include "MainFlowControl.h"
#include "SystemWatchdog.h"
#include <lwip/sockets.h>
#include "server_file.h"
#include "server_help.h"
#include "server_GPIO.h"
#ifdef ENABLE_MQTT
#include "interface_mqtt.h"
#endif // ENABLE_MQTT
#include "ClassControllCamera.h"
#include "connect_wlan.h"

#include "ClassLogFile.h"

#include "Helper.h"
#include "psram.h"
#include "statusled.h"
#include "basic_auth.h"
#include "../../include/defines.h"

/*an ota data write buffer ready to write to the flash*/
static char ota_write_data[SERVER_OTA_SCRATCH_BUFSIZE + 1] = {0};

static const char *TAG = "OTA";

esp_err_t handler_reboot(httpd_req_t *req);
static bool ota_update_task(std::string fn);

std::string _file_name_update;
bool initial_setup = false;

void task_do_Update_ZIP(void *pvParameter)
{
    StatusLED(AP_OR_OTA, 1, true); // Signaling an OTA update
    std::string filetype = toUpper(getFileType(_file_name_update));
    LogFile.WriteToFile(ESP_LOG_INFO, TAG, "File: " + _file_name_update + " Filetype: " + filetype);

    if (filetype == "ZIP")
    {
        std::string in, outHtml, outHtmlTmp, outHtmlOld, outbin, zw, retfirmware;

        outHtml = "/sdcard/html";
        outHtmlTmp = "/sdcard/html_tmp";
        outHtmlOld = "/sdcard/html_old";
        outbin = "/sdcard/firmware";

        /* Abort before anything is modified if the update file itself is missing (upstream PR #4218).
         * The task has to reboot either way: CheckUpdate() is waiting for the reboot. */
        struct stat sb;
        if (stat(_file_name_update.c_str(), &sb) != 0)
        {
            LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Update file does not exist: " + _file_name_update + " -> aborting update, keeping the current Web UI!");
            doRebootOTA();
            vTaskDelete(NULL);
        }

        /* Remove the old and tmp html folder in case they still exist */
        removeFolder(outHtmlTmp.c_str(), TAG);
        removeFolder(outHtmlOld.c_str(), TAG);

        /* Extract the ZIP file. The content of the html folder gets extracted to the temporar folder html-temp. */
        LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Extracting ZIP file " + _file_name_update + "...");
        retfirmware = unzip_firmware(_file_name_update, outHtmlTmp + "/", outHtml + "/", outbin + "/", "/sdcard/", initial_setup);
        LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Files unzipped.");

        /* Abort before the html folder is touched if the extraction failed, a partly extracted
           web UI must not replace the running one (upstream PR #4218) */
        if (retfirmware == "ERROR")
        {
            LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Extracting the ZIP file failed -> aborting update, keeping the current Web UI!");
            removeFolder(outHtmlTmp.c_str(), TAG);
            doRebootOTA();
            vTaskDelete(NULL);
        }

        /* ZIP file got extracted, replace the old html folder with the new one */
        /* Only swap if the new web UI was extracted, and never end up without an html folder: the rename result
           was ignored before, so a failed rename left the device without web UI (idea from the pwsh fork, f0fa433d) */
        DIR *newHtml = opendir(outHtmlTmp.c_str());
        if (newHtml != NULL) {
            closedir(newHtml);
            LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Renaming folder " + outHtml + " to " + outHtmlOld + "...");
            bool oldMoved = RenameFolder(outHtml, outHtmlOld);
            LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Renaming folder " + outHtmlTmp + " to " + outHtml + "...");
            if (RenameFolder(outHtmlTmp, outHtml)) {
                LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Deleting folder " + outHtmlOld + "...");
                removeFolder(outHtmlOld.c_str(), TAG);
            }
            else {
                LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "New web UI could not be moved to " + outHtml + ", keeping the old one");
                if (oldMoved && !RenameFolder(outHtmlOld, outHtml)) {
                    LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Old web UI could not be restored, it is in " + outHtmlOld);
                }
                removeFolder(outHtmlTmp.c_str(), TAG);
            }
        }
        else {
            LogFile.WriteToFile(ESP_LOG_INFO, TAG, "No web UI in the update, keeping the current one");
        }

        if (retfirmware.length() > 0)
        {
            LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Found firmware.bin");
            ota_update_task(retfirmware);
        }

        LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Trigger reboot due to firmware update");
        doRebootOTA();
    }
    else if (filetype == "BIN")
    {
        LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Do firmware update - file: " + _file_name_update);
        ota_update_task(_file_name_update);
        LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Trigger reboot due to firmware update");
        doRebootOTA();
    }
    else
    {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Only ZIP-Files support for update during startup!");
    }
}

void CheckUpdate()
{
    FILE *pfile = fopen("/sdcard/update.txt", "r");
    if (pfile == NULL)
    {
        LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "No pending update");
        return;
    }

    char zw[1024] = "";
    fgets(zw, 1024, pfile);
    _file_name_update = std::string(zw);

    if (fgets(zw, 1024, pfile))
    {
        std::string _szw = std::string(zw);
        if (_szw == "init")
        {
            LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Inital Setup triggered");
        }
    }

    fclose(pfile);
    DeleteFile("/sdcard/update.txt"); // Prevent Boot Loop!!!
    LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Start update process (" + _file_name_update + ")");

    xTaskCreate(&task_do_Update_ZIP, "task_do_Update_ZIP", configMINIMAL_STACK_SIZE * 35, NULL, tskIDLE_PRIORITY + 1, NULL);
    while (1)
    {
        // wait until reboot within task_do_Update_ZIP
        vTaskDelay(1000 / portTICK_PERIOD_MS);
    }
}

static bool ota_update_task(std::string fn)
{
    ESP_LOGI(TAG, "Starting OTA update");

    const esp_partition_t *configured = esp_ota_get_boot_partition();
    const esp_partition_t *running = esp_ota_get_running_partition();

    if (configured != running)
    {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Configured OTA boot partition at offset " + to_string(configured->address) + ", but running from offset " + to_string(running->address));
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "(This can happen if either the OTA boot data or preferred boot image become somehow corrupted.)");
    }

    ESP_LOGI(TAG, "Running partition type %d subtype %d (offset 0x%08x)", running->type, running->subtype, (unsigned int)running->address);

    const esp_partition_t *update_partition = esp_ota_get_next_update_partition(NULL);
    ESP_LOGI(TAG, "Writing to partition subtype %d at offset 0x%x", update_partition->subtype, (unsigned int)update_partition->address);

    FILE *f = fopen(fn.c_str(), "rb"); // previously only "r
    if (f == NULL)
    {
        // File does not exist
        return false;
    }

    int data_read = fread(ota_write_data, 1, SERVER_OTA_SCRATCH_BUFSIZE, f);

    if (data_read <= 0)
    {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Error: SSL data read error");
        fclose(f);
        return false;
    }

    esp_err_t err = ESP_OK;
    esp_ota_handle_t update_handle = 0;
    int binary_file_length = 0;
    bool image_header_was_checked = false;

    while (data_read > 0)
    {
        if (image_header_was_checked == false)
        {
            esp_app_desc_t new_app_info;
            if (data_read > sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t) + sizeof(esp_app_desc_t))
            {
                // check current version with downloading
                memcpy(&new_app_info, &ota_write_data[sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t)], sizeof(esp_app_desc_t));
                ESP_LOGI(TAG, "New firmware version: %s", new_app_info.version);

                esp_app_desc_t running_app_info;
                if (esp_ota_get_partition_description(running, &running_app_info) == ESP_OK)
                {
                    ESP_LOGI(TAG, "Running firmware version: %s", running_app_info.version);
                }

                const esp_partition_t *last_invalid_app = esp_ota_get_last_invalid_partition();
                esp_app_desc_t invalid_app_info;
                if (esp_ota_get_partition_description(last_invalid_app, &invalid_app_info) == ESP_OK)
                {
                    ESP_LOGI(TAG, "Last invalid firmware version: %s", invalid_app_info.version);
                }

                // check current version with last invalid partition
                if (last_invalid_app != NULL)
                {
                    if (memcmp(invalid_app_info.version, new_app_info.version, sizeof(new_app_info.version)) == 0)
                    {
                        LogFile.WriteToFile(ESP_LOG_WARN, TAG, "New version is the same as invalid version");
                        LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Previously, there was an attempt to launch the firmware with " + string(invalid_app_info.version) + " version, but it failed");
                        LogFile.WriteToFile(ESP_LOG_WARN, TAG, "The firmware has been rolled back to the previous version");
                        fclose(f);
                        return false;
                    }
                }

                image_header_was_checked = true;

                err = esp_ota_begin(update_partition, OTA_SIZE_UNKNOWN, &update_handle);
                if (err != ESP_OK)
                {
                    LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "esp_ota_begin failed (" + string(esp_err_to_name(err)) + ")");
                    fclose(f);
                    return false;
                }
                ESP_LOGI(TAG, "esp_ota_begin succeeded");
            }
            else
            {
                LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "received package is not fit len");
                fclose(f);
                return false;
            }
        }

        err = esp_ota_write(update_handle, (const void *)ota_write_data, data_read);
        if (err != ESP_OK)
        {
            LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "esp_ota_write failed (" + string(esp_err_to_name(err)) + ")");
            esp_ota_abort(update_handle);
            fclose(f);
            return false;
        }

        binary_file_length += data_read;
        ESP_LOGD(TAG, "Written image length %d", binary_file_length);

        data_read = fread(ota_write_data, 1, SERVER_OTA_SCRATCH_BUFSIZE, f);
    }
    fclose(f);

    ESP_LOGI(TAG, "Total Write binary data length: %d", binary_file_length);

    err = esp_ota_end(update_handle);
    if (err != ESP_OK)
    {
        if (err == ESP_ERR_OTA_VALIDATE_FAILED)
        {
            LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Image validation failed, image is corrupted");
        }
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "esp_ota_end failed (" + string(esp_err_to_name(err)) + ")!");
        return false;
    }

    err = esp_ota_set_boot_partition(update_partition);
    if (err != ESP_OK)
    {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "esp_ota_set_boot_partition failed (" + string(esp_err_to_name(err)) + ")!");
    }

    return true;
}

static void print_sha256(const uint8_t *image_hash, const char *label)
{
    char hash_print[HASH_LEN * 2 + 1];
    hash_print[HASH_LEN * 2] = 0;

    for (int i = 0; i < HASH_LEN; ++i)
    {
        sprintf(&hash_print[i * 2], "%02x", image_hash[i]);
    }

    ESP_LOGI(TAG, "%s: %s", label, hash_print);
}

void CheckOTAUpdate(void)
{
    ESP_LOGI(TAG, "Start CheckOTAUpdateCheck...");

    uint8_t sha_256[HASH_LEN] = {0};
    esp_partition_t partition;

    // get sha256 digest for the partition table
    partition.address = ESP_PARTITION_TABLE_OFFSET;
    partition.size = ESP_PARTITION_TABLE_MAX_LEN;
    partition.type = ESP_PARTITION_TYPE_DATA;
    esp_partition_get_sha256(&partition, sha_256);
    print_sha256(sha_256, "SHA-256 for the partition table: ");

    // get sha256 digest for bootloader
    partition.address = ESP_BOOTLOADER_OFFSET;
    partition.size = ESP_PARTITION_TABLE_OFFSET;
    partition.type = ESP_PARTITION_TYPE_APP;
    esp_partition_get_sha256(&partition, sha_256);
    print_sha256(sha_256, "SHA-256 for bootloader: ");

    // get sha256 digest for running partition
    esp_partition_get_sha256(esp_ota_get_running_partition(), sha_256);
    print_sha256(sha_256, "SHA-256 for current firmware: ");

    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t ota_state;
    esp_err_t res_stat_partition = esp_ota_get_state_partition(running, &ota_state);

    switch (res_stat_partition)
    {
    case ESP_OK:
        ESP_LOGD(TAG, "CheckOTAUpdate Partition: ESP_OK");
        if (ota_state == ESP_OTA_IMG_PENDING_VERIFY)
        {
            if (getSystemStatus() == 0)
            {
                ESP_LOGI(TAG, "Diagnostics completed successfully! Continuing execution...");
                esp_ota_mark_app_valid_cancel_rollback();
            }
            else
            {
                LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Diagnostics failed! Start rollback to the previous version...");
                esp_ota_mark_app_invalid_rollback_and_reboot();
            }
        }
        break;
    case ESP_ERR_INVALID_ARG:
        ESP_LOGD(TAG, "CheckOTAUpdate Partition: ESP_ERR_INVALID_ARG");
        break;
    case ESP_ERR_NOT_SUPPORTED:
        ESP_LOGD(TAG, "CheckOTAUpdate Partition: ESP_ERR_NOT_SUPPORTED");
        break;
    case ESP_ERR_NOT_FOUND:
        ESP_LOGD(TAG, "CheckOTAUpdate Partition: ESP_ERR_NOT_FOUND");
        break;
    }
}

/* Download of an update zip from the GitHub releases of this fork (System -> OTA Update).
 * Only the release download URL of this repository is used, the client sends tag and file name,
 * never a URL. The file is saved in /sdcard/firmware/, the Web UI then installs it with
 * /ota?task=update&file=<name> like an uploaded file. */
#define OTA_RELEASE_DOWNLOAD_URL "https://github.com/steigerbalett/AI-on-the-edge-device/releases/download/"
#define OTA_DOWNLOAD_BUFSIZE 4096

enum ota_download_state_t
{
    OTA_DL_IDLE = 0,
    OTA_DL_RUNNING,
    OTA_DL_DONE,
    OTA_DL_ERROR
};

static volatile int ota_dl_state = OTA_DL_IDLE;
static volatile int ota_dl_received = 0;
static volatile int ota_dl_total = -1;
static char ota_dl_tag[64] = "";
static char ota_dl_file[100] = "";
static char ota_dl_error[100] = "";

static bool ota_download_name_valid(const std::string &value, bool allow_brackets)
{
    // No '/' is allowed, so ".." can not leave the folder. GitHub renames brackets in asset names to dots
    if ((value.length() == 0) || (value.length() > 90) || (value[0] == '.'))
    {
        return false;
    }

    for (char ch : value)
    {
        if (isalnum((unsigned char)ch) || (ch == '.') || (ch == '-') || (ch == '_'))
        {
            continue;
        }

        if (allow_brackets && ((ch == '(') || (ch == ')')))
        {
            continue;
        }

        return false;
    }

    return true;
}

static std::string ota_download_url_encode(const std::string &value)
{
    std::string out;
    char hex[4];

    for (char ch : value)
    {
        if (isalnum((unsigned char)ch) || (ch == '.') || (ch == '-') || (ch == '_'))
        {
            out.push_back(ch);
        }
        else
        {
            snprintf(hex, sizeof(hex), "%%%02X", (unsigned char)ch);
            out.append(hex);
        }
    }

    return out;
}

static void ota_download_fail(const char *error)
{
    strlcpy(ota_dl_error, error, sizeof(ota_dl_error));
    LogFile.WriteToFile(ESP_LOG_ERROR, TAG, std::string("Download of ") + ota_dl_file + " failed: " + error);
    ota_dl_state = OTA_DL_ERROR;
}

static void task_ota_download(void *pvParameter)
{
    std::string url = std::string(OTA_RELEASE_DOWNLOAD_URL) + ota_download_url_encode(ota_dl_tag) + "/" + ota_download_url_encode(ota_dl_file);
    std::string out = std::string("/sdcard/firmware/") + ota_dl_file;
    char error[100] = "";

    LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Download update: " + url);

    char *buf = (char *)malloc_psram_heap(std::string(TAG) + "->ota_download", OTA_DOWNLOAD_BUFSIZE, MALLOC_CAP_SPIRAM);
    FILE *pfile = fopen(out.c_str(), "wb");

    esp_http_client_config_t config = {};
    config.url = url.c_str();
    config.crt_bundle_attach = esp_crt_bundle_attach;
    config.timeout_ms = 20000;
    config.buffer_size = 4096;    // the redirect to the asset host has a long Location header
    config.buffer_size_tx = 4096; // and the redirected request a long URL
    config.user_agent = "AI-on-the-edge-device";
    esp_http_client_handle_t client = esp_http_client_init(&config);

    if ((buf == NULL) || (pfile == NULL) || (client == NULL))
    {
        snprintf(error, sizeof(error), "%s", (pfile == NULL) ? "Can not create the file on the SD card" : "Out of memory");
    }
    else
    {
        int status = 0;

        for (int redirects = 0; redirects <= 5; redirects++)
        {
            esp_err_t err = esp_http_client_open(client, 0);
            if (err != ESP_OK)
            {
                snprintf(error, sizeof(error), "Connection failed (%s)", esp_err_to_name(err));
                break;
            }

            int64_t content_length = esp_http_client_fetch_headers(client);
            status = esp_http_client_get_status_code(client);

            if ((status == 301) || (status == 302) || (status == 303) || (status == 307) || (status == 308))
            {
                // github.com answers with a redirect to the asset host
                err = esp_http_client_set_redirection(client);
                esp_http_client_close(client);
                if (err != ESP_OK)
                {
                    snprintf(error, sizeof(error), "Redirect failed (%s)", esp_err_to_name(err));
                    break;
                }
                continue;
            }

            if (status != 200)
            {
                snprintf(error, sizeof(error), "HTTP status %d", status);
                break;
            }

            ota_dl_total = (content_length > 0) ? (int)content_length : -1;

            while (true)
            {
                int len = esp_http_client_read(client, buf, OTA_DOWNLOAD_BUFSIZE);
                if (len < 0)
                {
                    snprintf(error, sizeof(error), "Connection lost after %d bytes", ota_dl_received);
                    break;
                }

                if (len == 0)
                {
                    if (!esp_http_client_is_complete_data_received(client))
                    {
                        snprintf(error, sizeof(error), "Download incomplete (%d bytes)", ota_dl_received);
                    }
                    break;
                }

                if (fwrite(buf, 1, len, pfile) != (size_t)len)
                {
                    snprintf(error, sizeof(error), "Write to the SD card failed (card full?)");
                    break;
                }

                ota_dl_received += len;
            }
            break;
        }

        if ((error[0] == '\0') && (status != 200))
        {
            snprintf(error, sizeof(error), "Too many redirects");
        }
    }

    if (client != NULL)
    {
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
    }

    if (pfile != NULL)
    {
        fclose(pfile);
    }

    if (buf != NULL)
    {
        free_psram_heap(std::string(TAG) + "->ota_download", buf);
    }

    if ((error[0] == '\0') && (ota_dl_total > 0) && (ota_dl_received != ota_dl_total))
    {
        snprintf(error, sizeof(error), "Size mismatch (%d of %d bytes)", ota_dl_received, ota_dl_total);
    }

    if (error[0] != '\0')
    {
        unlink(out.c_str());
        ota_download_fail(error);
    }
    else
    {
        LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Download done: " + out + " (" + std::to_string(ota_dl_received) + " bytes)");
        ota_dl_state = OTA_DL_DONE;
    }

    vTaskDelete(NULL);
}

static esp_err_t ota_download_status(httpd_req_t *req)
{
    static const char *states[] = {"idle", "running", "done", "error"};
    std::string json = std::string("{\"state\":\"") + states[ota_dl_state] + "\"" +
                       ",\"received\":" + std::to_string(ota_dl_received) +
                       ",\"total\":" + std::to_string(ota_dl_total) +
                       ",\"file\":\"" + ota_dl_file + "\"" +
                       ",\"error\":\"" + ota_dl_error + "\"}";

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, json.c_str(), json.length());
}

static esp_err_t ota_download_start(httpd_req_t *req, const char *query)
{
    char value[100];
    std::string tag, file;

    if (httpd_query_key_value(query, "tag", value, sizeof(value)) == ESP_OK)
    {
        tag = UrlDecode(value);
    }

    if (httpd_query_key_value(query, "file", value, sizeof(value)) == ESP_OK)
    {
        file = UrlDecode(value);
    }

    if (!ota_download_name_valid(tag, false) || (tag.length() >= sizeof(ota_dl_tag)) ||
        !ota_download_name_valid(file, true) || (file.rfind("AI-on-the-edge-device__update__", 0) != 0) ||
        (toUpper(getFileType(file)) != "ZIP"))
    {
        httpd_resp_set_status(req, HTTPD_400);
        return httpd_resp_sendstr(req, "Download refused - only the update zip of a release of this fork can be downloaded");
    }

    if (ota_dl_state == OTA_DL_RUNNING)
    {
        httpd_resp_set_status(req, "409 Conflict");
        return httpd_resp_sendstr(req, "A download is already running");
    }

    strlcpy(ota_dl_tag, tag.c_str(), sizeof(ota_dl_tag));
    strlcpy(ota_dl_file, file.c_str(), sizeof(ota_dl_file));
    ota_dl_error[0] = '\0';
    ota_dl_received = 0;
    ota_dl_total = -1;
    ota_dl_state = OTA_DL_RUNNING;

    if (xTaskCreate(&task_ota_download, "task_ota_download", 10 * 1024, NULL, tskIDLE_PRIORITY + 1, NULL) != pdPASS)
    {
        ota_download_fail("Can not create the download task (out of memory)");
        httpd_resp_set_status(req, HTTPD_500);
        return httpd_resp_sendstr(req, ota_dl_error);
    }

    return httpd_resp_sendstr(req, "download started");
}

esp_err_t handler_ota_update(httpd_req_t *req)
{
#ifdef DEBUG_DETAIL_ON
    LogFile.WriteHeapInfo("handler_ota_update - Start");
#endif

    LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "handler_ota_update");
    char _query[300];
    char _filename[100];
    char _valuechar[30];
    std::string fn = "/sdcard/firmware/";
    bool _file_del = false;
    std::string _task = "";

    if (httpd_req_get_url_query_str(req, _query, sizeof(_query)) == ESP_OK)
    {
        ESP_LOGD(TAG, "Query: %s", _query);

        if (httpd_query_key_value(_query, "task", _valuechar, 30) == ESP_OK)
        {
            ESP_LOGD(TAG, "task is found: %s", _valuechar);
            _task = std::string(_valuechar);
        }

        if (httpd_query_key_value(_query, "file", _filename, 100) == ESP_OK)
        {
            // Accept a bare filename (Web UI) and a full path (scripts). A full path used to give
            // "/sdcard/firmware//sdcard/firmware/x.zip" (upstream PR #4218)
            if (_filename[0] == '/')
                fn = std::string(_filename);
            else
                fn.append(_filename);
            ESP_LOGD(TAG, "File: %s", fn.c_str());
        }
        if (httpd_query_key_value(_query, "delete", _filename, 100) == ESP_OK)
        {
            fn.append(_filename);
            _file_del = true;
            ESP_LOGD(TAG, "Delete Default File: %s", fn.c_str());
        }
    }

    if (_task.compare("download") == 0)
    {
        return ota_download_start(req, _query);
    }

    if (_task.compare("downloadstatus") == 0)
    {
        return ota_download_status(req);
    }

    if (_task.compare("emptyfirmwaredir") == 0)
    {
        ESP_LOGD(TAG, "Start empty directory /firmware");
        delete_all_in_directory("/sdcard/firmware");
        std::string zw = "firmware directory deleted - v2\n";
        ESP_LOGD(TAG, "%s", zw.c_str());
        printf("Ausgabe: %s\n", zw.c_str());

        httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
        httpd_resp_send(req, zw.c_str(), strlen(zw.c_str()));

        ESP_LOGD(TAG, "Done empty directory /firmware");
        return ESP_OK;
    }

    if (_task.compare("update") == 0)
    {
        std::string filetype = toUpper(getFileType(fn));
        if (filetype.length() == 0)
        {
            std::string zw = "Update failed - no file specified (zip, bin, tfl, tlite)";
            httpd_resp_sendstr_chunk(req, zw.c_str());
            httpd_resp_sendstr_chunk(req, NULL);
            return ESP_OK;
        }

        if ((filetype == "TFLITE") || (filetype == "TFL"))
        {
            std::string out = "/sdcard/config/" + getFileFullFileName(fn);
            DeleteFile(out);
            CopyFile(fn, out);
            DeleteFile(fn);

            const char *resp_str = "Neural Network File copied.";
            httpd_resp_sendstr_chunk(req, resp_str);
            httpd_resp_sendstr_chunk(req, NULL);
            return ESP_OK;
        }

        if ((filetype == "ZIP") || (filetype == "BIN"))
        {
            LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Update for reboot");
            FILE *pfile = fopen("/sdcard/update.txt", "w");
            fwrite(fn.c_str(), fn.length(), 1, pfile);
            fclose(pfile);

            std::string zw = "reboot\n";
            httpd_resp_sendstr_chunk(req, zw.c_str());
            httpd_resp_sendstr_chunk(req, NULL);
            ESP_LOGD(TAG, "Send reboot");
            return ESP_OK;
        }

        std::string zw = "Update failed - no valid file specified (zip, bin, tfl, tlite)!";
        httpd_resp_sendstr_chunk(req, zw.c_str());
        httpd_resp_sendstr_chunk(req, NULL);
        return ESP_OK;
    }

    if (_task.compare("unziphtml") == 0)
    {
        ESP_LOGD(TAG, "Task unziphtml");

        std::string in = "/sdcard/firmware/html.zip";
        std::string out = "/sdcard/html";

        delete_all_in_directory(out);

        unzip_file(in, out + "/");
        std::string zw = "Web Interface Update Successfull!\nNo reboot necessary";
        httpd_resp_send(req, zw.c_str(), strlen(zw.c_str()));
        return ESP_OK;
    }

    if (_file_del)
    {
        ESP_LOGD(TAG, "Delete !! _file_del: %s", fn.c_str());
        struct stat file_stat;
        int _result = stat(fn.c_str(), &file_stat);
        ESP_LOGD(TAG, "Ergebnis %d\n", _result);

        if (_result == 0)
        {
            ESP_LOGD(TAG, "Deleting file: %s", fn.c_str());
            /* Delete file */
            unlink(fn.c_str());
        }
        else
        {
            LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "File does not exist: " + fn);
        }

        /* Respond with an empty chunk to signal HTTP response completion */
        std::string zw = "file deleted\n";
        ESP_LOGD(TAG, "%s", zw.c_str());
        httpd_resp_send(req, zw.c_str(), strlen(zw.c_str()));
        return ESP_OK;
    }

    std::string zw = "ota without parameter - should not be the case!";
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_send(req, zw.c_str(), strlen(zw.c_str()));

    LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "ota without parameter - should not be the case!");

#ifdef DEBUG_DETAIL_ON
    LogFile.WriteHeapInfo("handler_ota_update - Done");
#endif

    return ESP_OK;
}

void hard_restart()
{
    esp_task_wdt_config_t twdt_config = {
        .timeout_ms = 1,
        .idle_core_mask = (1 << portNUM_PROCESSORS) - 1, // Bitmask of all cores
        .trigger_panic = true,
    };
    ESP_ERROR_CHECK(esp_task_wdt_init(&twdt_config));

    esp_task_wdt_add(NULL);
    while (true)
        ;
}

void task_reboot(void *DeleteMainFlow)
{
    // write a reboot, to identify a reboot by purpouse
    FILE *pfile = fopen("/sdcard/reboot.txt", "w");
    std::string _s_zw = "reboot";
    fwrite(_s_zw.c_str(), strlen(_s_zw.c_str()), 1, pfile);
    fclose(pfile);

    vTaskDelay(3000 / portTICK_PERIOD_MS);

    if ((bool)DeleteMainFlow)
    {
        DeleteMainFlowTask(); // Kill autoflow task if executed in extra task, if not don't kill parent task
    }

    Camera.LightOnOff(false);
    StatusLEDOff();

/* Stop service tasks */
#ifdef ENABLE_MQTT
    MQTTdestroy_client(true);
#endif // ENABLE_MQTT
    gpio_handler_destroy();

    esp_camera_return_all();
    esp_camera_deinit();

    if (CAM_PIN_PWDN != GPIO_NUM_NC)
    {
        gpio_config_t io_conf = {
            .pin_bit_mask = (1ULL << CAM_PIN_PWDN),
            .mode = GPIO_MODE_OUTPUT,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        gpio_config(&io_conf);

        // Kamera komplett ausschalten
        ESP_LOGI(TAG, "Camera power down");
        gpio_set_level(CAM_PIN_PWDN, 1);
    }
    
    WIFIDestroy();

    vTaskDelay(3000 / portTICK_PERIOD_MS);
    esp_restart(); // Reset type: CPU reset (Reset both CPUs)

    vTaskDelay(5000 / portTICK_PERIOD_MS);
    hard_restart(); // Reset type: System reset (Triggered by watchdog), if esp_restart stalls (WDT needs to be activated)

    LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Reboot failed!");
    vTaskDelete(NULL); // Delete this task if it comes to this point
}

std::string rebootCauseFromRequest(httpd_req_t *req, const char *what)
{
    std::string cause = std::string("HTTP ") + what;
    struct sockaddr_in6 addr;
    socklen_t len = sizeof(addr);
    int sock = httpd_req_to_sockfd(req);
    if (sock >= 0 && getpeername(sock, (struct sockaddr *)&addr, &len) == 0)
    {
        char ip[48] = {0};
        if (addr.sin6_family == AF_INET6)
        {
            // IPv4 clients show up as IPv4-mapped IPv6 address (::ffff:a.b.c.d)
            const uint8_t *b = (const uint8_t *)&addr.sin6_addr;
            bool mapped = true;
            for (int i = 0; i < 10; ++i)
                mapped &= (b[i] == 0);
            mapped &= (b[10] == 0xff && b[11] == 0xff);
            if (mapped)
                snprintf(ip, sizeof(ip), "%u.%u.%u.%u", b[12], b[13], b[14], b[15]);
            else
                inet6_ntoa_r(addr.sin6_addr, ip, sizeof(ip));
        }
        else if (addr.sin6_family == AF_INET)
        {
            inet_ntoa_r(((struct sockaddr_in *)&addr)->sin_addr, ip, sizeof(ip));
        }
        if (ip[0])
            cause += std::string(" from ") + ip;
    }
    return cause;
}

void doReboot(const char *cause)
{
    SystemWatchdogNoteReboot(cause);
    // Level ERROR: also visible with the default log level, so a planned reboot can be told apart from a crash
    LogFile.WriteToFile(ESP_LOG_ERROR, TAG, std::string("Reboot requested (") + cause + "), restart in 5 s");
    LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Reboot in 5sec");

    BaseType_t xReturned = xTaskCreate(&task_reboot, "task_reboot", configMINIMAL_STACK_SIZE * 4, (void *)true, 10, NULL);
    if (xReturned != pdPASS)
    {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "task_reboot not created -> force reboot without killing flow");
        task_reboot((void *)false);
    }
    vTaskDelay(10000 / portTICK_PERIOD_MS); // Prevent serving web client fetch response until system is shuting down
}

void doRebootOTA()
{
    SystemWatchdogNoteReboot("firmware update");
    LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Reboot in 5sec");

    Camera.LightOnOff(false);
    StatusLEDOff();

    esp_camera_return_all();
    esp_camera_deinit();

    if (CAM_PIN_PWDN != GPIO_NUM_NC)
    {
        gpio_config_t io_conf = {
            .pin_bit_mask = (1ULL << CAM_PIN_PWDN),
            .mode = GPIO_MODE_OUTPUT,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        gpio_config(&io_conf);

        // Kamera komplett ausschalten
        ESP_LOGI(TAG, "Camera power down");
        gpio_set_level(CAM_PIN_PWDN, 1);
    }

    vTaskDelay(5000 / portTICK_PERIOD_MS);
    esp_restart(); // Reset type: CPU reset (Reset both CPUs)

    vTaskDelay(5000 / portTICK_PERIOD_MS);
    hard_restart(); // Reset type: System reset (Triggered by watchdog), if esp_restart stalls (WDT needs to be activated)
}

esp_err_t handler_reboot(httpd_req_t *req)
{
#ifdef DEBUG_DETAIL_ON
    LogFile.WriteHeapInfo("handler_reboot - Start");
#endif

    LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "handler_reboot");
    LogFile.WriteToFile(ESP_LOG_INFO, TAG, "!!! System will restart within 5 sec!!!");

    std::string response =
        "<html><head><script>"
        "function m(h) {"
        "document.getElementById('t').innerHTML=h;"
        "setInterval(function (){h +='.'; document.getElementById('t').innerHTML=h;"
        "fetch('reboot_page.html',{mode: 'no-cors'}).then(r=>{parent.location.href=('index.html');})}, 1000);"
        "}</script></head></html><body style='font-family: arial'><h3 id=t></h3>"
        "<script>m('Rebooting!<br>The page will automatically reload in around 25..60s.<br><br>');</script>"
        "</body></html>";

    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    std::string cause = rebootCauseFromRequest(req, "/reboot");
    httpd_resp_send(req, response.c_str(), strlen(response.c_str()));

    doReboot(cause.c_str());

#ifdef DEBUG_DETAIL_ON
    LogFile.WriteHeapInfo("handler_reboot - Done");
#endif

    return ESP_OK;
}

void register_server_ota_sdcard_uri(httpd_handle_t server)
{
    ESP_LOGI(TAG, "Registering URI handlers");

    httpd_uri_t camuri = {};
    camuri.method = HTTP_GET;
    camuri.uri = "/ota";
    camuri.handler = APPLY_BASIC_AUTH_FILTER(handler_ota_update);
    camuri.user_ctx = (void *)"Do OTA";
    httpd_register_uri_handler(server, &camuri);

    camuri.method = HTTP_GET;
    camuri.uri = "/reboot";
    camuri.handler = APPLY_BASIC_AUTH_FILTER(handler_reboot);
    camuri.user_ctx = (void *)"Reboot";
    httpd_register_uri_handler(server, &camuri);
}
