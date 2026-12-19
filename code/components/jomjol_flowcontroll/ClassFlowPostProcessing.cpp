#include "ClassFlowPostProcessing.h"
#include "ClassFlowTakeImage.h"
#include "ClassLogFile.h"

#include <iomanip>
#include <sstream>
#include <algorithm>
#include <new>
#include <memory>
#include <cerrno>
#include <cstdlib>

#include <time.h>

#include "time_sntp.h"

#include "esp_log.h"
#include "esp_timer.h"

#include "../../include/defines.h"
#include "Helper.h"
#include "RoiChange.h"

static const char* TAG = "POSTPROC";

std::string ClassFlowPostProcessing::getNumbersName() {
    std::string ret="";

    for (int i = 0; i < NUMBERS.size(); ++i) {
        ret += NUMBERS[i]->name;
	    
        if (i < NUMBERS.size()-1) {
            ret = ret + "\t";
        }
    }

    // ESP_LOGI(TAG, "Result ClassFlowPostProcessing::getNumbersName: %s", ret.c_str());

    return ret;
}

std::string ClassFlowPostProcessing::GetJSON(std::string _lineend) {
    std::string json="{" + _lineend;

    for (int i = 0; i < NUMBERS.size(); ++i) {
        json += "\"" + NUMBERS[i]->name + "\":"  + _lineend;
        json += getJsonFromNumber(i, _lineend) + _lineend;

        if ((i+1) < NUMBERS.size()) {
            json += "," + _lineend;
        }
    }
	
    json += "}";

    return json;
}

string ClassFlowPostProcessing::getJsonFromNumber(int i, std::string _lineend) {
    std::string json = "";

    json += "  {" + _lineend;

    if (NUMBERS[i]->ReturnValue.length() > 0) {
        json += "    \"value\": \"" + NUMBERS[i]->ReturnValue + "\"," + _lineend;
    }
    else {
        json += "    \"value\": \"\"," + _lineend;
    }

    json += "    \"raw\": \"" + NUMBERS[i]->ReturnRawValue + "\"," + _lineend;
    json += "    \"pre\": \"" + NUMBERS[i]->ReturnPreValue + "\"," + _lineend;
    json += "    \"error\": \"" + NUMBERS[i]->ErrorMessageText + "\"," + _lineend;

    if (NUMBERS[i]->ReturnRateValue.length() > 0) {
        json += "    \"rate\": \"" + NUMBERS[i]->ReturnRateValue + "\"," + _lineend;
    }
    else {
        json += "    \"rate\": \"\"," + _lineend;
    }

    if (NUMBERS[i]->LeakDetection) {
        json += "    \"leak\": " + std::string(NUMBERS[i]->Leak ? "true" : "false") + "," + _lineend;
        json += "    \"leak_moving_hours\": " + RundeOutput(getLeakMovingHours(NUMBERS[i]), 1) + "," + _lineend;
        json += "    \"leak_low_flow_hours\": " + RundeOutput(getLeakLowFlowHours(NUMBERS[i]), 1) + "," + _lineend;
    }

    json += "    \"timestamp\": \"" + NUMBERS[i]->timeStamp + "\"" + _lineend;
    json += "  }" + _lineend;

    return json;
}

string ClassFlowPostProcessing::GetPreValue(std::string _number) {
    std::string result;
    int index = -1;

    if (_number == "") {
        _number = "default";
    }

    for (int i = 0; i < NUMBERS.size(); ++i) {
        if (NUMBERS[i]->name == _number) {
            index = i;
        }
    }

    if (index == -1) {
        return std::string("");
    }

    result = RundeOutput(NUMBERS[index]->PreValue, NUMBERS[index]->Nachkomma);

    return result;
}

bool ClassFlowPostProcessing::SetPreValue(double _newvalue, string _numbers, bool _extern) {
    std::lock_guard<std::mutex> lock(preValueMutex);
    //ESP_LOGD(TAG, "SetPrevalue: %f, %s", zw, _numbers.c_str());

    for (int j = 0; j < NUMBERS.size(); ++j) {
        //ESP_LOGD(TAG, "Number %d, %s", j, NUMBERS[j]->name.c_str());
			
        if (NUMBERS[j]->name == _numbers) {
            if (_newvalue >= 0) {  
                // if new value posivive, use provided value to preset PreValue
                NUMBERS[j]->PreValue = _newvalue;
            }
            else {          
                // if new value negative, use last raw value to preset PreValue
                char* p;
                double ReturnRawValueAsDouble = strtod(NUMBERS[j]->ReturnRawValue.c_str(), &p);
		    
                if (ReturnRawValueAsDouble == 0) {
                    LogFile.WriteToFile(ESP_LOG_WARN, TAG, "SetPreValue: RawValue not a valid value for further processing: " + NUMBERS[j]->ReturnRawValue);
                    return false;
                }
		    
                NUMBERS[j]->PreValue = ReturnRawValueAsDouble;
            }

            NUMBERS[j]->ReturnPreValue = std::to_string(NUMBERS[j]->PreValue);
            NUMBERS[j]->PreValueOkay = true;
            NUMBERS[j]->valueGuard.reset();     // value set from outside: forget held steps and jumps

            if (_extern) {
                time(&(NUMBERS[j]->timeStampLastPreValue));
                localtime(&(NUMBERS[j]->timeStampLastPreValue));
            }

            //ESP_LOGD(TAG, "Found %d! - set to %.8f", j,  NUMBERS[j]->PreValue);
            
            UpdatePreValueINI = true;   // Only update prevalue file if a new value is set
            SavePreValue();

            LogFile.WriteToFile(ESP_LOG_INFO, TAG, "SetPreValue: PreValue for " + NUMBERS[j]->name + " set to " + std::to_string(NUMBERS[j]->PreValue));
            return true;
        }
    }
    
    LogFile.WriteToFile(ESP_LOG_WARN, TAG, "SetPreValue: Numbersname not found or not valid");
    return false;   // No new value was set (e.g. wrong numbersname, no numbers at all)
}

bool ClassFlowPostProcessing::LoadPreValue(void) {
    std::vector<string> splitted;
    char zw[1024] = {};
    string zwtime, zwvalue, name;

    UpdatePreValueINI = false;       // Conversion to the new format

    // Close the descriptor on every return path, including empty or malformed files.
    std::unique_ptr<FILE, int(*)(FILE*)> pFile(fopen(FilePreValue.c_str(), "r"), fclose);
    if (!pFile) {
        return false;
    }

    if (fgets(zw, sizeof(zw), pFile.get()) == NULL) {
        return false;
    }
    ESP_LOGD(TAG, "Read line Prevalue.ini: %s", zw);
    zwtime = trim(std::string(zw));
    if (zwtime.empty()) {
        return false;
    }

    splitted = HelperZerlegeZeile(zwtime, "\t");

    // Conversion to the current tab-separated format: name, timestamp, value.
    if (splitted.size() > 1) {
        while (true) {
            if (splitted.size() < 3) {
                LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Invalid PreValue entry: expected name, timestamp and value");
                return false;
            }

            name = trim(splitted[0]);
            zwtime = trim(splitted[1]);
            zwvalue = trim(splitted[2]);
            if (name.empty() || !isStringNumeric(zwvalue)) {
                LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Invalid PreValue entry for '" + name + "'");
                return false;
            }
            char* valueEnd = NULL;
            errno = 0;
            const double parsedValue = strtod(zwvalue.c_str(), &valueEnd);
            if (valueEnd == zwvalue.c_str() || *valueEnd != '\0' || errno == ERANGE) {
                LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Invalid numeric PreValue for '" + name + "'");
                return false;
            }

            int yy = 0, month = 0, dd = 0, hh = 0, mm = 0, ss = 0;
            struct tm whenStart = {};
            if (sscanf(zwtime.c_str(), PREVALUE_TIME_FORMAT_INPUT,
                       &yy, &month, &dd, &hh, &mm, &ss) != 6) {
                LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Invalid PreValue timestamp for '" + name + "'");
                return false;
            }
            whenStart.tm_year = yy - 1900;
            whenStart.tm_mon = month - 1;
            whenStart.tm_mday = dd;
            whenStart.tm_hour = hh;
            whenStart.tm_min = mm;
            whenStart.tm_sec = ss;
            whenStart.tm_isdst = -1;
            const time_t parsedTime = mktime(&whenStart);
            if (parsedTime == static_cast<time_t>(-1)) {
                LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Unable to parse PreValue timestamp for '" + name + "'");
                return false;
            }

            for (int j = 0; j < NUMBERS.size(); ++j) {
                if (NUMBERS[j]->name == name) {
                    NUMBERS[j]->PreValue = parsedValue;
                    NUMBERS[j]->ReturnPreValue = RundeOutput(NUMBERS[j]->PreValue, NUMBERS[j]->Nachkomma + 1);
                    NUMBERS[j]->timeStampLastPreValue = parsedTime;

                    time_t tStart;
                    time(&tStart);
                    const double difference = difftime(tStart, parsedTime) / 60.0;
                    NUMBERS[j]->PreValueOkay = (difference <= PreValueAgeStartup);
                }
            }

            std::string nextLine;
            bool haveNextLine = false;
            while (fgets(zw, sizeof(zw), pFile.get()) != NULL) {
                nextLine = trim(std::string(zw));
                if (!nextLine.empty()) {
                    haveNextLine = true;
                    break;
                }
            }
            if (!haveNextLine) {
                break;
            }

            ESP_LOGD(TAG, "Read line Prevalue.ini: %s", zw);
            splitted = HelperZerlegeZeile(nextLine, "\t");
        }
    }
    else {
        // Old format stores the timestamp in the first line and the value in the second.
        if (NUMBERS.empty() || fgets(zw, sizeof(zw), pFile.get()) == NULL) {
            return false;
        }
        ESP_LOGD(TAG, "%s", zw);
        zwvalue = trim(std::string(zw));
        if (!isStringNumeric(zwvalue)) {
            LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Invalid legacy PreValue number");
            return false;
        }
        char* valueEnd = NULL;
        errno = 0;
        const double parsedValue = strtod(zwvalue.c_str(), &valueEnd);
        if (valueEnd == zwvalue.c_str() || *valueEnd != '\0' || errno == ERANGE) {
            LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Invalid numeric legacy PreValue");
            return false;
        }

        int yy = 0, month = 0, dd = 0, hh = 0, mm = 0, ss = 0;
        struct tm whenStart = {};
        if (sscanf(zwtime.c_str(), PREVALUE_TIME_FORMAT_INPUT,
                   &yy, &month, &dd, &hh, &mm, &ss) != 6) {
            LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Invalid legacy PreValue timestamp");
            return false;
        }
        whenStart.tm_year = yy - 1900;
        whenStart.tm_mon = month - 1;
        whenStart.tm_mday = dd;
        whenStart.tm_hour = hh;
        whenStart.tm_min = mm;
        whenStart.tm_sec = ss;
        whenStart.tm_isdst = -1;

        const time_t parsedTime = mktime(&whenStart);
        if (parsedTime == static_cast<time_t>(-1)) {
            LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Unable to parse legacy PreValue timestamp");
            return false;
        }

        time_t tStart;
        time(&tStart);
        const double difference = difftime(tStart, parsedTime) / 60.0;
        if (difference > PreValueAgeStartup) {
            return false;
        }

        NUMBERS[0]->PreValue = parsedValue;
        NUMBERS[0]->timeStampLastPreValue = parsedTime;
        NUMBERS[0]->Value = NUMBERS[0]->PreValue;
        NUMBERS[0]->ReturnValue = to_string(NUMBERS[0]->Value);

        if (NUMBERS[0]->digit_roi || NUMBERS[0]->analog_roi) {
            NUMBERS[0]->ReturnValue = RundeOutput(NUMBERS[0]->Value, NUMBERS[0]->Nachkomma);
        }

        // Close the input before rewriting the file in the current format.
        pFile.reset();
        UpdatePreValueINI = true;
        SavePreValue();
    }

    return true;
}

