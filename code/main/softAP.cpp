#ifdef ENABLE_SOFTAP
// If ENABLE_SOFTAP is disabled, set CONFIG_ESP_WIFI_SOFTAP_SUPPORT=n in sdkconfig.defaults to save 28k of flash

/*
 * Minimal captive portal for the WLAN setup
 *
 * Starts only if /sdcard/wlan.ini is missing. The device opens the access point "AI-on-the-Edge"
 * (no password). Every DNS query is answered with the IP of the device and every unknown URL is
 * redirected to the setup page, so phones and laptops open the page by themselves.
 * The page asks for SSID, password and an optional hostname, writes wlan.ini and restarts the device.
 *
 * A missing config.ini does not start the portal anymore: the device connects to the WLAN and the
 * configuration can be uploaded or created in the normal web interface.
 */

#include "../../include/defines.h"
#include "softAP.h"

#include <string.h>
#include <string>
#include <algorithm>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_mac.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "lwip/sockets.h"

#include "ClassLogFile.h"
#include "Helper.h"
#include "read_wlanini.h"
#include "statusled.h"

static const char *TAG = "WIFI AP";

#define PORTAL_IP_STR "192.168.4.1"
#define PORTAL_URL    "http://" PORTAL_IP_STR "/"

/* ---------------------------------------------------------------------------------------------- */
/* DNS: answer every A query with the IP of the access point                                       */
/* ---------------------------------------------------------------------------------------------- */

static void task_captive_dns(void *pvParameter)
{
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0)
    {
        ESP_LOGE(TAG, "DNS: socket failed");
        vTaskDelete(NULL);
        return;
    }

    struct sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(53);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0)
    {
        ESP_LOGE(TAG, "DNS: bind failed");
        close(sock);
        vTaskDelete(NULL);
        return;
    }

    const uint32_t ip = inet_addr(PORTAL_IP_STR);
    uint8_t buf[512];

    while (true)
    {
        struct sockaddr_in client = {};
        socklen_t clientLen = sizeof(client);
        int len = recvfrom(sock, buf, sizeof(buf) - 16, 0, (struct sockaddr *)&client, &clientLen);
        if (len < 0)
        {
            vTaskDelay(pdMS_TO_TICKS(100)); // transient socket error: back off instead of spinning
            continue;
        }
        if (len < 12)
            continue;

        uint16_t qdcount = (buf[4] << 8) | buf[5];
        if ((buf[2] & 0x80) || qdcount != 1) // only plain queries with one question
            continue;

        // end of the question name
        int pos = 12;
        while (pos < len && buf[pos] != 0)
            pos += buf[pos] + 1;
        pos += 1; // zero byte
        if (pos + 4 > len)
            continue;

        uint16_t qtype = (buf[pos] << 8) | buf[pos + 1];
        pos += 4; // type + class

        buf[2] = 0x81; // response, recursion desired
        buf[3] = 0x80; // recursion available, no error
        buf[6] = buf[7] = 0; // no answer
        buf[8] = buf[9] = buf[10] = buf[11] = 0; // no authority/additional records

        if (qtype == 1) // A record
        {
            buf[7] = 1; // one answer
            const uint8_t answer[] = {0xC0, 0x0C,             // name: pointer to the question
                                      0x00, 0x01, 0x00, 0x01, // type A, class IN
                                      0x00, 0x00, 0x00, 0x3C, // TTL 60 s
                                      0x00, 0x04};            // 4 bytes address
            memcpy(&buf[pos], answer, sizeof(answer));
            pos += sizeof(answer);
            memcpy(&buf[pos], &ip, 4);
            pos += 4;
        }

        sendto(sock, buf, pos, 0, (struct sockaddr *)&client, clientLen);
    }
}

/* ---------------------------------------------------------------------------------------------- */
/* HTTP                                                                                            */
/* ---------------------------------------------------------------------------------------------- */

