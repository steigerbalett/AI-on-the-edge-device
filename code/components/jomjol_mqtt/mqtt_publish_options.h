#pragma once

#ifndef MQTT_PUBLISH_OPTIONS_H
#define MQTT_PUBLISH_OPTIONS_H

/* [MQTT] Publish*: which topics are sent (and announced to Home Assistant). value is always sent. */
struct mqtt_publish_options_t {
    bool rawValue = false;          // PublishRawValue: <number>/raw
    bool error = true;              // PublishError: <number>/error (HA "Error" and "Problem")
    bool rate = true;               // PublishRate: <number>/rate, rate_per_time_unit
    bool changeAbsolute = true;     // PublishChangeAbsolute: <number>/changeabsolut, rate_per_digitization_round
    bool timestamp = true;          // PublishTimestamp: <number>/timestamp
    bool json = true;               // PublishJson: <number>/json
    bool leak = true;               // PublishLeak: <number>/leak (binary sensor "Leak")
    bool leakTimes = true;          // PublishLeakTimes: <number>/leak_moving_hours, leak_low_flow_hours
    bool systemData = true;         // PublishSystemData: uptime, freeMem, freeMemInternal, largestBlockInternal, wifiRSSI, CPUtemp
};

#endif // MQTT_PUBLISH_OPTIONS_H
