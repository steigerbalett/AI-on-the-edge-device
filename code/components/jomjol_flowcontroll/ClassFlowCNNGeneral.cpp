#include "ClassFlowCNNGeneral.h"

#include <math.h>
#include <iomanip>
#include <new> 
#include <sys/types.h>
#include <sstream>      // std::stringstream

#include "CTfLiteClass.h"
#include "ClassLogFile.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "RoiChange.h"

#include "../../include/defines.h"
#include "Helper.h"

static const char* TAG = "CNN";

//#ifdef CONFIG_HEAP_TRACING_STANDALONE
#ifdef HEAP_TRACING_CLASS_FLOW_CNN_GENERAL_DO_ALING_AND_CUT
    #include <esp_heap_trace.h>
    #define NUM_RECORDS 300
    static heap_trace_record_t trace_record[NUM_RECORDS]; // This buffer must be in internal RAM
#endif

ClassFlowCNNGeneral::ClassFlowCNNGeneral(ClassFlowAlignment *_flowalign, t_CNNType _cnntype) : ClassFlowImage(NULL, TAG) {
    string cnnmodelfile = "";
    modelxsize = 1;
    modelysize = 1;
    CNNGoodThreshold = 0.0;
    skipUnchanged = true;
    roundsSinceFull = 0;
    ListFlowControll = NULL;
    previousElement = NULL;   
    SaveAllFiles = false; 
    disabled = false;
    isLogImageSelect = false;
    CNNType = AutoDetect;
    CNNType = _cnntype;
    flowpostalignment = _flowalign;
    imagesRetention = 5;
}

ClassFlowCNNGeneral::~ClassFlowCNNGeneral()
{
    for (general* sequence : GENERAL) {
        if (sequence == NULL) continue;
        for (roi* region : sequence->ROI) {
            if (region == NULL) continue;
            heap_caps_free(region->refInput);
            region->refInput = NULL;
            heap_caps_free(region->prevInput);
            region->prevInput = NULL;
            delete region->image;
            region->image = NULL;
            delete region->image_org;
            region->image_org = NULL;
            delete region;
        }
        sequence->ROI.clear();
        delete sequence;
    }
    GENERAL.clear();
}

string ClassFlowCNNGeneral::getReadout(int _analog = 0, bool _extendedResolution, int prev, float _before_narrow_Analog, float AnalogToDigitTransitionStart, bool ContinuousLastDigit, float DigitToDigitTransitionStart) {
    string result = "";    

    if (GENERAL[_analog]->ROI.size() == 0) {
        return result;
    }
    
    LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "getReadout _analog=" + std::to_string(_analog) + ", _extendedResolution=" + std::to_string(_extendedResolution) + ", prev=" + std::to_string(prev));
 
    if (CNNType == Analogue || CNNType == Analogue100) {
        std::vector<roi*> &rois = GENERAL[_analog]->ROI;
        int count = rois.size();

        // Pointers not used for the value (ROI option "hidden", e.g. covered): their position is calculated.
        // The fractional part of the next higher pointer shows where the pointer stands (higher pointer at 3.7 ->
        // about 7). That estimate is coarse (an error of 0.1 of the higher pointer is a whole digit here), so it is
        // snapped to the next lower readable pointer, which gives the exact fraction: 7.0 estimated, lower pointer at 8.6
        // -> 6.86. With a previous value, post-processing does not use the digit of the estimate at all, it follows the
        // previous value (with carry from the lower pointers) and uses the estimate only as cross-check.
        // Without a readable higher pointer the digit is unknown ('N').
        std::vector<float> values(count);
        for (int i = 0; i < count; ++i) {
            rois[i]->estimate = -1;
            values[i] = rois[i]->hidden ? -1 : rois[i]->result_float;
        }
        for (int i = 0; i < count; ++i) {
            if (!rois[i]->hidden) {
                continue;
            }
            float estimate = -1;
            if (i > 0 && values[i - 1] >= 0) {
                float upper = values[i - 1];
                // rounded to 1/100, otherwise float noise turns 2.1 -> 0.99999 into digit 0 instead of 1
                estimate = roundf((upper - floor(upper)) * 1000) / 100;
                if (estimate >= 10) {
                    estimate -= 10;
                }
                if (i + 1 < count && !rois[i + 1]->hidden && rois[i + 1]->result_float >= 0) {
                    float frac = fmodf(rois[i + 1]->result_float, 10) / 10;     // lower pointer 8.6 -> .86
                    int digit = ((int)lroundf(estimate - frac) % 10 + 10) % 10;
                    estimate = digit + frac;
                }
                LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "getReadout: " + GENERAL[_analog]->name + "." + rois[i]->name + " is not used, calculated from " +
                                    rois[i - 1]->name + " (" + std::to_string(upper) + "): " + std::to_string(estimate));
            }
            else {
                LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "getReadout: " + GENERAL[_analog]->name + "." + rois[i]->name + " is not used and has no readable higher pointer -> N");
            }
            rois[i]->estimate = estimate;
            values[i] = estimate;
            if (!rois[i]->analyze) {
                rois[i]->result_float = estimate;   // shown in the web UI
            }
        }

        float number = values[count - 1];

        if (number < 0) {
            prev = -1;
            result = "N";
            if (_extendedResolution) {
                result = result + "N";
            }
        }
        else {
            int result_after_decimal_point = ((int) floor(number * 10) + 10) % 10;
            prev = PointerEvalAnalogNew(number, prev);
            result = std::to_string(prev);

            if (_extendedResolution) {
                result = result + std::to_string(result_after_decimal_point);
            }
        }

        for (int i = count - 2; i >= 0; --i) {
            if (values[i] < 0) {
                prev = -1;
                result = "N" + result;
                continue;
            }
            prev = PointerEvalAnalogNew(values[i], prev);
            result = std::to_string(prev) + result;
        }
        return result;
    }

    if (CNNType == Digit) {
        for (int i = 0; i < GENERAL[_analog]->ROI.size(); ++i) {
            if (!GENERAL[_analog]->ROI[i]->hidden && (GENERAL[_analog]->ROI[i]->result_klasse >= 0) && (GENERAL[_analog]->ROI[i]->result_klasse < 10)) {
                result = result + std::to_string(GENERAL[_analog]->ROI[i]->result_klasse);
            }
            else {
                result = result + "N";
            }
        }
        return result;
    }

    if ((CNNType == DoubleHyprid10) || (CNNType == Digit100)) {
        float number = GENERAL[_analog]->ROI[GENERAL[_analog]->ROI.size() - 1]->result_float;
        if (GENERAL[_analog]->ROI[GENERAL[_analog]->ROI.size() - 1]->hidden) {
            number = -1;    // not used for the value: 'N', post-processing follows the previous value
        }
        // NaN?
        if ((number >= 0) && (number < 10)) {
            // is only set if it is the first digit (no analogue before!)
            if (_extendedResolution) {
                int result_after_decimal_point = ((int) floor(number * 10)) % 10;
                int result_before_decimal_point = ((int) floor(number)) % 10;

                result = std::to_string(result_before_decimal_point) + std::to_string(result_after_decimal_point);
                prev = result_before_decimal_point;
                LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "getReadout(dig100-ext) result_before_decimal_point=" + std::to_string(result_before_decimal_point) + ", result_after_decimal_point=" + std::to_string(result_after_decimal_point) + ", prev=" + std::to_string(prev));
            }
            else {
                if (_before_narrow_Analog >= 0) {
                    prev = PointerEvalHybridNew(GENERAL[_analog]->ROI[GENERAL[_analog]->ROI.size() - 1]->result_float, _before_narrow_Analog, prev, true, AnalogToDigitTransitionStart, ContinuousLastDigit);
                }
                else {
                    prev = PointerEvalHybridNew(GENERAL[_analog]->ROI[GENERAL[_analog]->ROI.size() - 1]->result_float, prev, prev, false, AnalogToDigitTransitionStart, false, DigitToDigitTransitionStart);
                }

                // is necessary because a number greater than 9.994999 returns a 10! (for further details see check in PointerEvalHybridNew)
                if ((prev >= 0) && (prev < 10)) {
                    result = std::to_string(prev);
                    LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "getReadout(dig100)  prev=" + std::to_string(prev));
                }
                else {
                    result = "N";
                }
            }
        }
        else {
            result = "N";
            if (_extendedResolution && (CNNType != Digit)) {
                result = "NN";
            }
        }

        for (int i = GENERAL[_analog]->ROI.size() - 2; i >= 0; --i) {
            if (!GENERAL[_analog]->ROI[i]->hidden && (GENERAL[_analog]->ROI[i]->result_float >= 0) && (GENERAL[_analog]->ROI[i]->result_float < 10)) {
                prev = PointerEvalHybridNew(GENERAL[_analog]->ROI[i]->result_float, GENERAL[_analog]->ROI[i+1]->result_float, prev, false, AnalogToDigitTransitionStart, false, DigitToDigitTransitionStart);
                LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "getReadout#PointerEvalHybridNew()= " + std::to_string(prev));
                result = std::to_string(prev) + result;
                LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "getReadout#result= " + result);
            }
            else {
                prev = -1;
                result = "N" + result;
                LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "getReadout(result_float<0 /'N')  result_float=" + std::to_string(GENERAL[_analog]->ROI[i]->result_float));
            }
        }
        return result;
    }
    return result;
}