static const char PORTAL_PAGE[] =
    "<!DOCTYPE html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>AI-on-the-Edge WLAN setup</title><style>"
    "body{font-family:sans-serif;max-width:420px;margin:20px auto;padding:0 12px}"
    "input,button{width:100%;box-sizing:border-box;padding:10px;margin:6px 0 14px;font-size:16px}"
    "button{background:#1e6fd9;color:#fff;border:0;border-radius:4px}small{color:#666}"
    "#nets button{background:#f2f2f2;color:#000;text-align:left;margin:0 0 4px;display:flex;justify-content:space-between}"
    "#rescan{background:#fff;color:#1e6fd9;border:1px solid #1e6fd9;margin-top:4px}"
    ".show{display:flex;align-items:center;gap:8px;margin:-8px 0 14px}.show input{width:auto;margin:0}"
    "</style></head><body><h2>AI-on-the-Edge</h2><p>WLAN setup. <small>No usable wlan.ini on the SD card.</small></p>"
    "<label>WLANs in range <small>(tap to select)</small></label><div id='nets'><small>Scanning...</small></div>"
    "<button type='button' id='rescan' onclick='scan()'>Scan again</button>"
    "<form method='POST' action='/save'>"
    "<label>WLAN (SSID)</label><input name='ssid' id='ssid' required maxlength='32' autocomplete='off'>"
    "<label>Password</label><input name='pwd' id='pwd' type='password' maxlength='64' autocomplete='off' autocapitalize='off' spellcheck='false'>"
    "<label class='show'><input type='checkbox' onchange=\"document.getElementById('pwd').type=this.checked?'text':'password'\">Show password</label>"
    "<label>Hostname <small>(optional, default watermeter)</small></label><input name='hn' maxlength='32' pattern='[A-Za-z0-9-]*'>"
    "<button type='submit'>Save and restart</button></form>"
    "<script>function bars(r){return r>-55?'▂▄▆█':r>-67?'▂▄▆':r>-78?'▂▄':'▂';}"
    "function scan(){var d=document.getElementById('nets');d.innerHTML='<small>Scanning...</small>';"
    "fetch('/scan').then(r=>r.json()).then(l=>{d.innerHTML='';if(!l.length){d.innerHTML='<small>No WLAN found, enter the name below.</small>';}"
    "l.forEach(n=>{var b=document.createElement('button');b.type='button';var t=document.createElement('span');t.textContent=n.s;"
    "var q=document.createElement('span');q.textContent=bars(n.r)+(n.o?'':' 🔒');b.appendChild(t);b.appendChild(q);"
    "b.onclick=function(){document.getElementById('ssid').value=n.s;document.getElementById('pwd').focus();};d.appendChild(b);});})"
    ".catch(()=>{d.innerHTML='<small>Scan failed, enter the name below.</small>';});}scan();</script>"
    "</body></html>";

static esp_err_t portal_page_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, PORTAL_PAGE, HTTPD_RESP_USE_STRLEN);
}

/* Everything else (connectivity checks of Android, iOS, Windows, ...) is redirected to the setup page */
static esp_err_t portal_redirect_handler(httpd_req_t *req, httpd_err_code_t err)
{
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", PORTAL_URL);
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, "", 0);
}

static esp_err_t portal_scan_handler(httpd_req_t *req)
{
    std::string json = "[";
    wifi_scan_config_t scanConfig = {};
    if (esp_wifi_scan_start(&scanConfig, true) == ESP_OK)
    {
        uint16_t count = 20;
        static wifi_ap_record_t records[20];
        if (esp_wifi_scan_get_ap_records(&count, records) == ESP_OK)
        {
            for (int i = 0; i < count; i++)
            {
                std::string escaped;
                for (const char *c = (const char *)records[i].ssid; *c; c++)
                {
                    if (*c == '"' || *c == '\\')
                        escaped += '\\';
                    if ((unsigned char)*c >= 0x20)
                        escaped += *c;
                }
                if (escaped.empty() || json.find("\"s\":\"" + escaped + "\"") != std::string::npos)
                    continue; // same SSID from several access points: the first one has the best signal
                json += std::string(json.length() > 1 ? "," : "") + "{\"s\":\"" + escaped + "\",\"r\":" + std::to_string(records[i].rssi) +
                        ",\"o\":" + (records[i].authmode == WIFI_AUTH_OPEN ? "1" : "0") + "}";
            }
        }
    }
    json += "]";
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, json.c_str(), json.length());
}

