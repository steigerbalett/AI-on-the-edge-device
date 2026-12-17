#pragma once

#ifndef READINGDIAGNOSTICS_H
#define READINGDIAGNOSTICS_H

#include <string>

class ClassFlowControll;
class ClassFlowAlignment;
class ClassFlowCNNGeneral;

/*
 * Rejected readings ([Debug] SaveRejectedReadings, default false; idea from the fork of philipthamm, own
 * implementation): when a round is rejected (Neg. Rate, Rate too high, value guard, ...), the aligned image,
 * the ROI images with the predictions and the readings are saved in /sdcard/log/diagnostics/<time>/.
 * The next accepted reading is added as next.json. At most 60 rounds are kept (oldest removed).
 * The page "Rejected Readings" shows them, takes the correct labels and exports a training ZIP.
 * Nothing is written for accepted rounds (no extra SD card wear).
 */
namespace ReadingDiagnostics {
    void setEnabled(bool enabled);
    bool isEnabled();
    void finishRound(ClassFlowControll &flow, ClassFlowAlignment *alignment,
                     ClassFlowCNNGeneral *digits, ClassFlowCNNGeneral *analog);
}

#endif // READINGDIAGNOSTICS_H