void ClassFlowPostProcessing::SavePreValue() {
    string _zw;

    // PreValues unchanged --> File does not have to be rewritten
    if (!UpdatePreValueINI) {
        return;
    }

    FILE* rawFile = fopen(FilePreValue.c_str(), "w");
    if (rawFile == NULL) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "SavePreValue: unable to open " + FilePreValue);
        return;
    }
    std::unique_ptr<FILE, int(*)(FILE*)> pFile(rawFile, fclose);
    bool writeOkay = true;

    for (int j = 0; j < NUMBERS.size(); ++j) {
        char buffer[80] = {};
        struct tm* timeinfo = localtime(&NUMBERS[j]->timeStampLastPreValue);
        if (timeinfo == NULL || strftime(buffer, sizeof(buffer), PREVALUE_TIME_FORMAT_OUTPUT, timeinfo) == 0) {
            LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "SavePreValue: unable to format timestamp");
            writeOkay = false;
            break;
        }
        NUMBERS[j]->timeStamp = std::string(buffer);
        NUMBERS[j]->timeStampTimeUTC = NUMBERS[j]->timeStampLastPreValue;

        _zw = NUMBERS[j]->name + "\t" + NUMBERS[j]->timeStamp + "\t" +
              RundeOutput(NUMBERS[j]->PreValue, NUMBERS[j]->Nachkomma) + "\n";
        ESP_LOGD(TAG, "Write PreValue line: %s", _zw.c_str());

        if (fputs(_zw.c_str(), pFile.get()) < 0) {
            writeOkay = false;
            break;
        }
    }

    if (fclose(pFile.release()) != 0) {
        writeOkay = false;
    }
    if (writeOkay) {
        UpdatePreValueINI = false;
    } else {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "SavePreValue: failed while writing " + FilePreValue);
    }
}

ClassFlowPostProcessing::ClassFlowPostProcessing(std::vector<ClassFlow*>* lfc, ClassFlowCNNGeneral *_analog, ClassFlowCNNGeneral *_digit) {
    PreValueUse = false;
    PreValueAgeStartup = 30;
    ErrorMessage = false;
    ListFlowControll = NULL;
    FilePreValue = FormatFileName("/sdcard/config/prevalue.ini");
    ListFlowControll = lfc;
    flowTakeImage = NULL;
    flowAlignment = NULL;
    UpdatePreValueINI = false;
    flowAnalog = _analog;
    flowDigit = _digit;

    for (int i = 0; i < ListFlowControll->size(); ++i) {
        if (((*ListFlowControll)[i])->name().compare("ClassFlowTakeImage") == 0) {
            flowTakeImage = (ClassFlowTakeImage*) (*ListFlowControll)[i];
        }
        if (((*ListFlowControll)[i])->name().compare("ClassFlowAlignment") == 0) {
            flowAlignment = (ClassFlowAlignment*) (*ListFlowControll)[i];
        }
    }
}

void ClassFlowPostProcessing::handleDecimalExtendedResolution(string _decsep, string _value) {
    string _digit, _decpos;
    int _pospunkt = _decsep.find_first_of(".");
    // ESP_LOGD(TAG, "Name: %s, Pospunkt: %d", _decsep.c_str(), _pospunkt);

    if (_pospunkt > -1) {
        _digit = _decsep.substr(0, _pospunkt);
    }
    else {
        _digit = "default";
    }

    for (int j = 0; j < NUMBERS.size(); ++j) {
        bool _zwdc = alphanumericToBoolean(_value);

        // Set to default first (if nothing else is set)
        if ((_digit == "default") || (NUMBERS[j]->name == _digit)) {
            NUMBERS[j]->isExtendedResolution = _zwdc;
        }
    }
}

void ClassFlowPostProcessing::handleDecimalSeparator(string _decsep, string _value) {
    string _digit, _decpos;
    int _pospunkt = _decsep.find_first_of(".");
    // ESP_LOGD(TAG, "Name: %s, Pospunkt: %d", _decsep.c_str(), _pospunkt);

    if (_pospunkt > -1) {
        _digit = _decsep.substr(0, _pospunkt);
    }
    else {
        _digit = "default";
    }

    for (int j = 0; j < NUMBERS.size(); ++j) {
        int _zwdc = 0;
	    
        if (isStringNumeric(_value)) {
            _zwdc = std::stoi(_value);
        }

        //  Set to default first (if nothing else is set)
        if ((_digit == "default") || (NUMBERS[j]->name == _digit)) {
            NUMBERS[j]->DecimalShift = _zwdc;
            NUMBERS[j]->DecimalShiftInitial = _zwdc;
        }

        NUMBERS[j]->Nachkomma = NUMBERS[j]->AnzahlAnalog - NUMBERS[j]->DecimalShift;
    }
}

void ClassFlowPostProcessing::handleDigitToDigitTransitionStart(string _decsep, string _value) {
    string _digit, _decpos;
    int _pospunkt = _decsep.find_first_of(".");
    // ESP_LOGD(TAG, "Name: %s, Pospunkt: %d", _decsep.c_str(), _pospunkt);
    if (_pospunkt > -1) {
        _digit = _decsep.substr(0, _pospunkt);
    }
    else {
        _digit = "default";
    }

    for (int j = 0; j < NUMBERS.size(); ++j) {
        float _zwdc = Digit_Transition_Area_Forward;

        if (isStringNumeric(_value)) {
            _zwdc = std::stof(_value);
        }
        // Set to default first (if nothing else is set)
        if ((_digit == "default") || (NUMBERS[j]->name == _digit)) {
            NUMBERS[j]->DigitToDigitTransitionStart = _zwdc;
        }
    }
}

void ClassFlowPostProcessing::handleAnalogToDigitTransitionStart(string _decsep, string _value) {
    string _digit, _decpos;
    int _pospunkt = _decsep.find_first_of(".");
    // ESP_LOGD(TAG, "Name: %s, Pospunkt: %d", _decsep.c_str(), _pospunkt);
	
    if (_pospunkt > -1) {
        _digit = _decsep.substr(0, _pospunkt);
    }
    else {
        _digit = "default";
    }

    for (int j = 0; j < NUMBERS.size(); ++j) {
        float _zwdc = 9.2;
	    
        if (isStringNumeric(_value)) {
            _zwdc = std::stof(_value);
        }

        // Set to default first (if nothing else is set)
        if ((_digit == "default") || (NUMBERS[j]->name == _digit)) {
            NUMBERS[j]->AnalogToDigitTransitionStart = _zwdc;

        }
    }
}

void ClassFlowPostProcessing::handleAllowNegativeRate(string _decsep, string _value) {
    string _digit, _decpos;
    int _pospunkt = _decsep.find_first_of(".");
    // ESP_LOGD(TAG, "Name: %s, Pospunkt: %d", _decsep.c_str(), _pospunkt);
	
    if (_pospunkt > -1) {
        _digit = _decsep.substr(0, _pospunkt);
    }
    else {
        _digit = "default";
    }
  
    for (int j = 0; j < NUMBERS.size(); ++j) {
        bool _zwdc = alphanumericToBoolean(_value);

        // Set to default first (if nothing else is set)
        if ((_digit == "default") || (NUMBERS[j]->name == _digit)) {
            NUMBERS[j]->AllowNegativeRates = _zwdc;
        }
    }
}

void ClassFlowPostProcessing::handleIgnoreLeadingNaN(string _decsep, string _value) {
    string _digit, _decpos;
    int _pospunkt = _decsep.find_first_of(".");

    if (_pospunkt > -1) {
        _digit = _decsep.substr(0, _pospunkt);
    }
    else {
        _digit = "default";
    }

    for (int j = 0; j < NUMBERS.size(); ++j) {
        bool _zwdc = alphanumericToBoolean(_value);

        // Set to default first (if nothing else is set)
        if ((_digit == "default") || (NUMBERS[j]->name == _digit)) {
            NUMBERS[j]->IgnoreLeadingNaN = _zwdc;
        }
    }
}

void ClassFlowPostProcessing::handleContinuousLastDigit(string _decsep, string _value) {
    string _digit;
    int _pospunkt = _decsep.find_first_of(".");

    if (_pospunkt > -1) {
        _digit = _decsep.substr(0, _pospunkt);
    }
    else {
        _digit = "default";
    }

    for (int j = 0; j < NUMBERS.size(); ++j) {
        bool _zwdc = alphanumericToBoolean(_value);

        // Set to default first (if nothing else is set)
        if ((_digit == "default") || (NUMBERS[j]->name == _digit)) {
            NUMBERS[j]->ContinuousLastDigit = _zwdc;
        }
    }
}

void ClassFlowPostProcessing::handleMaxRateType(string _decsep, string _value) {
    string _digit, _decpos;
    int _pospunkt = _decsep.find_first_of(".");
    // ESP_LOGD(TAG, "Name: %s, Pospunkt: %d", _decsep.c_str(), _pospunkt);
	
    if (_pospunkt > -1) {
        _digit = _decsep.substr(0, _pospunkt);
    }
    else {
        _digit = "default";
    }

    for (int j = 0; j < NUMBERS.size(); ++j) {
        t_RateType _zwdc = AbsoluteChange;

        if (toUpper(_value) == "RATECHANGE") {
            _zwdc = RateChange;
        }

        // Set to default first (if nothing else is set)			
        if ((_digit == "default") || (NUMBERS[j]->name == _digit)) {
            NUMBERS[j]->MaxRateType = _zwdc;
        }
    }
}

void ClassFlowPostProcessing::handleMaxRateValue(string _decsep, string _value) {
    string _digit, _decpos;
    int _pospunkt = _decsep.find_first_of(".");
    // ESP_LOGD(TAG, "Name: %s, Pospunkt: %d", _decsep.c_str(), _pospunkt);
	
    if (_pospunkt > -1) {
        _digit = _decsep.substr(0, _pospunkt);
    }
    else {
        _digit = "default";
    }
	
    for (int j = 0; j < NUMBERS.size(); ++j) {
        float _zwdc = 1;
	    
        if (isStringNumeric(_value)) {
            _zwdc = std::stof(_value);
        }

        // Set to default first (if nothing else is set)			
        if ((_digit == "default") || (NUMBERS[j]->name == _digit)) {
            NUMBERS[j]->useMaxRateValue = true;
            NUMBERS[j]->MaxRateValue = _zwdc;
        }
    }
}

void ClassFlowPostProcessing::handleChangeRateThreshold(string _decsep, string _value) {
    string _digit, _decpos;
    int _pospunkt = _decsep.find_first_of(".");
    // ESP_LOGD(TAG, "Name: %s, Pospunkt: %d", _decsep.c_str(), _pospunkt);

    if (_pospunkt > -1) {
        _digit = _decsep.substr(0, _pospunkt);
    }
    else {
        _digit = "default";
    }

    for (int j = 0; j < NUMBERS.size(); ++j) {
        int _zwdc = 2;

        if (isStringNumeric(_value)) {
            _zwdc = std::stof(_value);
        }

        // Set to default first (if nothing else is set)
        if ((_digit == "default") || (NUMBERS[j]->name == _digit)) {
            NUMBERS[j]->ChangeRateThreshold = _zwdc;
        }
    }
}

void ClassFlowPostProcessing::handlecheckDigitIncreaseConsistency(std::string _decsep, std::string _value)
{
    std::string _digit;
    int _pospunkt = _decsep.find_first_of(".");
    // ESP_LOGD(TAG, "Name: %s, Pospunkt: %d", _decsep.c_str(), _pospunkt);

    if (_pospunkt > -1) {
        _digit = _decsep.substr(0, _pospunkt);
    }
    else {
        _digit = "default";
    }

    for (int j = 0; j < NUMBERS.size(); ++j) {
        bool _rt = alphanumericToBoolean(_value);

        // Set to default first (if nothing else is set)
        if ((_digit == "default") || (NUMBERS[j]->name == _digit)) {
            NUMBERS[j]->checkDigitIncreaseConsistency = _rt;
        }
    }
}