/**
 * @brief Determines the number of an ROI in connection with previous ROI results
 * 
 * @param number: is the current ROI as float value from recognition
 * @param number_of_predecessors: is the last (lower) ROI as float from recognition
 * @param eval_predecessors: is the evaluated number. Sometimes a much lower value can change higer values
 *                          example: 9.8, 9.9, 0.1
 *                          0.1 => 0 (eval_predecessors)
 *                          The 0 makes a 9.9 to 0 (eval_predecessors)
 *                          The 0 makes a 9.8 to 0 
 * @param Analog_Predecessors false/true if the last ROI is an analog or digit ROI (default=false)
 *                              runs in special handling because analog is much less precise
 * @param digitAnalogTransitionStart start of the transitionlogic begins on number_of_predecessor (default=9.2)
 * @param ContinuousLastDigit the digit before the analog ROIs rolls continuously with the first pointer (default=false)
 *
 * @return int the determined number of the current ROI
 */
int ClassFlowCNNGeneral::PointerEvalHybridNew(float number, float number_of_predecessors, int eval_predecessors, bool Analog_Predecessors, float digitAnalogTransitionStart, bool ContinuousLastDigit, float digitDigitTransitionStart) {
    int result;
    int result_after_decimal_point = ((int) floor(number * 10)) % 10;
    int result_before_decimal_point = ((int) floor(number) + 10) % 10;

    if (eval_predecessors < 0) {   
        // on first digit is no spezial logic for transition needed
        // we use the recognition as given. The result is the int value of the recognition
        // add precisition of 2 digits and round before trunc
        // a number greater than 9.994999 is returned as 10, this leads to an error during the decimal shift because the NUMBERS[j]->ReturnRawValue is one digit longer.
        // To avoid this, an additional test must be carried out, see "if ((CNNType == DoubleHyprid10) || (CNNType == Digit100))" check in getReadout()
        // Another alternative would be "result = (int) ((int) trunc(round((number+10 % 10)*1000))) / 1000;", which could, however, lead to other errors?
        result = (int) ((int) trunc(round((number+10 % 10)*100)) )  / 100;

        LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "PointerEvalHybridNew - No predecessor - Result = " + std::to_string(result) +
                                                    " number: " + std::to_string(number) + " number_of_predecessors = " + std::to_string(number_of_predecessors)+ " eval_predecessors = " + std::to_string(eval_predecessors) + " Digit_Uncertainty = " +  std::to_string(Digit_Uncertainty));
        return result;
    }

    if (Analog_Predecessors) {
        result = PointerEvalAnalogToDigitNew(number, number_of_predecessors, eval_predecessors, digitAnalogTransitionStart, ContinuousLastDigit);
        LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "PointerEvalHybridNew - Analog predecessor, evaluation over PointerEvalAnalogNew = " + std::to_string(result) +
                                                    " number: " + std::to_string(number) + " number_of_predecessors = " + std::to_string(number_of_predecessors)+ " eval_predecessors = " + std::to_string(eval_predecessors) + " Digit_Uncertainty = " +  std::to_string(Digit_Uncertainty));
        return result;
    }

    if ((number_of_predecessors >= Digit_Transition_Area_Predecessor ) && (number_of_predecessors <= (10.0 - Digit_Transition_Area_Predecessor))) {
        // no digit change, because predecessor is far enough away (0+/-DigitTransitionRangePredecessor) --> number is rounded
        // Band around the digit --> Round off, as digit reaches inaccuracy in the frame
        if ((result_after_decimal_point <= DigitBand) || (result_after_decimal_point >= (10-DigitBand))) {
            result = ((int) round(number) + 10) % 10;
        }
        else {
            result = ((int) trunc(number) + 10) % 10;
        }

        LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "PointerEvalHybridNew - NO analogue predecessor, no change of digits, as pre-decimal point far enough away = " + std::to_string(result) +
                                                    " number: " + std::to_string(number) + " number_of_predecessors = " + std::to_string(number_of_predecessors)+ " eval_predecessors = " + std::to_string(eval_predecessors) + " Digit_Uncertainty = " +  std::to_string(Digit_Uncertainty));
        return result;
    }  

    // Zero crossing at the predecessor has taken place (! evaluation via Prev_value and not number!) --> round up here (2.8 --> 3, but also 3.1 --> 3)
    if (eval_predecessors <= 1) {
        // We simply assume that the current digit after the zero crossing of the predecessor
        // has passed through at least half (x.5)
        if (result_after_decimal_point > 5) {
            // The current digit does not yet have a zero crossing, but the predecessor does..
            result =  (result_before_decimal_point + 1) % 10;
        }
        else {
            // Act. digit and predecessor have zero crossing
            result =  result_before_decimal_point % 10;
        }
        LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "PointerEvalHybridNew - NO analogue predecessor, zero crossing has taken placen = " + std::to_string(result) +
                                                    " number: " + std::to_string(number) + " number_of_predecessors = " + std::to_string(number_of_predecessors)+ " eval_predecessors = " + std::to_string(eval_predecessors) + " Digit_Uncertainty = " +  std::to_string(Digit_Uncertainty));
        return result;
    }

    // remains only >= 9.x --> no zero crossing yet --> 2.8 --> 2, 
    // and from 9.7(DigitTransitionRangeLead) 3.1 --> 2
    // The 9.7 is configurable per number (DigitToDigitTransitionStart, upstream PR #4190): 10.0 disables the
    // reduction for meters whose higher digit turns early and slowly together with the lower one.
    // everything >=x.4 can be considered as current number in transition. With 9.x predecessor the current
    // number can still be x.6 - x.7. 
    // Preceding (else - branch) does not already happen from 9.
    if (digitDigitTransitionStart>=number_of_predecessors || result_after_decimal_point >= 4) {
        // The current digit, like the previous digit, does not yet have a zero crossing. 
        result =  result_before_decimal_point % 10;
    }
    else {
        // current digit precedes the smaller digit (9.x). So already >=x.0 while the previous digit has not yet
        // has no zero crossing. Therefore, it is reduced by 1.
        result =  (result_before_decimal_point - 1 + 10) % 10;
    }

    LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "PointerEvalHybridNew - O analogue predecessor, >= 9.5 --> no zero crossing yet = " + std::to_string(result) +
                                                " number: " + std::to_string(number) + " number_of_predecessors = " + std::to_string(number_of_predecessors)+ " eval_predecessors = " + std::to_string(eval_predecessors) + " Digit_Uncertainty = " +  std::to_string(Digit_Uncertainty) + " result_after_decimal_point = " + std::to_string(result_after_decimal_point) + " digitDigitTransitionStart = " + std::to_string(digitDigitTransitionStart));
    return result;
}

