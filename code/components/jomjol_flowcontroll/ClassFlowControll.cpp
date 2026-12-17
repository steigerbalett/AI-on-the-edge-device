#include "ClassFlowControll.h"
#include "FlowFastMode.h"
#include "esp_timer.h"
#include "SystemWatchdog.h"

#include "connect_wlan.h"
#include "read_wlanini.h"

#include "freertos/task.h"

#include <sys/stat.h>
#include <cmath>
#include "ReadingDiagnostics.h"
#include <new>

#ifdef __cplusplus
extern "C" {
#endif
#include <dirent.h>
#ifdef __cplusplus
}
#endif

#include "ClassLogFile.h"
#include "time_sntp.h"
#include "Helper.h"
#include "server_ota.h"
#ifdef ENABLE_MQTT
    #include "interface_mqtt.h"
    #include "server_mqtt.h"
#endif //ENABLE_MQTT

#include "server_help.h"
#include "MainFlowControl.h"
#include "basic_auth.h"
#include "../../include/defines.h"

volatile bool g_flowFastMode = false;
volatile bool g_flowContinuous = false;

static const char* TAG = "FLOWCTRL";

//#define DEBUG_DETAIL_ON

std::string ClassFlowControll::doSingleStep(std::string _stepname, std::string _host)
{
    std::string _classname = "";
    std::string result = "";

    ESP_LOGD(TAG, "Step %s start", _stepname.c_str());

    if ((_stepname.compare("[TakeImage]") == 0) || (_stepname.compare(";[TakeImage]") == 0)) {
        _classname = "ClassFlowTakeImage";
    }
	
    if ((_stepname.compare("[Alignment]") == 0) || (_stepname.compare(";[Alignment]") == 0)) {
        _classname = "ClassFlowAlignment";
    }
	
    if ((_stepname.compare(0, 7, "[Digits") == 0) || (_stepname.compare(0, 8, ";[Digits") == 0)) {
        _classname = "ClassFlowCNNGeneral";
    }
	
    if ((_stepname.compare("[Analog]") == 0) || (_stepname.compare(";[Analog]") == 0)) {
        _classname = "ClassFlowCNNGeneral";
    }
	
    #ifdef ENABLE_MQTT
        if ((_stepname.compare("[MQTT]") == 0) || (_stepname.compare(";[MQTT]") == 0)) {
            _classname = "ClassFlowMQTT";
        }
    #endif //ENABLE_MQTT

    #ifdef ENABLE_INFLUXDB
        if ((_stepname.compare("[InfluxDB]") == 0) || (_stepname.compare(";[InfluxDB]") == 0)) {
            _classname = "ClassFlowInfluxDB";
        }
        if ((_stepname.compare("[InfluxDBv2]") == 0) || (_stepname.compare(";[InfluxDBv2]") == 0)) {
            _classname = "ClassFlowInfluxDBv2";
        }
    #endif //ENABLE_INFLUXDB
	
    #ifdef ENABLE_WEBHOOK
        if ((_stepname.compare("[Webhook]") == 0) || (_stepname.compare(";[Webhook]") == 0)) {
            _classname = "ClassFlowWebhook";
        }
    #endif //ENABLE_WEBHOOK

    for (int i = 0; i < FlowControll.size(); ++i) {
        if (FlowControll[i]->name().compare(_classname) == 0) {
            if (!(FlowControll[i]->name().compare("ClassFlowTakeImage") == 0)) {
                // if it is a TakeImage, the image does not need to be included, this happens automatically with the html query.
                FlowControll[i]->doFlow("");
            }
		
            result = FlowControll[i]->getHTMLSingleStep(_host);
        }
    }

    ESP_LOGD(TAG, "Step %s end", _stepname.c_str());

    return result;
}

std::string ClassFlowControll::TranslateAktstatus(std::string _input)
{
    if (_input.compare("ClassFlowTakeImage") == 0) {
        return ("Take Image");
    }

    if (_input.compare("ClassFlowAlignment") == 0) {
        return ("Aligning");
    }

    if (_input.compare("ClassFlowCNNGeneral") == 0) {
        return ("Digitization of ROIs");
    }

    #ifdef ENABLE_MQTT
        if (_input.compare("ClassFlowMQTT") == 0) {
            return ("Sending MQTT");
        }
    #endif //ENABLE_MQTT
		
    #ifdef ENABLE_INFLUXDB
        if (_input.compare("ClassFlowInfluxDB") == 0) {
            return ("Sending InfluxDB");
        }
		
        if (_input.compare("ClassFlowInfluxDBv2") == 0) {
            return ("Sending InfluxDBv2");
        }
    #endif //ENABLE_INFLUXDB
	
    #ifdef ENABLE_WEBHOOK
        if (_input.compare("ClassFlowWebhook") == 0) {
            return ("Sending Webhook");
        }
    #endif //ENABLE_WEBHOOK
	
    if (_input.compare("ClassFlowPostProcessing") == 0) {
        return ("Post-Processing");
    }

    return "Unkown Status";
}

std::vector<HTMLInfo*> ClassFlowControll::GetAllDigit() 
{
    if (flowdigit) {
        ESP_LOGD(TAG, "ClassFlowControll::GetAllDigit - flowdigit != NULL");
        return flowdigit->GetHTMLInfo();
    }

    std::vector<HTMLInfo*> empty;
    return empty;
}

std::vector<HTMLInfo*> ClassFlowControll::GetAllAnalog()
{
    if (flowanalog) {
        return flowanalog->GetHTMLInfo();
    }

    std::vector<HTMLInfo*> empty;
    return empty;
}

t_CNNType ClassFlowControll::GetTypeDigit()
{
    if (flowdigit) {
        return flowdigit->getCNNType();
    }

    return t_CNNType::None;
}