/* Configurable settings of a number (not its state), as they are without a config entry */
void ClassFlowPostProcessing::SetNumberParameterDefaults(NumberPost *_number) {
    _number->AllowNegativeRates = false;
    _number->IgnoreLeadingNaN = false;
    _number->UseValueGuard = true;
    _number->AcceptAfterRejects = 20;
    _number->MaxRateValue = 0.05;
    _number->MaxRateType = RateChange; // per minute: does not grow with the interval, after outages or rejected rounds
    _number->useMaxRateValue = false;
    _number->checkDigitIncreaseConsistency = false;
    _number->DecimalShift = 0;
    _number->DecimalShiftInitial = 0;
    _number->isExtendedResolution = false;
    _number->AnalogToDigitTransitionStart=9.2;
    _number->DigitToDigitTransitionStart=Digit_Transition_Area_Forward;
    _number->ContinuousLastDigit = false;
    _number->ChangeRateThreshold = 1;   // 2 held back real changes of up to 2 steps of the last digit
    _number->LeakDetection = false;
    _number->LeakSource = "auto";
    _number->LeakPixel = false;
    _number->LeakTime = 6;              // hours
    _number->LeakStillTime = 15;        // minutes
    _number->LeakMaxRate = 0.002;       // value units per minute (m³: 2 l/min)
    _number->LeakIgnoreFlow = -1;       // auto
    _number->LeakStarX = 0;
    _number->LeakStarY = 0;
    _number->LeakStarDX = 0;            // no star ROI
    _number->LeakStarDY = 0;
}

/* <NUMBER>.LeakStar = x y dx dy: star ROI of the leak detection (0 0 0 0 = none) */
void ClassFlowPostProcessing::handleLeakStar(string _decsep, const std::vector<string> &_splitted) {
    string _digit = "default";
    int _pospunkt = _decsep.find_first_of(".");
    if (_pospunkt > -1) {
        _digit = _decsep.substr(0, _pospunkt);
    }

    int v[4];
    for (int i = 0; i < 4; ++i) {
        string zw = trim(_splitted[i + 1]);
        if (!isStringNumeric(zw)) {
            LogFile.WriteToFile(ESP_LOG_WARN, TAG, "LeakStar of " + _digit + " ignored: \"" + zw + "\" is no number");
            return;
        }
        v[i] = std::max(0, (int)std::stof(zw));
    }
    if (v[2] < 4 || v[3] < 4) {
        v[2] = 0;   // too small or not set: no star ROI
        v[3] = 0;
    }

    for (int j = 0; j < NUMBERS.size(); ++j) {
        if ((_digit != "default") && (NUMBERS[j]->name != _digit)) {
            continue;
        }
        NUMBERS[j]->LeakStarX = v[0];
        NUMBERS[j]->LeakStarY = v[1];
        NUMBERS[j]->LeakStarDX = v[2];
        NUMBERS[j]->LeakStarDY = v[3];
    }
}

/* The star ROI is the leak source with LeakSource = star, and with LeakSource = auto as soon as it is drawn */
bool ClassFlowPostProcessing::LeakUsesStar(NumberPost *_number) {
    if (_number->LeakStarDX <= 0 || _number->LeakStarDY <= 0) {
        return false;
    }
    string src = toUpper(_number->LeakSource);
    return (src == "STAR") || (src == "AUTO") || (src.length() == 0);
}

#define LEAK_STAR_SIZE 32   // the star image is compared at 32 x 32 pixels (noise of single pixels averages out)

/* Cut the star ROI out of the aligned image and compare it with the previous round */
void ClassFlowPostProcessing::CompareLeakStar(NumberPost *_number) {
    _number->leakStarKnown = false;
    _number->leakStarMoved = false;

    CAlignAndCutImage *caic = (flowAlignment != NULL) ? flowAlignment->GetAlignAndCutImage() : NULL;
    if (caic == NULL || !caic->ImageOkay()) {
        return;
    }

    CImageBasis *cut = caic->CutAndSave(_number->LeakStarX, _number->LeakStarY, _number->LeakStarDX, _number->LeakStarDY);
    if (cut == NULL) {
        LogFile.WriteToFile(ESP_LOG_WARN, TAG, _number->name + ": leak star ROI is outside of the image");
        return;
    }
    CImageBasis *small = new (std::nothrow) CImageBasis("leakstar", LEAK_STAR_SIZE, LEAK_STAR_SIZE, cut->channels);
    bool ok = (small != NULL) && small->ImageOkay() && cut->Resize(LEAK_STAR_SIZE, LEAK_STAR_SIZE, small);
    delete cut;
    if (!ok) {
        delete small;
        return;
    }

    int size = LEAK_STAR_SIZE * LEAK_STAR_SIZE * small->channels;
    int rect[4] = {_number->LeakStarX, _number->LeakStarY, _number->LeakStarDX, _number->LeakStarDY};
    bool sameRect = std::equal(rect, rect + 4, _number->leakStarPrevRect);
    if (sameRect && (int)_number->leakStarPrev.size() == size) {
        _number->leakStarMoved = !roiUnchanged(roiCompare(_number->leakStarPrev.data(), small->rgb_image, size, small->channels));
        _number->leakStarKnown = true;
    }
    _number->leakStarPrev.assign(small->rgb_image, small->rgb_image + size);
    std::copy(rect, rect + 4, _number->leakStarPrevRect);
    delete small;
}

/* Star ROIs for the alignment of only the needed image parts (fast mode) */
void ClassFlowPostProcessing::AppendLeakStarRects(std::vector<composite_rect_t> &_rects, int _margin) {
    for (NumberPost *number : NUMBERS) {
        if (number->LeakDetection && LeakUsesStar(number)) {
            _rects.push_back({number->LeakStarX - _margin, number->LeakStarY - _margin,
                              number->LeakStarX + number->LeakStarDX + _margin, number->LeakStarY + number->LeakStarDY + _margin});
        }
    }
}

/* Star ROIs in the preview image (magenta) */
void ClassFlowPostProcessing::DrawLeakStar(CImageBasis *_zw) {
    if (_zw == NULL || !_zw->ImageOkay()) {
        return;
    }
    for (NumberPost *number : NUMBERS) {
        if (number->LeakStarDX > 0 && number->LeakStarDY > 0) {
            int cx = number->LeakStarX + number->LeakStarDX / 2;
            int cy = number->LeakStarY + number->LeakStarDY / 2;
            _zw->drawRect(number->LeakStarX, number->LeakStarY, number->LeakStarDX, number->LeakStarDY, 255, 0, 255, 2);
            _zw->drawLine(number->LeakStarX, cy, number->LeakStarX + number->LeakStarDX, cy, 255, 0, 255, 1);
            _zw->drawLine(cx, number->LeakStarY, cx, number->LeakStarY + number->LeakStarDY, 255, 0, 255, 1);
        }
    }
}

/* Star ROIs for /roi.json (Overview meter view) */
string ClassFlowPostProcessing::getLeakStarJson() {
    string json = "";
    for (NumberPost *number : NUMBERS) {
        if (number->LeakStarDX <= 0 || number->LeakStarDY <= 0) {
            continue;
        }
        if (json.length() > 0) {
            json += ",";
        }
        json += "{\"number\":\"" + number->name + "\",\"name\":\"star\",\"type\":\"star\",\"x\":" + std::to_string(number->LeakStarX) +
                ",\"y\":" + std::to_string(number->LeakStarY) + ",\"dx\":" + std::to_string(number->LeakStarDX) +
                ",\"dy\":" + std::to_string(number->LeakStarDY) + ",\"value\":null,\"active\":" +
                string((number->LeakDetection && LeakUsesStar(number)) ? "true" : "false") + ",\"moved\":" +
                string((number->leakStarKnown && number->leakStarMoved) ? "true" : "false") + "}";
    }
    return json;
}

/* <NUMBER>.LeakDetection / LeakSource / LeakMode / LeakTime / LeakStillTime */
void ClassFlowPostProcessing::handleLeakParameter(string _decsep, string _param, string _value) {
    string _digit = "default";
    int _pospunkt = _decsep.find_first_of(".");
    if (_pospunkt > -1) {
        _digit = _decsep.substr(0, _pospunkt);
    }

    _value = trim(_value);
    if (_value.length() >= 2 && _value.front() == '"' && _value.back() == '"') {
        _value = _value.substr(1, _value.length() - 2);
    }

    for (int j = 0; j < NUMBERS.size(); ++j) {
        if ((_digit != "default") && (NUMBERS[j]->name != _digit)) {
            continue;
        }

        if (_param == "LEAKDETECTION") {
            NUMBERS[j]->LeakDetection = alphanumericToBoolean(_value);
        }
        else if (_param == "LEAKSOURCE") {
            NUMBERS[j]->LeakSource = _value;
        }
        else if (_param == "LEAKMODE") {
            NUMBERS[j]->LeakPixel = (toUpper(_value) == "PIXEL");
        }
        else if ((_param == "LEAKTIME") && isStringNumeric(_value) && (std::stof(_value) > 0)) {
            NUMBERS[j]->LeakTime = std::stof(_value);
        }
        else if ((_param == "LEAKSTILLTIME") && isStringNumeric(_value) && (std::stof(_value) > 0)) {
            NUMBERS[j]->LeakStillTime = std::stof(_value);
        }
        else if ((_param == "LEAKMAXRATE") && isStringNumeric(_value) && (std::stof(_value) > 0)) {
            NUMBERS[j]->LeakMaxRate = std::stof(_value);
        }
        else if (_param == "LEAKIGNOREFLOW") {
            NUMBERS[j]->LeakIgnoreFlow = (toUpper(_value) == "AUTO") ? -1 : (alphanumericToBoolean(_value) ? 1 : 0);
        }
    }
}

/* Source ROI of the leak detection: LeakSource (any digit or analog ROI, also of another number) or the finest
   ROI of the number (last analog pointer, without pointers the last digit) */
roi* ClassFlowPostProcessing::LeakSourceROI(NumberPost *_number, bool *_analog) {
    roi *r = NULL;

    if (_number->LeakSource.length() > 0 && toUpper(_number->LeakSource) != "AUTO") {
        if (flowAnalog && (r = flowAnalog->FindROI(_number->LeakSource)) != NULL) {
            *_analog = true;
            return r;
        }
        if (flowDigit && (r = flowDigit->FindROI(_number->LeakSource)) != NULL) {
            *_analog = false;
            return r;
        }
        return NULL;
    }

    if (_number->analog_roi && _number->analog_roi->ROI.size() > 0) {
        *_analog = true;
        return _number->analog_roi->ROI.back();
    }
    if (_number->digit_roi && _number->digit_roi->ROI.size() > 0) {
        *_analog = false;
        return _number->digit_roi->ROI.back();
    }
    return NULL;
}

/* Leak detection, once per round. A leak is suspected if
   1. the source ROI moved continuously, without a standstill of at least LeakStillTime, for LeakTime, and
   2. at least half of this time the meter moved at a small flow (rate of the value <= LeakMaxRate).
   Normal consumption has pauses (night), a dripping tap or a running toilet does not. Condition 2 tells a leak
   from long regular consumption (garden, washing): that moves the source too, but with a large flow. A tap opened
   while a leak runs does not reset the detection, its time only does not count as leak flow.
   LeakMode value: the reading of the ROI changed by at least 0.2 (a digit of a class11 model by 1) since the last
   detected movement. LeakMode pixel: the ROI image differs from the previous round (turning star; it shows only
   that something flows, the amount comes from the value of the number). LeakIgnoreFlow (pixel only): star rule
   without flow check, every round in a movement phase counts, i.e. a star turning for LeakTime is a leak. */
