#pragma once

#ifndef CLASSFFLOWPOSTPROCESSING_H
#define CLASSFFLOWPOSTPROCESSING_H

#include "ClassFlow.h"
#include "ClassFlowTakeImage.h"
#include "ClassFlowCNNGeneral.h"
#include "ClassFlowDefineTypes.h"

#include <string>
#include <cmath>
#include <mutex>

class ClassFlowPostProcessing :
    public ClassFlow
{
protected:
    std::mutex preValueMutex;   // PreValue is set from HTTP/MQTT tasks while the flow task post-processes

    bool UpdatePreValueINI;

    int PreValueAgeStartup; 
    bool ErrorMessage;
	
    ClassFlowCNNGeneral* flowAnalog;
    ClassFlowCNNGeneral* flowDigit;    

    string FilePreValue;

    ClassFlowTakeImage *flowTakeImage;
    ClassFlowAlignment *flowAlignment;

    bool LoadPreValue(void);
    string ShiftDecimal(string in, int _decShift);

    string ErsetzteN(string, double _prevalue, bool _allowNegative = false, double _tolerance = 0, double _expected = NAN);
    double checkDigitConsistency(double input, int _decilamshift, bool _isanalog, double _preValue);
    std::vector<float> RoiFloats(int _number);
    string RoiFloatsText(int _number);
    bool PlausibleValue(int _number, double _value, double _minutes, string *_reason = nullptr);
    bool CorrectTransition(int _number, const string &_rawBeforeShift, double _minutes, double _expected);

    bool InitNUMBERS();
    static void SetNumberParameterDefaults(NumberPost *_number);
    void ParseParameterLines(FILE* pfile, string& aktparamgraph);
	
    void handleDecimalSeparator(string _decsep, string _value);
    void handleMaxRateValue(string _decsep, string _value);
    void handleDecimalExtendedResolution(string _decsep, string _value); 
    void handleMaxRateType(string _decsep, string _value);
    void handleAnalogToDigitTransitionStart(string _decsep, string _value);
    void handleDigitToDigitTransitionStart(string _decsep, string _value);
    void handleAllowNegativeRate(string _decsep, string _value);
    void handleIgnoreLeadingNaN(string _decsep, string _value);
    double AllowedDelta(NumberPost *_number, double _minutes);
    bool ResyncAfterRejects(int j, time_t imagetime);
    void handleContinuousLastDigit(string _decsep, string _value);
    void handleChangeRateThreshold(string _decsep, string _value);
    void handlecheckDigitIncreaseConsistency(std::string _decsep, std::string _value);
    void handleLeakParameter(string _decsep, string _param, string _value);
    roi* LeakSourceROI(NumberPost *_number, bool *_analog);
    void CheckLeak(NumberPost *_number);
    bool LeakIgnoresFlow(NumberPost *_number);
    string UnusedROIsAsN(NumberPost *_number, const string &_raw);
    void CheckUnusedROIs(NumberPost *_number, const string &_withN, const string &_estimated, const string &_tracked);
    void handleLeakStar(string _decsep, const std::vector<string> &_splitted);
    bool LeakUsesStar(NumberPost *_number);
    void CompareLeakStar(NumberPost *_number);

    void WriteDataLog(int _index);

public:
    bool PreValueUse;
    std::vector<NumberPost*> NUMBERS;

    ClassFlowPostProcessing(std::vector<ClassFlow*>* lfc, ClassFlowCNNGeneral *_analog, ClassFlowCNNGeneral *_digit);
    virtual ~ClassFlowPostProcessing();
    bool ReadParameter(FILE* pfile, string& aktparamgraph);
    bool ReloadParameter(FILE* pfile, string& aktparamgraph);
    bool doFlow(string time);
    string getReadout(int _number);
    string getReadoutParam(bool _rawValue, bool _noerror, int _number = 0);
    string getReadoutError(int _number = 0);
    string getReadoutRate(int _number = 0);
    string getReadoutTimeStamp(int _number = 0);
    void SavePreValue();
    string getJsonFromNumber(int i, std::string _lineend);
    string GetPreValue(std::string _number = "");
    bool SetPreValue(double zw, string _numbers, bool _extern = false);

    std::string GetJSON(std::string _lineend = "\n");
    std::string getNumbersName();

    void UpdateNachkommaDecimalShift();

    std::vector<NumberPost*>* GetNumbers(){return &NUMBERS;};
    float getLeakMovingHours(NumberPost *_number);
    float getLeakLowFlowHours(NumberPost *_number);
    void AppendLeakStarRects(std::vector<composite_rect_t> &_rects, int _margin);
    void DrawLeakStar(CImageBasis *_zw);
    string getLeakStarJson();

    string name(){return "ClassFlowPostProcessing";};
};

#endif //CLASSFFLOWPOSTPROCESSING_H