t_CNNType ClassFlowControll::GetTypeAnalog()
{
    if (flowanalog) {
        return flowanalog->getCNNType();
    }

    return t_CNNType::None;
}

void ClassFlowControll::GetROIRects(std::vector<composite_rect_t> &_rects, int _margin)
{
    if (flowdigit) {
        flowdigit->AppendROIRects(_rects, _margin);
    }
    if (flowanalog) {
        flowanalog->AppendROIRects(_rects, _margin);
    }
    if (flowpostprocessing) {
        flowpostprocessing->AppendLeakStarRects(_rects, _margin);
    }
}

#ifdef ALGROI_LOAD_FROM_MEM_AS_JPG
void ClassFlowControll::DigitDrawROI(CImageBasis *_zw)
{
    if (flowdigit) {
        flowdigit->DrawROI(_zw);
    }
}

void ClassFlowControll::AnalogDrawROI(CImageBasis *_zw)
{
    if (flowanalog) {
        flowanalog->DrawROI(_zw);
    }
    if (flowpostprocessing) {
        flowpostprocessing->DrawLeakStar(_zw);   // star ROI of the leak detection
    }
}
#endif

#ifdef ENABLE_MQTT
bool ClassFlowControll::StartMQTTService() 
{
    /* Start the MQTT service */
    for (int i = 0; i < FlowControll.size(); ++i) {
        if (FlowControll[i]->name().compare("ClassFlowMQTT") == 0) {
            return ((ClassFlowMQTT*) (FlowControll[i]))->Start(AutoInterval);
        }  
    } 
    return false;
}
#endif //ENABLE_MQTT

ClassFlowControll::ClassFlowControll()
{
    SetInitialParameter();
}

ClassFlowControll::~ClassFlowControll()
{
    // Destroy dependants before the flows they reference (PostProcessing, CNN,
    // Alignment, then TakeImage), so borrowed image pointers remain valid.
    for (auto it = FlowControll.rbegin(); it != FlowControll.rend(); ++it) {
        delete *it;
    }
    FlowControll.clear();
    flowpostprocessing = NULL;
    flowdigit = NULL;
    flowanalog = NULL;
    flowalignment = NULL;
    flowtakeimage = NULL;
}

void ClassFlowControll::SetInitialParameter(void)
{
    AutoStart = true;
    SetupModeActive = false;
    AutoInterval = 0.5;
    SynchronizeToClock = false;
    TimeOffsetSeconds = 0;
    ClockIntervalSeconds = 60;
    g_flowFastMode = false;
    g_flowContinuous = false;
    flowdigit = NULL;
    flowanalog = NULL;
    flowpostprocessing = NULL;
    flowalignment = NULL;
    flowtakeimage = NULL;
    disabled = false;
    aktRunNr = 0;
    // Not via setStatus(): the global flow object is constructed before the watchdog has logged the
    // state of the last reset, and the step saved in RTC memory must not be overwritten here
    std::lock_guard<std::mutex> lock(statusMutex);
    aktstatus = "Flow task not yet created";
    aktstatusWithTime = "Flow task not yet created";
}

bool ClassFlowControll::getIsAutoStart(void)
{
    //return AutoStart;
    return true; // Flow must always be enabled, else the manual trigger (REST, MQTT) will not work!
}


void ClassFlowControll::setAutoStartInterval(long &_interval)
{
    // AutoInterval: minutes -> ms, rounded (the web page stores seconds as 0.333333 minutes, clock slots need exactly 20000 ms)
    _interval = lround(AutoInterval * 60.0 * 1000.0);
    if (SynchronizeToClock) {
        _interval = lround(ClockIntervalSeconds * 1000.0);     // SynchronizeToClock has its own interval
    }
}

ClassFlow* ClassFlowControll::CreateClassFlow(std::string _type)
{
    ClassFlow* cfc = NULL;
    _type = trim(_type);

    if (toUpper(_type).compare("[TAKEIMAGE]") == 0) {
        cfc = new (std::nothrow) ClassFlowTakeImage(&FlowControll);
        flowtakeimage = (ClassFlowTakeImage*) cfc;
    }
	
    if (toUpper(_type).compare("[ALIGNMENT]") == 0) {
        cfc = new (std::nothrow) ClassFlowAlignment(&FlowControll);
        flowalignment = (ClassFlowAlignment*) cfc;
    }
	
    if (toUpper(_type).compare("[ANALOG]") == 0) {
        cfc = new (std::nothrow) ClassFlowCNNGeneral(flowalignment);
        flowanalog = (ClassFlowCNNGeneral*) cfc;
    }
	
    if (toUpper(_type).compare(0, 7, "[DIGITS") == 0) {
        cfc = new (std::nothrow) ClassFlowCNNGeneral(flowalignment);
        flowdigit = (ClassFlowCNNGeneral*) cfc;
    }
	
    #ifdef ENABLE_MQTT
        if (toUpper(_type).compare("[MQTT]") == 0) {
            cfc = new (std::nothrow) ClassFlowMQTT(&FlowControll);
        }
    #endif //ENABLE_MQTT
	
    #ifdef ENABLE_INFLUXDB
        if (toUpper(_type).compare("[INFLUXDB]") == 0) {
            cfc = new (std::nothrow) ClassFlowInfluxDB(&FlowControll);
        }

        if (toUpper(_type).compare("[INFLUXDBV2]") == 0) {
            cfc = new (std::nothrow) ClassFlowInfluxDBv2(&FlowControll);
        }
    #endif //ENABLE_INFLUXDB
	
    #ifdef ENABLE_WEBHOOK
        if (toUpper(_type).compare("[WEBHOOK]") == 0) {
            cfc = new (std::nothrow) ClassFlowWebhook(&FlowControll);
        }
    #endif //ENABLE_WEBHOOK

    if (toUpper(_type).compare("[POSTPROCESSING]") == 0) {
        cfc = new (std::nothrow) ClassFlowPostProcessing(&FlowControll, flowanalog, flowdigit); 
        flowpostprocessing = (ClassFlowPostProcessing*) cfc;
    }

    const std::string normalizedType = toUpper(_type);
    const bool disabledSection = !_type.empty() && (_type[0] == ';');

    if (cfc) {
        FlowControll.push_back(cfc);
    } else if (!disabledSection &&
               normalizedType != "[AUTOTIMER]" && normalizedType != "[DATALOGGING]" &&
               normalizedType != "[DEBUG]" && normalizedType != "[SYSTEM]") {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Unable to allocate flow component " + _type);
    }

    if (toUpper(_type).compare("[AUTOTIMER]") == 0) {
        cfc = this;
    }

    if (toUpper(_type).compare("[DATALOGGING]") == 0) {
        cfc = this;
    }

    if (toUpper(_type).compare("[DEBUG]") == 0) {
        cfc = this;
    }

    if (toUpper(_type).compare("[SYSTEM]") == 0) {
        cfc = this;
    }

    return cfc;
}

