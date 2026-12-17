#pragma once

#ifndef CLASSFLOWALIGNMENT_H
#define CLASSFLOWALIGNMENT_H

#include "ClassFlow.h"
#include "Helper.h"
#include "CAlignAndCutImage.h"
#include "CFindTemplate.h"

#ifdef ALGROI_LOAD_FROM_MEM_AS_JPG
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#endif

#include <string>

using namespace std;

class ClassFlowAlignment : public ClassFlow
{
protected:
    float initialrotate;
    bool initialflip;
    bool use_antialiasing;
    RefInfo References[2];
    int anz_ref;
    string namerawimage;
    bool SaveAllFiles;
    CAlignAndCutImage *AlignAndCutImage;
    std::string FileStoreRefAlignment;
    float SAD_criteria;
    string timingDetail;     // breakdown of the last doFlow() for "Round timing"
    bool ownsImageBasis;
#ifdef ALGROI_LOAD_FROM_MEM_AS_JPG
    SemaphoreHandle_t AlgROIMutex;
    bool PublishAlgROI(const ImageData *image);
#endif

    void SetInitialParameter(void);
    bool LoadReferenceAlignmentValues(void);
    void SaveReferenceAlignmentValues();

public:
    string getTimingDetail(){return timingDetail;};
    CImageBasis *ImageBasis, *ImageTMP;
#ifdef ALGROI_LOAD_FROM_MEM_AS_JPG
    ImageData *AlgROI;
    esp_err_t SendAlgROIToHTTP(httpd_req_t *req);
    ImageData *GetAlgROICopy(void);

    // The ROI preview (two JPEG encodings per round) is only made when somebody looks at it:
    // web UI request within the last ALGROI_PREVIEW_IDLE_US, or a webhook that uploads it.
    static void NotePreviewRequest(void);
    static bool PreviewWanted(void);
    static bool previewNeededByUpload;
    // Fast mode: one preview on explicit request (GUI button, /preview?request=1)
    static void RequestPreviewOnce(void);
    static std::string PreviewStateJson(void);
#endif

    ClassFlowAlignment(std::vector<ClassFlow *> *lfc);
    ~ClassFlowAlignment() override;

    CAlignAndCutImage *GetAlignAndCutImage() { return AlignAndCutImage; };
    // rotation and found marker positions of the last round (page "Rejected Readings")
    std::string getDiagnosticsJson() {
        std::string json = "{\"rotation\":" + std::to_string(initialrotate) + ",\"flip\":" + (initialflip ? "true" : "false") +
                           ",\"algorithm\":" + std::to_string(References[0].alignment_algo) + ",\"references\":[";
        for (int i = 0; i < 2 && i < anz_ref; ++i) {
            json += std::string(i ? "," : "") + "{\"target_x\":" + std::to_string(References[i].target_x) +
                    ",\"target_y\":" + std::to_string(References[i].target_y) +
                    ",\"found_x\":" + std::to_string(References[i].found_x) +
                    ",\"found_y\":" + std::to_string(References[i].found_y) +
                    ",\"sad\":" + std::to_string(References[i].fastalg_SAD) + "}";
        }
        return json + "]}";
    }

    void DrawRef(CImageBasis *_zw);

    bool ReadParameter(FILE *pfile, string &aktparamgraph);
    bool doFlow(string time);
    string getHTMLSingleStep(string host);
    string name() { return "ClassFlowAlignment"; };
};

#endif // CLASSFLOWALIGNMENT_H