int ClassFlowCNNGeneral::PointerEvalAnalogToDigitNew(float number, float numeral_preceder,  int eval_predecessors, float AnalogToDigitTransitionStart, bool ContinuousLastDigit) {
    int result;
    int result_after_decimal_point = ((int) floor(number * 10)) % 10;
    int result_before_decimal_point = ((int) floor(number) + 10) % 10;
    bool roundedUp = false;

    // Drum geared continuously to the first analog pointer: its position is digit + pointer/10
    // (e.g. 7.6 at pointer 6), so there is no step to detect. Remove the pointer's share and round;
    // this tolerates +/-0.5 of combined reading error and wraps 9 <-> 0 in both directions.
    // AnalogToDigitTransitionStart is not used in this mode.
    if (ContinuousLastDigit) {
        float pointer = numeral_preceder;

        // Near 0 the pointer reading can be on the wrong side (e.g. 9.8 although the next pointer shows
        // it has passed 0). The analog evaluation already resolved this (eval_predecessors), so move the
        // reading to that side: 9.8 evaluated as 0 -> -0.2, 0.1 evaluated as 9 -> 10.1.
        if (eval_predecessors >= 0) {
            int pointer_before_decimal_point = (int) floor(pointer);

            if (pointer_before_decimal_point - eval_predecessors >= 5) {
                pointer -= 10;
            }
            else if (eval_predecessors - pointer_before_decimal_point >= 5) {
                pointer += 10;
            }
        }

        result = ((int) round(number - pointer / 10.0) + 10) % 10;
        LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "PointerEvalAnalogToDigitNew - Continuous last digit - Result = " + std::to_string(result) +
                                                    " number: " + std::to_string(number) + " numeral_preceder = " + std::to_string(numeral_preceder) +
                                                    " eval_predecessors = " + std::to_string(eval_predecessors));
        return result;
    }

    // Within the digit inequalities 
    if ((result_after_decimal_point >= (10-Digit_Uncertainty * 10))     // Band around the digit --> Round off, as digit reaches inaccuracy in the frame
        || (eval_predecessors <= 4 && result_after_decimal_point>=6))  {   // or digit runs after (analogue =0..4, digit >=6)
        result = (int) (round(number) + 10) % 10;
        roundedUp = true;
        // before/ after decimal point, because we adjust the number based on the uncertainty.
        result_after_decimal_point = ((int) floor(result * 10)) % 10;
        result_before_decimal_point = ((int) floor(result) + 10) % 10;
        LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "PointerEvalAnalogToDigitNew - Digit Uncertainty - Result = " + std::to_string(result) +
                                                    " number: " + std::to_string(number) + " numeral_preceder: " + std::to_string(numeral_preceder) +
                                                    " erg before comma: " + std::to_string(result_before_decimal_point) + 
                                                    " erg after comma: " + std::to_string(result_after_decimal_point));
    } 
    else {
        result = (int) ((int) trunc(number) + 10) % 10;
        LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "PointerEvalAnalogToDigitNew - NO digit Uncertainty - Result = " + std::to_string(result) +
                                                    " number: " + std::to_string(number) + " numeral_preceder = " + std::to_string(numeral_preceder));
    }

    // No zero crossing has taken place.
    // Only eval_predecessors used because numeral_preceder could be wrong here.
    // numeral_preceder<=0.1 & eval_predecessors=9 corresponds to analogue was reset because of previous analogue that are not yet at 0.
    if ((eval_predecessors>=6 && (numeral_preceder>AnalogToDigitTransitionStart || numeral_preceder<=0.2) && roundedUp)) {
        result =  ((result_before_decimal_point+10) - 1) % 10;
        LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "PointerEvalAnalogToDigitNew - Nulldurchgang noch nicht stattgefunden = " + std::to_string(result) +
                                    " number: " + std::to_string(number) + 
                                    " numeral_preceder = " + std::to_string(numeral_preceder) + 
                                    " eerg after comma = " +  std::to_string(result_after_decimal_point));
    }

    return result;
}

int ClassFlowCNNGeneral::PointerEvalAnalogNew(float number, int numeral_preceder) {
    float number_min, number_max;
    int result;

    if (numeral_preceder == -1) {
        result = (int) floor(number);
        LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "PointerEvalAnalogNew - No predecessor - Result = " + std::to_string(result) +
                                                    " number: " + std::to_string(number) + " numeral_preceder = " + std::to_string(numeral_preceder) + " Analog_error = " +  std::to_string(Analog_error));
        return result;
    }

    number_min = number - Analog_error / 10.0;
    number_max = number + Analog_error / 10.0;

    if ((int) floor(number_max) - (int) floor(number_min) != 0) {
        if (numeral_preceder <= Analog_error) {
            result = ((int) floor(number_max) + 10) % 10;
            LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "PointerEvalAnalogNew - number ambiguous, correction upwards - result = " + std::to_string(result) +
                                                        " number: " + std::to_string(number) + " numeral_preceder = " + std::to_string(numeral_preceder) + " Analog_error = " +  std::to_string(Analog_error));
            return result;
        }
        if (numeral_preceder >= 10 - Analog_error) {
            result = ((int) floor(number_min) + 10) % 10;
            LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "PointerEvalAnalogNew - number ambiguous, downward correction - result = " + std::to_string(result) +
                                                        " number: " + std::to_string(number) + " numeral_preceder = " + std::to_string(numeral_preceder) + " Analog_error = " +  std::to_string(Analog_error));
            return result;
        }
    }
    
    result = ((int) floor(number) + 10) % 10;
    LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "PointerEvalAnalogNew - number unambiguous, no correction necessary - result = " + std::to_string(result) +
                                                " number: " + std::to_string(number) + " numeral_preceder = " + std::to_string(numeral_preceder) + " Analog_error = " +  std::to_string(Analog_error));

    return result;
}

