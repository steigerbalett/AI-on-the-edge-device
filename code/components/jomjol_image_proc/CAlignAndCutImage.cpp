#include "CAlignAndCutImage.h"
#include "CRotateImage.h"
#include "../stb/stb_image.h"
#include "ClassLogFile.h"

#include <math.h>
#include <algorithm>
#include <cstring>
#include <stdint.h>
#include <limits.h>
#include <new>
#include <esp_log.h>
#include "esp_timer.h"
#include "psram.h"

#include "../../include/defines.h"
#include "Helper.h"

static const char* TAG = "c_align_and_cut_image";

static bool getCutRectangle(int imageWidth, int imageHeight,
                             int x, int y, int requestedWidth, int requestedHeight,
                             int* right, int* bottom)
{
    if (right == NULL || bottom == NULL || imageWidth <= 0 || imageHeight <= 0 ||
        x < 0 || y < 0 || requestedWidth <= 0 || requestedHeight <= 0 ||
        x >= imageWidth || y >= imageHeight) return false;

    const int64_t requestedRight = static_cast<int64_t>(x) + requestedWidth;
    const int64_t requestedBottom = static_cast<int64_t>(y) + requestedHeight;
    *right = static_cast<int>(std::min<int64_t>(requestedRight, imageWidth));
    *bottom = static_cast<int>(std::min<int64_t>(requestedBottom, imageHeight));
    return *right > x && *bottom > y;
}

static bool getCutBufferSize(int width, int height, int channels, size_t* size)
{
    if (size == NULL || width <= 0 || height <= 0 || channels <= 0) return false;
    const size_t w = static_cast<size_t>(width);
    const size_t h = static_cast<size_t>(height);
    const size_t c = static_cast<size_t>(channels);
    if (w > SIZE_MAX / h || w * h > SIZE_MAX / c) return false;
    const size_t total = w * h * c;
    if (total > static_cast<size_t>(INT_MAX)) return false;
    *size = total;
    return true;
}

CAlignAndCutImage::CAlignAndCutImage(std::string _name, CImageBasis *_org, CImageBasis *_temp) : CImageBasis(_name)
{
    name = _name;
    rgb_image = _org->rgb_image;
    channels = _org->channels;
    width = _org->width;
    height = _org->height;
    bpp = _org->bpp;
    externalImage = true;   

    islocked = false; 

    ImageTMP = _temp;
}


bool CAlignAndCutImage::Align(RefInfo *_temp1, RefInfo *_temp2)
{
    int dx, dy;
    int r0_x, r0_y, r1_x, r1_y;
    bool isSimilar1, isSimilar2;

    if (_temp1 == NULL || _temp2 == NULL || rgb_image == NULL ||
        ImageTMP == NULL || !ImageTMP->ImageOkay() ||
        ImageTMP->width != width || ImageTMP->height != height ||
        ImageTMP->channels != channels) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Align: source image or snapshot workspace is unavailable");
        return false;
    }

    // Copy the source while briefly holding the image lock. The template search
    // then reads only this immutable snapshot and does not block HTTP image access.
    size_t snapshotSize = 0;
    if (!getCutBufferSize(width, height, channels, &snapshotSize)) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Align: invalid source image dimensions");
        return false;
    }

    int64_t t0 = esp_timer_get_time();
    timeSnapshotUs = timeFindUs = timeTransformUs = 0;
    uint8_t* source = RGBImageLock();
    if (source == NULL) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Align: unable to lock source image for snapshot");
        return false;
    }

    uint8_t* snapshot = ImageTMP->RGBImageLock();
    if (snapshot == NULL) {
        RGBImageRelease();
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Align: unable to lock snapshot workspace");
        return false;
    }

    std::memcpy(snapshot, source, snapshotSize);
    ImageTMP->RGBImageRelease();
    RGBImageRelease();

    int64_t t1 = esp_timer_get_time();
    timeSnapshotUs = t1 - t0;
    CFindTemplate* ft = new (std::nothrow) CFindTemplate(
        "align", snapshot, channels, width, height, bpp);
    if (ft == NULL) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "Align: unable to allocate template matcher");
        return false;
    }

    r0_x = _temp1->target_x;
    r0_y = _temp1->target_y;
    ESP_LOGD(TAG, "Before ft->FindTemplate(_temp1); %s", _temp1->image_file.c_str());
    isSimilar1 = ft->FindTemplate(_temp1, true);
    _temp1->width = ft->tpl_width;
    _temp1->height = ft->tpl_height;

    r1_x = _temp2->target_x;
    r1_y = _temp2->target_y;
    ESP_LOGD(TAG, "Before ft->FindTemplate(_temp2); %s", _temp2->image_file.c_str());
    isSimilar2 = ft->FindTemplate(_temp2, true);
    _temp2->width = ft->tpl_width;
    _temp2->height = ft->tpl_height;

    delete ft;
    int64_t t2 = esp_timer_get_time();
    timeFindUs = t2 - t1;

    dx = _temp1->target_x - _temp1->found_x;
    dy = _temp1->target_y - _temp1->found_y;

    r0_x += dx;
    r0_y += dy;

    r1_x += dx;
    r1_y += dy;

    float w_org, w_ist, d_winkel;

    w_org = atan2((float)(_temp2->found_y - _temp1->found_y), (float)(_temp2->found_x - _temp1->found_x));
    w_ist = atan2((float)(r1_y - r0_y), (float)(r1_x - r0_x));

    d_winkel = (w_ist - w_org) * 180 / M_PI;

    CRotateImage rt("Align", this, ImageTMP);
    rt.TranslateRotate(dx, dy, d_winkel, _temp1->target_x, _temp1->target_y);
    timeTransformUs = esp_timer_get_time() - t2;
    ESP_LOGD(TAG, "Alignment: dx %d - dy %d - rot %f", dx, dy, d_winkel);

    return (isSimilar1 && isSimilar2);
}

