#pragma once

#ifndef FLOWFASTMODE_H
#define FLOWFASTMODE_H

/*
 * Fast mode ([AutoTimer] FastMode / Continuous), set when the configuration is read.
 * - wait before the picture 0.5 s instead of WaitBeforeTakingPicture
 * - alignment transforms only the ROIs (no full image)
 * - no automatic preview: the GUI asks for one image with /preview?request=1
 * - Continuous: the next round starts right after the previous one (Interval is ignored)
 */
extern volatile bool g_flowFastMode;
extern volatile bool g_flowContinuous;     // only effective together with g_flowFastMode

#define FASTMODE_WAIT_BEFORE_PICTURE_MS 500

#endif // FLOWFASTMODE_H