bool ClassFlowCNNGeneral::ReadParameter(FILE* pfile, string& aktparamgraph) {
    std::vector<string> splitted;

    aktparamgraph = trim(aktparamgraph);

    if (aktparamgraph.size() == 0) {
        if (!this->GetNextParagraph(pfile, aktparamgraph)) {
            return false;
        }
    }

    if ((toUpper(aktparamgraph) != "[ANALOG]") && (toUpper(aktparamgraph) != ";[ANALOG]") 
        && (toUpper(aktparamgraph) != "[DIGIT]") && (toUpper(aktparamgraph) != ";[DIGIT]")
        && (toUpper(aktparamgraph) != "[DIGITS]") && (toUpper(aktparamgraph) != ";[DIGITS]")) {      
        // Paragraph passt nicht
        return false;
    }

    if (aktparamgraph[0] == ';') {
        disabled = true;
        while (getNextLine(pfile, &aktparamgraph) && !isNewParagraph(aktparamgraph));
        ESP_LOGD(TAG, "[Analog/Digit] is disabled!");
        return true;
    }

    while (this->getNextLine(pfile, &aktparamgraph) && !this->isNewParagraph(aktparamgraph)) {
        splitted = ZerlegeZeile(aktparamgraph);
        if ((toUpper(splitted[0]) == "ROIIMAGESLOCATION") && (splitted.size() > 1)) {
            this->imagesLocation = "/sdcard" + splitted[1];
            this->isLogImage = true;
        }
        
        if ((toUpper(splitted[0]) == "LOGIMAGESELECT") && (splitted.size() > 1)) {
            LogImageSelect = splitted[1];
            isLogImageSelect = true;            
        }

        if ((toUpper(splitted[0]) == "ROIIMAGESRETENTION") && (splitted.size() > 1)) {
            if (isStringNumeric(splitted[1])) {
                this->imagesRetention = std::stoi(splitted[1]);
            }
        }

        if ((toUpper(splitted[0]) == "MODEL") && (splitted.size() > 1)) {
            this->cnnmodelfile = splitted[1];
        }
        
        if ((toUpper(splitted[0]) == "SKIPUNCHANGEDROIS") && (splitted.size() > 1)) {
            skipUnchanged = alphanumericToBoolean(splitted[1]);
        }


        if ((toUpper(splitted[0]) == "CNNGOODTHRESHOLD") && (splitted.size() > 1)) {
            if (isStringNumeric(splitted[1])) {
                CNNGoodThreshold = std::stof(splitted[1]);
            }
        }
        
        if (splitted.size() >= 5) {
            general* _analog = GetGENERAL(splitted[0], true);
            if (_analog == NULL || _analog->ROI.empty()) {
                LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Unable to create ROI " + splitted[0]);
                disabled = true;
                return false;
            }
            roi* neuroi = _analog->ROI[_analog->ROI.size()-1];
            neuroi->posx = std::stoi(splitted[1]);
            neuroi->posy = std::stoi(splitted[2]);
            neuroi->deltax = std::stoi(splitted[3]);
            neuroi->deltay = std::stoi(splitted[4]);
            neuroi->CCW = false;
            
            if (splitted.size() >= 6) {
                neuroi->CCW = toUpper(splitted[5]) == "TRUE";
            }

            // 7th field: not used for the value (covered), 8th field: evaluated by the network (default: if used)
            neuroi->hidden = false;
            if (splitted.size() >= 7) {
                neuroi->hidden = toUpper(splitted[6]) == "TRUE";
            }
            neuroi->analyze = !neuroi->hidden;
            if (splitted.size() >= 8) {
                neuroi->analyze = toUpper(splitted[7]) == "TRUE";
            }
            
            neuroi->result_float = -1;
            neuroi->image = NULL;
            neuroi->image_org = NULL;
        }

        if ((toUpper(splitted[0]) == "SAVEALLFILES") && (splitted.size() > 1)) {
            SaveAllFiles = alphanumericToBoolean(splitted[1]);
        }
    }

    if (!getNetworkParameter()) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "An error occured on setting up the Network -> Disabling it!");
        disabled = true; // An error occured, disable this CNN!
        return false;
    }

    for (int _ana = 0; _ana < GENERAL.size(); ++_ana) {
        for (int i = 0; i < GENERAL[_ana]->ROI.size(); ++i) {
            GENERAL[_ana]->ROI[i]->image = new (std::nothrow) CImageBasis("ROI " + GENERAL[_ana]->ROI[i]->name,
                    modelxsize, modelysize, modelchannel);
            GENERAL[_ana]->ROI[i]->image_org = new (std::nothrow) CImageBasis("ROI " + GENERAL[_ana]->ROI[i]->name + " original",
                    GENERAL[_ana]->ROI[i]->deltax, GENERAL[_ana]->ROI[i]->deltay, 3);
            if (GENERAL[_ana]->ROI[i]->image == NULL || GENERAL[_ana]->ROI[i]->image_org == NULL ||
                !GENERAL[_ana]->ROI[i]->image->ImageOkay() || !GENERAL[_ana]->ROI[i]->image_org->ImageOkay()) {
                LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Unable to allocate ROI image buffers for " + GENERAL[_ana]->ROI[i]->name);
                delete GENERAL[_ana]->ROI[i]->image;
                GENERAL[_ana]->ROI[i]->image = NULL;
                delete GENERAL[_ana]->ROI[i]->image_org;
                GENERAL[_ana]->ROI[i]->image_org = NULL;
                disabled = true;
                return false;
            }
        }
    }

    return true;
}

general* ClassFlowCNNGeneral::FindGENERAL(string _name_number) {
    for (int i = 0; i < GENERAL.size(); ++i) {
        if (GENERAL[i]->name == _name_number) {
            return GENERAL[i];
        }
    }
    
    return NULL;
}

general* ClassFlowCNNGeneral::GetGENERAL(string _name, bool _create = true) {
    string _analog, _roi;
    int _pospunkt = _name.find_first_of(".");

    if (_pospunkt > -1) {
        _analog = _name.substr(0, _pospunkt);
        _roi = _name.substr(_pospunkt+1, _name.length() - _pospunkt - 1);
    }
    else {
        _analog = "default";
        _roi = _name;
    }

    general *_ret = NULL;

    for (int i = 0; i < GENERAL.size(); ++i) {
        if (GENERAL[i]->name == _analog) {
            _ret = GENERAL[i];
        }
    }

    // not found and should not be created
    if (!_create) {        
        return _ret;
    }

    if (_ret == NULL) {
        _ret = new (std::nothrow) general;
        if (_ret == NULL) {
            LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Unable to allocate GENERAL sequence");
            return NULL;
        }
        _ret->name = _analog;
        GENERAL.push_back(_ret);
    }

    roi* neuroi = new (std::nothrow) roi;
    if (neuroi == NULL) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Unable to allocate ROI descriptor");
        return NULL;
    }
    neuroi->image = NULL;
    neuroi->image_org = NULL;
    neuroi->result_float = -1;
    neuroi->result_klasse = -1;
    neuroi->isReject = true;
    neuroi->CCW = false;
    neuroi->hidden = false;
    neuroi->analyze = true;
    neuroi->estimate = -1;
    neuroi->name = _roi;
    _ret->ROI.push_back(neuroi);

    ESP_LOGD(TAG, "GetGENERAL - GENERAL %s - roi %s - CCW: %d", _analog.c_str(), _roi.c_str(), neuroi->CCW);

    return _ret;
}

string ClassFlowCNNGeneral::getHTMLSingleStep(string host) {
    string result, zw;
    std::vector<HTMLInfo*> htmlinfo;

    result = "<p>Found ROIs: </p> <p><img src=\"" + host + "/img_tmp/alg_roi.jpg\"></p>\n";
    result = result + "Analog Pointers: <p> ";

    htmlinfo = GetHTMLInfo();
    
    for (int i = 0; i < htmlinfo.size(); ++i) {
        std::stringstream stream;
        stream << std::fixed << std::setprecision(1) << htmlinfo[i]->val;
        zw = stream.str();

        result = result + "<img src=\"" + host + "/img_tmp/" +  htmlinfo[i]->filename + "\"> " + zw;
        delete htmlinfo[i];
    }
    
    htmlinfo.clear();         

    return result;
}

bool ClassFlowCNNGeneral::doFlow(string time) {
#ifdef HEAP_TRACING_CLASS_FLOW_CNN_GENERAL_DO_ALING_AND_CUT
    //register a buffer to record the memory trace
    ESP_ERROR_CHECK( heap_trace_init_standalone(trace_record, NUM_RECORDS) );
    // start tracing
    ESP_ERROR_CHECK( heap_trace_start(HEAP_TRACE_LEAKS) );
#endif

    if (disabled) {
      return true;
    }

    int64_t startUs = esp_timer_get_time();
    timeLoadUs = timeAllocUs = timeInvokeUs = 0;
    invokeCount = 0;
    roisReused = 0;
    roiDiffs = "";
    timingDetail = "";

    if (!doAlignAndCut(time)){
        return false;
    }
    int64_t cutUs = esp_timer_get_time() - startUs;

    LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "doFlow after alignment");

    doNeuralNetwork(time);

    {
        int64_t totalUs = esp_timer_get_time() - startUs;
        int64_t restUs = totalUs - cutUs - timeLoadUs - timeAllocUs - timeInvokeUs;
        std::string model = cnnmodelfile.substr(cnnmodelfile.find_last_of('/') + 1);
        timingDetail = model + ": cut " + std::to_string(cutUs / 1000) + ", load " + std::to_string(timeLoadUs / 1000) +
                       ", allocate " + std::to_string(timeAllocUs / 1000) + ", " + std::to_string(invokeCount) + " ROIs " +
                       std::to_string(timeInvokeUs / 1000) + (invokeCount > 0 ? " (" + std::to_string(timeInvokeUs / 1000 / invokeCount) + "/ROI)" : "") +
                       ", rest " + std::to_string(restUs / 1000);
        if (skipUnchanged) {
            timingDetail += ", reused " + std::to_string(roisReused) + " (deviation " + roiDiffs + ")";
        }
    }

    RemoveOldLogs();

#ifdef HEAP_TRACING_CLASS_FLOW_CNN_GENERAL_DO_ALING_AND_CUT
    ESP_ERROR_CHECK( heap_trace_stop() );
    heap_trace_dump(); 