// Render the initially rotated image only where the marker search reads it:
// the search window of the marker plus the template size, and the "Fast" check position.
static void renderSearchArea(const uint8_t* raw, uint8_t* out, int w, int h, int ch,
                             const composite_rot_t &r0, RefInfo *_ref)
{
    // read the size from the file header every round: the reference image may have been replaced
    int tw = 0, th = 0, comp = 0;
    if (!stbi_info(_ref->image_file.c_str(), &tw, &th, &comp)) {
        tw = th = 0;
    }
    if (tw <= 0 || th <= 0 || _ref->search_x <= 0 || _ref->search_y <= 0) {
        compositeRenderR0Region(raw, out, w, h, ch, r0, 0, 0, w, h);   // unknown: whole image
        return;
    }
    const int64_t x0 = (int64_t)_ref->target_x - _ref->search_x;
    const int64_t y0 = (int64_t)_ref->target_y - _ref->search_y;
    const int64_t x1 = (int64_t)_ref->target_x + _ref->search_x + tw + 1;
    const int64_t y1 = (int64_t)_ref->target_y + _ref->search_y + th + 1;
    compositeRenderR0Region(raw, out, w, h, ch, r0,
                            (int)std::max<int64_t>(x0, 0), (int)std::max<int64_t>(y0, 0),
                            (int)std::min<int64_t>(x1, w), (int)std::min<int64_t>(y1, h));
    if (_ref->alignment_algo == 2 && _ref->fastalg_x > -1 && _ref->fastalg_y > -1) {
        compositeRenderR0Region(raw, out, w, h, ch, r0, _ref->fastalg_x, _ref->fastalg_y,
                                std::min(_ref->fastalg_x + tw + 1, w), std::min(_ref->fastalg_y + th + 1, h));
    }
}


