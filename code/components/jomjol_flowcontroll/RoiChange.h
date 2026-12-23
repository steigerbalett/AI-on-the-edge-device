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
#define ROI_SKIP_BLOCK_SIZE        4      // pixels, edge length of the blocks of roiMaxBlockDiff()
#define ROI_SKIP_BLOCK_DIFF_MAX    8.0f   // largest block deviation allowed for "same reading" (camera noise: up to about 7)
#define ROI_SKIP_MAX_REUSE         9      // after this many reused rounds the ROI is evaluated again in any case

typedef struct
{
    float meanDiff;     // mean absolute deviation after brightness correction
    int bigPermille;    // share of strongly changed values in 1/1000
} roi_change_t;

// Per channel mean and spread: the camera's exposure / white balance changes from round to round
// (brightness, contrast and colour cast). The current image is mapped onto the reference before comparing.
static inline void roiMatchExposure(const uint8_t *ref, const uint8_t *cur, int size, int channels, float *gain, float *shift)
{
    int pixels = size / channels;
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
}

static inline roi_change_t roiCompare(const uint8_t *ref, const uint8_t *cur, int size, int channels)
{
    roi_change_t r = {255.0f, 1000};
    if (ref == NULL || cur == NULL || size <= 0 || channels < 1 || channels > 4 || size % channels != 0)
        return r;

    float gain[4], shift[4];
    roiMatchExposure(ref, cur, size, channels, gain, shift);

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

/*
 * Largest deviation of a small block (mean of the signed deviations of its pixels, half overlapping blocks).
 * The mean over the whole ROI and the share of strongly changed pixels miss a thin or pale pointer: it covers only a
 * few pixels, on the demo images a pointer moving from 2.0 to 3.8 still counted as unchanged. Inside a block the noise
 * of the pixels averages out, but a moving edge shifts the whole block: a red pointer is noticed from 0.05 digits on.
 */
static inline float roiMaxBlockDiff(const uint8_t *ref, const uint8_t *cur, int width, int height, int channels)
{
    const int b = ROI_SKIP_BLOCK_SIZE;
    if (ref == NULL || cur == NULL || width < b || height < b || channels < 1 || channels > 4)
        return 255.0f;

    float gain[4], shift[4];
    roiMatchExposure(ref, cur, width * height * channels, channels, gain, shift);

    float largest = 0;
    for (int y = 0; y + b <= height; y += b / 2)
        for (int x = 0; x + b <= width; x += b / 2)
            for (int c = 0; c < channels; ++c)
            {
                float sum = 0;
                for (int j = y; j < y + b; ++j)
                    for (int i = x; i < x + b; ++i)
                    {
                        int k = (j * width + i) * channels + c;
                        sum += gain[c] * cur[k] + shift[c] - ref[k];
                    }
                float d = fabsf(sum) / (b * b);
                if (d > largest)
                    largest = d;
            }
    return largest;
}

#endif // ROICHANGE_H
