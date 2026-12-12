#include "ClassFlowAlignment.h"
#include "ClassFlowTakeImage.h"
#include "ClassFlow.h"
#include "MainFlowControl.h"
#include "FlowFastMode.h"

#include "CRotateImage.h"
#include "esp_log.h"

#include "ClassLogFile.h"
#include "psram.h"
#include "../../include/defines.h"
#include <new>
#include <cstring>
#include "esp_timer.h"

static const char *TAG = "ALIGN";

// #define DEBUG_DETAIL_ON

void ClassFlowAlignment::SetInitialParameter(void)
{
    initialrotate = 0;
    anz_ref = 0;
    use_antialiasing = false;
    initialflip = false;
    SaveAllFiles = false;
    namerawimage = "/sdcard/img_tmp/raw.jpg";
    FileStoreRefAlignment = "/sdcard/config/align.txt";
    ListFlowControll = NULL;
    AlignAndCutImage = NULL;
    ImageBasis = NULL;
    ownsImageBasis = false;
    ImageTMP = NULL;
#ifdef ALGROI_LOAD_FROM_MEM_AS_JPG
    AlgROIMutex = xSemaphoreCreateMutex();
    AlgROI = new (std::nothrow) ImageData;
    if (AlgROIMutex == NULL) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Unable to create AlgROI publication mutex");
    }
#endif
    previousElement = NULL;
    disabled = false;
    SAD_criteria = 0.05;
}

ClassFlowAlignment::ClassFlowAlignment(std::vector<ClassFlow *> *lfc)
{
    SetInitialParameter();
    ListFlowControll = lfc;

    for (int i = 0; i < ListFlowControll->size(); ++i) {
        if (((*ListFlowControll)[i])->name().compare("ClassFlowTakeImage") == 0) {
            ImageBasis = ((ClassFlowTakeImage *)(*ListFlowControll)[i])->rawImage;
        }
    }

    // the function take pictures does not exist --> must be created first ONLY FOR TEST PURPOSES
    if (!ImageBasis)  {
        ESP_LOGD(TAG, "CImageBasis had to be created");
        ImageBasis = new (std::nothrow) CImageBasis("ImageBasis", namerawimage);
        ownsImageBasis = (ImageBasis != NULL);
        if (ImageBasis != NULL && !ImageBasis->ImageOkay()) { delete ImageBasis; ImageBasis = NULL; ownsImageBasis = false; }
    }
}

ClassFlowAlignment::~ClassFlowAlignment()
{
    delete AlignAndCutImage;
    AlignAndCutImage = NULL;
    delete ImageTMP;
    ImageTMP = NULL;
    if (ownsImageBasis) {
        delete ImageBasis;
        ImageBasis = NULL;
        ownsImageBasis = false;
    }
#ifdef ALGROI_LOAD_FROM_MEM_AS_JPG
    if (AlgROIMutex != NULL) {
        (void)xSemaphoreTake(AlgROIMutex, portMAX_DELAY);
        delete AlgROI;
        AlgROI = NULL;
        (void)xSemaphoreGive(AlgROIMutex);
        vSemaphoreDelete(AlgROIMutex);
        AlgROIMutex = NULL;
    } else {
        delete AlgROI;
        AlgROI = NULL;
    }
#endif
}

#ifdef ALGROI_LOAD_FROM_MEM_AS_JPG
#define ALGROI_PREVIEW_IDLE_US (5LL * 60 * 1000 * 1000)   // 5 minutes

static volatile int64_t lastPreviewRequestUs = 0;          // 0 = never requested since boot
bool ClassFlowAlignment::previewNeededByUpload = false;

void ClassFlowAlignment::NotePreviewRequest(void)
{
    lastPreviewRequestUs = esp_timer_get_time();
}

static volatile bool previewOnceRequested = false;   // fast mode: GUI asked for one preview
static volatile int previewSerial = 0;              // counts the previews made on request

void ClassFlowAlignment::RequestPreviewOnce(void)
{
    previewOnceRequested = true;
}

std::string ClassFlowAlignment::PreviewStateJson(void)
{
    return std::string("{\"fastmode\":") + (g_flowFastMode ? "true" : "false") +
           ",\"continuous\":" + ((g_flowFastMode && g_flowContinuous) ? "true" : "false") +
           ",\"pending\":" + (previewOnceRequested ? "true" : "false") +
           ",\"serial\":" + std::to_string(previewSerial) + "}";
}

