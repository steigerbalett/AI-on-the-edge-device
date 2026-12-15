#ifdef ENABLE_MQTT

#pragma once

#ifndef SERVERMQTT_H
#define SERVERMQTT_H

#include "ClassFlowDefineTypes.h"
#include "mqtt_publish_options.h"

void SetHomeassistantDiscoveryEnabled(bool enabled);
void mqttServer_setPublishOptions(const mqtt_publish_options_t &_options);
void mqttServer_setParameter(std::vector<NumberPost*>* _NUMBERS, int interval, float roundInterval);
void mqttServer_setMeterType(std::string meterType, std::string valueUnit, std::string timeUnit,std::string rateUnit);
void setMqtt_Server_Retain(bool SetRetainFlag);
void mqttServer_setMainTopic( std::string maintopic);
void mqttServer_setDmoticzInTopic( std::string domoticzintopic);


std::string mqttServer_getMainTopic();

void register_server_mqtt_uri(httpd_handle_t server);

bool publishSystemData(int qos);

std::string getTimeUnit(void);
void GotConnected(std::string maintopic, bool SetRetainFlag);
esp_err_t sendDiscovery_and_static_Topics(void);
void scheduleDiscoveryAndStaticTopics(void); // sent after the next round

std::string createNodeId(std::string &topic);

#endif //SERVERMQTT_H
#endif //ENABLE_MQTT