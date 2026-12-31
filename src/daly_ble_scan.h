#pragma once

#include <Arduino.h>

void debugPrintf(const char *format, ...);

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
  bool settingsValid;
  char state[24];
  char address[18];
  uint32_t cellUpdateMs;
  uint32_t balanceUpdateMs;
  uint32_t settingsUpdateMs;
  uint32_t responseCount;
  uint8_t cellCount;
  uint8_t lastResponseCommand;
  uint8_t cellFrameMask;
  uint16_t cellMillivolts[16];
  uint8_t balanceRaw[8];
  uint16_t balancingCellsMask;
  bool balanceStateValid;
  uint32_t balanceStateUpdateMs;
  uint16_t balanceStartMillivolts;
  uint16_t balanceDeltaMillivolts;
  uint32_t settingsWriteEvent;
  uint32_t settingsWriteStartMs;
  bool settingsWriteAccepted;
};

struct BmsBleSnapshot
{
  bool enabled;
  bool connected;
  bool cellsValid;
  bool notifyCccdFound;
  bool notifySubscribed;
  bool writeSupported;
  bool writeNoResponseSupported;
  bool lastRequestOk;
  bool settingsValid;
  bool deviceInfoValid;
  char deviceId[24];
  char state[24];
  char address[18];
  uint32_t updateMs;
  uint32_t responseCount;
  uint32_t notificationCount;
  uint32_t notificationBytes;
  uint32_t frameCount;
  uint32_t checksumFailCount;
  uint32_t jkAlarmBitmap;
  bool jkAlarmValid;
  uint32_t jkWireResistanceBitmap;
  bool jkWireResistanceValid;
  int16_t jkBalanceCurrentMa;
  uint8_t jkBalanceAction;
  uint8_t jkStatusByte201;
  bool jkBalanceStateValid;
  uint32_t requestCount;
  uint8_t lastRequestCommand;
  uint8_t settingsWriteStatus;
  uint8_t settingsWriteCommand;
  uint32_t settingsUpdateMs;
  uint32_t settingsWriteStartedMs;
  uint32_t balanceTriggerMillivolts;
  uint32_t balanceStartMillivolts;
  bool dalyStateValid;
  uint8_t dalyOperatingState;
  bool dalyChargeMosOn;
  bool dalyDischargeMosOn;
  uint32_t dalyRemainingCapacityMah;
  bool dalyBalanceStateValid;
  uint8_t dalyBalancingCell;
  uint8_t dalyLastBalancingCell;
  uint32_t dalyLastBalancingCellAtMs;
  bool dalyBalanceCurrentValid;
  uint16_t dalyBalanceCurrentMa;
  uint32_t dalyBalanceUpdateMs;
  bool dalySettingsValid;
  uint16_t dalyBalanceStartMillivolts;
  uint16_t dalyBalanceDeltaMillivolts;
  uint32_t dalySettingsUpdateMs;
  uint8_t dalySettingsWriteStatus;
  uint16_t dalySettingsWriteStartMillivolts;
  uint16_t dalySettingsWriteDeltaMillivolts;
  uint32_t dalySettingsWriteStartedMs;
  uint8_t supportedCommands[32];
  int32_t settingsRaw[35];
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
bool queueBmsBleControl(uint8_t command, bool enabled);
bool queueJkSetting(uint8_t command, int32_t value);
bool queueDalyBalancerSettings(uint16_t startMillivolts, uint16_t deltaMillivolts);
bool queueDalyBmsSettings(uint16_t startMillivolts, uint16_t deltaMillivolts);