void ClassFlowPostProcessing::CheckLeak(NumberPost *_number) {
    if (!_number->LeakDetection) {
        _number->Leak = false;
        _number->leakMovingSinceUs = 0;
        return;
    }

    bool analog = false;
    bool star = LeakUsesStar(_number);
    roi *r = star ? NULL : LeakSourceROI(_number, &analog);
    string source = star ? "star" : ((r != NULL) ? r->name : "");
    if (source != _number->leakSourceName) {
        _number->leakSourceName = source;
        _number->leakAnchor = -1;
        if (source.length() == 0) {
            LogFile.WriteToFile(ESP_LOG_WARN, TAG, _number->name + ": leak detection - ROI \"" + _number->LeakSource + "\" not found");
        }
    }
    if (!star && r == NULL) {
        return;
    }

    int64_t now = esp_timer_get_time();
    bool moved = false;
    bool pixel = star || _number->LeakPixel;    // the star ROI has no reading, only its image is compared

    if (star) {
        CompareLeakStar(_number);
        moved = _number->leakStarKnown && _number->leakStarMoved;
    }
    else if (_number->LeakPixel) {
        moved = r->motionKnown && r->moved;
    }
    else {
        float reading = -1;
        float step = 0.2;
        if (!analog && flowDigit && flowDigit->getCNNType() == Digit) {
            reading = (r->result_klasse >= 0 && r->result_klasse < 10) ? r->result_klasse : -1;
            step = 1;
        }
        else if (r->result_float >= 0 && r->result_float < 10.05) {
            reading = r->result_float;
        }

        if (reading >= 0) {
            if (_number->leakAnchor < 0) {
                _number->leakAnchor = reading;
            }
            else {
                float d = fabsf(reading - _number->leakAnchor);
                d = std::min(d, 10 - d);    // 9.9 -> 0.1 is a movement of 0.2
                if (d >= step - 0.01) {
                    moved = true;
                    _number->leakAnchor = reading;
                }
            }
        }
    }

    // a standstill must be longer than the time between two rounds, otherwise every round would look like one
    int64_t still = (int64_t)(_number->LeakStillTime * 60e6);
    int64_t roundTime = 0;
    if (_number->leakLastCheckUs > 0) {
        roundTime = now - _number->leakLastCheckUs;
        still = std::max(still, (int64_t)(2.5 * roundTime));
    }
    _number->leakLastCheckUs = now;

    // flow of this round from the value of the number (unknown if the round gave no valid value)
    bool rateKnown = (_number->ReturnRateValue.length() > 0);
    bool smallFlow = rateKnown && (fabs(_number->FlowRateAct) <= _number->LeakMaxRate);

    // star rule without flow check (LeakMode pixel): every movement of the star counts as leak flow. Auto: on if the
    // number has no 4th analog ROI, its value is then too coarse to tell a leak from regular consumption
    if (pixel && LeakIgnoresFlow(_number)) {
        smallFlow = true;
    }

    if (moved) {
        if (_number->leakMovingSinceUs == 0 || (now - _number->leakLastMoveUs) > still) {
            _number->leakMovingSinceUs = now;   // new movement after a standstill
            _number->leakLowFlowUs = 0;
        }
        _number->leakLastMoveUs = now;
    }
    else if (_number->leakMovingSinceUs != 0 && (now - _number->leakLastMoveUs) > still) {
        _number->leakMovingSinceUs = 0;     // standstill
        _number->leakLowFlowUs = 0;
    }

    // rounds inside a movement phase with a small flow count as leak flow (also rounds between two detected
    // movements of a slowly moving pointer), rounds with a large flow (regular consumption) do not
    if (_number->leakMovingSinceUs != 0 && _number->leakMovingSinceUs != now && smallFlow) {
        _number->leakLowFlowUs += roundTime;
    }

    int64_t leakTime = (int64_t)(_number->LeakTime * 3600e6);
    bool leak = (_number->leakMovingSinceUs != 0) && ((now - _number->leakMovingSinceUs) >= leakTime) &&
                (_number->leakLowFlowUs >= leakTime / 2);

    if (leak && !_number->Leak) {
        LogFile.WriteToFile(ESP_LOG_WARN, TAG, _number->name + ": LEAK suspected - " + source + " has been moving for " +
                            RundeOutput((now - _number->leakMovingSinceUs) / 3600e6, 1) + " h without a standstill of " +
                            RundeOutput(_number->LeakStillTime, 0) + " min, " + RundeOutput(_number->leakLowFlowUs / 3600e6, 1) +
                            " h of it at a small flow");
    }
    else if (!leak && _number->Leak) {
        LogFile.WriteToFile(ESP_LOG_INFO, TAG, _number->name + ": leak warning cleared, " + source + " is standing still");
    }
    _number->Leak = leak;
}

/* Raw value (before the decimal shift) with 'N' for every analog pointer that is not used for the value but has an
   estimate (pointers without estimate are 'N' already). Analog part = after the '.' if the number has digits. */
string ClassFlowPostProcessing::UnusedROIsAsN(NumberPost *_number, const string &_raw) {
    if (_number->analog_roi == NULL) {
        return _raw;
    }
    string out = _raw;
    size_t start = 0;
    if (_number->digit_roi != NULL) {
        size_t dot = _raw.find('.');
        if (dot == string::npos) {
            return _raw;
        }
        start = dot + 1;
    }
    std::vector<roi*> &rois = _number->analog_roi->ROI;
    for (size_t i = 0; i < rois.size(); ++i) {
        if (!rois[i]->hidden || rois[i]->estimate < 0) {
            continue;
        }
        size_t pos = start + i;
        if (pos < out.length()) {
            out[pos] = 'N';
        }
        if (i == rois.size() - 1 && _number->isExtendedResolution && pos + 1 < out.length()) {
            out[pos + 1] = 'N';     // extended resolution: fraction of the last pointer
        }
    }
    return out;
}

/* Cross-check of the pointers that followed the previous value: the estimate from the higher pointer is noisy (an
   error of 0.1 of the higher pointer is a whole digit), but on average it must agree with the followed digit. The
   difference (estimate - followed, -5..4) of the highest such pointer is averaged over about 20 rounds; an average of
   a whole digit or more means the previous value is probably wrong: warn once, again only after it agreed in between.
   _withN = value with 'N' at the followed positions, _estimated = value from the estimates, _tracked = result. */
void ClassFlowPostProcessing::CheckUnusedROIs(NumberPost *_number, const string &_withN, const string &_estimated, const string &_tracked) {
    if (_withN.length() != _estimated.length() || _withN.length() != _tracked.length()) {
        return;
    }
    for (size_t p = 0; p < _withN.length(); ++p) {
        char e = _estimated[p], t = _tracked[p];
        if (_withN[p] != 'N' || e < '0' || e > '9' || t < '0' || t > '9') {
            continue;
        }
        int d = ((e - t) % 10 + 15) % 10 - 5;     // -5..4
        _number->unusedOffset = 0.95f * _number->unusedOffset + 0.05f * d;
        if (fabsf(_number->unusedOffset) >= 1.0f && !_number->unusedOffsetWarned) {
            _number->unusedOffsetWarned = true;
            LogFile.WriteToFile(ESP_LOG_WARN, TAG, _number->name + ": a pointer not used for the value follows the previous value (" +
                                _tracked + "), but its estimate from the higher pointer is on average " + RundeOutput(_number->unusedOffset, 1) +
                                " digits off (" + _estimated + "). If the value is wrong, set the previous value");
        }
        else if (fabsf(_number->unusedOffset) < 0.3f) {
            _number->unusedOffsetWarned = false;
        }
        return;     // only the highest of these pointers
    }
}

bool ClassFlowPostProcessing::LeakIgnoresFlow(NumberPost *_number) {
    if (_number->LeakIgnoreFlow >= 0) {
        return _number->LeakIgnoreFlow == 1;
    }
    return (_number->analog_roi == NULL) || (_number->analog_roi->ROI.size() < 4);
}

/* Hours with movement at a small flow since the last standstill */
float ClassFlowPostProcessing::getLeakLowFlowHours(NumberPost *_number) {
    if (!_number->LeakDetection || _number->leakMovingSinceUs == 0) {
        return 0;
    }
    return _number->leakLowFlowUs / 3600e6;
}

/* Hours of continuous movement of the leak source (0 = standing still), for the web UI and MQTT json */
float ClassFlowPostProcessing::getLeakMovingHours(NumberPost *_number) {
    if (!_number->LeakDetection || _number->leakMovingSinceUs == 0) {
        return 0;
    }
    return (esp_timer_get_time() - _number->leakMovingSinceUs) / 3600e6;
}

/* Parameter lines of the [PostProcessing] section (shared by the first load and the reload without reboot) */
void ClassFlowPostProcessing::ParseParameterLines(FILE* pfile, string& aktparamgraph) {
    std::vector<string> splitted;

    while (this->getNextLine(pfile, &aktparamgraph) && !this->isNewParagraph(aktparamgraph)) {
        splitted = ZerlegeZeile(aktparamgraph);
        std::string _param = GetParameterName(splitted[0]);

        if ((toUpper(_param) == "EXTENDEDRESOLUTION") && (splitted.size() > 1)) {
            handleDecimalExtendedResolution(splitted[0], splitted[1]);
        }

        if ((toUpper(_param) == "DECIMALSHIFT") && (splitted.size() > 1)) {
            handleDecimalSeparator(splitted[0], splitted[1]);
        }
	    
        if ((toUpper(_param) == "ANALOGTODIGITTRANSITIONSTART") && (splitted.size() > 1)) {
            handleAnalogToDigitTransitionStart(splitted[0], splitted[1]);
        }

        if ((toUpper(_param) == "DIGITTODIGITTRANSITIONSTART") && (splitted.size() > 1)) {
            handleDigitToDigitTransitionStart(splitted[0], splitted[1]);
        }
	    
        if ((toUpper(_param) == "MAXRATEVALUE") && (splitted.size() > 1)) {
            handleMaxRateValue(splitted[0], splitted[1]);
        }
	    
        if ((toUpper(_param) == "MAXRATETYPE") && (splitted.size() > 1)) {
            handleMaxRateType(splitted[0], splitted[1]);
        }
	    
        if ((toUpper(_param) == "PREVALUEUSE") && (splitted.size() > 1)) {
            PreValueUse = alphanumericToBoolean(splitted[1]);
        }
		
        if ((toUpper(_param) == "CHANGERATETHRESHOLD") && (splitted.size() > 1)) {
            handleChangeRateThreshold(splitted[0], splitted[1]);
        }
	    
        if ((toUpper(_param) == "CHECKDIGITINCREASECONSISTENCY") && (splitted.size() > 1)) {
            handlecheckDigitIncreaseConsistency(splitted[0], splitted[1]);
        }
			
        if ((toUpper(_param) == "ALLOWNEGATIVERATES") && (splitted.size() > 1)) {
            handleAllowNegativeRate(splitted[0], splitted[1]);
        }
			
        if ((toUpper(_param) == "ERRORMESSAGE") && (splitted.size() > 1)) {
            ErrorMessage = alphanumericToBoolean(splitted[1]);
        }
			
        if ((toUpper(_param) == "IGNORELEADINGNAN") && (splitted.size() > 1)) {
            handleIgnoreLeadingNaN(splitted[0], splitted[1]);
        }

        if ((toUpper(_param) == "CONTINUOUSLASTDIGIT") && (splitted.size() > 1)) {
            handleContinuousLastDigit(splitted[0], splitted[1]);
        }

        if ((toUpper(_param) == "ACCEPTAFTERREJECTS") && (splitted.size() > 1) && isStringNumeric(splitted[1]) && std::stoi(splitted[1]) >= 0) {
            std::string name = splitted[0].find('.') != std::string::npos ? splitted[0].substr(0, splitted[0].find('.')) : "default";
            for (NumberPost *number : NUMBERS) {
                if (name == "default" || number->name == name) {
                    number->AcceptAfterRejects = std::stoi(splitted[1]);
                }
            }
        }

        if ((toUpper(_param) == "VALUEGUARD") && (splitted.size() > 1)) {
            std::string name = splitted[0].find('.') != std::string::npos ? splitted[0].substr(0, splitted[0].find('.')) : "default";
            for (NumberPost *number : NUMBERS) {
                if (name == "default" || number->name == name) {
                    number->UseValueGuard = alphanumericToBoolean(splitted[1]);
                }
            }
        }

        if (toUpper(_param) == "LEAKSTAR") {
            if (splitted.size() > 4) {
                handleLeakStar(splitted[0], splitted);
            }
        }
        else if ((toUpper(_param).rfind("LEAK", 0) == 0) && (splitted.size() > 1)) {
            handleLeakParameter(splitted[0], toUpper(_param), splitted[1]);
        }

        if ((toUpper(_param) == "PREVALUEAGESTARTUP") && (splitted.size() > 1)) {
            if (isStringNumeric(splitted[1])) {
                PreValueAgeStartup = std::stoi(splitted[1]);
            }
        }
    }

}

