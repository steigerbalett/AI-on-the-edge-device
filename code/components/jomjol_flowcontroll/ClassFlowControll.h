#pragma once

#ifndef CLASSFLOWCONTROLL_H
#define CLASSFLOWCONTROLL_H

#include <string>
#include <mutex>
#include <map>
#include <stdint.h>

#include "ClassFlow.h"
#include "ClassFlowTakeImage.h"
#include "ClassFlowAlignment.h"
#include "ClassFlowCNNGeneral.h"
#include "ClassFlowPostProcessing.h"
#ifdef ENABLE_MQTT
	#include "ClassFlowMQTT.h"
#endif //ENABLE_MQTT
#ifdef ENABLE_INFLUXDB
	#include "ClassFlowInfluxDB.h"
	#include "ClassFlowInfluxDBv2.h"
#endif //ENABLE_INFLUXDB
#ifdef ENABLE_WEBHOOK
	#include "ClassFlowWebhook.h"
#endif //ENABLE_WEBHOOK
#include "ClassFlowCNNGeneral.h"

class ClassFlowControll :
    public ClassFlow
{
protected:
	std::vector<ClassFlow*> FlowControll;
	ClassFlowPostProcessing* flowpostprocessing;
	ClassFlowAlignment* flowalignment;	
	ClassFlowCNNGeneral* flowanalog;
	ClassFlowCNNGeneral* flowdigit;
//	ClassFlowDigit* flowdigit;
	ClassFlowTakeImage* flowtakeimage;
	ClassFlow* CreateClassFlow(std::string _type);

	bool AutoStart;
	float AutoInterval;
	bool SynchronizeToClock;	// rounds start at multiples of the interval on the clock (default), else every interval after the last start
	int TimeOffsetSeconds;		// shift of the clock slots in seconds
	float ClockIntervalSeconds;	// interval of the clock slots (only with SynchronizeToClock, replaces Interval)
	void SetInitialParameter(void);	
	std::string aktstatusWithTime;
	std::string aktstatus;
	std::mutex statusMutex;	// status is written by the flow task and read by HTTP handlers
	void setStatus(const std::string &_status, const std::string &_statusWithTime);
	int aktRunNr;
	volatile int lastRoundMs = -1;	// duration of the last complete round (System Info, /info?type=RoundTime)
	std::string configFile;
	std::map<std::string, uint32_t> configSectionHashes;	// config.ini as it was loaded, per section
	std::map<std::string, std::string> configSectionNames;	// section name as written in config.ini (for messages)
	bool ReadConfigSectionHashes(std::map<std::string, uint32_t> &_hashes, std::map<std::string, bool> &_disabled);

public:
	ClassFlowControll();
	~ClassFlowControll() override;
	bool SetupModeActive;

	void InitFlow(std::string config);
	void ReloadConfig(std::string &_state, std::string &_sections);	// apply a changed config.ini without reboot
	bool doFlow(string time);
	void doFlowTakeImageOnly(string time);
	bool getStatusSetupModus(){return SetupModeActive;};
	string getReadout(bool _rawvalue, bool _noerror, int _number);
	string getReadoutAll(int _type);	
	bool UpdatePrevalue(std::string _newvalue, std::string _numbers, bool _extern);
	string GetPrevalue(std::string _number = "");	
	bool ReadParameter(FILE* pfile, string& aktparamgraph);	
	string getJSON();
	string getROIJson();
	int getLastRoundMs() { return lastRoundMs; }
	const std::vector<NumberPost*> &getNumbers();
	string getNumbersName();

	string TranslateAktstatus(std::string _input);

	#ifdef ALGROI_LOAD_FROM_MEM_AS_JPG
	void GetROIRects(std::vector<composite_rect_t> &_rects, int _margin);   // all digit + analog ROIs
	void DigitDrawROI(CImageBasis *_zw);
	void AnalogDrawROI(CImageBasis *_zw);
	#endif

	esp_err_t GetJPGStream(std::string _fn, httpd_req_t *req);
	esp_err_t SendRawJPG(httpd_req_t *req, bool previewCapture);

	std::string doSingleStep(std::string _stepname, std::string _host);

	bool getIsAutoStart();
	void setAutoStartInterval(long &_interval);
	bool getSynchronizeToClock() const { return SynchronizeToClock; }
	int getTimeOffsetSeconds() const { return TimeOffsetSeconds; }

	std::string getActStatusWithTime();
	std::string getActStatus();
	void setActStatus(std::string _aktstatus);

	std::vector<HTMLInfo*> GetAllDigit();
	std::vector<HTMLInfo*> GetAllAnalog();	

	t_CNNType GetTypeDigit();
	t_CNNType GetTypeAnalog();
	
	#ifdef ENABLE_MQTT
	bool StartMQTTService();
	#endif //ENABLE_MQTT

	int CleanTempFolder();

	string name(){return "ClassFlowControll";};
};

#endif



