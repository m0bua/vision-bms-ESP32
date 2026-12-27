#pragma once

#include <Arduino.h>

constexpr uint8_t BMS_BLE_MODEL_NONE = 0;
constexpr uint8_t BMS_BLE_MODEL_DALY = 1;
constexpr uint8_t BMS_BLE_MODEL_JKONG = 2;

struct DalyBleScanDevice
{
  char name[32];
  char address[18];
  int8_t rssi;
  uint8_t addressType;
};

struct DalyBleSnapshot
{
  bool enabled;
  bool connected;
  bool cellsValid;
  bool balanceRawValid;
  char state[24];
  char address[18];
  uint32_t cellUpdateMs;
  uint32_t balanceUpdateMs;
  uint32_t responseCount;
  uint8_t cellCount;
  uint8_t lastResponseCommand;
  uint8_t cellFrameMask;
  uint16_t cellMillivolts[16];
  uint8_t balanceRaw[8];
};

struct BmsBleSnapshot
{
  bool enabled;
  bool connected;
  bool cellsValid;
  char state[24];
  char address[18];
  uint32_t updateMs;
  uint32_t responseCount;
  float packVoltage;
  float current;
  uint8_t soc;
  uint8_t soh;
  uint8_t cellCount;
  int16_t temperaturesC[2];
  uint16_t cellMillivolts[32];
};

void initDalyBleScan();
void configureDalyBleMonitor(bool enabled, const char *address, uint8_t addressType);
bool startDalyBleScan();
bool isDalyBleScanRunning();
uint8_t getDalyBleScanDeviceCount();
bool getDalyBleScanDevice(uint8_t index, DalyBleScanDevice &device);
DalyBleSnapshot getDalyBleSnapshot();
void configureBmsBleMonitor(uint8_t model, const char *address, uint8_t addressType);
BmsBleSnapshot getBmsBleSnapshot();