void ClassFlowControll::InitFlow(std::string config)
{
    setStatus("Initialization", "Initialization");

    string line;
    flowpostprocessing = NULL;

    ClassFlow* cfc;
    FILE* pFile;
    config = FormatFileName(config);
    pFile = fopen(config.c_str(), "r");

    line = "";

    char zw[1024];
	
    if (pFile != NULL) {
        fgets(zw, 1024, pFile);
        ESP_LOGD(TAG, "%s", zw);
        line = std::string(zw);
    }

    while ((line.size() > 0) && !(feof(pFile))) {
        cfc = CreateClassFlow(line);
        // printf("Name: %s\n", cfc->name().c_str());
	    
        if (cfc) {
            ESP_LOGI(TAG, "Start ReadParameter (%s)", line.c_str());
            cfc->ReadParameter(pFile, line);
        }
        else {
            // This controller only instantiates flow steps. Other or disabled
            // config sections (for example GPIO and commented-out integrations)
            // are handled elsewhere or intentionally inactive. Skip their whole
            // paragraph instead of treating each key/value line as a flow name.
            if (!this->GetNextParagraph(pFile, line)) {
                line.clear();
            }
        }
    }

    fclose(pFile);

    configFile = config;
    std::map<std::string, bool> disabled;
    if (!ReadConfigSectionHashes(configSectionHashes, disabled)) {
        configSectionHashes.clear();
    }
}

/* Fingerprint of every section of config.ini (key: section name in upper case without a leading ';'). Lines are
   compared trimmed, empty lines are ignored. Lines before the first section have the key "". */
bool ClassFlowControll::ReadConfigSectionHashes(std::map<std::string, uint32_t> &_hashes, std::map<std::string, bool> &_disabled)
{
    _hashes.clear();
    _disabled.clear();
    if (configFile.empty()) {
        return false;
    }
    FILE *f = fopen(configFile.c_str(), "r");
    if (f == NULL) {
        return false;
    }

    char buf[1024];
    std::string section = "";
    uint32_t hash = 2166136261u;
    bool any = false;

    auto store = [&]() {
        if (any || !section.empty()) {
            _hashes[section] = hash;
        }
    };

    while (fgets(buf, sizeof(buf), f) != NULL) {
        std::string line = trim(std::string(buf));
        if (line.empty()) {
            continue;
        }
        std::string head = line;
        bool off = false;
        if (head[0] == ';') {
            head = trim(head.substr(1));
            off = true;
        }
        if (!head.empty() && head[0] == '[') {
            store();
            section = toUpper(head);
            _disabled[section] = off;
            configSectionNames[section] = head;
            hash = 2166136261u;
            any = false;
        }
        for (char c : line) {
            hash = (hash ^ (uint8_t)c) * 16777619u;
        }
        hash = (hash ^ '\n') * 16777619u;
        any = true;
    }
    store();
    fclose(f);
    return true;
}

/* Apply a changed config.ini without reboot. Called by the flow task between rounds only.
   Sections that can be applied at runtime: [PostProcessing], [AutoTimer], [DataLogging], [Debug], [TakeImage]
   (camera settings; not resolution or demo mode). Any other changed section needs a reboot, then nothing is applied.
   _state: applied | unchanged | reboot | error; _sections: the changed sections (for reboot: those that need it). */
