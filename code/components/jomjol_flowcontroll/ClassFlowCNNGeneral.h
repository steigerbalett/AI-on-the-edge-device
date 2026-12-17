#pragma once

#ifndef CLASSFLOWCNNGENERAL_H
#define CLASSFLOWCNNGENERAL_H

#include "../../include/defines.h"
#include"ClassFlowDefineTypes.h"
#include "ClassFlowAlignment.h"


enum t_CNNType {
    AutoDetect,
    Analogue,
    Analogue100,
    Digit,
    DigitHyprid10,
    DoubleHyprid10,
    Digit100,
    None
 };

class ClassFlowCNNGeneral :
    public ClassFlowImage
{
protected:
    t_CNNType CNNType;
    bool skipUnchanged;       // SkipUnchangedROIs (beta, default false): keep the result of ROIs whose image did not change
    int skipUnchangedLast;    // SkipUnchangedLastROIs: only the last n ROIs of every number (fast moving), 0 = all, -1 = default (digits 1, analog 2)
    bool analogSection;       // [Analog] (else [Digits])
    string timingDetail;
    string roiDiffs;          // deviation of every ROI from its reference (mean/strong per mille) for the timing log
    int roisReused = 0;      // breakdown of the last round (cut, model load, allocate, inference)
    int64_t timeLoadUs = 0, timeAllocUs = 0, timeInvokeUs = 0;
    int invokeCount = 0;
    std::vector<general*> GENERAL;
    float CNNGoodThreshold;

    string cnnmodelfile;
    int modelxsize, modelysize, modelchannel;
    bool isLogImageSelect;
    string LogImageSelect;
    ClassFlowAlignment* flowpostalignment;

    bool SaveAllFiles;   

    int PointerEvalAnalogNew(float zahl, int numeral_preceder);
    int PointerEvalAnalogToDigitNew(float zahl, float numeral_preceder,  int eval_predecessors, float AnalogToDigitTransitionStart, bool ContinuousLastDigit = false);
    int PointerEvalHybridNew(float zahl, float number_of_predecessors, int eval_predecessors, bool Analog_Predecessors = false, float AnalogToDigitTransitionStart=9.2, bool ContinuousLastDigit = false, float DigitToDigitTransitionStart=Digit_Transition_Area_Forward);



    bool doNeuralNetwork(string time); 
    bool doAlignAndCut(string time);

    bool getNetworkParameter();

public:
    ClassFlowCNNGeneral(ClassFlowAlignment *_flowalign, t_CNNType _cnntype = AutoDetect);
    ~ClassFlowCNNGeneral() override;

    bool ReadParameter(FILE* pfile, string& aktparamgraph);
    bool doFlow(string time);

    string getHTMLSingleStep(string host);
    string getReadout(int _analog, bool _extendedResolution = false, int prev = -1, float _before_narrow_Analog = -1, float AnalogToDigitTransitionStart=9.2, bool ContinuousLastDigit = false, float DigitToDigitTransitionStart=Digit_Transition_Area_Forward); 

    string getReadoutRawString(int _analog);  
    roi* FindROI(const string &_name);   // "number.roi" or "roi"
    string getROIJson(); // position and last result of every ROI, for the meter drawing of the Overview page

    void DrawROI(CImageBasis *_zw); 
    void AppendROIRects(std::vector<composite_rect_t> &_rects, int _margin);

   	std::vector<HTMLInfo*> GetHTMLInfo();   

    int getNumberGENERAL();
    general* GetGENERAL(int _analog);
    general* GetGENERAL(string _name, bool _create);
    general* FindGENERAL(string _name_number);    
    string getNameGENERAL(int _analog);    

    bool isExtendedResolution(int _number = 0);

    void UpdateNameNumbers(std::vector<std::string> *_name_numbers);

    t_CNNType getCNNType(){return CNNType;};
    const string &getModelPath() const { return cnnmodelfile; }
    string getTimingDetail(){return timingDetail;};

    string name(){return "ClassFlowCNNGeneral";}; 
};

#endif

