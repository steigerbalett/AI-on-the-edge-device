#include "ReadingDiagnostics.h"

#include "ClassFlowControll.h"
#include "ClassFlowAlignment.h"
#include "ClassFlowCNNGeneral.h"
#include "ClassLogFile.h"
#include "Helper.h"
#include "time_sntp.h"
#include "../../include/defines.h"

#include <algorithm>
#include <cstdio>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#include "esp_timer.h"

static const char *TAG = "DIAGNOSTICS";

namespace {
const std::string root = "/sdcard/log/diagnostics";
constexpr size_t maxCaptures = 60;

bool enabled = false;
bool initialized = false;
std::vector<std::string> captures;          // folders, oldest first
std::vector<std::string> waitingForNext;    // folders without next.json
std::string previousAccepted;               // readings JSON of the last accepted round

bool isCaptureName(const std::string &name)
{
    return name.size() == 15 && name[8] == '-' && name.find_first_not_of("0123456789-") == std::string::npos;
}

bool fileExists(const std::string &path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

bool writeText(const std::string &path, const std::string &text)
{
    FILE *f = fopen(path.c_str(), "wb");
    if (f == NULL) {
        return false;
    }
    bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
    ok = (fclose(f) == 0) && ok;
    if (!ok) {
        unlink(path.c_str());
    }
    return ok;
}

std::string jsonString(const std::string &in)
{
    std::string out = "\"";
    for (char c : in) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        }
        else if ((unsigned char)c >= 0x20) {
            out += c;
        }
    }
    return out + "\"";
}

std::string readingsJson(ClassFlowControll &flow)
{
    std::string json = flow.getJSON();
    return json.empty() ? "{}" : json;
}

void initialize()
{
    if (initialized) {
        return;
    }
    initialized = true;
    MakeDir("/sdcard/log");
    MakeDir(root);
    if (fileExists(root + "/pending")) {
        removeFolder((root + "/pending").c_str(), TAG);     // left over from a reset while saving
    }
    DIR *dir = opendir(root.c_str());
    if (dir == NULL) {
        return;
    }
    while (struct dirent *entry = readdir(dir)) {
        std::string name = entry->d_name;
        if (!isCaptureName(name)) {
            continue;
        }
        std::string folder = root + "/" + name;
        captures.push_back(folder);
        if (!fileExists(folder + "/next.json")) {
            waitingForNext.push_back(folder);
        }
    }
    closedir(dir);
    std::sort(captures.begin(), captures.end());
}

void prune()
{
    while (captures.size() > maxCaptures) {
        std::string oldest = captures.front();
        captures.erase(captures.begin());
        waitingForNext.erase(std::remove(waitingForNext.begin(), waitingForNext.end(), oldest), waitingForNext.end());
        removeFolder(oldest.c_str(), TAG);
    }
}

void saveImage(CImageBasis *image, const std::string &path)
{
    if (image != NULL && image->rgb_image != NULL) {
        image->SaveToFile(path);
    }
}

std::string saveRegions(ClassFlowCNNGeneral *flow, const std::string &folder, const char *kind)
{
    std::string json;
    if (flow == NULL) {
        return json;
    }
    t_CNNType type = flow->getCNNType();
    for (int g = 0; g < flow->getNumberGENERAL(); ++g) {
        general *group = flow->GetGENERAL(g);
        for (size_t i = 0; i < group->ROI.size(); ++i) {
            roi *r = group->ROI[i];
            if (r->image_org == NULL) {
                continue;
            }
            std::string stem = std::string(kind) + "-" + std::to_string(g) + "-" + std::to_string(i);
            saveImage(r->image_org, folder + "/" + stem + ".jpg");
            saveImage(r->image, folder + "/" + stem + "-input.jpg");

            double prediction = (type == Digit) ? r->result_klasse : r->result_float;
            json += std::string(json.empty() ? "" : ",") + "{\"group\":" + jsonString(group->name) +
                    ",\"name\":" + jsonString(r->name) + ",\"kind\":\"" + kind + "\"" +
                    ",\"model\":" + jsonString(flow->getModelPath()) +
                    ",\"prediction\":" + std::to_string(prediction) +
                    ",\"model_rejected\":" + (r->isReject ? "true" : "false") +
                    ",\"used_for_value\":" + (r->hidden ? "false" : "true") +
                    ",\"analysed\":" + (r->analyze ? "true" : "false") +
                    ",\"counterclockwise\":" + (r->CCW ? "true" : "false") +
                    ",\"image\":\"" + stem + ".jpg\",\"input\":\"" + stem + "-input.jpg\"" +
                    ",\"bounds_xywh\":[" + std::to_string(r->posx) + "," + std::to_string(r->posy) + "," +
                    std::to_string(r->deltax) + "," + std::to_string(r->deltay) + "]}";
        }
    }
    return json;
}
} // namespace