void ClassFlowControll::ReloadConfig(std::string &_state, std::string &_sections)
{
    std::map<std::string, uint32_t> now;
    std::map<std::string, bool> disabled;
    _sections = "";

    if (configSectionHashes.empty() || !ReadConfigSectionHashes(now, disabled)) {
        _state = "error";
        return;
    }

    static const char *live[] = {"[POSTPROCESSING]", "[AUTOTIMER]", "[DATALOGGING]", "[DEBUG]", "[TAKEIMAGE]"};
    std::vector<std::string> changed, reboot;

    auto isLive = [](const std::string &_s) {
        for (const char *l : live) {
            if (_s == l) {
                return true;
            }
        }
        return false;
    };

    for (auto &e : now) {
        auto old = configSectionHashes.find(e.first);
        if (old == configSectionHashes.end() || old->second != e.second) {
            changed.push_back(e.first);
            if (!isLive(e.first) || old == configSectionHashes.end() || disabled[e.first]) {
                reboot.push_back(e.first);
            }
        }
    }
    for (auto &e : configSectionHashes) {
        if (now.find(e.first) == now.end()) {
            changed.push_back(e.first);
            reboot.push_back(e.first);      // section removed
        }
    }

    auto join = [this](const std::vector<std::string> &_list) {
        std::string s;
        for (const std::string &e : _list) {
            auto name = configSectionNames.find(e);
            s += (s.empty() ? "" : ", ") + (e.empty() ? std::string("(top of file)") : (name != configSectionNames.end() ? name->second : e));
        }
        return s;
    };

    if (changed.empty()) {
        _state = "unchanged";
        return;
    }
    if (!reboot.empty()) {
        _state = "reboot";
        _sections = join(reboot);
        LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Configuration changed in " + _sections + ": needs a reboot to be applied");
        return;
    }

    FILE *f = fopen(configFile.c_str(), "r");
    if (f == NULL) {
        _state = "error";
        return;
    }

    bool ok = true;
    if (flowtakeimage) {
        flowtakeimage->needsReboot = false;
    }

    for (const std::string &section : changed) {
        // find the section header
        fseek(f, 0, SEEK_SET);
        char buf[1024];
        std::string line;
        bool found = false;
        while (fgets(buf, sizeof(buf), f) != NULL) {
            line = trim(std::string(buf));
            if (!line.empty() && line[0] == '[' && toUpper(line) == section) {
                found = true;
                break;
            }
        }
        if (!found) {
            ok = false;
            break;
        }

        if (section == "[POSTPROCESSING]") {
            ok = flowpostprocessing != NULL && flowpostprocessing->ReloadParameter(f, line);
        }
        else if (section == "[TAKEIMAGE]") {
            line = "[TakeImage]";       // ClassFlowTakeImage compares the exact spelling
            ok = flowtakeimage != NULL && flowtakeimage->ReadParameter(f, line) && !flowtakeimage->needsReboot;
            if (flowtakeimage != NULL && flowtakeimage->needsReboot) {
                _state = "reboot";
                _sections = "[TakeImage] (image size or demo mode)";
                fclose(f);
                LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Configuration: camera settings applied, " + _sections + " needs a reboot");
                return;
            }
        }
        else {
            if (section == "[DEBUG]") {
                ReadingDiagnostics::setEnabled(false);   // a removed entry means the default
            }
            if (section == "[AUTOTIMER]") {
                g_flowFastMode = false;         // a removed or disabled entry means the default
                g_flowContinuous = false;
                SynchronizeToClock = false;
                TimeOffsetSeconds = 0;
                ClockIntervalSeconds = 60;
            }
            ok = ReadParameter(f, line);
        }
        if (!ok) {
            break;
        }
    }
    fclose(f);

    if (!ok) {
        _state = "error";
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Configuration could not be applied without reboot");
        return;
    }

    configSectionHashes = now;
    _state = "applied";
    _sections = join(changed);
    LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Configuration applied without reboot: " + _sections);
}

std::string ClassFlowControll::getActStatusWithTime()
{
    std::lock_guard<std::mutex> lock(statusMutex);
    return aktstatusWithTime;
}

std::string ClassFlowControll::getActStatus()
{
    std::lock_guard<std::mutex> lock(statusMutex);
    return aktstatus;
}

void ClassFlowControll::setStatus(const std::string &_status, const std::string &_statusWithTime)
{
    std::lock_guard<std::mutex> lock(statusMutex);
    aktstatus = _status;
    aktstatusWithTime = _statusWithTime;
    SystemWatchdogSetStep(_status.c_str()); // last flow step survives a crash (RTC memory)
}

void ClassFlowControll::setActStatus(std::string _aktstatus)
{
    setStatus(_aktstatus, _aktstatus);
}

void ClassFlowControll::doFlowTakeImageOnly(string time)
{
    std::string zw_time;

    for (int i = 0; i < FlowControll.size(); ++i) {
        if (FlowControll[i]->name() == "ClassFlowTakeImage") {
            zw_time = getCurrentTimeString("%H:%M:%S");
            std::string status = TranslateAktstatus(FlowControll[i]->name());
            setStatus(status, status + " (" + zw_time + ")");
            #ifdef ENABLE_MQTT
                MQTTPublish(mqttServer_getMainTopic() + "/" + "status", aktstatus, 1, false);
            #endif //ENABLE_MQTT

            FlowControll[i]->doFlow(time);
        }
    }
}