#endif   

    return true;
}

bool ClassFlowCNNGeneral::doAlignAndCut(string time) {
    if (disabled) {
        return true;
    }

    if (flowpostalignment == NULL) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Alignment flow is unavailable");
        return false;
    }
    CAlignAndCutImage *caic = flowpostalignment->GetAlignAndCutImage();
    if (caic == NULL) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Aligned source image is unavailable");
        return false;
    }

    for (int _ana = 0; _ana < GENERAL.size(); ++_ana) {
        for (int i = 0; i < GENERAL[_ana]->ROI.size(); ++i) {
            roi *region = GENERAL[_ana]->ROI[i];
            if (region == NULL || region->image_org == NULL || region->image == NULL) {
                LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "ROI image buffers are unavailable");
                return false;
            }
            ESP_LOGD(TAG, "General %d - Align&Cut", i);

            if (!caic->CutAndSave(region->posx, region->posy, region->deltax, region->deltay, region->image_org)) {
                LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "ROI crop failed");
                return false;
            }
            if (SaveAllFiles) {
                if (GENERAL[_ana]->name == "default") {
                    region->image_org->SaveToFile(FormatFileName("/sdcard/img_tmp/" + region->name + ".jpg"));
                } else {
                    region->image_org->SaveToFile(FormatFileName("/sdcard/img_tmp/" + GENERAL[_ana]->name + "_" + region->name + ".jpg"));
                }
            }

            if (!region->image_org->Resize(modelxsize, modelysize, region->image)) {
                LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "ROI resize failed");
                return false;
            }
            if (SaveAllFiles) {
                if (GENERAL[_ana]->name == "default") {
                    region->image->SaveToFile(FormatFileName("/sdcard/img_tmp/" + region->name + ".jpg"));
                } else {
                    region->image->SaveToFile(FormatFileName("/sdcard/img_tmp/" + GENERAL[_ana]->name + "_" + region->name + ".jpg"));
                }
            }
        }
    }
    return true;
} 

void ClassFlowCNNGeneral::AppendROIRects(std::vector<composite_rect_t> &_rects, int _margin)
{
    for (int _ana = 0; _ana < (int)GENERAL.size(); ++_ana) {
        for (int i = 0; i < (int)GENERAL[_ana]->ROI.size(); ++i) {
            const roi *r = GENERAL[_ana]->ROI[i];
            _rects.push_back({r->posx - _margin, r->posy - _margin,
                              r->posx + r->deltax + _margin, r->posy + r->deltay + _margin});
        }
    }
}

void ClassFlowCNNGeneral::DrawROI(CImageBasis *_zw) {
    if (_zw == NULL || !_zw->ImageOkay()) return;
    { 
        if (CNNType == Analogue || CNNType == Analogue100) {
            int r = 0;
            int g = 255;
            int b = 0;

            for (int _ana = 0; _ana < GENERAL.size(); ++_ana) {
                for (int i = 0; i < GENERAL[_ana]->ROI.size(); ++i) {
                    _zw->drawRect(GENERAL[_ana]->ROI[i]->posx, GENERAL[_ana]->ROI[i]->posy, GENERAL[_ana]->ROI[i]->deltax, GENERAL[_ana]->ROI[i]->deltay, r, g, b, 1);
                    _zw->drawEllipse( (int) (GENERAL[_ana]->ROI[i]->posx + GENERAL[_ana]->ROI[i]->deltax/2), (int)  (GENERAL[_ana]->ROI[i]->posy + GENERAL[_ana]->ROI[i]->deltay/2), (int) (GENERAL[_ana]->ROI[i]->deltax/2), (int) (GENERAL[_ana]->ROI[i]->deltay/2), r, g, b, 2);
                    _zw->drawLine((int) (GENERAL[_ana]->ROI[i]->posx + GENERAL[_ana]->ROI[i]->deltax/2), (int) GENERAL[_ana]->ROI[i]->posy, (int) (GENERAL[_ana]->ROI[i]->posx + GENERAL[_ana]->ROI[i]->deltax/2), (int) (GENERAL[_ana]->ROI[i]->posy + GENERAL[_ana]->ROI[i]->deltay), r, g, b, 2);
                    _zw->drawLine((int) GENERAL[_ana]->ROI[i]->posx, (int) (GENERAL[_ana]->ROI[i]->posy + GENERAL[_ana]->ROI[i]->deltay/2), (int) GENERAL[_ana]->ROI[i]->posx + GENERAL[_ana]->ROI[i]->deltax, (int) (GENERAL[_ana]->ROI[i]->posy + GENERAL[_ana]->ROI[i]->deltay/2), r, g, b, 2);
                }
            }
        }
        else {
            for (int _dig = 0; _dig < GENERAL.size(); ++_dig) {
                for (int i = 0; i < GENERAL[_dig]->ROI.size(); ++i) {
                    _zw->drawRect(GENERAL[_dig]->ROI[i]->posx, GENERAL[_dig]->ROI[i]->posy, GENERAL[_dig]->ROI[i]->deltax, GENERAL[_dig]->ROI[i]->deltay, 0, 0, (255 - _dig*100), 2);
                }
            }
        }
    }
} 

bool ClassFlowCNNGeneral::getNetworkParameter() {
    if (disabled) {
        return true;
    }

    CTfLiteClass *tflite = new (std::nothrow) CTfLiteClass;
    if (tflite == NULL) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Unable to allocate CTfLiteClass object");
        LogFile.WriteHeapInfo("CTfLiteClass object allocation");
        return false;
    }  
    string zwcnn = "/sdcard" + cnnmodelfile;
    zwcnn = FormatFileName(zwcnn);
    ESP_LOGD(TAG, "%s", zwcnn.c_str());
    
    if (!tflite->LoadModel(zwcnn)) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Can't load tflite model " + cnnmodelfile + " -> Init aborted!");
        LogFile.WriteHeapInfo("getNetworkParameter-LoadModel");
        delete tflite;
        return false;
    } 

    if (!tflite->MakeAllocate()) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Can't allocate tflite model -> Init aborted!");
        LogFile.WriteHeapInfo("getNetworkParameter-MakeAllocate");
        delete tflite;
        return false;
    }

    if (CNNType == AutoDetect) {
        tflite->GetInputDimension(false);
        modelxsize = tflite->ReadInputDimenstion(0);
        modelysize = tflite->ReadInputDimenstion(1);
        modelchannel = tflite->ReadInputDimenstion(2);

        int _anzoutputdimensions = tflite->GetAnzOutPut();
        switch (_anzoutputdimensions) {
            case 2:
                CNNType = Analogue;
                ESP_LOGD(TAG, "TFlite-Type set to Analogue");
                break;
            case 10:
                CNNType = DoubleHyprid10;
                ESP_LOGD(TAG, "TFlite-Type set to DoubleHyprid10");
                break;
            case 11:
                CNNType = Digit;
                ESP_LOGD(TAG, "TFlite-Type set to Digit");
                break;
/*            case 20:
                CNNType = DigitHyprid10;
                ESP_LOGD(TAG, "TFlite-Type set to DigitHyprid10");
                break;
*/
//            case 22:
//                CNNType = DigitHyprid;
//                ESP_LOGD(TAG, "TFlite-Type set to DigitHyprid");
//                break;
             case 100:
                if (modelxsize==32 && modelysize == 32) {
                    CNNType = Analogue100;
                    ESP_LOGD(TAG, "TFlite-Type set to Analogue100");
                } 
                else {
                    CNNType = Digit100;
                    ESP_LOGD(TAG, "TFlite-Type set to Digit");
                }
                break;
            default:
                LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "tflite does not fit the firmware (outout_dimension=" + std::to_string(_anzoutputdimensions) + ")");
        }
    }

    delete tflite;
    return true;
}