/* Apply a changed [PostProcessing] section without reboot: the numbers keep their state (previous value, trend,
   timestamps), only their settings are reset to the defaults and read again. */
bool ClassFlowPostProcessing::ReloadParameter(FILE* pfile, string& aktparamgraph) {
    aktparamgraph = trim(aktparamgraph);
    if (toUpper(aktparamgraph) != "[POSTPROCESSING]" || NUMBERS.empty()) {
        return false;
    }

    bool preValueUseBefore = PreValueUse;
    PreValueUse = false;
    PreValueAgeStartup = 30;
    ErrorMessage = false;
    for (NumberPost *number : NUMBERS) {
        SetNumberParameterDefaults(number);
    }

    ParseParameterLines(pfile, aktparamgraph);
    UpdateNachkommaDecimalShift();

    if (PreValueUse && !preValueUseBefore) {
        LoadPreValue();
    }
    return true;
}

bool ClassFlowPostProcessing::ReadParameter(FILE* pfile, string& aktparamgraph) {

    aktparamgraph = trim(aktparamgraph);

    if (aktparamgraph.size() == 0) {
        if (!this->GetNextParagraph(pfile, aktparamgraph)) {
            return false;
        }
    }

    // Paragraph does not fit PostProcessing
    if (aktparamgraph.compare("[PostProcessing]") != 0) {
        return false;
    }

    if (!InitNUMBERS()) {
        disabled = true;
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Post-processing initialization failed; disabling this step and skipping its configuration");
        // InitFlow() advances using aktparamgraph. Consume this entire section so a failed
        // allocation cannot leave the parser on [PostProcessing] and recreate the flow forever.
        while (this->getNextLine(pfile, &aktparamgraph) && !this->isNewParagraph(aktparamgraph)) {}
        return true;
    }

    ParseParameterLines(pfile, aktparamgraph);

    if (PreValueUse) {
        return LoadPreValue();
    }

    return true;
}

ClassFlowPostProcessing::~ClassFlowPostProcessing() {
    for (NumberPost* number : NUMBERS) {
        delete number;
    }
    NUMBERS.clear();
}

bool ClassFlowPostProcessing::InitNUMBERS() {
    // The configuration can be reloaded; release any previous per-number state first.
    for (NumberPost* number : NUMBERS) {
        delete number;
    }
    NUMBERS.clear();

    int anzDIGIT = 0;
    int anzANALOG = 0;
    std::vector<std::string> name_numbers;

    if (flowDigit) {
        anzDIGIT = flowDigit->getNumberGENERAL();
        flowDigit->UpdateNameNumbers(&name_numbers);
    }

    if (flowAnalog) {
        anzANALOG = flowAnalog->getNumberGENERAL();
        flowAnalog->UpdateNameNumbers(&name_numbers);
    }

    ESP_LOGD(TAG, "Anzahl NUMBERS: %d - DIGITS: %d, ANALOG: %d", name_numbers.size(), anzDIGIT, anzANALOG);
    if (name_numbers.empty()) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "No digit or analog numbers are available for post-processing");
        return false;
    }

    for (int _num = 0; _num < name_numbers.size(); ++_num) {
        NumberPost *_number = new (std::nothrow) NumberPost;
        if (_number == NULL) {
            LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Unable to allocate post-processing state for number " + name_numbers[_num]);
            for (NumberPost* number : NUMBERS) {
                delete number;
            }
            NUMBERS.clear();
            return false;
        }

        _number->name = name_numbers[_num];
        
        _number->digit_roi = NULL;
			
        if (flowDigit) {
            _number->digit_roi = flowDigit->FindGENERAL(name_numbers[_num]);
        }
        
        if (_number->digit_roi) {
            _number->AnzahlDigit = _number->digit_roi->ROI.size();
        }
        else {
            _number->AnzahlDigit = 0;
        }

        _number->analog_roi = NULL;
			
        if (flowAnalog) {
            _number->analog_roi = flowAnalog->FindGENERAL(name_numbers[_num]);
        }

        if (_number->analog_roi) {
            _number->AnzahlAnalog = _number->analog_roi->ROI.size();
        }
        else {
            _number->AnzahlAnalog = 0;
        }

        _number->FlowRateAct = 0; // m3 / min
        _number->TrendRate = 0;
        _number->PreValueOkay = false;
        SetNumberParameterDefaults(_number);

        _number->Value = 0; // last value read out, incl. corrections
        _number->ReturnValue = ""; // corrected return value, possibly with error message
        _number->ReturnRawValue = ""; // raw value (with N & leading 0)    
        _number->PreValue = 0; // last value read out well
        _number->ReturnPreValue = "";
        _number->ErrorMessageText = ""; // Error message for consistency check

        _number->Nachkomma = _number->AnzahlAnalog;

        NUMBERS.push_back(_number);
    }

    for (int i = 0; i < NUMBERS.size(); ++i) {
        ESP_LOGD(TAG, "Number %s, Anz DIG: %d, Anz ANA %d", NUMBERS[i]->name.c_str(), NUMBERS[i]->AnzahlDigit, NUMBERS[i]->AnzahlAnalog);
    }
    return true;
}

string ClassFlowPostProcessing::ShiftDecimal(string in, int _decShift) {
    if (_decShift == 0) {
        return in;
    }

    int _pos_dec_org, _pos_dec_neu;

    _pos_dec_org = findDelimiterPos(in, ".");
	
    if (_pos_dec_org == std::string::npos) {
        _pos_dec_org = in.length();
    }
    else {
        in = in.erase(_pos_dec_org, 1);
    }
    
    _pos_dec_neu = _pos_dec_org + _decShift;

    // comma is before the first digit
    if (_pos_dec_neu <= 0) {
        for (int i = 0; i > _pos_dec_neu; --i) {
            in = in.insert(0, "0");
        }
			
        in = "0." + in;
        return in;
    }

    // Comma should be after string (123 --> 1230)
    if (_pos_dec_neu > in.length()) {
        for (int i = in.length(); i < _pos_dec_neu; ++i) {
            in = in.insert(in.length(), "0");
        }  
        return in;      
    }

    string zw;
    zw = in.substr(0, _pos_dec_neu);
    zw = zw + ".";
    zw = zw + in.substr(_pos_dec_neu, in.length() - _pos_dec_neu);

    return zw;
}

