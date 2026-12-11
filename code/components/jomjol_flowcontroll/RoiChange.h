#pragma once

#ifndef ROICHANGE_H
#define ROICHANGE_H

#include <stdint.h>
#include <stdlib.h>
#include <math.h>

/*
 * Detects ROIs whose image did not change since their last neural network evaluation, so the
 * previous result can be used again (a digit network needs about 2 s per ROI on an ESP32).
 *
 * The images are compared pixel by pixel after matching mean and spread of every colour channel
 * (exposure, contrast and white balance of the camera change from round to round). A ROI counts as unchanged if the mean deviation is small AND only very
 * few pixels deviate strongly: a moving digit drum or pointer changes a band of pixels a lot,
 * while camera noise changes all pixels a little.
 */

#define ROI_SKIP_MEAN_DIFF_MAX     4.0f   // mean absolute deviation (0..255) allowed for "unchanged"
#define ROI_SKIP_PIXEL_DIFF        40     // a pixel (channel value) deviating more than this counts as strongly changed
#define ROI_SKIP_BIG_PERMILLE      15     // at most this share (1/1000) of strongly changed values allowed
#define ROI_SKIP_MAX_REUSE         9      // after this many reused rounds the ROI is evaluated again in any case

typedef struct
{
    float meanDiff;     // mean absolute deviation after brightness correction
    int bigPermille;    // share of strongly changed values in 1/1000
} roi_change_t;

static inline roi_change_t roiCompare(const uint8_t *ref, const uint8_t *cur, int size, int channels)
{
    roi_change_t r = {255.0f, 1000};
    if (ref == NULL || cur == NULL || size <= 0 || channels < 1 || channels > 4 || size % channels != 0)
        return r;

    // Per channel mean and spread: the camera's exposure / white balance changes from round to round
    // (brightness, contrast and colour cast). The current image is mapped onto the reference before comparing.
    int pixels = size / channels;
    float gain[4], shift[4];
    for (int c = 0; c < channels; ++c)
    {
        double sr = 0, sc = 0, qr = 0, qc = 0;
        for (int i = c; i < size; i += channels)
        {
            sr += ref[i];
            sc += cur[i];
            qr += (double)ref[i] * ref[i];
            qc += (double)cur[i] * cur[i];
        }
        double mr = sr / pixels, mc = sc / pixels;
        double vr = qr / pixels - mr * mr, vc = qc / pixels - mc * mc;
        double g = (vc > 4.0 && vr > 4.0) ? sqrt(vr / vc) : 1.0;
        if (g < 0.5) g = 0.5;      // more than a factor 2 is not an exposure change any more
        if (g > 2.0) g = 2.0;
        gain[c] = (float)g;
        shift[c] = (float)(mr - g * mc);
    }

    double sumDiff = 0;
    int big = 0;
    for (int i = 0; i < size; ++i)
    {
        int c = i % channels;
        float d = fabsf(gain[c] * cur[i] + shift[c] - ref[i]);
        sumDiff += d;
        if (d > ROI_SKIP_PIXEL_DIFF)
            ++big;
    }
    r.meanDiff = (float)(sumDiff / size);
    r.bigPermille = (int)((1000L * big) / size);
    return r;
}

static inline bool roiUnchanged(const roi_change_t &c)
{
    return c.meanDiff <= ROI_SKIP_MEAN_DIFF_MAX && c.bigPermille <= ROI_SKIP_BIG_PERMILLE;
}

#endif // ROICHANGE_H