bool ClassFlowCNNGeneral::doNeuralNetwork(string time) {
    if (disabled) {
        return true;
    }

    string logPath = CreateLogFolder(time);

    // Leak detection (LeakMode = pixel): did the ROI image change since the previous round? A turning star or a
    // slowly moving pointer changes from round to round, camera noise and exposure changes do not count (roiCompare)
    for (general *sequence : GENERAL) {
        for (roi *r : sequence->ROI) {
            r->motionKnown = false;
            r->moved = false;
            CImageBasis *img = r->image;
            if (img == NULL || img->rgb_image == NULL) {
                continue;
            }
            int size = img->width * img->height * img->channels;
            if (r->prevInput != NULL && r->prevSize == size) {
                r->moved = !roiUnchanged(roiCompare(r->prevInput, img->rgb_image, size, img->channels));
                r->motionKnown = true;
            }
            else {
                heap_caps_free(r->prevInput);
                r->prevInput = static_cast<uint8_t*>(heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
                r->prevSize = (r->prevInput != NULL) ? size : 0;
            }
            if (r->prevInput != NULL) {
                memcpy(r->prevInput, img->rgb_image, size);
            }
        }
    }

    // Skip unchanged ROIs: decide before the model is loaded, so a round without changes needs no network at all.
    // Chain rule: the last ROI of a number moves first. If it did not change, the ROIs before it (coarser digits or
    // pointers) did not change either and keep their result without comparing. Every ROI_SKIP_MAX_REUSE + 1 rounds
    // all ROIs are evaluated again.
    int roiTotal = 0, roiReused = 0;
    roiDiffs = "";
    bool fullRound = false;
    if (skipUnchanged) {
        if (roundsSinceFull >= ROI_SKIP_MAX_REUSE) {
            fullRound = true;
            roundsSinceFull = 0;
        }
        else {
            ++roundsSinceFull;
        }
    }
    for (general *sequence : GENERAL) {
        std::vector<std::string> diffs(sequence->ROI.size());
        bool lastSeen = false;          // the last evaluated ROI of this number was handled
        bool chain = false;             // the last ROI is unchanged: the ROIs before it are unchanged as well
        for (int k = (int)sequence->ROI.size() - 1; k >= 0; --k) {
            roi *r = sequence->ROI[k];
            ++roiTotal;
            r->reuse = false;
            if (!r->analyze) {
                // ROI not evaluated by the network (covered, or switched off in the expert settings)
                r->reuse = true;
                r->isReject = false;
                r->lastValid = false;
                r->result_float = -1;
                r->result_klasse = -1;
                ++roiReused;
                diffs[k] = "off";
                continue;
            }
            bool isLast = !lastSeen;
            lastSeen = true;
            CImageBasis *img = r->image;
            if (img == NULL || img->rgb_image == NULL || !skipUnchanged) {
                continue;
            }
            if (fullRound) {
                diffs[k] = "full";
                continue;
            }
            if (chain) {
                if (r->lastValid) {
                    r->reuse = true;
                    ++r->reuseRounds;
                    ++roiReused;
                    diffs[k] = "chain";
                }
                else {
                    diffs[k] = "invalid";
                }
                continue;
            }
            int size = img->width * img->height * img->channels;
            if (r->refInput == NULL || r->refSize != size) {
                diffs[k] = "new";
                continue;
            }
            roi_change_t c = roiCompare(r->refInput, img->rgb_image, size, img->channels);
            char buf[24];
            snprintf(buf, sizeof(buf), "%.1f/%d", c.meanDiff, c.bigPermille);
            diffs[k] = buf;
            if (roiUnchanged(c) && r->lastValid && r->reuseRounds < ROI_SKIP_MAX_REUSE) {
                r->reuse = true;
                ++r->reuseRounds;
                ++roiReused;
                chain = isLast;
            }
        }
        for (const std::string &d : diffs) {
            if (!d.empty()) {
                roiDiffs += (roiDiffs.empty() ? "" : " ") + d;
            }
        }
    }
    roisReused = roiReused;
    if (roiTotal > 0 && roiReused == roiTotal) {
        LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "All ROIs unchanged, network not needed this round");
        return true;
    }

    CTfLiteClass *tflite = new (std::nothrow) CTfLiteClass;
    if (tflite == NULL) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Unable to allocate CTfLiteClass object");
        LogFile.WriteHeapInfo("CTfLiteClass object allocation");
        return false;
    }  
    string zwcnn = "/sdcard" + cnnmodelfile;
    zwcnn = FormatFileName(zwcnn);
    ESP_LOGD(TAG, "%s", zwcnn.c_str());

    int64_t loadStartUs = esp_timer_get_time();
    bool modelLoaded = tflite->LoadModel(zwcnn);
    timeLoadUs = esp_timer_get_time() - loadStartUs;
    if (!modelLoaded) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Can't load tflite model " + cnnmodelfile + " -> Exec aborted this round!");
        LogFile.WriteHeapInfo("doNeuralNetwork-LoadModel");
        delete tflite;
        return false;
    }

    int64_t allocStartUs = esp_timer_get_time();
    bool allocated = tflite->MakeAllocate();
    timeAllocUs = esp_timer_get_time() - allocStartUs;
    if (!allocated) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Can't allocate tfilte model -> Exec aborted this round!");
        LogFile.WriteHeapInfo("doNeuralNetwork-MakeAllocate");
        delete tflite;
        return false;
    }

    // For each NUMBER
    for (int n = 0; n < GENERAL.size(); ++n) {
        LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "Processing Number '" + GENERAL[n]->name + "'");
        // For each ROI
        for (int roi = 0; roi < GENERAL[n]->ROI.size(); ++roi) {
            {
                // Skip unchanged ROIs: keep result_float / result_klasse / isReject of the last evaluation
                struct roi *cur = GENERAL[n]->ROI[roi];
                if (cur->reuse) {
                    continue;
                }
                // Reference for the next rounds = the input of this evaluation
                cur->lastValid = false;
                cur->reuseRounds = 0;
                if (skipUnchanged && cur->image != NULL && cur->image->rgb_image != NULL) {
                    int size = cur->image->width * cur->image->height * cur->image->channels;
                    if (cur->refInput == NULL || cur->refSize != size) {
                        heap_caps_free(cur->refInput);
                        cur->refInput = static_cast<uint8_t*>(heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
                        cur->refSize = (cur->refInput != NULL) ? size : 0;
                    }
                    if (cur->refInput != NULL) {
                        memcpy(cur->refInput, cur->image->rgb_image, size);
                    }
                }
            }
            LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "ROI #" + std::to_string(roi) + " - TfLite");
            //ESP_LOGD(TAG, "General %d - TfLite", i);

            switch (CNNType) {
                case Analogue:
                    LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "CNN Type: Analogue");
                    {
                        float f1 = 0, f2 = 0;

                        if (!tflite->LoadInputImageBasis(GENERAL[n]->ROI[roi]->image)) {
                            GENERAL[n]->ROI[roi]->isReject = true;
                            GENERAL[n]->ROI[roi]->result_float = -1;
                            LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "CNN input image could not be copied into Tensor Arena");
                            continue;
                        }
                        { int64_t invokeStartUs = esp_timer_get_time(); tflite->Invoke(); timeInvokeUs += esp_timer_get_time() - invokeStartUs; ++invokeCount; }
                        if (!tflite->LastInvokeSucceeded()) {
                            GENERAL[n]->ROI[roi]->isReject = true;
                            GENERAL[n]->ROI[roi]->result_float = -1;
                            LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "TensorFlow Lite inference failed");
                            continue;
                        }
                        LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "After Invoke");

                        f1 = tflite->GetOutputValue(0);
                        f2 = tflite->GetOutputValue(1);
						float result = fmod(atan2(f1, f2) / (M_PI * 2) + 2, 1);
                        GENERAL[n]->ROI[roi]->isReject = false; // was never reset: a pointer stayed "rejected" after one failed round
                              
                        if(GENERAL[n]->ROI[roi]->CCW) {
                            GENERAL[n]->ROI[roi]->result_float = 10 - (result * 10);
                        }
                        else {
                            GENERAL[n]->ROI[roi]->result_float = result * 10;
                        }
                              
                        ESP_LOGD(TAG, "General result (Analog)%i - CCW: %d -  %f", roi, GENERAL[n]->ROI[roi]->CCW, GENERAL[n]->ROI[roi]->result_float);
                        if (isLogImage) {
                            LogImage(logPath, GENERAL[n]->ROI[roi]->name, &GENERAL[n]->ROI[roi]->result_float, NULL, time, GENERAL[n]->ROI[roi]->image_org);
                        }
                    } break;

                case Digit:
                    LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "CNN Type: Digit");
                    {
                        GENERAL[n]->ROI[roi]->result_klasse = tflite->GetClassFromImageBasis(GENERAL[n]->ROI[roi]->image);
                        if (GENERAL[n]->ROI[roi]->result_klasse < 0) {
                            GENERAL[n]->ROI[roi]->isReject = true;
                            LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Digit inference failed for ROI " + GENERAL[n]->ROI[roi]->name);
                            continue;
                        }
                        ESP_LOGD(TAG, "General result (Digit)%i: %d", roi, GENERAL[n]->ROI[roi]->result_klasse);

                        if (isLogImage) {
                            string _imagename = GENERAL[n]->name +  "_" + GENERAL[n]->ROI[roi]->name;
                            if (isLogImageSelect) {
                                if (LogImageSelect.find(GENERAL[n]->ROI[roi]->name) != std::string::npos) {
                                    LogImage(logPath, _imagename, NULL, &GENERAL[n]->ROI[roi]->result_klasse, time, GENERAL[n]->ROI[roi]->image_org);
                                }
                            }
                            else {
                                LogImage(logPath, _imagename, NULL, &GENERAL[n]->ROI[roi]->result_klasse, time, GENERAL[n]->ROI[roi]->image_org);
                            }
                        }
                    } break;

                case DoubleHyprid10:
                    {
                    LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "CNN Type: DoubleHyprid10");
                        int _num, _numplus, _numminus;
                        float _val, _valplus, _valminus;
                        float _fit;
                        float _result_save_file;

                        if (!tflite->LoadInputImageBasis(GENERAL[n]->ROI[roi]->image)) {
                            GENERAL[n]->ROI[roi]->isReject = true;
                            GENERAL[n]->ROI[roi]->result_float = -1;
                            LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "CNN input image could not be copied into Tensor Arena");
                            continue;
                        }
                        { int64_t invokeStartUs = esp_timer_get_time(); tflite->Invoke(); timeInvokeUs += esp_timer_get_time() - invokeStartUs; ++invokeCount; }
                        if (!tflite->LastInvokeSucceeded()) {
                            GENERAL[n]->ROI[roi]->isReject = true;
                            GENERAL[n]->ROI[roi]->result_float = -1;
                            LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "TensorFlow Lite inference failed");
                            continue;
                        }
                        LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "After Invoke");

                        _num = tflite->GetOutClassification(0, 9);
                        _numplus = (_num + 1) % 10;
                        _numminus = (_num - 1 + 10) % 10;

                        _val = tflite->GetOutputValue(_num);
                        _valplus = tflite->GetOutputValue(_numplus);
                        _valminus = tflite->GetOutputValue(_numminus);

                        float result = _num;

                        if (_valplus > _valminus) {
                            result = result + _valplus / (_valplus + _val);
                            _fit = _val + _valplus;
                        }
                        else {
                            result = result - _valminus / (_val + _valminus);
                            _fit = _val + _valminus;
                        }
                        
                        if (result >= 10) {
                            result = result - 10;
                        }
                        
                        if (result < 0) {
                            result = result + 10;
                        }

                        string zw = "_num (p, m): " + to_string(_num) + " " + to_string(_numplus) + " " + to_string(_numminus);
                        zw = zw + " _val (p, m): " + to_string(_val) + " " + to_string(_valplus) + " " + to_string(_valminus);
                        zw = zw + " result: " + to_string(result) + " _fit: " + to_string(_fit);
                        LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, zw);

                        _result_save_file = result;

                        if (_fit < CNNGoodThreshold) {
                            GENERAL[n]->ROI[roi]->isReject = true;
                            result = -1;
                            _result_save_file+= 100;     // In case fit is not sufficient, the result should still be saved with "-10x.y".
                            string zw = "Value Rejected due to Threshold (Fit: " + to_string(_fit) + ", Threshold: " + to_string(CNNGoodThreshold) + ")";
                            LogFile.WriteToFile(ESP_LOG_WARN, TAG, zw);
                        }
                        else {
                            GENERAL[n]->ROI[roi]->isReject = false;
                        }

                        GENERAL[n]->ROI[roi]->result_float = result;
                        ESP_LOGD(TAG, "Result General(Analog)%i: %f", roi, GENERAL[n]->ROI[roi]->result_float);

                        if (isLogImage) {
                            string _imagename = GENERAL[n]->name +  "_" + GENERAL[n]->ROI[roi]->name;
                            if (isLogImageSelect) {
                                if (LogImageSelect.find(GENERAL[n]->ROI[roi]->name) != std::string::npos) {
                                    LogImage(logPath, _imagename, &_result_save_file, NULL, time, GENERAL[n]->ROI[roi]->image_org);
                                }
                            }
                            else {
                                LogImage(logPath, _imagename, &_result_save_file, NULL, time, GENERAL[n]->ROI[roi]->image_org);
                            }
                        }
                    } break;
                case Digit100:
                case Analogue100:
                    {
                    LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, "CNN Type: Digit100 or Analogue100");
                        int _num;
                        float _result_save_file;
                        
                        if (!tflite->LoadInputImageBasis(GENERAL[n]->ROI[roi]->image)) {
                            GENERAL[n]->ROI[roi]->isReject = true;
                            GENERAL[n]->ROI[roi]->result_float = -1;
                            LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "CNN input image could not be copied into Tensor Arena");
                            continue;
                        }
                        { int64_t invokeStartUs = esp_timer_get_time(); tflite->Invoke(); timeInvokeUs += esp_timer_get_time() - invokeStartUs; ++invokeCount; }
                        if (!tflite->LastInvokeSucceeded()) {
                            GENERAL[n]->ROI[roi]->isReject = true;
                            GENERAL[n]->ROI[roi]->result_float = -1;
                            LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "TensorFlow Lite inference failed");
                            continue;
                        }
    
                        _num = tflite->GetOutClassification();
                        
                        if(GENERAL[n]->ROI[roi]->CCW) {
                            GENERAL[n]->ROI[roi]->result_float = 10 - ((float)_num / 10.0);
                        }
                        else {
                            GENERAL[n]->ROI[roi]->result_float = (float)_num / 10.0;
                        }

                        _result_save_file = GENERAL[n]->ROI[roi]->result_float;
                        
                        GENERAL[n]->ROI[roi]->isReject = false;

                        // dig-class100: the model outputs logits. Same fit as for dig-cont: probability (softmax) of the
                        // best class plus its more likely neighbour. Below CNNGoodThreshold the digit becomes 'N', so
                        // it can be calculated from the previous value and the trend (before: never 'N' with class100)
                        if (CNNType == Digit100 && CNNGoodThreshold > 0 && _num >= 0) {
                            int classes = tflite->GetAnzOutPut(true);
                            if (classes > 2) {
                                float maxLogit = tflite->GetOutputValue(_num);
                                double sum = 0;
                                for (int c = 0; c < classes; ++c) {
                                    sum += exp((double)tflite->GetOutputValue(c) - maxLogit);
                                }
                                double pBest = 1.0 / sum;
                                double pPlus = exp((double)tflite->GetOutputValue((_num + 1) % classes) - maxLogit) / sum;
                                double pMinus = exp((double)tflite->GetOutputValue((_num - 1 + classes) % classes) - maxLogit) / sum;
                                float _fit = (float)(pBest + (pPlus > pMinus ? pPlus : pMinus));
                                if (_fit < CNNGoodThreshold) {
                                    GENERAL[n]->ROI[roi]->isReject = true;
                                    GENERAL[n]->ROI[roi]->result_float = -1;
                                    _result_save_file += 100;
                                    LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Value Rejected due to Threshold (Fit: " + to_string(_fit) +
                                                                           ", Threshold: " + to_string(CNNGoodThreshold) + ")");
                                }
                            }
                        }
                        
                        ESP_LOGD(TAG, "Result General(Analog)%i - CCW: %d -  %f", roi, GENERAL[n]->ROI[roi]->CCW, GENERAL[n]->ROI[roi]->result_float);

                        if (isLogImage) {
                            string _imagename = GENERAL[n]->name +  "_" + GENERAL[n]->ROI[roi]->name;
                            if (isLogImageSelect) {
                                if (LogImageSelect.find(GENERAL[n]->ROI[roi]->name) != std::string::npos) {
                                    LogImage(logPath, _imagename, &_result_save_file, NULL, time, GENERAL[n]->ROI[roi]->image_org);
                                }
                            }
                            else {
                                LogImage(logPath, _imagename, &_result_save_file, NULL, time, GENERAL[n]->ROI[roi]->image_org);
                            }
                        }

                    } break;
            
                default:
                    break;
            }
            GENERAL[n]->ROI[roi]->lastValid = !GENERAL[n]->ROI[roi]->isReject && GENERAL[n]->ROI[roi]->result_float >= 0;
        }
    }

    delete tflite;

    return true;
}