bool ClassFlowAlignment::PreviewWanted(void)
{
    if (previewNeededByUpload) {
        return true;
    }
    if (g_flowFastMode) {
        return previewOnceRequested;
    }
    int64_t last = lastPreviewRequestUs;
    return last != 0 && (esp_timer_get_time() - last) < ALGROI_PREVIEW_IDLE_US;
}

bool ClassFlowAlignment::PublishAlgROI(const ImageData *image)
{
    if (image == NULL || image->size == 0 || image->size > MAX_JPG_SIZE ||
        AlgROIMutex == NULL) return false;

    if (xSemaphoreTake(AlgROIMutex, portMAX_DELAY) != pdTRUE) return false;

    if (AlgROI == NULL) AlgROI = new (std::nothrow) ImageData;
    if (AlgROI == NULL) {
        (void)xSemaphoreGive(AlgROIMutex);
        return false;
    }

    // Keep the last complete JPEG visible until the replacement is fully copied.
    std::memcpy(AlgROI->data, image->data, image->size);
    AlgROI->size = image->size;

    (void)xSemaphoreGive(AlgROIMutex);
    return true;
}

esp_err_t ClassFlowAlignment::SendAlgROIToHTTP(httpd_req_t *req)
{
    if (req == NULL || AlgROIMutex == NULL) return ESP_ERR_INVALID_ARG;

    // Copy under the publication mutex, then release it before network I/O.
    // A slow browser must never stall the flow task publishing the next frame.
    ImageData *snapshot = new (std::nothrow) ImageData;
    if (snapshot == NULL) return ESP_ERR_NO_MEM;

    if (xSemaphoreTake(AlgROIMutex, pdMS_TO_TICKS(250)) != pdTRUE) {
        delete snapshot;
        return ESP_ERR_TIMEOUT;
    }

    if (AlgROI == NULL || AlgROI->size == 0 || AlgROI->size > MAX_JPG_SIZE) {
        (void)xSemaphoreGive(AlgROIMutex);
        delete snapshot;
        return ESP_ERR_NOT_FOUND;
    }

    std::memcpy(snapshot->data, AlgROI->data, AlgROI->size);
    snapshot->size = AlgROI->size;
    (void)xSemaphoreGive(AlgROIMutex);

    esp_err_t result = httpd_resp_set_type(req, "image/jpeg");
    if (result == ESP_OK) {
        result = httpd_resp_send(req, (const char *)snapshot->data, snapshot->size);
    }
    delete snapshot;
    return result;
}