bool ClassFlowControll::doFlow(string time)
{
    bool result = true;
    std::string zw_time;
    int repeat = 0;
    int qos = 1;

    #ifdef DEBUG_DETAIL_ON 
        LogFile.WriteHeapInfo("ClassFlowControll::doFlow - Start");
    #endif

    // Time per step for one INFO line per round (idea from the pwsh fork, 92fc6c8c)
    int64_t roundStartUs = esp_timer_get_time();
    std::string roundSteps;

    for (int i = 0; i < FlowControll.size(); ++i) {
        int64_t stepStartUs = esp_timer_get_time();
        zw_time = getCurrentTimeString("%H:%M:%S");
        std::string status = TranslateAktstatus(FlowControll[i]->name());
        setStatus(status, status + " (" + zw_time + ")");
        LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "Status: " + aktstatusWithTime);
        #ifdef ENABLE_MQTT
            MQTTPublish(mqttServer_getMainTopic() + "/" + "status", aktstatus, qos, false);
        #endif //ENABLE_MQTT

        #ifdef DEBUG_DETAIL_ON
            string zw = "FlowControll.doFlow - " + FlowControll[i]->name();
            LogFile.WriteHeapInfo(zw);
        #endif

        if (!FlowControll[i]->doFlow(time)) {
            repeat++;
            LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Fehler im vorheriger Schritt - wird zum " + to_string(repeat) + ". Mal wiederholt");
            if (i) { i -= 1; }   // vPrevious step must be repeated (probably take pictures)
            result = false;
            if (repeat > 5) {
                LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Wiederholung 5x nicht erfolgreich --> reboot");
                doReboot(("flow step failed 5x: " + FlowControll[i]->name()).c_str());
                //Step was repeated 5x --> reboot
            }
        }
        else {
            result = true;
        }

        std::string stepName = FlowControll[i]->name();
        if (stepName.rfind("ClassFlow", 0) == 0) {
            stepName = stepName.substr(9);
        }
        roundSteps += (roundSteps.empty() ? "" : ", ") + stepName + " " + to_string((esp_timer_get_time() - stepStartUs) / 1000) + " ms";
        std::string stepDetail = FlowControll[i]->getTimingDetail();
        if (!stepDetail.empty()) {
            roundSteps += " [" + stepDetail + "]";
        }
        
        #ifdef DEBUG_DETAIL_ON  
            LogFile.WriteHeapInfo("ClassFlowControll::doFlow");
        #endif
    }

    lastRoundMs = (int)((esp_timer_get_time() - roundStartUs) / 1000);
    ReadingDiagnostics::finishRound(*this, flowalignment, flowdigit, flowanalog);    // only with [Debug] SaveRejectedReadings
    LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Round timing: total " + to_string(lastRoundMs) + " ms (" + roundSteps + ")");

    zw_time = getCurrentTimeString("%H:%M:%S");
    setStatus("Flow finished", std::string("Flow finished (") + zw_time + ")");
    //LogFile.WriteToFile(ESP_LOG_INFO, TAG, aktstatusWithTime);
    #ifdef ENABLE_MQTT
        MQTTPublish(mqttServer_getMainTopic() + "/" + "status", aktstatus, qos, false);
    #endif //ENABLE_MQTT

    return result;
}


string ClassFlowControll::getReadoutAll(int _type)
{
    std::string out = "";
	
    if (flowpostprocessing) {
        std::vector<NumberPost*> *numbers = flowpostprocessing->GetNumbers();

        for (int i = 0; i < (*numbers).size(); ++i) {
            out = out + (*numbers)[i]->name + "\t";
		
            switch (_type) {
                case READOUT_TYPE_VALUE:
                    out = out + (*numbers)[i]->ReturnValue;
                    break;
                case READOUT_TYPE_PREVALUE:
                    if (flowpostprocessing->PreValueUse) {
                        if ((*numbers)[i]->PreValueOkay) {
                            out = out + (*numbers)[i]->ReturnPreValue;
                        }
                        else {
                            out = out + "PreValue too old"; 
                        }
                    }
                    else {
                        out = out + "PreValue deactivated";
                    }
                    break;
                case READOUT_TYPE_RAWVALUE:
                    out = out + (*numbers)[i]->ReturnRawValue;
                    break;
                case READOUT_TYPE_ERROR:
                    out = out + (*numbers)[i]->ErrorMessageText;
                    break;
            }
		
            if (i < (*numbers).size()-1) {
                out = out + "\r\n";
            }
        }
    // ESP_LOGD(TAG, "OUT: %s", out.c_str());
    }

    return out;
}	

string ClassFlowControll::getReadout(bool _rawvalue = false, bool _noerror = false, int _number = 0)
{
    if (flowpostprocessing) {
        return flowpostprocessing->getReadoutParam(_rawvalue, _noerror, _number);
    }

    return std::string("");
}

string ClassFlowControll::GetPrevalue(std::string _number)	
{
    if (flowpostprocessing) {
        return flowpostprocessing->GetPreValue(_number);   
    }

    return std::string("");    
}

bool ClassFlowControll::UpdatePrevalue(std::string _newvalue, std::string _numbers, bool _extern)
{
    double newvalueAsDouble;
    char* p;

    _newvalue = trim(_newvalue);
    // ESP_LOGD(TAG, "Input UpdatePreValue: %s", _newvalue.c_str());

    if (_newvalue.substr(0,8).compare("0.000000") == 0 || _newvalue.compare("0.0") == 0 || _newvalue.compare("0") == 0) {
        newvalueAsDouble = 0;   // preset to value = 0
    }
    else {
        newvalueAsDouble = strtod(_newvalue.c_str(), &p);
        if (newvalueAsDouble == 0) {
            LogFile.WriteToFile(ESP_LOG_WARN, TAG, "UpdatePrevalue: No valid value for processing: " + _newvalue);
            return false;
        }
    }
    
    if (flowpostprocessing) {
        if (flowpostprocessing->SetPreValue(newvalueAsDouble, _numbers, _extern)) {
            return true;
        }
        else {
            return false;
        }
    }
    else {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "UpdatePrevalue: ERROR - Class Post-Processing not initialized");
        return false;
    }
}