bool CAlignAndCutImage::AlignComposite(RefInfo *_temp1, RefInfo *_temp2, float _initialAngle,
                                       const std::vector<composite_rect_t> *_onlyRects)
{
    if (_temp1 == NULL || _temp2 == NULL || rgb_image == NULL ||
        ImageTMP == NULL || !ImageTMP->ImageOkay() ||
        ImageTMP->width != width || ImageTMP->height != height ||
        ImageTMP->channels != channels) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "AlignComposite: source image or workspace is unavailable");
        return false;
    }
    size_t imageSize = 0;
    if (!getCutBufferSize(width, height, channels, &imageSize)) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "AlignComposite: invalid source image dimensions");
        return false;
    }

    int64_t t0 = esp_timer_get_time();
    timeSnapshotUs = timeFindUs = timeTransformUs = 0;
    const composite_rot_t r0 = compositeRotation(_initialAngle, width / 2, height / 2);

    // 1. initially rotated image, only inside the marker search areas (into the workspace)
    uint8_t* source = RGBImageLock();
    if (source == NULL) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "AlignComposite: unable to lock source image");
        return false;
    }
    uint8_t* work = ImageTMP->RGBImageLock();
    if (work == NULL) {
        RGBImageRelease();
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "AlignComposite: unable to lock workspace");
        return false;
    }
    renderSearchArea(source, work, width, height, channels, r0, _temp1);
    renderSearchArea(source, work, width, height, channels, r0, _temp2);
    ImageTMP->RGBImageRelease();
    RGBImageRelease();

    int64_t t1 = esp_timer_get_time();
    timeSnapshotUs = t1 - t0;

    // 2. marker search, exactly as in Align()
    CFindTemplate* ft = new (std::nothrow) CFindTemplate("align", work, channels, width, height, bpp);
    if (ft == NULL) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "AlignComposite: unable to allocate template matcher");
        return false;
    }
    int r0_x = _temp1->target_x;
    int r0_y = _temp1->target_y;
    bool isSimilar1 = ft->FindTemplate(_temp1, true);
    _temp1->width = ft->tpl_width;
    _temp1->height = ft->tpl_height;

    int r1_x = _temp2->target_x;
    int r1_y = _temp2->target_y;
    bool isSimilar2 = ft->FindTemplate(_temp2, true);
    _temp2->width = ft->tpl_width;
    _temp2->height = ft->tpl_height;
    delete ft;

    int64_t t2 = esp_timer_get_time();
    timeFindUs = t2 - t1;

    int dx = _temp1->target_x - _temp1->found_x;
    int dy = _temp1->target_y - _temp1->found_y;
    r0_x += dx;
    r0_y += dy;
    r1_x += dx;
    r1_y += dy;

    float w_org = atan2((float)(_temp2->found_y - _temp1->found_y), (float)(_temp2->found_x - _temp1->found_x));
    float w_ist = atan2((float)(r1_y - r0_y), (float)(r1_x - r0_x));
    float d_winkel = (w_ist - w_org) * 180 / M_PI;

    // 3. initial rotation + translation + alignment rotation in one pass, then back into the source
    const composite_rot_t ra = compositeRotation(d_winkel, _temp1->target_x, _temp1->target_y);
    source = RGBImageLock();
    if (source == NULL) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "AlignComposite: unable to lock source image for transform");
        return false;
    }
    work = ImageTMP->RGBImageLock();
    if (work == NULL) {
        RGBImageRelease();
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "AlignComposite: unable to lock workspace for transform");
        return false;
    }
    if (_onlyRects == NULL) {
        compositeRenderFinal(source, work, width, height, channels, r0, ra, dx, dy);
        std::memcpy(source, work, imageSize);
    }
    else {
        // all areas are read from the unchanged source first, then copied back
        for (const composite_rect_t &r : *_onlyRects) {
            compositeRenderFinalRegion(source, work, width, height, channels, r0, ra, dx, dy, r.x0, r.y0, r.x1, r.y1);
        }
        for (const composite_rect_t &r : *_onlyRects) {
            const int x0 = std::max(r.x0, 0), x1 = std::min(r.x1, width);
            const int y0 = std::max(r.y0, 0), y1 = std::min(r.y1, height);
            if (x1 <= x0) continue;
            const size_t rowBytes = static_cast<size_t>(x1 - x0) * channels;
            for (int y = y0; y < y1; ++y) {
                const size_t offset = (static_cast<size_t>(y) * width + x0) * channels;
                std::memcpy(source + offset, work + offset, rowBytes);
            }
        }
    }
    ImageTMP->RGBImageRelease();
    RGBImageRelease();

    timeTransformUs = esp_timer_get_time() - t2;
    ESP_LOGD(TAG, "AlignComposite: init %f, dx %d - dy %d - rot %f", _initialAngle, dx, dy, d_winkel);

    return (isSimilar1 && isSimilar2);
}

void CAlignAndCutImage::CutAndSave(std::string _template1, int x1, int y1, int dx, int dy)
{
    if (rgb_image == NULL || channels <= 0) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "CutAndSave: source image is not available");
        return;
    }

    int x2 = 0, y2 = 0;
    if (!getCutRectangle(width, height, x1, y1, dx, dy, &x2, &y2)) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "CutAndSave: invalid crop rectangle");
        return;
    }
    const int cropWidth = x2 - x1;
    const int cropHeight = y2 - y1;
    size_t bufferSize = 0;
    if (!getCutBufferSize(cropWidth, cropHeight, channels, &bufferSize)) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "CutAndSave: crop size overflow");
        return;
    }

    uint8_t* source = RGBImageLock();
    if (source == NULL) {
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "CutAndSave: source image is locked");
        return;
    }
    uint8_t* output = static_cast<uint8_t*>(malloc_psram_heap(
        std::string(TAG) + "->odata", bufferSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (output == NULL) {
        RGBImageRelease();
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "CutAndSave: PSRAM allocation failed");
        return;
    }

    const size_t rowBytes = static_cast<size_t>(cropWidth) * static_cast<size_t>(channels);
    for (int row = 0; row < cropHeight; ++row) {
        const size_t sourceOffset = (static_cast<size_t>(y1 + row) * static_cast<size_t>(width) +
                                     static_cast<size_t>(x1)) * static_cast<size_t>(channels);
        std::memcpy(output + static_cast<size_t>(row) * rowBytes, source + sourceOffset, rowBytes);
    }

#ifdef STBI_ONLY_JPEG
    stbi_write_jpg(_template1.c_str(), cropWidth, cropHeight, channels, output, 100);
#else
    stbi_write_bmp(_template1.c_str(), cropWidth, cropHeight, channels, output);
#endif

    RGBImageRelease();
    free_psram_heap(std::string(TAG) + "->odata", output);
}