ImageData *ClassFlowAlignment::GetAlgROICopy(void)
{
    if (AlgROIMutex == NULL) return NULL;
    ImageData *copy = new (std::nothrow) ImageData;
    if (copy == NULL) return NULL;

    if (xSemaphoreTake(AlgROIMutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        delete copy;
        return NULL;
    }

    if (AlgROI == NULL || AlgROI->size == 0 || AlgROI->size > MAX_JPG_SIZE) {
        (void)xSemaphoreGive(AlgROIMutex);
        delete copy;
        return NULL;
    }

    std::memcpy(copy->data, AlgROI->data, AlgROI->size);
    copy->size = AlgROI->size;
    (void)xSemaphoreGive(AlgROIMutex);
    return copy;
}
#endif

bool ClassFlowAlignment::ReadParameter(FILE *pfile, string &aktparamgraph)
{
    std::vector<string> splitted;
    int suchex = 15;
    int suchey = 15;
    int alg_algo = 2; // FAST is the default (was 0 = default); 1 =HIGHACCURACY; 2= FAST; 3= OFF //add disable aligment algo |01.2023

    aktparamgraph = trim(aktparamgraph);

    if (aktparamgraph.size() == 0)
    {
        if (!this->GetNextParagraph(pfile, aktparamgraph)) {
            return false;
        }
    }

    if (aktparamgraph.compare("[Alignment]") != 0)
    {
        // Paragraph does not fit Alignment
        return false;
    }

    while (this->getNextLine(pfile, &aktparamgraph) && !this->isNewParagraph(aktparamgraph))
    {
        splitted = ZerlegeZeile(aktparamgraph);

        if ((toUpper(splitted[0]) == "FLIPIMAGESIZE") && (splitted.size() > 1)) {
            initialflip = alphanumericToBoolean(splitted[1]);
        }
        else if (((toUpper(splitted[0]) == "initialrotate") || (toUpper(splitted[0]) == "INITIALROTATE")) && (splitted.size() > 1)) {
            if (isStringNumeric(splitted[1])) {
                this->initialrotate = std::stod(splitted[1]);
            }
        }
        else if ((toUpper(splitted[0]) == "SEARCHFIELDX") && (splitted.size() > 1)) {
            if (isStringNumeric(splitted[1])) {
                suchex = std::stod(splitted[1]);
            }
        }
        else if ((toUpper(splitted[0]) == "SEARCHFIELDY") && (splitted.size() > 1)) {
            if (isStringNumeric(splitted[1])) {
                suchey = std::stod(splitted[1]);
            }
        }
        else if ((toUpper(splitted[0]) == "ANTIALIASING") && (splitted.size() > 1)) {
            use_antialiasing = alphanumericToBoolean(splitted[1]);
        }
        else if ((splitted.size() == 3) && (anz_ref < 2)) {
            if ((isStringNumeric(splitted[1])) && (isStringNumeric(splitted[2])))
            {
                References[anz_ref].image_file = FormatFileName("/sdcard" + splitted[0]);
                References[anz_ref].target_x = std::stod(splitted[1]);
                References[anz_ref].target_y = std::stod(splitted[2]);
                anz_ref++;
            }
            else
            {
                References[anz_ref].image_file = FormatFileName("/sdcard" + splitted[0]);
                References[anz_ref].target_x = 10;
                References[anz_ref].target_y = 10;
                anz_ref++;
            }
        }

        else if ((toUpper(splitted[0]) == "SAVEALLFILES") && (splitted.size() > 1)) {
            SaveAllFiles = alphanumericToBoolean(splitted[1]);
        }
        else if ((toUpper(splitted[0]) == "ALIGNMENTALGO") && (splitted.size() > 1)) {
#ifdef DEBUG_DETAIL_ON
            std::string zw2 = "Alignment mode selected: " + splitted[1];
            LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, zw2);
#endif
            if (toUpper(splitted[1]) == "HIGHACCURACY") {
                alg_algo = 1;
            }
            if (toUpper(splitted[1]) == "FAST") {
                alg_algo = 2;
            }
            if (toUpper(splitted[1]) == "OFF") {
                // no align algo if set to 3 = off => no draw ref //add disable aligment algo |01.2023
                alg_algo = 3;
            }
        }
    }

    for (int i = 0; i < anz_ref; ++i) {
        References[i].search_x = suchex;
        References[i].search_y = suchey;
        References[i].fastalg_SAD_criteria = SAD_criteria;
        References[i].alignment_algo = alg_algo;
#ifdef DEBUG_DETAIL_ON
        std::string zw2 = "Alignment mode written: " + std::to_string(alg_algo);
        LogFile.WriteToFile(ESP_LOG_DEBUG, TAG, zw2);
#endif
    }

    // no align algo if set to 3 = off => no draw ref //add disable aligment algo |01.2023
    if (References[0].alignment_algo != 3) {
        return LoadReferenceAlignmentValues();
    }

    return true;
}

string ClassFlowAlignment::getHTMLSingleStep(string host)
{
    string result;

    result = "<p>Rotated Image: </p> <p><img src=\"" + host + "/img_tmp/rot.jpg\"></p>\n";
    result = result + "<p>Found Alignment: </p> <p><img src=\"" + host + "/img_tmp/rot_roi.jpg\"></p>\n";
    result = result + "<p>Aligned Image: </p> <p><img src=\"" + host + "/img_tmp/alg.jpg\"></p>\n";
    return result;
}

bool ClassFlowAlignment::doFlow(string time)
{
    const int64_t flowStartUs = esp_timer_get_time();
    int64_t initialRotateUs = 0, alignUs = 0, previewUs = 0;
    bool partialTransform = false;
    timingDetail = "";
    if (ImageBasis == NULL || !ImageBasis->ImageOkay()) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Alignment has no valid source image");
        return false;
    }