bool ClassFlowControll::ReadParameter(FILE* pfile, string& aktparamgraph)
{
    std::vector<string> splitted;
    aktparamgraph = trim(aktparamgraph);

    if (aktparamgraph.size() == 0) {
        if (!this->GetNextParagraph(pfile, aktparamgraph)) {
            return false;
        }
    }

    if ((toUpper(aktparamgraph).compare("[AUTOTIMER]") != 0) && (toUpper(aktparamgraph).compare("[DEBUG]") != 0) &&
        (toUpper(aktparamgraph).compare("[SYSTEM]") != 0 && (toUpper(aktparamgraph).compare("[DATALOGGING]") != 0))) {     
        // Paragraph passt nicht zu Debug oder DataLogging
        return false;
    }

    while (this->getNextLine(pfile, &aktparamgraph) && !this->isNewParagraph(aktparamgraph)) {
        splitted = ZerlegeZeile(aktparamgraph, " =");

        if ((toUpper(splitted[0]) == "INTERVAL") && (splitted.size() > 1)) {
            if (isStringNumeric(splitted[1])) {
                AutoInterval = std::stof(splitted[1]);
            }
        }

        if ((toUpper(splitted[0]) == "SAVEREJECTEDREADINGS") && (splitted.size() > 1)) {
            ReadingDiagnostics::setEnabled(alphanumericToBoolean(splitted[1]));
        }

        if ((toUpper(splitted[0]) == "SYNCHRONIZETOCLOCK") && (splitted.size() > 1)) {
            SynchronizeToClock = alphanumericToBoolean(splitted[1]);
        }

        if ((toUpper(splitted[0]) == "CLOCKINTERVALSECONDS") && (splitted.size() > 1)) {
            if (isStringNumeric(splitted[1]) && std::stof(splitted[1]) >= 1) {
                ClockIntervalSeconds = std::stof(splitted[1]);
            }
            else {
                LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Invalid ClockIntervalSeconds, using 60");
                ClockIntervalSeconds = 60;
            }
        }

        if ((toUpper(splitted[0]) == "TIMEOFFSETSECONDS") && (splitted.size() > 1)) {
            if (isStringNumeric(splitted[1]) && std::stoi(splitted[1]) >= 0) {
                TimeOffsetSeconds = std::stoi(splitted[1]);
            }
            else {
                TimeOffsetSeconds = 0;
                LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Invalid TimeOffsetSeconds, using 0");
            }
        }

        if ((toUpper(splitted[0]) == "FASTMODE") && (splitted.size() > 1)) {
            g_flowFastMode = alphanumericToBoolean(splitted[1]);
        }

        if ((toUpper(splitted[0]) == "CONTINUOUS") && (splitted.size() > 1)) {
            g_flowContinuous = alphanumericToBoolean(splitted[1]);
        }

        if ((toUpper(splitted[0]) == "DATALOGACTIVE") && (splitted.size() > 1)) {
            LogFile.SetDataLogToSD(alphanumericToBoolean(splitted[1]));
        }

        if ((toUpper(splitted[0]) == "DATAFILESRETENTION") && (splitted.size() > 1)) {
            if (isStringNumeric(splitted[1])) {
                LogFile.SetDataLogRetention(std::stoi(splitted[1]));
            }
        }

        if ((toUpper(splitted[0]) == "LOGLEVEL") && (splitted.size() > 1)) {
            /* matches esp_log_level_t */
            if ((toUpper(splitted[1]) == "TRUE") || (toUpper(splitted[1]) == "2")) {
                LogFile.setLogLevel(ESP_LOG_WARN);
            }
            else if ((toUpper(splitted[1]) == "FALSE") || (toUpper(splitted[1]) == "0") || (toUpper(splitted[1]) == "1")) {
                LogFile.setLogLevel(ESP_LOG_ERROR);
            }
            else if (toUpper(splitted[1]) == "3") {
                LogFile.setLogLevel(ESP_LOG_INFO);
            }
            else if (toUpper(splitted[1]) == "4") {
                LogFile.setLogLevel(ESP_LOG_DEBUG);
            }

            /* If system reboot was not triggered by user and reboot was caused by execption -> keep log level to DEBUG */
            if (!getIsPlannedReboot() && (esp_reset_reason() == ESP_RST_PANIC)) {
                LogFile.setLogLevel(ESP_LOG_DEBUG);
            }
        }
	    
        if ((toUpper(splitted[0]) == "LOGFILESRETENTION") && (splitted.size() > 1)) {
            if (isStringNumeric(splitted[1])) {
                LogFile.SetLogFileRetention(std::stoi(splitted[1]));
            }
        }

        /* TimeServer and TimeZone got already read from the config, see setupTime () */
        
        #if (defined WLAN_USE_ROAMING_BY_SCANNING || (defined WLAN_USE_MESH_ROAMING && defined WLAN_USE_MESH_ROAMING_ACTIVATE_CLIENT_TRIGGERED_QUERIES))
        if ((toUpper(splitted[0]) == "RSSITHRESHOLD") && (splitted.size() > 1)) {
            int RSSIThresholdTMP = atoi(splitted[1].c_str());
            RSSIThresholdTMP = min(0, max(-100, RSSIThresholdTMP)); // Verify input limits (-100 - 0)
            
            if (ChangeRSSIThreshold(WLAN_CONFIG_FILE, RSSIThresholdTMP)) {
                // reboot necessary so that the new wlan.ini is also used !!!
                fclose(pfile);
                LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Rebooting to activate new RSSITHRESHOLD ...");
                doReboot("new RSSIThreshold");
            }
        }
        #endif

        if ((toUpper(splitted[0]) == "HOSTNAME") && (splitted.size() > 1)) {
            if (ChangeHostName(WLAN_CONFIG_FILE, splitted[1])) {
                // reboot necessary so that the new wlan.ini is also used !!!
                fclose(pfile);
                LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Rebooting to activate new HOSTNAME...");
                doReboot("new hostname");
            }
        }

        if ((toUpper(splitted[0]) == "SETUPMODE") && (splitted.size() > 1)) {
            SetupModeActive = alphanumericToBoolean(splitted[1]);        
        }
    }
    return true;
}

