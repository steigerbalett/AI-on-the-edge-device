#pragma once

#ifndef ROICHANGE_H
#define ROICHANGE_H

#include <stdint.h>
#include <stdlib.h>

/*
 * Detects ROIs whose image did not change since their last neural network evaluation, so the
 * previous result can be used again (a digit network needs about 2 s per ROI on an ESP32).
 *
 * The images are compared pixel by pixel after removing the difference of the mean brightness
 * (flash LED / exposure). A ROI counts as unchanged if the mean deviation is small AND only very
 * few pixels deviate strongly: a moving digit drum or pointer changes a band of pixels a lot,
 * while camera noise changes all pixels a little.
 */

#define ROI_SKIP_MEAN_DIFF_MAX     3.0f   // mean absolute deviation (0..255) allowed for "unchanged"
#define ROI_SKIP_PIXEL_DIFF        40     // a pixel (channel value) deviating more than this counts as strongly changed
#define ROI_SKIP_BIG_PERMILLE      15     // at most this share (1/1000) of strongly changed values allowed
#define ROI_SKIP_MAX_REUSE         9      // after this many reused rounds the ROI is evaluated again in any case

typedef struct
{
    float meanDiff;     // mean absolute deviation after brightness correction
    int bigPermille;    // share of strongly changed values in 1/1000
} roi_change_t;

static inline roi_change_t roiCompare(const uint8_t *ref, const uint8_t *cur, int size)
{
    roi_change_t r = {255.0f, 1000};
    if (ref == NULL || cur == NULL || size <= 0)
        return r;

    long sumRef = 0, sumCur = 0;
    for (int i = 0; i < size; ++i)
    {
        sumRef += ref[i];
        sumCur += cur[i];
    }
    int offset = (int)((sumCur - sumRef) / size); // brightness difference

    long sumDiff = 0;
    int big = 0;
    for (int i = 0; i < size; ++i)
    {
        int d = abs((int)cur[i] - (int)ref[i] - offset);
        sumDiff += d;
        if (d > ROI_SKIP_PIXEL_DIFF)
            ++big;
    }
    r.meanDiff = (float)sumDiff / size;
    r.bigPermille = (int)((1000L * big) / size);
    return r;
}

static inline bool roiUnchanged(const roi_change_t &c)
{
    return c.meanDiff <= ROI_SKIP_MEAN_DIFF_MAX && c.bigPermille <= ROI_SKIP_BIG_PERMILLE;
}

#endif // ROICHANGE_H