#ifdef ALGROI_LOAD_FROM_MEM_AS_JPG
    // Nobody looks at the preview: skip both JPEG encodings of this round (saves several 100 ms).
    // The old preview is dropped, so a browser opened later gets "at work" until the next round
    // instead of an outdated picture.
    const bool previewWanted = PreviewWanted();
    // Fast mode keeps the last requested preview, the GUI fetches it on its own
    if (!previewWanted && !g_flowFastMode && AlgROIMutex != NULL && xSemaphoreTake(AlgROIMutex, portMAX_DELAY) == pdTRUE) {
        if (AlgROI != NULL) {
            AlgROI->size = 0;
        }
        (void)xSemaphoreGive(AlgROIMutex);
    }

    // Encode into a private temporary buffer, then publish the complete JPEG.
    // HTTP readers never observe a buffer while the encoder is modifying it.
    // fast mode: only the aligned preview, not the intermediate one
    ImageData *initialPreview = (previewWanted && !g_flowFastMode) ? ImageBasis->writeToMemoryAsJPG(90) : NULL;
    if (initialPreview != NULL) {
        if (!PublishAlgROI(initialPreview)) {
            LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Unable to publish initial ROI preview");
        }
        delete initialPreview;
    } else if (previewWanted && !g_flowFastMode) {
        LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Unable to create initial ROI preview");
        LogFile.WriteHeapInfo("ClassFlowAlignment-doFlow");
    }
#endif

    if (ImageTMP == NULL) {
        ImageTMP = new (std::nothrow) CImageBasis("tmpImage", ImageBasis);
        if (ImageTMP == NULL || !ImageTMP->ImageOkay()) {
            LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Can't allocate tmpImage -> Exec this round aborted!");
            LogFile.WriteHeapInfo("ClassFlowAlignment-doFlow");
            delete ImageTMP;
            ImageTMP = NULL;
            return false;
        }
    }

    delete AlignAndCutImage;
    AlignAndCutImage = new (std::nothrow) CAlignAndCutImage("AlignAndCutImage", ImageBasis, ImageTMP);
    if (AlignAndCutImage == NULL) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Can't allocate AlignAndCutImage -> Exec this round aborted!");
        LogFile.WriteHeapInfo("ClassFlowAlignment-doFlow");
        delete ImageTMP;
        ImageTMP = NULL;
        return false;
    }

    CRotateImage rt("rawImage", AlignAndCutImage, ImageTMP, initialflip);

    if (initialflip) {
        uint8_t* sourceImage = ImageBasis->RGBImageLock();
        if (sourceImage == NULL) {
            LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Unable to lock source image for initial flip");
            delete AlignAndCutImage;
            AlignAndCutImage = NULL;
            delete ImageTMP;
            ImageTMP = NULL;
            return false;
        }
        uint8_t* temporaryImage = ImageTMP->RGBImageLock();
        if (temporaryImage == NULL) {
            ImageBasis->RGBImageRelease();
            LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Unable to lock temporary image for initial flip");
            delete AlignAndCutImage;
            AlignAndCutImage = NULL;
            delete ImageTMP;
            ImageTMP = NULL;
            return false;
        }

        int _zw = ImageBasis->height;
        ImageBasis->height = ImageBasis->width;
        ImageBasis->width = _zw;

        _zw = ImageTMP->width;
        ImageTMP->width = ImageTMP->height;
        ImageTMP->height = _zw;

        ImageTMP->RGBImageRelease();
        ImageBasis->RGBImageRelease();
    }

    // Initial rotation, marker search and alignment in one image pass (pixel-identical result).
    // Flip, anti-aliasing and "save all files" (rot.jpg) keep the separate steps.
    const bool composite = (References[0].alignment_algo != 3) && !initialflip && !use_antialiasing && !SaveAllFiles;

    int64_t stepUs = esp_timer_get_time();
    if (!composite && ((initialrotate != 0) || initialflip)) {
        if (use_antialiasing) {
            rt.RotateAntiAliasing(initialrotate);
        }
        else {
            rt.Rotate(initialrotate);
        }

        if (SaveAllFiles) {
            AlignAndCutImage->SaveToFile(FormatFileName("/sdcard/img_tmp/rot.jpg"));
        }
    }

    initialRotateUs = esp_timer_get_time() - stepUs;
    stepUs = esp_timer_get_time();

    // no align algo if set to 3 = off //add disable aligment algo |01.2023
    bool searched = false;
    if (References[0].alignment_algo != 3) {
        // Fast mode without preview: only the ROIs are needed from the aligned image
        std::vector<composite_rect_t> roiRects;
        bool onlyROIs = false;
#ifdef ALGROI_LOAD_FROM_MEM_AS_JPG
        onlyROIs = composite && g_flowFastMode && !previewWanted;
#endif
        if (onlyROIs) {
            flowctrl.GetROIRects(roiRects, 2);
            onlyROIs = !roiRects.empty();
        }
        partialTransform = onlyROIs;
        const bool aligned = composite
            ? AlignAndCutImage->AlignComposite(&References[0], &References[1], initialrotate, onlyROIs ? &roiRects : NULL)
            : AlignAndCutImage->Align(&References[0], &References[1]);
        if (!aligned) {
            SaveReferenceAlignmentValues();
            searched = true;
        }
    } // no align
    alignUs = esp_timer_get_time() - stepUs;
    stepUs = esp_timer_get_time();