int ClassFlowControll::CleanTempFolder() {
    const char* folderPath = "/sdcard/img_tmp";
    
    ESP_LOGD(TAG, "Clean up temporary folder to avoid damage of sdcard sectors: %s", folderPath);
    DIR *dir = opendir(folderPath);
	
    if (!dir) {
        ESP_LOGE(TAG, "Failed to stat dir: %s", folderPath);
        return -1;
    }

    struct dirent *entry;
    int deleted = 0;
	
    while ((entry = readdir(dir)) != NULL) {
        std::string path = string(folderPath) + "/" + entry->d_name;
        if (entry->d_type == DT_REG) {
            if (unlink(path.c_str()) == 0) {
                deleted ++;
            } 
            else {
                ESP_LOGE(TAG, "can't delete file: %s", path.c_str());
            }
        } 
        else if (entry->d_type == DT_DIR) {
            deleted += removeFolder(path.c_str(), TAG);
        }
    }
	
    closedir(dir);
    ESP_LOGD(TAG, "%d files deleted", deleted);
    
    return 0;
}

esp_err_t ClassFlowControll::SendRawJPG(httpd_req_t *req, bool previewCapture)
{
    return flowtakeimage != NULL ? flowtakeimage->SendRawJPG(req, previewCapture) : ESP_FAIL;
}

esp_err_t ClassFlowControll::GetJPGStream(std::string _fn, httpd_req_t *req)
{
    ESP_LOGD(TAG, "ClassFlowControll::GetJPGStream %s", _fn.c_str());

    #ifdef DEBUG_DETAIL_ON 
        LogFile.WriteHeapInfo("ClassFlowControll::GetJPGStream - Start");
    #endif

    CImageBasis *_send = NULL;
    esp_err_t result = ESP_FAIL;
    bool _sendDelete = false;

    if (_fn == "alg.jpg") {
        if (flowalignment && flowalignment->ImageBasis && flowalignment->ImageBasis->ImageOkay()) {
            _send = flowalignment->ImageBasis;
        }
        else {
            LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "ClassFlowControll::GetJPGStream: alg.jpg cannot be served");
            std::string filename = "/sdcard/html/Flowstate_at_work.jpg";
            result = send_file(req, filename);
            /* Respond with an empty chunk to signal HTTP response completion */
            httpd_resp_send_chunk(req, NULL, 0);
            return result;
        }
    }
    else if (_fn == "alg_roi.jpg") {
        std::string status = getActStatus(); // copy: the flow task changes it while this handler runs
        #ifdef ALGROI_LOAD_FROM_MEM_AS_JPG      // no CImageBasis needed to create alg_roi.jpg (ca. 790kB less RAM)
            if (!g_flowFastMode) {
                ClassFlowAlignment::NotePreviewRequest();   // keeps the preview being made for the next minutes
            }   // fast mode: only an explicit /preview?request=1 makes a new preview
            if (status.find("Initialization (delayed)") != -1) {
                std::string filename = "/sdcard/html/Flowstate_initialization_delayed.jpg";
                result = send_file(req, filename);
				/* Respond with an empty chunk to signal HTTP response completion */
                httpd_resp_send_chunk(req, NULL, 0);
				return result;
            }
            else if (status.find("Initialization") != -1) {
                std::string filename = "/sdcard/html/Flowstate_initialization.jpg";
                result = send_file(req, filename);
				/* Respond with an empty chunk to signal HTTP response completion */
                httpd_resp_send_chunk(req, NULL, 0);
				return result;
            }
            else if (status.find("Take Image") != -1) {
                if (flowalignment != NULL) {
                    std::string filename = "/sdcard/html/Flowstate_take_image.jpg";
                    result = send_file(req, filename);
                    /* Respond with an empty chunk to signal HTTP response completion */
                    httpd_resp_send_chunk(req, NULL, 0);
                    return result;
                }
                else {
                    LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "ClassFlowControll::GetJPGStream: alg_roi.jpg cannot be served -> alg.jpg is going to be served!");
                    if (flowalignment && flowalignment->ImageBasis && flowalignment->ImageBasis->ImageOkay()) {
                        _send = flowalignment->ImageBasis;
                    }
                    else {
                        std::string filename = "/sdcard/html/Flowstate_at_work.jpg";
                        result = send_file(req, filename);
                        /* Respond with an empty chunk to signal HTTP response completion */
                        httpd_resp_send_chunk(req, NULL, 0);
                        return result;
                    }
                }
            }
            else {
                if (flowalignment != NULL) {
                    result = flowalignment->SendAlgROIToHTTP(req);
                    if (result != ESP_ERR_NOT_FOUND && result != ESP_ERR_TIMEOUT) {
                        return result;
                    }
                }

                std::string filename = "/sdcard/html/Flowstate_at_work.jpg";
                result = send_file(req, filename);
                /* Respond with an empty chunk to signal HTTP response completion */
                httpd_resp_send_chunk(req, NULL, 0);
                return result;
            }
        #else
            if (!flowalignment) {
                ESP_LOGD(TAG, "ClassFloDControll::GetJPGStream: FlowAlignment is not (yet) initialized. Interrupt serving!");
                std::string filename = "/sdcard/html/Flowstate_at_work.jpg";
                result = send_file(req, filename);
                /* Respond with an empty chunk to signal HTTP response completion */
                httpd_resp_send_chunk(req, NULL, 0);
                return result;
            }

            if (flowalignment->ImageBasis == NULL || !flowalignment->ImageBasis->ImageOkay()) {
                std::string filename = "/sdcard/html/Flowstate_at_work.jpg";
                result = send_file(req, filename);
                /* Respond with an empty chunk to signal HTTP response completion */
                httpd_resp_send_chunk(req, NULL, 0);
                return result;
            }
            _send = new (std::nothrow) CImageBasis("alg_roi", flowalignment->ImageBasis);

            if (_send != NULL && _send->ImageOkay()) {
                flowalignment->DrawRef(_send);
                if (flowdigit) flowdigit->DrawROI(_send);
                if (flowanalog) flowanalog->DrawROI(_send);
                if (flowpostprocessing) flowpostprocessing->DrawLeakStar(_send);
                _sendDelete = true;
            } 
			else {
                LogFile.WriteToFile(ESP_LOG_WARN, TAG, "ClassFlowControll::GetJPGStream: Not enough memory to create alg_roi.jpg -> alg.jpg is going to be served!");
                delete _send;
                _send = flowalignment->ImageBasis;
                _sendDelete = false;
            }
        #endif
    }
    else {
        std::vector<HTMLInfo*> htmlinfo;
    
        htmlinfo = GetAllDigit();
        ESP_LOGD(TAG, "After getClassFlowControll::GetAllDigit");

        for (int i = 0; i < htmlinfo.size(); ++i) {
            if (_fn == htmlinfo[i]->filename) {
                if (htmlinfo[i]->image) {
                    _send = htmlinfo[i]->image;
                }
            }

            if (_fn == htmlinfo[i]->filename_org) {
                if (htmlinfo[i]->image_org) {
                    _send = htmlinfo[i]->image_org;
                }
            }
            delete htmlinfo[i];
        }
        htmlinfo.clear();

        if (!_send) {
            htmlinfo = GetAllAnalog();
            ESP_LOGD(TAG, "After getClassFlowControll::GetAllAnalog");
	        
            for (int i = 0; i < htmlinfo.size(); ++i) {
                if (_fn == htmlinfo[i]->filename) {
                    if (htmlinfo[i]->image) {
                        _send = htmlinfo[i]->image;
                    }
                }

                if (_fn == htmlinfo[i]->filename_org) {
                    if (htmlinfo[i]->image_org) {
                        _send = htmlinfo[i]->image_org;
                    }
                }
                delete htmlinfo[i];
            }
            htmlinfo.clear();
        }
    }

    #ifdef DEBUG_DETAIL_ON 
        LogFile.WriteHeapInfo("ClassFlowControll::GetJPGStream - before send");
    #endif

    if (_send) {
        ESP_LOGD(TAG, "Sending file: %s ...", _fn.c_str());
        set_content_type_from_file(req, _fn.c_str());
        result = _send->SendJPGtoHTTP(req);
	
        /* Respond with an empty chunk to signal HTTP response completion */
        httpd_resp_send_chunk(req, NULL, 0);
        ESP_LOGD(TAG, "File sending complete");

        if (_sendDelete) {
            delete _send;
        }
            
        _send = NULL;  
    }

    #ifdef DEBUG_DETAIL_ON 
        LogFile.WriteHeapInfo("ClassFlowControll::GetJPGStream - done");
    #endif

    return result;
}

