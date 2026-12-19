#pragma once

#ifndef CLASSFLOWDEFINETYPES_H
#define CLASSFLOWDEFINETYPES_H

#include "ClassFlowImage.h"

#include <vector>
#include <stdint.h>
#include "ValueGuard.h"

/**
 * Properties of one ROI
 * FIXME: naming of members could use some refactoring to comply with common C++ coding style guidelines
 */
struct roi {
    int posx, posy, deltax, deltay;
    float result_float;
    int result_klasse;
    bool isReject, CCW;
    bool hidden;    // not used for the value (covered): an analog pointer is calculated from its neighbours, a digit is 'N'
    bool analyze = true;    // evaluated by the neural network (default: not for a covered ROI), e.g. only as leak source
    float estimate = -1;    // analog pointer not used for the value: position calculated from its neighbours (-1 = none)
    string name;
    CImageBasis *image, *image_org;
    // Skip unchanged ROIs: network input of the last real evaluation (PSRAM) and how often its result was reused
    uint8_t *refInput = nullptr;
    int refSize = 0;
    int reuseRounds = 0;
    bool lastValid = false;     // last real evaluation gave a usable result
    bool reuse = false;         // this round: keep the previous result
    // Leak detection (LeakMode = pixel): ROI image of the previous round (PSRAM) and whether it changed since then
    uint8_t *prevInput = nullptr;
    int prevSize = 0;
    bool motionKnown = false;   // a previous image existed, "moved" is valid
    bool moved = false;         // image differs from the previous round
};

/**
 * FIXME: Why is this additional layer needed?
 */
struct general {
    string name;
    std::vector<roi*> ROI;
};

enum t_RateType {
    AbsoluteChange, // ignores the time difference; only the value difference is used comparison with NumberPost.maxRate
    RateChange      // time difference is considered and a normalized rate is used for comparison with NumberPost.maxRate
 };

/**
 * Holds all properties and settings of a sequence. A sequence is a set of digit and/or analog ROIs that are combined to 
 * provide one meter reading (value).
 * FIXME: can be renamed to `Sequence`
 */
struct NumberPost {
    float MaxRateValue;         // maxRate; upper bound for the difference between two consecutive readings; affected by maxRateType;
    bool useMaxRateValue;       // consistencyChecksEnabled; enables consistency checks; uses maxRate and maxRateType
    t_RateType MaxRateType;        // maxRateType; affects how the value of maxRate is used for comparing the current and previous value
    int ChangeRateThreshold;  // threshold parameter for negative rate detection
    bool PreValueOkay;          // previousValueValid; indicates that the reading of the previous round has no errors
    bool AllowNegativeRates;    // allowNegativeRate; defines if the consistency checks allow negative rates between consecutive meter readings.
    bool IgnoreLeadingNaN;
    bool checkDigitIncreaseConsistency; // extendedConsistencyCheck; performs an additional consistency check to avoid wrong readings
    time_t timeStampLastValue;     // Timestamp for the last read value; is used for the log
    time_t timeStampLastPreValue;  // Timestamp for the last PreValue set; is used for useMaxRateValue
    time_t timeStampTimeUTC;    // time of the last valid value, used as timestamp for InfluxDB
    string timeStamp;           // localTimeStr; timestamp of last valid reading formatted as local time
    double FlowRateAct;         // currentRate; ΔValue/min; since usage is not limited to water meters, the physical unit is not known.
    double TrendRate;           // smoothed ΔValue/min of the last accepted readings; predicts the value when a digit is unreadable
    double PreValue;            // lastValidValue; most recent value that could be read w/o any errors
    double Value;               // value; most recent readout; may include corrections
    string ReturnRateValue;     // currentRateStr; current normalized rate; ΔValue/min
    string ReturnChangeAbsolute; // currentChangeStr; absolute difference between current and previous measurement
    string ReturnRawValue;      // rawValueStr; Raw value (with N & leading 0)    
    string ReturnValue;         // valueStr; corrected return value, if necessary with error message
    string ReturnPreValue;      // lastValidValueStr; corrected return value without error message
    string ErrorMessageText;    // errorMessage; Error message for consistency checks
    int AnzahlAnalog;           // numAnalogRoi; number of analog ROIs used in this sequence
    int AnzahlDigit;          // numDigitRoi; number of digit ROIs used in this sequence
    int DecimalShift;           // decimalShift; each increment shifts the decimal separator by one digit; value=value*10^decimalShift; pos. value shifts to the right
    int DecimalShiftInitial;    // decimalShiftInitial; same as decimalShift but is a const to reset decimalShift after calculations
    float DigitToDigitTransitionStart;  // digitToDigitTransitionStartValue; from which value of a digit predecessor (9.x, no zero crossing yet) a current digit at x.0 .. x.3 is reduced by 1
    float AnalogToDigitTransitionStart; // AnalogToDigitTransitionStartValue; FIXME: need a better description; When is the digit > x.1, i.e. when does it start to tilt?
    bool ContinuousLastDigit;   // continuousLastDigit; last digit drum rolls continuously with the first analog pointer (drum = digit + pointer/10)
    int Nachkomma;              // decimalPlaces; usually defined by the number of analog ROIs; affected by DecimalShift