bool CAlignAndCutImage::CutAndSave(int x1, int y1, int dx, int dy, CImageBasis *_target)
{
    if (_target == NULL || rgb_image == NULL || channels <= 0) return false;

    int x2 = 0, y2 = 0;
    if (!getCutRectangle(width, height, x1, y1, dx, dy, &x2, &y2)) return false;
    const int cropWidth = x2 - x1;
    const int cropHeight = y2 - y1;
    size_t cropBufferSize = 0;
    if (!getCutBufferSize(cropWidth, cropHeight, channels, &cropBufferSize)) return false;
    if (_target->height != cropHeight || _target->width != cropWidth ||
        _target->channels != channels || !_target->ImageOkay()) {
        ESP_LOGD(TAG, "CAlignAndCutImage::CutAndSave - Image size does not match!");
        return false;
    }

    uint8_t* output = _target->RGBImageLock();
    if (output == NULL) return false;
    uint8_t* source = RGBImageLock();
    if (source == NULL) {
        _target->RGBImageRelease();
        return false;
    }

    const size_t rowBytes = static_cast<size_t>(cropWidth) * static_cast<size_t>(channels);
    for (int row = 0; row < cropHeight; ++row) {
        const size_t sourceOffset = (static_cast<size_t>(y1 + row) * static_cast<size_t>(width) +
                                     static_cast<size_t>(x1)) * static_cast<size_t>(channels);
        std::memcpy(output + static_cast<size_t>(row) * rowBytes, source + sourceOffset, rowBytes);
    }

    RGBImageRelease();
    _target->RGBImageRelease();
    return true;
}

CImageBasis* CAlignAndCutImage::CutAndSave(int x1, int y1, int dx, int dy)
{
    if (rgb_image == NULL || channels <= 0) return NULL;
    int x2 = 0, y2 = 0;
    if (!getCutRectangle(width, height, x1, y1, dx, dy, &x2, &y2)) return NULL;
    const int cropWidth = x2 - x1;
    const int cropHeight = y2 - y1;
    size_t bufferSize = 0;
    if (!getCutBufferSize(cropWidth, cropHeight, channels, &bufferSize)) return NULL;

    uint8_t* source = RGBImageLock();
    if (source == NULL) return NULL;
    uint8_t* output = static_cast<uint8_t*>(malloc_psram_heap(
        std::string(TAG) + "->odata", bufferSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (output == NULL) {
        RGBImageRelease();
        LogFile.WriteToFile(ESP_LOG_ERROR, TAG, "CutAndSave: PSRAM allocation failed");
        return NULL;
    }

    const size_t rowBytes = static_cast<size_t>(cropWidth) * static_cast<size_t>(channels);
    for (int row = 0; row < cropHeight; ++row) {
        const size_t sourceOffset = (static_cast<size_t>(y1 + row) * static_cast<size_t>(width) +
                                     static_cast<size_t>(x1)) * static_cast<size_t>(channels);
        std::memcpy(output + static_cast<size_t>(row) * rowBytes, source + sourceOffset, rowBytes);
    }
    RGBImageRelease();

    CImageBasis* result = new (std::nothrow) CImageBasis("CutAndSave", output, channels, cropWidth, cropHeight, bpp);
    if (result == NULL) {
        free_psram_heap(std::string(TAG) + "->odata (unowned)", output);
        return NULL;
    }
    if (!result->SetIndepended()) {
        delete result;
        free_psram_heap(std::string(TAG) + "->odata (invalid result)", output);
        return NULL;
    }
    // SetIndepended copied the externally-owned crop into its own managed PSRAM block.
    free_psram_heap(std::string(TAG) + "->odata (transferred)", output);
    return result;
}