bool ClassFlowPostProcessing::doFlow(string zwtime) {
    if (disabled) return true;
    std::lock_guard<std::mutex> lock(preValueMutex);
    string zwvalue;
    time_t imagetime = flowTakeImage->getTimeImageTaken();
	
    if (imagetime == 0) {
        time(&imagetime);
    }

    struct tm* timeinfo;
    timeinfo = localtime(&imagetime);
    char strftime_buf[64];
    strftime(strftime_buf, sizeof(strftime_buf), "%Y-%m-%dT%H:%M:%S", timeinfo);
    zwtime = std::string(strftime_buf);

    ESP_LOGD(TAG, "Quantity NUMBERS: %d", NUMBERS.size());

    for (int j = 0; j < NUMBERS.size(); ++j) {
        NUMBERS[j]->ReturnRawValue = "";
        NUMBERS[j]->ReturnRateValue = "";
        NUMBERS[j]->ReturnValue = "";
        NUMBERS[j]->ReturnChangeAbsolute = RundeOutput(0.0, NUMBERS[j]->Nachkomma); // always reset change absolute
        NUMBERS[j]->ErrorMessageText = "";
        NUMBERS[j]->Value = -1;

        // calculate time difference
        // double LastValueTimeDifference = difftime(imagetime, NUMBERS[j]->timeStampLastValue);         // in seconds
        double LastPreValueTimeDifference = difftime(imagetime, NUMBERS[j]->timeStampLastPreValue);   // in seconds

        // Update decimal point, as the decimal places can also change when changing from CNNType Auto --> xyz:
        UpdateNachkommaDecimalShift();

        int previous_value = -1;

        if (NUMBERS[j]->analog_roi) {
            NUMBERS[j]->ReturnRawValue = flowAnalog->getReadout(j, NUMBERS[j]->isExtendedResolution);
			
            if (NUMBERS[j]->ReturnRawValue.length() > 0) {
                char zw = NUMBERS[j]->ReturnRawValue[0];

                if (zw >= 48 && zw <=57) {
                    previous_value = zw - 48;
                }
            }
        }
		
        #ifdef SERIAL_DEBUG
            ESP_LOGD(TAG, "After analog->getReadout: ReturnRaw %s", NUMBERS[j]->ReturnRawValue.c_str());
        #endif

        if (NUMBERS[j]->digit_roi && NUMBERS[j]->analog_roi) {
            NUMBERS[j]->ReturnRawValue = "." + NUMBERS[j]->ReturnRawValue;
        }

        if (NUMBERS[j]->digit_roi) {
            if (NUMBERS[j]->analog_roi) {
                NUMBERS[j]->ReturnRawValue = flowDigit->getReadout(j, false, previous_value, NUMBERS[j]->analog_roi->ROI[0]->result_float, NUMBERS[j]->AnalogToDigitTransitionStart, NUMBERS[j]->ContinuousLastDigit, NUMBERS[j]->DigitToDigitTransitionStart) + NUMBERS[j]->ReturnRawValue;
            }
            else {
                NUMBERS[j]->ReturnRawValue = flowDigit->getReadout(j, NUMBERS[j]->isExtendedResolution, previous_value, -1, NUMBERS[j]->AnalogToDigitTransitionStart, false, NUMBERS[j]->DigitToDigitTransitionStart);        // Extended Resolution only if there are no analogue digits
            }
        }
	    
        #ifdef SERIAL_DEBUG
            ESP_LOGD(TAG, "After digit->getReadout: ReturnRaw %s", NUMBERS[j]->ReturnRawValue.c_str());
        #endif
	    
        string rawBeforeShift = NUMBERS[j]->ReturnRawValue;
        NUMBERS[j]->ReturnRawValue = ShiftDecimal(NUMBERS[j]->ReturnRawValue, NUMBERS[j]->DecimalShift);

        #ifdef SERIAL_DEBUG
            ESP_LOGD(TAG, "After ShiftDecimal: ReturnRaw %s", NUMBERS[j]->ReturnRawValue.c_str());
        #endif

        if (NUMBERS[j]->IgnoreLeadingNaN) {
            while ((NUMBERS[j]->ReturnRawValue.length() > 1) && (NUMBERS[j]->ReturnRawValue[0] == 'N')) {
                NUMBERS[j]->ReturnRawValue.erase(0, 1);
            }
        }

        #ifdef SERIAL_DEBUG
            ESP_LOGD(TAG, "After IgnoreLeadingNaN: ReturnRaw %s", NUMBERS[j]->ReturnRawValue.c_str());
        #endif
			
        NUMBERS[j]->ReturnValue = NUMBERS[j]->ReturnRawValue;

        // Analog pointers not used for the value (covered): with a previous value, their digit follows the previous
        // value with the carry of the lower pointers ('N' -> ErsetzteN). Their estimate from the higher pointer is
        // much less precise and is only used as cross-check (and without previous value).
        bool unusedTracked = false;
        string withN;
        bool hasUnused = false;     // ROIs not used for the value: their 'N' is regular, not worth an INFO log line
        for (general *g : {NUMBERS[j]->digit_roi, NUMBERS[j]->analog_roi}) {
            if (g != NULL) {
                for (roi *r : g->ROI) {
                    hasUnused |= r->hidden;
                }
            }
        }
        if (PreValueUse && NUMBERS[j]->PreValueOkay) {
            string tracked = UnusedROIsAsN(NUMBERS[j], rawBeforeShift);
            if (tracked != rawBeforeShift) {
                string shiftedRaw = ShiftDecimal(rawBeforeShift, NUMBERS[j]->DecimalShift);
                tracked = ShiftDecimal(tracked, NUMBERS[j]->DecimalShift);
                size_t stripped = shiftedRaw.length() - NUMBERS[j]->ReturnRawValue.length();   // IgnoreLeadingNaN
                if (stripped < tracked.length()) {
                    NUMBERS[j]->ReturnValue = tracked.substr(stripped);
                    withN = NUMBERS[j]->ReturnValue;
                    unusedTracked = true;
                }
            }
        }

        if (findDelimiterPos(NUMBERS[j]->ReturnValue, "N") != std::string::npos) {
            if (PreValueUse && NUMBERS[j]->PreValueOkay) {
                double tolerance = std::max(2.0, (double)NUMBERS[j]->ChangeRateThreshold) / pow(10, NUMBERS[j]->Nachkomma);
                // Trend: value expected from the rate of the last accepted readings (only if they are recent)
                double minutesSincePre = LastPreValueTimeDifference / 60;
                double expected = NUMBERS[j]->PreValue;
                if (minutesSincePre > 0 && minutesSincePre <= 60) {
                    expected += NUMBERS[j]->TrendRate * minutesSincePre;
                }
                NUMBERS[j]->ReturnValue = ErsetzteN(NUMBERS[j]->ReturnValue, NUMBERS[j]->PreValue, NUMBERS[j]->AllowNegativeRates, tolerance, expected);
                if (unusedTracked) {
                    CheckUnusedROIs(NUMBERS[j], withN, NUMBERS[j]->ReturnRawValue, NUMBERS[j]->ReturnValue);
                }
                LogFile.WriteToFile(hasUnused ? ESP_LOG_DEBUG : ESP_LOG_INFO, TAG, NUMBERS[j]->name + ": unreadable digit interpolated: Raw " + NUMBERS[j]->ReturnRawValue +
                                    " -> " + NUMBERS[j]->ReturnValue + " (previous value " + RundeOutput(NUMBERS[j]->PreValue, NUMBERS[j]->Nachkomma) +
                                    ", expected by trend " + RundeOutput(expected, NUMBERS[j]->Nachkomma) + ")");
            }
            else {
                string _zw = NUMBERS[j]->name + ": Raw: " + NUMBERS[j]->ReturnRawValue + ", Value: " + NUMBERS[j]->ReturnValue + ", Status: " + NUMBERS[j]->ErrorMessageText;
                LogFile.WriteToFile(ESP_LOG_INFO, TAG, _zw);
                NUMBERS[j]->ReturnValue = "";
                NUMBERS[j]->timeStampLastValue = imagetime;
                WriteDataLog(j);
                continue; // there is no number because there is still an N.
            }
        }
			
        #ifdef SERIAL_DEBUG
            ESP_LOGD(TAG, "After findDelimiterPos: ReturnValue %s", NUMBERS[j]->ReturnRawValue.c_str());
        #endif
			
        // Delete leading zeros (unless there is only one 0 left)
        while ((NUMBERS[j]->ReturnValue.length() > 1) && (NUMBERS[j]->ReturnValue[0] == '0')) {
            NUMBERS[j]->ReturnValue.erase(0, 1);
        }
			
        #ifdef SERIAL_DEBUG
            ESP_LOGD(TAG, "After removeLeadingZeros: ReturnValue %s", NUMBERS[j]->ReturnRawValue.c_str());
        #endif
			
        NUMBERS[j]->Value = std::stod(NUMBERS[j]->ReturnValue);
			
        #ifdef SERIAL_DEBUG
            ESP_LOGD(TAG, "After setting the Value: Value %f and as double is %f", NUMBERS[j]->Value, std::stod(NUMBERS[j]->ReturnValue));
        #endif

        if (NUMBERS[j]->checkDigitIncreaseConsistency) {
            if (flowDigit) {
                LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "Before checkDigitConsistency: value=" + std::to_string(NUMBERS[j]->Value));
                NUMBERS[j]->Value = checkDigitConsistency(NUMBERS[j]->Value, NUMBERS[j]->DecimalShift, NUMBERS[j]->analog_roi != NULL, NUMBERS[j]->PreValue);
                LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "After checkDigitConsistency: value=" + std::to_string(NUMBERS[j]->Value));
            }
            else {
        #ifdef SERIAL_DEBUG
                ESP_LOGD(TAG, "checkDigitIncreaseConsistency = true - no digit numbers defined!");
        #endif
                LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "checkDigitIncreaseConsistency = true - no digit numbers defined!");
            }
        }

        #ifdef SERIAL_DEBUG
            ESP_LOGD(TAG, "After checkDigitIncreaseConsistency: Value %f", NUMBERS[j]->Value);
        #endif

        // Transition correction: a pointer or digit standing at a boundary is sometimes read one too low or too high
        // (e.g. 550.70 instead of 550.80 just after the lower pointer passed 0). Before the reading is rejected as
        // "Neg. Rate" or "Rate too high", positions near a boundary are tried with -1/+1 (with carry).
        if (PreValueUse && NUMBERS[j]->PreValueOkay) {
            double minutesSincePre = LastPreValueTimeDifference / 60;
            double expected = NUMBERS[j]->PreValue;
            if (minutesSincePre > 0 && minutesSincePre <= 60) {
                expected += NUMBERS[j]->TrendRate * minutesSincePre;
            }
            CorrectTransition(j, rawBeforeShift, minutesSincePre, expected);
        }

        bool valueGuardRollback = false;
        if (PreValueUse && NUMBERS[j]->PreValueOkay) {
            if ((NUMBERS[j]->Nachkomma > 0) && (NUMBERS[j]->ChangeRateThreshold > 0)) {
                double _difference1 = (NUMBERS[j]->PreValue - (NUMBERS[j]->ChangeRateThreshold / pow(10, NUMBERS[j]->Nachkomma)));
                double _difference2 = (NUMBERS[j]->PreValue + (NUMBERS[j]->ChangeRateThreshold / pow(10, NUMBERS[j]->Nachkomma)));

                if ((NUMBERS[j]->Value >= _difference1) && (NUMBERS[j]->Value <= _difference2)) {
                    NUMBERS[j]->Value = NUMBERS[j]->PreValue;
                    NUMBERS[j]->ReturnValue = std::to_string(NUMBERS[j]->PreValue);
                }
            }

            if ((!NUMBERS[j]->AllowNegativeRates) && (NUMBERS[j]->Value < NUMBERS[j]->PreValue)) {
                LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "handleAllowNegativeRate for device: " + NUMBERS[j]->name);
					
                if ((NUMBERS[j]->Value < NUMBERS[j]->PreValue)) {
                    // more debug if extended resolution is on, see #2447
                    if (NUMBERS[j]->isExtendedResolution) {
                        LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "Neg: value=" + std::to_string(NUMBERS[j]->Value) 
                                                    + ", preValue=" + std::to_string(NUMBERS[j]->PreValue) 
                                                    + ", preToll=" + std::to_string(NUMBERS[j]->PreValue - (2 / pow(10, NUMBERS[j]->Nachkomma))));
                    } 

                    if (NUMBERS[j]->UseValueGuard && NUMBERS[j]->valueGuard.checkNegative(NUMBERS[j]->Value, AllowedDelta(NUMBERS[j], LastPreValueTimeDifference / 60))) {
                        // Value guard: the readings stay consistently below a large step taken over before -> that step was the misreading
                        LogFile.WriteToFile(ESP_LOG_WARN, TAG, NUMBERS[j]->name + ": Value guard: previous value " +
                                            RundeOutput(NUMBERS[j]->PreValue, NUMBERS[j]->Nachkomma) + " was a misreading, corrected to " +
                                            RundeOutput(NUMBERS[j]->Value, NUMBERS[j]->Nachkomma));
                        valueGuardRollback = true;
                        NUMBERS[j]->valueGuard.reset();     // the history contains the misreading
                    }
                }

                if (!valueGuardRollback && (NUMBERS[j]->Value < NUMBERS[j]->PreValue)) {
                    if (ResyncAfterRejects(j, imagetime)) {
                        valueGuardRollback = true;     // many rejected readings that agree: taken over (see ValueGuard.h)
                    }
                    else {
                        NUMBERS[j]->ErrorMessageText = NUMBERS[j]->ErrorMessageText + "Neg. Rate - Read: " + zwvalue + " - Raw: " + NUMBERS[j]->ReturnRawValue + " - Pre: " + RundeOutput(NUMBERS[j]->PreValue, NUMBERS[j]->Nachkomma) + " ";
                        NUMBERS[j]->Value = NUMBERS[j]->PreValue;
                        NUMBERS[j]->ReturnValue = "";
                        NUMBERS[j]->timeStampLastValue = imagetime;

                        string _zw = NUMBERS[j]->name + ": Raw: " + NUMBERS[j]->ReturnRawValue + ", Value: " + NUMBERS[j]->ReturnValue + ", Status: " + NUMBERS[j]->ErrorMessageText +
                                     ", ROIs: " + RoiFloatsText(j);
                        LogFile.WriteToFile(ESP_LOG_WARN, TAG, _zw);
                        WriteDataLog(j);
                        continue;
                    }
                }
            }

            #ifdef SERIAL_DEBUG
                ESP_LOGD(TAG, "After AllowNegativeRates: Value %f", NUMBERS[j]->Value);
            #endif

            // LastValueTimeDifference = LastValueTimeDifference / 60;       // in minutes
            LastPreValueTimeDifference = LastPreValueTimeDifference / 60; // in minutes
            NUMBERS[j]->FlowRateAct = (NUMBERS[j]->Value - NUMBERS[j]->PreValue) / LastPreValueTimeDifference;
            NUMBERS[j]->ReturnRateValue =  to_string(NUMBERS[j]->FlowRateAct);

            if ((NUMBERS[j]->useMaxRateValue) && !valueGuardRollback && (NUMBERS[j]->Value != NUMBERS[j]->PreValue)) {
                double _ratedifference;
					
                if (NUMBERS[j]->MaxRateType == RateChange) {
                    _ratedifference = NUMBERS[j]->FlowRateAct;
                }
                else {
                    // TODO:
                    // Since I don't know if this is desired, I'll comment it out first.
                    // int roundDifference = (int)(round(LastPreValueTimeDifference / LastValueTimeDifference)); // calculate how many rounds have passed since NUMBERS[j]->timeLastPreValue was set
                    // _ratedifference = ((NUMBERS[j]->Value - NUMBERS[j]->PreValue) / ((int)(round(LastPreValueTimeDifference / LastValueTimeDifference)))); // Difference per round, as a safeguard in case a reading error(Neg. Rate - Read: or Rate too high - Read:) occurs in the meantime
                    _ratedifference = (NUMBERS[j]->Value - NUMBERS[j]->PreValue);
                }

                if (abs(_ratedifference) > abs(NUMBERS[j]->MaxRateValue)) {
                    if (ResyncAfterRejects(j, imagetime)) {
                        valueGuardRollback = true;     // many rejected readings that agree: taken over (see ValueGuard.h)
                    }
                    else {
                        NUMBERS[j]->ErrorMessageText = NUMBERS[j]->ErrorMessageText + "Rate too high - Read: " + RundeOutput(NUMBERS[j]->Value, NUMBERS[j]->Nachkomma) + " - Pre: " + RundeOutput(NUMBERS[j]->PreValue, NUMBERS[j]->Nachkomma) + " - Rate: " + RundeOutput(_ratedifference, NUMBERS[j]->Nachkomma);
                        NUMBERS[j]->Value = NUMBERS[j]->PreValue;
                        NUMBERS[j]->ReturnValue = "";
                        NUMBERS[j]->ReturnRateValue = "";
                        NUMBERS[j]->timeStampLastValue = imagetime;

                        string _zw = NUMBERS[j]->name + ": Raw: " + NUMBERS[j]->ReturnRawValue + ", Value: " + NUMBERS[j]->ReturnValue + ", Status: " + NUMBERS[j]->ErrorMessageText +
                                     ", ROIs: " + RoiFloatsText(j);
                        LogFile.WriteToFile(ESP_LOG_WARN, TAG, _zw);
                        WriteDataLog(j);
                        continue;
                    }
                }
            }

        #ifdef SERIAL_DEBUG
           ESP_LOGD(TAG, "After MaxRateCheck: Value %f", NUMBERS[j]->Value);
        #endif

            if (valueGuardRollback) {
                NUMBERS[j]->FlowRateAct = 0;
                NUMBERS[j]->ReturnRateValue = to_string(0.0);
            }
            else if (NUMBERS[j]->UseValueGuard) {
                // Value guard: a step much larger than the recent flow must be confirmed by the following readings
                ValueGuard::Result guard = NUMBERS[j]->valueGuard.checkAccepted(NUMBERS[j]->Value, NUMBERS[j]->PreValue,
                                                                                 AllowedDelta(NUMBERS[j], LastPreValueTimeDifference),
                                                                                 LastPreValueTimeDifference);
                if (guard == ValueGuard::HOLD_NEW || guard == ValueGuard::HOLD_PENDING) {
                    if (ResyncAfterRejects(j, imagetime)) {
                        valueGuardRollback = true;     // many rejected readings that agree: taken over (see ValueGuard.h)
                    }
                    else {
                        NUMBERS[j]->ErrorMessageText = NUMBERS[j]->ErrorMessageText + "Large step held, awaiting confirmation - Read: " +
                                                       RundeOutput(NUMBERS[j]->Value, NUMBERS[j]->Nachkomma) + " - Pre: " +
                                                       RundeOutput(NUMBERS[j]->PreValue, NUMBERS[j]->Nachkomma);
                        NUMBERS[j]->Value = NUMBERS[j]->PreValue;
                        NUMBERS[j]->ReturnValue = "";
                        NUMBERS[j]->ReturnRateValue = "";
                        NUMBERS[j]->timeStampLastValue = imagetime;

                        string _zw = NUMBERS[j]->name + ": Raw: " + NUMBERS[j]->ReturnRawValue + ", Value: " + NUMBERS[j]->ReturnValue + ", Status: " + NUMBERS[j]->ErrorMessageText +
                                     ", ROIs: " + RoiFloatsText(j);
                        LogFile.WriteToFile(ESP_LOG_WARN, TAG, _zw);
                        WriteDataLog(j);
                        continue;
                    }
                }
                if (guard == ValueGuard::ACCEPT_AFTER_CONFIRM) {
                    LogFile.WriteToFile(ESP_LOG_WARN, TAG, NUMBERS[j]->name + ": Value guard: large step confirmed by the following readings: " +
                                        RundeOutput(NUMBERS[j]->PreValue, NUMBERS[j]->Nachkomma) + " -> " + RundeOutput(NUMBERS[j]->Value, NUMBERS[j]->Nachkomma));
                }
                else if (guard == ValueGuard::ACCEPT_OUTLIER_DISCARDED) {
                    LogFile.WriteToFile(ESP_LOG_INFO, TAG, NUMBERS[j]->name + ": Value guard: held large step was a misreading, discarded");
                }
            }
        }
        
        NUMBERS[j]->ReturnChangeAbsolute = RundeOutput(NUMBERS[j]->Value - NUMBERS[j]->PreValue, NUMBERS[j]->Nachkomma);

        // Trend for interpolating unreadable digits: smoothed rate of accepted readings, reset after long gaps
        {
            double minutes = difftime(imagetime, NUMBERS[j]->timeStampLastPreValue) / 60;
            if (NUMBERS[j]->PreValueOkay && minutes > 0 && minutes <= 60) {
                double rate = (NUMBERS[j]->Value - NUMBERS[j]->PreValue) / minutes;
                if (rate < 0 && !NUMBERS[j]->AllowNegativeRates) {
                    rate = 0;
                }
                NUMBERS[j]->TrendRate = 0.5 * NUMBERS[j]->TrendRate + 0.5 * rate;
            }
            else {
                NUMBERS[j]->TrendRate = 0;
            }
            // history of the last 20 accepted readings: robust trend (median slope), replaces the smoothed rate
            NUMBERS[j]->valueGuard.addAccepted((double)imagetime / 60.0, NUMBERS[j]->Value);
            if (NUMBERS[j]->valueGuard.historySize() >= 3) {
                double trend = NUMBERS[j]->valueGuard.trendRate();
                NUMBERS[j]->TrendRate = (trend < 0 && !NUMBERS[j]->AllowNegativeRates) ? 0 : trend;
            }
        }

        NUMBERS[j]->PreValue = NUMBERS[j]->Value;
        NUMBERS[j]->PreValueOkay = true;

        NUMBERS[j]->timeStampLastValue = imagetime;    
        NUMBERS[j]->timeStampLastPreValue = imagetime;

        NUMBERS[j]->ReturnValue = RundeOutput(NUMBERS[j]->Value, NUMBERS[j]->Nachkomma);
        NUMBERS[j]->ReturnPreValue = RundeOutput(NUMBERS[j]->PreValue, NUMBERS[j]->Nachkomma);

        NUMBERS[j]->ErrorMessageText = "no error";
        UpdatePreValueINI = true;

        string _zw = NUMBERS[j]->name + ": Raw: " + NUMBERS[j]->ReturnRawValue + ", Value: " + NUMBERS[j]->ReturnValue + ", Status: " + NUMBERS[j]->ErrorMessageText;
        LogFile.WriteToFile(ESP_LOG_INFO, TAG, _zw);
        WriteDataLog(j);
    }

    for (NumberPost *number : NUMBERS) {
        CheckLeak(number);
    }

    SavePreValue();
    return true;
}

