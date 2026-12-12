#pragma once

#ifndef COMPOSITETRANSFORM_H
#define COMPOSITETRANSFORM_H

#include <stdint.h>
#include <math.h>

/*
 * Alignment in one pass over the image.
 *
 * Before, every round the full camera image was
 *   1. rotated by the configured initial angle (InitialRotate),
 *   2. translated and 3. rotated by the alignment result,
 * each step reading the whole image, writing a temporary image and copying it back.
 *
 * Here the three nearest-neighbour mappings are chained per output pixel, with exactly the same
 * arithmetic (float matrix, truncation, fill outside) as CRotateImage::Rotate() / Translate().
 * The result is identical, pixel for pixel. The marker search only needs the initially rotated
 * image inside the search windows, so only those windows are rendered for it.
 */

#define COMPOSITE_FILL_VALUE 0      // same as FILL_VALUE in CRotateImage.cpp

struct composite_rot_t
{
    bool active;        // false = identity (angle 0: CRotateImage::Rotate() leaves the image unchanged)
    float m[2][3];
};

// Matrix exactly as in CRotateImage::Rotate(_angle, _centerx, _centery) without flip
static inline composite_rot_t compositeRotation(float _angle, int _centerx, int _centery)
{
    composite_rot_t r;
    r.active = (_angle != 0);
    float x_center = _centerx;
    float y_center = _centery;
    _angle = _angle / 180 * M_PI;
    r.m[0][0] = cos(_angle);
    r.m[0][1] = sin(_angle);
    r.m[0][2] = (1 - r.m[0][0]) * x_center - r.m[0][1] * y_center;
    r.m[1][0] = -r.m[0][1];
    r.m[1][1] = r.m[0][0];
    r.m[1][2] = r.m[0][1] * x_center + (1 - r.m[0][0]) * y_center;
    return r;
}

// One rotation step: target pixel (x, y) -> source pixel. false = outside (filled)
static inline bool compositeRotateMap(const composite_rot_t &r, int x, int y, int w, int h, int &xs, int &ys)
{
    if (!r.active)
    {
        xs = x;
        ys = y;
        return true;
    }
    xs = int(r.m[0][0] * x + r.m[0][1] * y);
    ys = int(r.m[1][0] * x + r.m[1][1] * y);
    xs += int(r.m[0][2]);
    ys += int(r.m[1][2]);
    return (xs >= 0) && (xs < w) && (ys >= 0) && (ys < h);
}

// Pixel of the initially rotated image R0 at (x, y), read from the raw image
static inline void compositeR0Pixel(const uint8_t *raw, int w, int h, int ch, const composite_rot_t &r0,
                                    int x, int y, uint8_t *out)
{
    int xs, ys;
    if (compositeRotateMap(r0, x, y, w, h, xs, ys))
    {
        const uint8_t *p = raw + ch * (ys * w + xs);
        for (int c = 0; c < ch; ++c)
            out[c] = p[c];
    }
    else
    {
        for (int c = 0; c < ch; ++c)
            out[c] = COMPOSITE_FILL_VALUE;
    }
}

// Render R0 inside [x0, x1) x [y0, y1) into out (full image layout)
static inline void compositeRenderR0Region(const uint8_t *raw, uint8_t *out, int w, int h, int ch,
                                           const composite_rot_t &r0, int x0, int y0, int x1, int y1)
{
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
            compositeR0Pixel(raw, w, h, ch, r0, x, y, out + ch * (y * w + x));
}

struct composite_rect_t
{
    int x0, y0, x1, y1;     // [x0, x1) x [y0, y1)
};

// Final image inside [x0, x1) x [y0, y1): Rotate(alignment) of Translate(dx, dy) of R0, read from the raw image
static inline void compositeRenderFinalRegion(const uint8_t *raw, uint8_t *out, int w, int h, int ch,
                                              const composite_rot_t &r0, const composite_rot_t &ra, int dx, int dy,
                                              int x0, int y0, int x1, int y1)
{
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
        {
            uint8_t *p_target = out + ch * (y * w + x);
            int xt, yt;
            // alignment rotation reads the translated image
            if (!compositeRotateMap(ra, x, y, w, h, xt, yt))
            {
                for (int c = 0; c < ch; ++c)
                    p_target[c] = COMPOSITE_FILL_VALUE;
                continue;
            }
            // translation reads R0 (Translate(): source = target - d)
            int xr = xt - dx, yr = yt - dy;
            if ((xr < 0) || (xr >= w) || (yr < 0) || (yr >= h))
            {
                for (int c = 0; c < ch; ++c)
                    p_target[c] = COMPOSITE_FILL_VALUE;
                continue;
            }
            compositeR0Pixel(raw, w, h, ch, r0, xr, yr, p_target);
        }
}

// Whole final image
static inline void compositeRenderFinal(const uint8_t *raw, uint8_t *out, int w, int h, int ch,
                                        const composite_rot_t &r0, const composite_rot_t &ra, int dx, int dy)
{
    compositeRenderFinalRegion(raw, out, w, h, ch, r0, ra, dx, dy, 0, 0, w, h);
}

#endif // COMPOSITETRANSFORM_H