#ifdef ALGROI_LOAD_FROM_MEM_AS_JPG
    if (previewWanted || SaveAllFiles) {
        // no align algo if set to 3 = off => no draw ref //add disable aligment algo |01.2023
        if (References[0].alignment_algo != 3) {
            DrawRef(ImageTMP);
        }

        flowctrl.DigitDrawROI(ImageTMP);
        flowctrl.AnalogDrawROI(ImageTMP);
    }
    if (previewWanted) {
        ImageData *alignedPreview = ImageTMP->writeToMemoryAsJPG(90);
        if (alignedPreview != NULL) {
            if (!PublishAlgROI(alignedPreview)) {
                LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Unable to publish aligned ROI preview");
            }
            else if (g_flowFastMode && previewOnceRequested) {
                previewOnceRequested = false;
                previewSerial = previewSerial + 1;
            }
            delete alignedPreview;
        } else {
            LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Unable to create aligned ROI preview");
        }
    }
#endif

    if (SaveAllFiles) {
        AlignAndCutImage->SaveToFile(FormatFileName("/sdcard/img_tmp/alg.jpg"));
        ImageTMP->SaveToFile(FormatFileName("/sdcard/img_tmp/alg_roi.jpg"));
    }

    previewUs = esp_timer_get_time() - stepUs;

    // must be deleted to have memory space for loading tflite
    delete ImageTMP;
    ImageTMP = NULL;

    timingDetail = std::string(g_flowFastMode ? "fast mode, " : "") +
                   (composite ? (partialTransform ? "one pass ROIs only, " : "one pass, ") : "") +
                   "initial rotate " + std::to_string(initialRotateUs / 1000) +
                   (composite ? ", search areas " : ", snapshot ") + std::to_string(AlignAndCutImage->timeSnapshotUs / 1000) +
                   ", markers " + std::to_string(AlignAndCutImage->timeFindUs / 1000) + (searched ? " (searched)" : " (fast)") +
                   ", transform " + std::to_string(AlignAndCutImage->timeTransformUs / 1000) +
                   ", align total " + std::to_string(alignUs / 1000) +
                   ", preview/files " + std::to_string(previewUs / 1000) +
                   ", before " + std::to_string((esp_timer_get_time() - flowStartUs - initialRotateUs - alignUs - previewUs) / 1000);

    // no align algo if set to 3 = off => no draw ref //add disable aligment algo |01.2023
    if (References[0].alignment_algo != 3) {
        return LoadReferenceAlignmentValues();
    }

    return true;
}