/* A reading was rejected (Neg. Rate, Rate too high, large step held). After <NUMBER>.AcceptAfterRejects rejected
   readings in a row that agree with each other (not falling, not rising faster than the max. rate), the reading is
   taken over anyway: a misread previous value no longer blocks all following readings. */
bool ClassFlowPostProcessing::ResyncAfterRejects(int j, time_t imagetime) {
    NumberPost *n = NUMBERS[j];
    double lowTol = 2 / pow(10, n->Nachkomma);
    double upPerMinute = (n->useMaxRateValue && n->MaxRateType == RateChange) ? fabs((double)n->MaxRateValue) : 0;
    if (!n->valueGuard.noteRejected(n->Value, (double)imagetime / 60.0, lowTol, upPerMinute, n->AcceptAfterRejects)) {
        return false;
    }
    LogFile.WriteToFile(ESP_LOG_WARN, TAG, n->name + ": " + std::to_string(n->AcceptAfterRejects) +
                        " rejected readings in a row agree with each other: " + RundeOutput(n->Value, n->Nachkomma) +
                        " taken over (previous value was " + RundeOutput(n->PreValue, n->Nachkomma) + ")");
    return true;
}

/* Largest increase since the previous value that the max. rate check allows (0 = no max. rate check: value guard inactive) */
double ClassFlowPostProcessing::AllowedDelta(NumberPost *_number, double _minutes) {
    if (!_number->useMaxRateValue) {
        return 0;
    }
    if (_number->MaxRateType == RateChange) {
        return fabs((double)_number->MaxRateValue) * std::max(_minutes, 0.0);
    }
    return fabs((double)_number->MaxRateValue);
}

void ClassFlowPostProcessing::WriteDataLog(int _index) {
    if (!LogFile.GetDataLogToSD()) {
        return;
    }
    
    string analog = "";
    string digit = "";
    string timezw = "";
    char buffer[80];
    struct tm* timeinfo = localtime(&NUMBERS[_index]->timeStampLastValue);
    strftime(buffer, 80, PREVALUE_TIME_FORMAT_OUTPUT, timeinfo);
    timezw = std::string(buffer);
    
    if (flowAnalog) {
        analog = flowAnalog->getReadoutRawString(_index);
    }

    if (flowDigit) {
        digit = flowDigit->getReadoutRawString(_index);
    }
	
    LogFile.WriteToData(timezw, NUMBERS[_index]->name, NUMBERS[_index]->ReturnRawValue, NUMBERS[_index]->ReturnValue, NUMBERS[_index]->ReturnPreValue, 
        NUMBERS[_index]->ReturnRateValue, NUMBERS[_index]->ReturnChangeAbsolute, NUMBERS[_index]->ErrorMessageText, digit, analog);

    ESP_LOGD(TAG, "WriteDataLog: %s, %s, %s, %s, %s", NUMBERS[_index]->ReturnRawValue.c_str(), NUMBERS[_index]->ReturnValue.c_str(), NUMBERS[_index]->ErrorMessageText.c_str(), digit.c_str(), analog.c_str());
}

void ClassFlowPostProcessing::UpdateNachkommaDecimalShift() {
    for (int j = 0; j < NUMBERS.size(); ++j) {
        // There are only digits
        if (NUMBERS[j]->digit_roi && !NUMBERS[j]->analog_roi) {
            // ESP_LOGD(TAG, "Nurdigit");
            NUMBERS[j]->DecimalShift = NUMBERS[j]->DecimalShiftInitial;

            // Extended resolution is on and should also be used for this digit.
            if (NUMBERS[j]->isExtendedResolution && flowDigit->isExtendedResolution()) {
                NUMBERS[j]->DecimalShift = NUMBERS[j]->DecimalShift-1;
            }

            NUMBERS[j]->Nachkomma = -NUMBERS[j]->DecimalShift;
        }

        if (!NUMBERS[j]->digit_roi && NUMBERS[j]->analog_roi) {
            // ESP_LOGD(TAG, "Nur analog");
            NUMBERS[j]->DecimalShift = NUMBERS[j]->DecimalShiftInitial;
		
            if (NUMBERS[j]->isExtendedResolution && flowAnalog->isExtendedResolution()) {
                NUMBERS[j]->DecimalShift = NUMBERS[j]->DecimalShift-1;
            }

            NUMBERS[j]->Nachkomma = -NUMBERS[j]->DecimalShift;
        }

        // digit + analog
        if (NUMBERS[j]->digit_roi && NUMBERS[j]->analog_roi) {
            // ESP_LOGD(TAG, "Nur digit + analog");

            NUMBERS[j]->DecimalShift = NUMBERS[j]->DecimalShiftInitial;
            NUMBERS[j]->Nachkomma = NUMBERS[j]->analog_roi->ROI.size() - NUMBERS[j]->DecimalShift;

            // Extended resolution is on and should also be used for this digit.
            if (NUMBERS[j]->isExtendedResolution && flowAnalog->isExtendedResolution()) {
                NUMBERS[j]->Nachkomma = NUMBERS[j]->Nachkomma+1;
            }
        }

        ESP_LOGD(TAG, "UpdateNachkommaDecShift NUMBER%i: Nachkomma %i, DecShift %i", j, NUMBERS[j]->Nachkomma,NUMBERS[j]->DecimalShift);
    }
}

string ClassFlowPostProcessing::getReadout(int _number) {
    return NUMBERS[_number]->ReturnValue;
}

string ClassFlowPostProcessing::getReadoutParam(bool _rawValue, bool _noerror, int _number) {
    if (_rawValue) {
        return NUMBERS[_number]->ReturnRawValue;
    }

    if (_noerror) {
        return NUMBERS[_number]->ReturnValue;
    }
	
    return NUMBERS[_number]->ReturnValue;
}

/* Float results of the ROIs of a number in the order of the raw value (digits, then pointers).
   -1 = not readable. */
std::vector<float> ClassFlowPostProcessing::RoiFloats(int _number) {
    std::vector<float> result;
    if (NUMBERS[_number]->digit_roi) {
        for (roi *r : NUMBERS[_number]->digit_roi->ROI) {
            result.push_back(r->result_float);
        }
    }
    if (NUMBERS[_number]->analog_roi) {
        for (roi *r : NUMBERS[_number]->analog_roi->ROI) {
            result.push_back(r->result_float);
        }
    }
    return result;
}

string ClassFlowPostProcessing::RoiFloatsText(int _number) {
    string text;
    auto add = [&text](general *g, const char *label) {
        if (!g) {
            return;
        }
        text += (text.empty() ? "" : " | ") + string(label);
        for (roi *r : g->ROI) {
            char buf[40];
            if (r->result_float < 0) {
                snprintf(buf, sizeof(buf), " %.20s=N", r->name.c_str());
            }
            else {
                snprintf(buf, sizeof(buf), " %.20s=%.2f", r->name.c_str(), r->result_float);
            }
            text += buf;
        }
    };
    add(NUMBERS[_number]->digit_roi, "digits");
    add(NUMBERS[_number]->analog_roi, "pointers");
    return text;
}