// flowpostprocessing is NULL until InitFlow() has parsed the config, and InitFlow() resets it to NULL
// whenever the flow is rebuilt; REST handlers can call these at any time.
string ClassFlowControll::getNumbersName()
{
    if (flowpostprocessing) {
        return flowpostprocessing->getNumbersName();
    }

    return "";
}

string ClassFlowControll::getJSON()
{
    if (flowpostprocessing) {
        return flowpostprocessing->GetJSON();
    }

    return "";
}

static string jsonEscape(const string &in)
{
    string out;
    for (char c : in) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        }
        else if ((unsigned char)c < 0x20) {
            out += ' ';
        }
        else {
            out += c;
        }
    }
    return out;
}

/**
 * Position and last result of every digit and analog ROI plus the values of the numbers,
 * used by the meter drawing (SVG) of the Overview page: {"numbers":[...],"rois":[...]}
 **/
string ClassFlowControll::getROIJson()
{
    string numbers = "";
    string rois = "";

    if (flowpostprocessing) {
        std::vector<NumberPost*> *list = flowpostprocessing->GetNumbers();
        for (int i = 0; i < (*list).size(); ++i) {
            if (numbers.length() > 0) {
                numbers += ",";
            }
            numbers += "{\"name\":\"" + jsonEscape((*list)[i]->name) + "\",\"value\":\"" + jsonEscape((*list)[i]->ReturnValue) +
                       "\",\"raw\":\"" + jsonEscape((*list)[i]->ReturnRawValue) + "\",\"error\":\"" + jsonEscape((*list)[i]->ErrorMessageText) + "\"";
            if ((*list)[i]->LeakDetection) {
                numbers += ",\"leak\":" + string((*list)[i]->Leak ? "true" : "false") +
                           ",\"leakSource\":\"" + jsonEscape((*list)[i]->leakSourceName) + "\"" +
                           ",\"leakMovingHours\":" + RundeOutput(flowpostprocessing->getLeakMovingHours((*list)[i]), 1) +
                           ",\"leakLowFlowHours\":" + RundeOutput(flowpostprocessing->getLeakLowFlowHours((*list)[i]), 1) +
                           ",\"leakTime\":" + RundeOutput((*list)[i]->LeakTime, 1);
            }
            numbers += "}";
        }
    }

    if (flowdigit) {
        rois = flowdigit->getROIJson();
    }

    if (flowanalog) {
        string analog = flowanalog->getROIJson();
        if ((rois.length() > 0) && (analog.length() > 0)) {
            rois += ",";
        }
        rois += analog;
    }

    if (flowpostprocessing) {
        string star = flowpostprocessing->getLeakStarJson();
        if ((rois.length() > 0) && (star.length() > 0)) {
            rois += ",";
        }
        rois += star;
    }

    return "{\"status\":\"" + jsonEscape(getActStatus()) + "\",\"numbers\":[" + numbers + "],\"rois\":[" + rois + "]}";
}

/**
 * @returns a vector of all current sequences (empty while the flow is not initialized)
 **/
const std::vector<NumberPost*> &ClassFlowControll::getNumbers()
{
    static const std::vector<NumberPost*> noNumbers;

    if (flowpostprocessing) {
        return *flowpostprocessing->GetNumbers();
    }

    return noNumbers;
}