bool ClassFlowCNNGeneral::isExtendedResolution(int _number) {
    if (CNNType == Digit) {
        return false;
    }
    
    return true;
}

std::vector<HTMLInfo*> ClassFlowCNNGeneral::GetHTMLInfo() {
    std::vector<HTMLInfo*> result;

    for (int _ana = 0; _ana < GENERAL.size(); ++_ana) {
        for (int i = 0; i < GENERAL[_ana]->ROI.size(); ++i) {
            ESP_LOGD(TAG, "Image: %d", (int) GENERAL[_ana]->ROI[i]->image);
            if (GENERAL[_ana]->ROI[i]->image) {
                if (GENERAL[_ana]->name == "default") {
                    GENERAL[_ana]->ROI[i]->image->SaveToFile(FormatFileName("/sdcard/img_tmp/" + GENERAL[_ana]->ROI[i]->name + ".jpg"));
                }
                else {
                    GENERAL[_ana]->ROI[i]->image->SaveToFile(FormatFileName("/sdcard/img_tmp/" + GENERAL[_ana]->name + "_" + GENERAL[_ana]->ROI[i]->name + ".jpg"));
                }
            }

            HTMLInfo *zw = new (std::nothrow) HTMLInfo;
            if (zw == NULL) {
                LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Unable to allocate ROI HTML metadata");
                continue;
            }
            if (GENERAL[_ana]->name == "default") {
                zw->filename = GENERAL[_ana]->ROI[i]->name + ".jpg";
                zw->filename_org = GENERAL[_ana]->ROI[i]->name + ".jpg";
            }
            else {
                zw->filename = GENERAL[_ana]->name + "_" + GENERAL[_ana]->ROI[i]->name + ".jpg";
                zw->filename_org = GENERAL[_ana]->name + "_" + GENERAL[_ana]->ROI[i]->name + ".jpg";
            }

            if (CNNType == Digit) {
                zw->val = GENERAL[_ana]->ROI[i]->result_klasse;
            }
            else {
                zw->val = GENERAL[_ana]->ROI[i]->result_float;
            }
            
            zw->image = GENERAL[_ana]->ROI[i]->image;
            zw->image_org = GENERAL[_ana]->ROI[i]->image_org;

            result.push_back(zw);
        }
    }

    return result;
}