/* Would the value pass the negative rate and maximum rate checks of doFlow? */
bool ClassFlowPostProcessing::PlausibleValue(int _number, double _value, double _minutes, string *_reason) {
    NumberPost *n = NUMBERS[_number];
    double unit = pow(10, -n->Nachkomma);
    double threshold = (n->Nachkomma > 0 && n->ChangeRateThreshold > 0) ? n->ChangeRateThreshold * unit : 0;

    if (!n->AllowNegativeRates && _value < n->PreValue - threshold - unit / 10) {
        if (_reason) {
            *_reason = "Neg. Rate";
        }
        return false;
    }
    if (n->useMaxRateValue && fabs(_value - n->PreValue) > threshold + unit / 10) {
        double rate = (n->MaxRateType == RateChange) ? (_value - n->PreValue) / _minutes : (_value - n->PreValue);
        if (fabs(rate) > fabs(n->MaxRateValue)) {
            if (_reason) {
                *_reason = "Rate too high";
            }
            return false;
        }
    }
    return true;
}

/* Transition correction (see doFlow). Only positions whose ROI stands near a digit boundary (fraction <= 0.3 or
   >= 0.7; unreadable digits and the extra digit of the extended resolution always) are changed, only one position
   by -1 or +1; the carry to the higher digits follows from the arithmetic. Of the plausible candidates the one
   closest to the value expected by the trend wins. A reading that is off by more (e.g. 5 read as 7) stays rejected.
   Example: previous 550.78, read 550.70 (first pointer 7.9 read as 7 because the second just passed 0) -> 550.80. */
bool ClassFlowPostProcessing::CorrectTransition(int _number, const string &_rawBeforeShift, double _minutes, double _expected) {
    NumberPost *n = NUMBERS[_number];
    string reason;

    if (PlausibleValue(_number, n->Value, _minutes, &reason)) {
        return false;
    }

    // positions of the raw value (without '.'), the last one has the lowest weight
    int rawDigits = 0, rawDecimals = 0;
    bool afterPoint = false;
    for (char c : _rawBeforeShift) {
        if (c == '.') {
            afterPoint = true;
            continue;
        }
        rawDigits++;
        if (afterPoint) {
            rawDecimals++;
        }
    }

    std::vector<float> floats = RoiFloats(_number);
    std::vector<bool> nearBoundary;
    for (float f : floats) {
        float frac = f - floorf(f);
        nearBoundary.push_back(f < 0 || frac <= 0.3f || frac >= 0.7f);
    }
    while ((int)nearBoundary.size() < rawDigits) {
        nearBoundary.push_back(true);   // extended resolution: extra digit of the last ROI
    }
    if ((int)nearBoundary.size() > rawDigits) {
        return false;   // layout unknown, do not guess
    }

    double unit = pow(10, -n->Nachkomma);
    bool found = false;
    double best = 0;
    string bestText;

    for (int r = 0; r < rawDigits; r++) {          // r = position from the right
        if (!nearBoundary[rawDigits - 1 - r]) {
            continue;
        }
        double weight = pow(10, r - rawDecimals + n->DecimalShift);
        if (weight < unit / 2) {
            continue;   // below the displayed resolution
        }
        for (int delta = -1; delta <= 1; delta += 2) {
            double candidate = std::stod(RundeOutput(n->Value + delta * weight, n->Nachkomma));
            if (candidate < 0 || !PlausibleValue(_number, candidate, _minutes)) {
                continue;
            }
            if (!found || fabs(candidate - _expected) < fabs(best - _expected)) {
                found = true;
                best = candidate;
                bestText = "position " + std::to_string(rawDigits - r) + (delta > 0 ? " +1" : " -1");
            }
        }
    }

    if (!found) {
        return false;
    }

    LogFile.WriteToFile(ESP_LOG_INFO, TAG, n->name + ": transition corrected (" + reason + "): Raw " + n->ReturnRawValue +
                        " read " + RundeOutput(n->Value, n->Nachkomma) + " -> " + RundeOutput(best, n->Nachkomma) +
                        " (" + bestText + ", previous value " + RundeOutput(n->PreValue, n->Nachkomma) +
                        ", expected by trend " + RundeOutput(_expected, n->Nachkomma) + ", ROIs: " + RoiFloatsText(_number) + ")");
    n->Value = best;
    n->ReturnValue = RundeOutput(best, n->Nachkomma);
    return true;
}

/* Interpolate unreadable digits ('N') from the readable digits around them, the previous value and the trend.
   Candidates: every digit 0-9 for each 'N' (up to 3) and, because a digit above an unreadable one is read without
   its neighbour (e.g. the drum is half way from 1 to 2 while the 'N' digit rolls from 9 to 0), the digit directly
   above each 'N' also -1/+1. A counter only counts up, so only candidates not below the previous value (minus a small
   tolerance for reading noise) are used; of these the one closest to the value expected by the trend wins
   (previous value + rate of the last readings * elapsed time; without a trend that is the previous value).
   Examples (previous 19.97, trend +0.02 per round):
     read 2N.99 (tens drum already shows 2) -> 19.99, read N0.03 -> 20.03, read 1N.98 -> 19.98.
   With negative rates allowed the candidate closest to the expected value is used.
   More than 3 unreadable digits: the digits of the previous value are copied. */
string ClassFlowPostProcessing::ErsetzteN(string input, double _prevalue, bool _allowNegative, double _tolerance, double _expected) {
    size_t posPunkt = input.find('.');
    int decimals = (posPunkt == std::string::npos) ? 0 : (int)(input.length() - posPunkt - 1);

    std::string digits;
    std::vector<int> posN; // positions in digits, 0 = most significant
    for (char c : input) {
        if (c == '.') {
            continue;
        }
        if (c == 'N') {
            posN.push_back(digits.length());
            digits += '0';
        }
        else if (c >= '0' && c <= '9') {
            digits += c;
        }
        else {
            return input; // unexpected character, keep the value as it is (it will be rejected later)
        }
    }

    if (posN.empty() || digits.empty() || digits.length() > 17) {
        return input;
    }

    int len = digits.length();
    double scale = pow(10, decimals);
    long long prev = llround(_prevalue * scale);
    long long tol = llround(_tolerance * scale);
    long long expected = std::isnan(_expected) ? prev : llround(_expected * scale);
    if (!_allowNegative && expected < prev) {
        expected = prev;
    }
    long long base = std::stoll(digits);
    int n = posN.size();

    auto weightOf = [len](int pos) { return (long long)llround(pow(10, (double)(len - 1 - pos))); };

    std::string output = input;

    if (n > 3) {
        // too many unreadable digits: use the digits of the previous value
        std::string prevDigits = std::to_string(llabs(prev));
        if ((int)prevDigits.length() < len) {
            prevDigits.insert(0, len - prevDigits.length(), '0');
        }
        size_t offset = prevDigits.length() - len;
        int i = 0;
        for (size_t p = 0, d = 0; p < output.length(); p++) {
            if (output[p] == '.') {
                continue;
            }
            if (i < n && (int)d == posN[i]) {
                output[p] = prevDigits[offset + posN[i]];
                i++;
            }
            d++;
        }
        return output;
    }

    // readable digits directly above an 'N' may be off by one
    std::vector<int> posAbove;
    for (int i = 0; i < n; i++) {
        int above = posN[i] - 1;
        if (above >= 0 && std::find(posN.begin(), posN.end(), above) == posN.end() &&
                std::find(posAbove.begin(), posAbove.end(), above) == posAbove.end()) {
            posAbove.push_back(above);
        }
    }
    int m = posAbove.size();

    int combinationsN = (int)llround(pow(10, n));
    int combinationsAbove = (int)llround(pow(3, m));

    bool found = false;
    long long bestValue = 0;
    int bestChanges = 0;

    for (int k = 0; k < combinationsN; k++) {
        long long valueN = base;
        int rest = k;
        for (int i = 0; i < n; i++) {
            valueN += (rest % 10) * weightOf(posN[i]);
            rest /= 10;
        }

        for (int a = 0; a < combinationsAbove; a++) {
            long long value = valueN;
            int changes = 0;    // number of readable digits changed by -1/+1
            int restA = a;
            for (int i = 0; i < m; i++) {
                int delta = (restA % 3) - 1;
                value += delta * weightOf(posAbove[i]);    // carry/borrow is handled by the arithmetic
                changes += (delta != 0);
                restA /= 3;
            }
            if (value < 0) {
                continue;
            }

            bool valid = _allowNegative || value >= prev - tol;
            bool bestValid = found && (_allowNegative || bestValue >= prev - tol);
            bool better;

            if (!found) {
                better = true;
            }
            else if (valid != bestValid) {
                better = valid;
            }
            else if (valid) {
                // closest to the expected value; on a tie the reading with fewer changed digits
                long long d = llabs(value - expected), bestD = llabs(bestValue - expected);
                better = d < bestD || (d == bestD && changes < bestChanges);
            }
            else {
                // all below the previous value: the highest one (the negative rate check rejects it later)
                better = value > bestValue || (value == bestValue && changes < bestChanges);
            }

            if (better) {
                bestValue = value;
                bestChanges = changes;
                found = true;
            }
        }
    }

    // write the chosen value back with the original layout (leading zeros, decimal point)
    std::string bestDigits = std::to_string(bestValue);
    if ((int)bestDigits.length() < len) {
        bestDigits.insert(0, len - bestDigits.length(), '0');
    }
    if ((int)bestDigits.length() > len) {
        return input;   // carry beyond the most significant digit, keep it unreadable
    }

    for (size_t p = 0, d = 0; p < output.length(); p++) {
        if (output[p] == '.') {
            continue;
        }
        output[p] = bestDigits[d];
        d++;
    }

    return output;
}

double ClassFlowPostProcessing::checkDigitConsistency(double input, int _decilamshift, bool _isanalog, double _preValue) {
    // Integer arithmetic: with double the digits were taken from e.g. 123.4 / 0.1 = 1233.99999 -> wrong digit,
    // the same problem the interpolation of unreadable digits had.
    const int D = 6;                                   // fixed decimals for the integer representation
    const long long SCALE = 1000000LL;                 // 10^D
    int pot = _decilamshift;

    // if there are no analogue values, the last one cannot be evaluated
    if (!_isanalog) {
        pot++;
    }

    LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "checkDigitConsistency: pot=" + std::to_string(pot) + ", decimalshift=" + std::to_string(_decilamshift));

    if (input <= 0 || _preValue < 0 || input >= 1e12 || _preValue >= 1e12 || pot - 1 < -D) {
        return input;   // outside the range this check can handle exactly
    }

    long long value = llround(input * SCALE);
    const long long pre = llround(_preValue * SCALE);
    const int pot_max = ((int) log10(input)) + 1;

    auto pow10ll = [](int e) { long long r = 1; while (e-- > 0) r *= 10; return r; };
    auto digitAt = [&](long long v, int p) { return (int)((v / pow10ll(p + D)) % 10); };   // digit at 10^p

    while (pot <= pot_max) {
        const int aktdigit_before = digitAt(value, pot - 1);
        const int olddigit_before = digitAt(pre, pot - 1);
        const int aktdigit = digitAt(value, pot);
        const int olddigit = digitAt(pre, pot);

        const bool no_nulldurchgang = (olddigit_before <= aktdigit_before);

        if (no_nulldurchgang) {
            if (aktdigit != olddigit) {
                value += (long long)(olddigit - aktdigit) * pow10ll(pot + D);    // New Digit is replaced by old Digit
            }
        }
        else {
            // despite zero crossing, digit was not incremented --> add 1
            if (aktdigit == olddigit) {
                value += pow10ll(pot + D);
            }
        }

        LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "checkDigitConsistency: input=" + std::to_string((double)value / SCALE));
        pot++;
    }

    return (double)value / SCALE;
}

string ClassFlowPostProcessing::getReadoutRate(int _number) {
    return std::to_string(NUMBERS[_number]->FlowRateAct);
}

string ClassFlowPostProcessing::getReadoutTimeStamp(int _number) {
   return NUMBERS[_number]->timeStamp; 
}

string ClassFlowPostProcessing::getReadoutError(int _number) {
    return NUMBERS[_number]->ErrorMessageText;
}