    string DomoticzIdx;         // Domoticz counter Idx
    
    string FieldV1;             // influxdbFieldName_v1; Name of the Field in InfluxDBv1
    string MeasurementV1;       // influxdbMeasurementName_v1; Name of the Measurement in InfluxDBv1

    string FieldV2;             // influxdbFieldName_v2; Name of the Field in InfluxDBv2
    string MeasurementV2;       // influxdbMeasurementName_v2; Name of the Measurement in InfluxDBv2

    bool isExtendedResolution;  // extendResolution; Adds the decimal place of the least significant analog ROI to the value

    // Leak detection: the source ROI moves continuously (no standstill of LeakStillTime) for LeakTime
    bool LeakDetection;         // setting <NUMBER>.LeakDetection
    string LeakSource;          // setting <NUMBER>.LeakSource: ROI "number.roi" or "roi"; "auto" or empty = finest ROI of this number
    bool LeakPixel;             // setting <NUMBER>.LeakMode = pixel: compare the ROI image with the previous round
    float LeakTime;             // setting <NUMBER>.LeakTime in hours
    float LeakStillTime;        // setting <NUMBER>.LeakStillTime in minutes
    float LeakMaxRate;          // setting <NUMBER>.LeakMaxRate: flow (value units / minute) up to which a movement counts as leak flow
    int LeakIgnoreFlow;         // setting <NUMBER>.LeakIgnoreFlow (LeakMode pixel): 1 = star rule without flow check, 0 = with, -1 = auto (no 4th analog ROI)
    bool Leak = false;          // state: leak suspected
    int64_t leakMovingSinceUs = 0;  // state: start of the current movement without standstill (0 = standing still)
    int64_t leakLastMoveUs = 0;     // state: last detected movement
    int64_t leakLastCheckUs = 0;    // state: last evaluation (the standstill must be longer than the round interval)
    int64_t leakLowFlowUs = 0;      // state: time with movement at a small flow (<= LeakMaxRate) since leakMovingSinceUs
    float leakAnchor = -1;          // state: reading at the last detected movement (LeakMode = value)
    string leakSourceName;          // state: ROI used (for log and web UI)
    float unusedOffset = 0;         // state: average difference (digits) between estimate and followed digit of a pointer not used for the value
    bool unusedOffsetWarned = false;    // state: warning about unusedOffset logged
    bool UseValueGuard;         // setting <NUMBER>.ValueGuard: large steps must be confirmed, a taken-over misreading is rolled back
    ValueGuard valueGuard;      // state of the value guard and history of the last 20 accepted readings (trend)
    int AcceptAfterRejects;     // setting <NUMBER>.AcceptAfterRejects: rejected readings in a row that agree, then taken over (0 = off)
    // Leak star ROI (<NUMBER>.LeakStar = x y dx dy): own area of the aligned image only for the leak detection, e.g. the
    // turning star of a water meter. No neural network, no value; its image is compared with the previous round.
    int LeakStarX = 0, LeakStarY = 0, LeakStarDX = 0, LeakStarDY = 0;   // setting, LeakStarDX = 0: no star ROI
    std::vector<uint8_t> leakStarPrev;  // state: star image (scaled down) of the previous round
    int leakStarPrevRect[4] = {0, 0, 0, 0}; // state: star ROI of leakStarPrev (a changed ROI is no movement)
    bool leakStarKnown = false;     // state: leakStarMoved is valid
    bool leakStarMoved = false;     // state: star image differs from the previous round

    general *digit_roi;         // digitRoi; set of digit ROIs for the sequence
    general *analog_roi;        // analogRoi; set of analog ROIs for the sequence

    string name;                // name; Designation for the sequence 
};

#endif
