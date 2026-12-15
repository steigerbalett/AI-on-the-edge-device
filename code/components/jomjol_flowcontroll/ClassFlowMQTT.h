#ifdef ENABLE_MQTT

#pragma once

#ifndef CLASSFFLOWMQTT_H
#define CLASSFFLOWMQTT_H

#include "ClassFlow.h"

#include "ClassFlowPostProcessing.h"
#include "mqtt_publish_options.h"

#include <string>

class ClassFlowMQTT :
    public ClassFlow
{
protected:
    std::string uri, topic, topicError, clientname, topicRate, topicTimeStamp, topicUptime, topicFreeMem;
    std::string OldValue;
	ClassFlowPostProcessing* flowpostprocessing;  
    std::string user, password; 
    std::string caCertFilename, clientCertFilename, clientKeyFilename;
    bool validateServerCert;
    bool SetRetainFlag;
    mqtt_publish_options_t publish;     // [MQTT] PublishRawValue, PublishError, PublishRate, ... : topics sent
    bool disabledTopicsCleared;         // retained values of topics not sent removed from the broker once
    int keepAlive; // Seconds
    float roundInterval; // Minutes
    std::string maintopic, domoticzintopic; 
	void SetInitialParameter(void);        
    void handleIdx(string _decsep, string _value);
    void clearTopic(const std::string &_topic, int _qos);

public:
    ClassFlowMQTT();
    ClassFlowMQTT(std::vector<ClassFlow*>* lfc);
    ClassFlowMQTT(std::vector<ClassFlow*>* lfc, ClassFlow *_prev);

    bool Start(float AutoInterval);

    bool ReadParameter(FILE* pfile, string& aktparamgraph);
    bool doFlow(string time);
    string name(){return "ClassFlowMQTT";};
};
#endif //CLASSFFLOWMQTT_H
#endif //ENABLE_MQTT