static std::string formValue(const std::string &body, const char *key)
{
    char value[256] = ""; // a 64 character password can be up to 192 characters URL encoded
    if (httpd_query_key_value(body.c_str(), key, value, sizeof(value)) != ESP_OK)
        return "";
    std::string raw(value);
    std::replace(raw.begin(), raw.end(), '+', ' '); // form encoding: '+' is a space, "%2B" is a '+'
    std::string out = UrlDecode(raw);
    out.erase(std::remove_if(out.begin(), out.end(), [](char c) { return c == '\r' || c == '\n'; }), out.end());
    return out;
}

static esp_err_t portal_save_handler(httpd_req_t *req)
{
    if (req->content_len == 0 || req->content_len > 600)
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid form");

    std::string body(req->content_len, '\0');
    int received = 0;
    while (received < (int)req->content_len)
    {
        int ret = httpd_req_recv(req, &body[received], req->content_len - received);
        if (ret <= 0)
            return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Receive failed");
        received += ret;
    }

    std::string ssid = formValue(body, "ssid");
    std::string pwd = formValue(body, "pwd");
    std::string hn = formValue(body, "hn");

    if (ssid.empty())
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "SSID missing");

    FILE *f = fopen(WLAN_CONFIG_FILE, "w");
    if (f == NULL)
    {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Unable to write wlan.ini");
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Unable to write wlan.ini to the SD card");
    }

    std::string text = ";++++++++++++++++++++++++++++++++++\n"
                       "; AI on the edge - WLAN configuration (written by the setup portal)\n"
                       "; ssid: Name of WLAN network (mandatory)\n"
                       "; password: Password of WLAN network (mandatory)\n\n";
    text += "ssid = \"" + ssid + "\"\n";
    text += "password = \"" + pwd + "\"\n\n";
    text += "; Hostname: Name of device in network, default \"watermeter\"\n";
    text += hn.empty() ? std::string(";hostname = \"watermeter\"\n\n") : "hostname = \"" + hn + "\"\n\n";
    text += "; Fixed IP: ip, gateway, netmask, dns (leave out for DHCP)\n"
            ";ip = \"xxx.xxx.xxx.xxx\"\n;gateway = \"xxx.xxx.xxx.xxx\"\n;netmask = \"xxx.xxx.xxx.xxx\"\n;dns = \"xxx.xxx.xxx.xxx\"\n\n"
            "; WLAN Mesh Parameter: Threshold for RSSI value to check for start switching access point (0 = disabled)\n"
            "RSSIThreshold = 0\n";

    bool ok = fputs(text.c_str(), f) >= 0;
    ok = (fclose(f) == 0) && ok;
    if (!ok)
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Unable to write wlan.ini to the SD card");

    LogFile.WriteToFile(ESP_LOG_INFO, TAG, "wlan.ini written by the setup portal (SSID: " + ssid + ") -> restart");

    const char *answer = "<!DOCTYPE html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'></head>"
                         "<body style='font-family:sans-serif;max-width:420px;margin:20px auto'><h2>Saved</h2>"
                         "<p>The device restarts and connects to the WLAN. Find its IP address in your router "
                         "or open http://watermeter (or your hostname).</p></body></html>";
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, answer, HTTPD_RESP_USE_STRLEN);

    vTaskDelay(pdMS_TO_TICKS(2000));
    esp_restart();
    return ESP_OK;
}