int ClassFlowCNNGeneral::getNumberGENERAL() {
    return GENERAL.size();
}

string ClassFlowCNNGeneral::getNameGENERAL(int _analog) {
    if (_analog < GENERAL.size()) {
        return GENERAL[_analog]->name;
    }

    return "GENERAL DOES NOT EXIST";
}

general* ClassFlowCNNGeneral::GetGENERAL(int _analog) {
    if (_analog < GENERAL.size()) {
        return GENERAL[_analog];
    }

    return NULL;
}

void ClassFlowCNNGeneral::UpdateNameNumbers(std::vector<std::string> *_name_numbers) {
    for (int _dig = 0; _dig < GENERAL.size(); _dig++) {
        std::string _name = GENERAL[_dig]->name;
        bool found = false;
        
        for (int i = 0; i < (*_name_numbers).size(); ++i) {
            if ((*_name_numbers)[i] == _name) {
                found = true;
            }
        }
        if (!found) {
            (*_name_numbers).push_back(_name);
        }
    }
}

/* One JSON object per ROI: number, name, type, position/size in the aligned image and the last result
 * ("value": null if the ROI could not be read). Analog pointers: 0.0 .. 9.9, digits: 0 .. 9 (class11)
 * or 0.0 .. 9.9 (dig-class100 / dig-cont, the fraction shows how far the wheel has turned). */
/* ROI by name: "number.roi" or only "roi" (first match), NULL if not found */
roi* ClassFlowCNNGeneral::FindROI(const string &_name)
{
    string number = "";
    string name = _name;
    size_t dot = _name.find('.');
    if (dot != string::npos) {
        number = _name.substr(0, dot);
        name = _name.substr(dot + 1);
    }

    for (general *sequence : GENERAL) {
        if (sequence == NULL || (number.length() > 0 && sequence->name != number)) {
            continue;
        }
        for (roi *r : sequence->ROI) {
            if (r != NULL && r->name == name) {
                return r;
            }
        }
    }
    return NULL;
}

string ClassFlowCNNGeneral::getROIJson()
{
    string out = "";
    bool analog = (CNNType == Analogue || CNNType == Analogue100);

    for (int n = 0; n < GENERAL.size(); ++n) {
        if (GENERAL[n] == NULL) {
            continue;
        }

        for (int i = 0; i < GENERAL[n]->ROI.size(); ++i) {
            roi *r = GENERAL[n]->ROI[i];
            string value = "null";

            if (CNNType == Digit) {
                if ((r->result_klasse >= 0) && (r->result_klasse < 10)) {
                    value = std::to_string(r->result_klasse);
                }
            }
            else if ((r->result_float >= 0) && (r->result_float < 10.05)) {
                value = RundeOutput(r->result_float, 1);
            }

            if (out.length() > 0) {
                out += ",";
            }

            out += "{\"number\":\"" + GENERAL[n]->name + "\",\"name\":\"" + r->name + "\"" +
                   ",\"type\":\"" + (analog ? "analog" : "digit") + "\"" +
                   ",\"x\":" + std::to_string(r->posx) + ",\"y\":" + std::to_string(r->posy) +
                   ",\"dx\":" + std::to_string(r->deltax) + ",\"dy\":" + std::to_string(r->deltay) +
                   ",\"value\":" + value +
                   ",\"hidden\":" + (r->hidden ? "true" : "false") +
                   ",\"reused\":" + (r->reuse ? "true" : "false") + "}";
        }
    }

    return out;
}

string ClassFlowCNNGeneral::getReadoutRawString(int _analog) 
{
    string rt = "";

    if (_analog >= GENERAL.size() || GENERAL[_analog]==NULL || GENERAL[_analog]->ROI.size() == 0) {
        return rt;
    }
 
    for (int i = 0; i < GENERAL[_analog]->ROI.size(); ++i) {
        if (CNNType == Analogue || CNNType == Analogue100) {
            rt = rt + "," + RundeOutput(GENERAL[_analog]->ROI[i]->result_float, 1);
        }

        if (CNNType == Digit) {
            if (GENERAL[_analog]->ROI[i]->result_klasse >= 10) {
                rt = rt + ",N";
            }
            else {
                rt = rt + "," + RundeOutput(GENERAL[_analog]->ROI[i]->result_klasse, 0);
            }
        }

        if ((CNNType == DoubleHyprid10) || (CNNType == Digit100)) {
            rt = rt + "," + RundeOutput(GENERAL[_analog]->ROI[i]->result_float, 1);
        }
    }
    return rt;
}