namespace ReadingDiagnostics {

void setEnabled(bool _enabled)
{
    if (_enabled && !enabled) {
        LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Rejected readings are saved in " + root);
    }
    enabled = _enabled;
}

bool isEnabled()
{
    return enabled;
}

void finishRound(ClassFlowControll &flow, ClassFlowAlignment *alignment,
                 ClassFlowCNNGeneral *digits, ClassFlowCNNGeneral *analog)
{
    if (!enabled) {
        return;
    }
    initialize();

    const std::vector<NumberPost *> &numbers = flow.getNumbers();
    bool rejected = std::any_of(numbers.begin(), numbers.end(), [](const NumberPost *n) {
        return !n->ErrorMessageText.empty() && n->ErrorMessageText != "no error";
    });
    std::string time = getCurrentTimeString(LOGFILE_TIME_FORMAT);

    if (!rejected) {
        bool accepted = !numbers.empty() && std::all_of(numbers.begin(), numbers.end(), [](const NumberPost *n) {
            return n->ErrorMessageText == "no error" && !n->ReturnValue.empty();
        });
        if (accepted) {
            previousAccepted = readingsJson(flow);
            std::string next = "{\"round\":\"" + time + "\",\"readings\":" + previousAccepted + "}";
            waitingForNext.erase(std::remove_if(waitingForNext.begin(), waitingForNext.end(), [&](const std::string &folder) {
                return writeText(folder + "/next.json", next);
            }), waitingForNext.end());
        }
        return;
    }

    if (!getTimeIsSet() || !isCaptureName(time)) {
        return;     // folder names need the time
    }
    int64_t startUs = esp_timer_get_time();
    std::string folder = root + "/pending";
    std::string destination = root + "/" + time;
    if (fileExists(destination)) {
        return;     // a second rejected round in the same second
    }
    if (fileExists(folder)) {
        removeFolder(folder.c_str(), TAG);
    }
    if (!MakeDir(folder)) {
        LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Could not create " + folder);
        return;
    }

    std::string alignmentJson = "{}";
    if (alignment != NULL) {
        saveImage(alignment->GetAlignAndCutImage(), folder + "/aligned.jpg");
        alignmentJson = alignment->getDiagnosticsJson();
    }

    std::string regions = saveRegions(digits, folder, "digit");
    std::string analogRegions = saveRegions(analog, folder, "analog");
    if (!analogRegions.empty()) {
        regions += (regions.empty() ? "" : ",") + analogRegions;
    }

    std::string record = "{\"round\":\"" + time + "\",\"readings\":" + readingsJson(flow) +
                         (previousAccepted.empty() ? "" : ",\"previous\":" + previousAccepted) +
                         ",\"alignment\":" + alignmentJson + ",\"regions\":[" + regions + "]}";

    if (writeText(folder + "/reading.json", record) && rename(folder.c_str(), destination.c_str()) == 0) {
        captures.push_back(destination);
        waitingForNext.push_back(destination);
        prune();
        LogFile.WriteToFile(ESP_LOG_INFO, TAG, "Rejected reading saved: " + destination + " (" +
                            std::to_string((esp_timer_get_time() - startUs) / 1000) + " ms)");
    }
    else {
        LogFile.WriteToFile(ESP_LOG_WARN, TAG, "Could not save the rejected reading");
        removeFolder(folder.c_str(), TAG);
    }
}

} // namespace ReadingDiagnostics