static httpd_handle_t start_portal_webserver(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.lru_purge_enable = true; // phones open several connections for the connectivity check
    httpd_handle_t server = NULL;
    if (httpd_start(&server, &config) != ESP_OK)
    {
        ESP_LOGE(TAG, "Web server not started");
        return NULL;
    }

    httpd_uri_t page = {};
    page.uri = "/";
    page.method = HTTP_GET;
    page.handler = portal_page_handler;
    httpd_register_uri_handler(server, &page);

    httpd_uri_t scan = {};
    scan.uri = "/scan";
    scan.method = HTTP_GET;
    scan.handler = portal_scan_handler;
    httpd_register_uri_handler(server, &scan);

    httpd_uri_t save = {};
    save.uri = "/save";
    save.method = HTTP_POST;
    save.handler = portal_save_handler;
    httpd_register_uri_handler(server, &save);

    httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, portal_redirect_handler);

    return server;
}

/* ---------------------------------------------------------------------------------------------- */
/* Access point                                                                                    */
/* ---------------------------------------------------------------------------------------------- */

static void wifi_init_softAP(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();
    esp_netif_create_default_wifi_sta(); // needed for the scan of WLANs

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    wifi_config_t wifi_config = {};
    strcpy((char *)wifi_config.ap.ssid, (const char *)EXAMPLE_ESP_WIFI_SSID);
    strcpy((char *)wifi_config.ap.password, (const char *)EXAMPLE_ESP_WIFI_PASS);
    wifi_config.ap.channel = EXAMPLE_ESP_WIFI_CHANNEL;
    wifi_config.ap.max_connection = EXAMPLE_MAX_STA_CONN;
    wifi_config.ap.authmode = (strlen(EXAMPLE_ESP_WIFI_PASS) == 0) ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA_WPA2_PSK;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "Access point \"%s\" started, setup page: " PORTAL_URL, EXAMPLE_ESP_WIFI_SSID);
}

/* true if wlan.ini contains a non-empty "ssid = ..." line */
static bool wlanIniHasSsid(void)
{
    FILE *f = fopen(WLAN_CONFIG_FILE, "r");
    if (f == NULL)
        return false;

    bool found = false;
    char line[160];
    while (!found && fgets(line, sizeof(line), f) != NULL)
    {
        std::string l = trim(std::string(line));
        if (l.empty() || l[0] == ';' || toUpper(l.substr(0, 4)) != "SSID")
            continue;
        size_t eq = l.find('=');
        if (eq == std::string::npos || trim(l.substr(4, eq - 4)) != "")
            continue;
        std::string v = trim(l.substr(eq + 1));
        if (v.length() >= 2 && v.front() == '"' && v.back() == '"')
            v = v.substr(1, v.length() - 2);
        found = !v.empty();
    }
    fclose(f);
    return found;
}

void CheckStartAPMode()
{
    if (!FileExists(CONFIG_FILE))
        LogFile.WriteToFile(ESP_LOG_WARN, TAG, "config.ini not found: upload or create the configuration in the web interface");

    RecoverWlanIni(WLAN_CONFIG_FILE); // an interrupted rewrite left wlan.ini.new / wlan.ini.old

    if (FileExists(WLAN_CONFIG_FILE))
    {
        if (wlanIniHasSsid())
            return;
        LogFile.WriteToFile(ESP_LOG_WARN, TAG, "wlan.ini has no SSID -> starting setup access point \"" EXAMPLE_ESP_WIFI_SSID "\" (captive portal)");
    }
    else
    {
        LogFile.WriteToFile(ESP_LOG_WARN, TAG, "wlan.ini not found -> starting setup access point \"" EXAMPLE_ESP_WIFI_SSID "\" (captive portal)");
    }
    StatusLED(AP_OR_OTA, 2, true);

    wifi_init_softAP();
    start_portal_webserver();
    xTaskCreate(&task_captive_dns, "captive_dns", 3072, NULL, tskIDLE_PRIORITY + 3, NULL);

    while (true) // wait for the setup, the save handler restarts the device
        vTaskDelay(pdMS_TO_TICKS(1000));
}

#endif // #ifdef ENABLE_SOFTAP