void ClassFlowAlignment::SaveReferenceAlignmentValues()
{
    FILE *pFile;
    std::string zwtime, zwvalue;

    pFile = fopen(FileStoreRefAlignment.c_str(), "w");

    if (pFile == NULL) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "SaveReferenceAlignmentValues: Failed to open " + FileStoreRefAlignment);
        return;
    }

    if (strlen(zwtime.c_str()) == 0) {
        time_t rawtime;
        struct tm *timeinfo;
        char buffer[80];

        time(&rawtime);
        timeinfo = localtime(&rawtime);

        strftime(buffer, 80, "%Y-%m-%dT%H:%M:%S", timeinfo);
        zwtime = std::string(buffer);
    }

    fputs(zwtime.c_str(), pFile);
    fputs("\n", pFile);

    zwvalue = std::to_string(References[0].fastalg_x) + "\t" + std::to_string(References[0].fastalg_y);
    zwvalue = zwvalue + "\t" + std::to_string(References[0].fastalg_SAD) + "\t" + std::to_string(References[0].fastalg_min);
    zwvalue = zwvalue + "\t" + std::to_string(References[0].fastalg_max) + "\t" + std::to_string(References[0].fastalg_avg);
    fputs(zwvalue.c_str(), pFile);
    fputs("\n", pFile);

    zwvalue = std::to_string(References[1].fastalg_x) + "\t" + std::to_string(References[1].fastalg_y);
    zwvalue = zwvalue + "\t" + std::to_string(References[1].fastalg_SAD) + "\t" + std::to_string(References[1].fastalg_min);
    zwvalue = zwvalue + "\t" + std::to_string(References[1].fastalg_max) + "\t" + std::to_string(References[1].fastalg_avg);
    fputs(zwvalue.c_str(), pFile);
    fputs("\n", pFile);

    fclose(pFile);
}

bool ClassFlowAlignment::LoadReferenceAlignmentValues(void)
{
    FILE *pFile;
    char zw[1024];
    string zwvalue;
    std::vector<string> splitted;

    pFile = fopen(FileStoreRefAlignment.c_str(), "r");

    if (pFile == NULL) {
        return false;
    }

    fgets(zw, 1024, pFile);
    ESP_LOGD(TAG, "%s", zw);

    fgets(zw, 1024, pFile);
    splitted = ZerlegeZeile(std::string(zw), " \t");

    if (splitted.size() < 6) {
        fclose(pFile);
        return false;
    }

    References[0].fastalg_x = stoi(splitted[0]);
    References[0].fastalg_y = stoi(splitted[1]);
    References[0].fastalg_SAD = stof(splitted[2]);
    References[0].fastalg_min = stoi(splitted[3]);
    References[0].fastalg_max = stoi(splitted[4]);
    References[0].fastalg_avg = stof(splitted[5]);

    fgets(zw, 1024, pFile);
    splitted = ZerlegeZeile(std::string(zw));

    if (splitted.size() < 6) {
        fclose(pFile);
        return false;
    }

    References[1].fastalg_x = stoi(splitted[0]);
    References[1].fastalg_y = stoi(splitted[1]);
    References[1].fastalg_SAD = stof(splitted[2]);
    References[1].fastalg_min = stoi(splitted[3]);
    References[1].fastalg_max = stoi(splitted[4]);
    References[1].fastalg_avg = stof(splitted[5]);

    fclose(pFile);

    /*#ifdef DEBUG_DETAIL_ON
        std::string _zw = "\tLoadReferences[0]\tx,y:\t" + std::to_string(References[0].fastalg_x) + "\t" + std::to_string(References[0].fastalg_x);
        _zw = _zw + "\tSAD, min, max, avg:\t" + std::to_string(References[0].fastalg_SAD) + "\t" + std::to_string(References[0].fastalg_min);
        _zw = _zw + "\t" + std::to_string(References[0].fastalg_max) + "\t" + std::to_string(References[0].fastalg_avg);
        LogFile.WriteToDedicatedFile("/sdcard/alignment.txt", _zw);
        _zw = "\tLoadReferences[1]\tx,y:\t" + std::to_string(References[1].fastalg_x) + "\t" + std::to_string(References[1].fastalg_x);
        _zw = _zw + "\tSAD, min, max, avg:\t" + std::to_string(References[1].fastalg_SAD) + "\t" + std::to_string(References[1].fastalg_min);
        _zw = _zw + "\t" + std::to_string(References[1].fastalg_max) + "\t" + std::to_string(References[1].fastalg_avg);
        LogFile.WriteToDedicatedFile("/sdcard/alignment.txt", _zw);
    #endif*/

    return true;
}

void ClassFlowAlignment::DrawRef(CImageBasis *_zw)
{
    if (_zw->ImageOkay()) {
        _zw->drawRect(References[0].target_x, References[0].target_y, References[0].width, References[0].height, 255, 0, 0, 2);
        _zw->drawRect(References[1].target_x, References[1].target_y, References[1].width, References[1].height, 255, 0, 0, 2);
    }
}
