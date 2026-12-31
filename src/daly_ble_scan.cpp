#include "daly_ble_scan.h"

#include <NimBLEDevice.h>
#include <cstring>

namespace
{
constexpr uint8_t DALY_BLE_SCAN_DEVICE_CAPACITY = 16;
constexpr uint32_t DALY_BLE_SCAN_DURATION_SECONDS = 6;
constexpr uint8_t DALY_CELL_COUNT = 15;
constexpr uint8_t DALY_CELL_FRAME_COUNT = 5;

struct ScanState
{
  bool initialized = false;
  bool running = false;
  uint8_t count = 0;
  DalyBleScanDevice devices[DALY_BLE_SCAN_DEVICE_CAPACITY] = {};
};

struct MonitorControl
{
  bool enabled = true;
  char address[18] = "";
  uint8_t addressType = 0;
};

struct BmsMonitorControl
{
  uint8_t model = BMS_BLE_MODEL_NONE;
  char address[18] = "";
  uint8_t addressType = 0;
};

struct PendingBmsControl
{
  bool pending = false;
  uint8_t command = 0;
  bool enabled = false;
};

struct PendingJkSettings
{
  bool pending = false;
  uint8_t command = 0;
  int32_t value = 0;
};

struct PendingBalancerSettings
{
  bool pending = false;
  uint16_t startMillivolts = 0;
  uint16_t deltaMillivolts = 0;
};

using PendingDalyBmsSettings = PendingBalancerSettings;

ScanState scanState;
MonitorControl monitorControl;
PendingBalancerSettings pendingBalancerSettings;
DalyBleSnapshot monitorSnapshot = {};
BmsMonitorControl bmsMonitorControl;
PendingBmsControl pendingBmsControl;
PendingJkSettings pendingJkSettings;
PendingDalyBmsSettings pendingDalyBmsSettings;
BmsBleSnapshot bmsBleSnapshot = {};
portMUX_TYPE scanStateMux = portMUX_INITIALIZER_UNLOCKED;
portMUX_TYPE monitorMux = portMUX_INITIALIZER_UNLOCKED;
portMUX_TYPE bmsBleMux = portMUX_INITIALIZER_UNLOCKED;
NimBLEScan *scanner = nullptr;

uint8_t notifyFrame[13] = {};
uint8_t notifyFrameLength = 0;
uint8_t receivedCellFrames = 0;
uint8_t bmsNotifyFrame[13] = {};
uint8_t bmsNotifyFrameLength = 0;
uint16_t bmsReceivedCellFrames = 0;
int8_t bmsCellFrameBase = -1;
uint8_t jkFrame[300] = {};
uint16_t jkFrameLength = 0;
uint8_t jkHeaderMatch = 0;
volatile uint8_t activeBmsBleModel = BMS_BLE_MODEL_NONE;

void copyString(char *destination, size_t capacity, const char *source)
{
  if (capacity == 0)
  {
    return;
  }
  snprintf(destination, capacity, "%s", source ? source : "");
}

bool validDalyFrame(const uint8_t *frame)
{
  if (frame[0] != 0xA5)
  {
    return false;
  }
  uint8_t checksum = 0;
  for (uint8_t i = 0; i < 12; ++i)
  {
    checksum += frame[i];
  }
  return checksum == frame[12];
}

void processDalyFrame(const uint8_t *frame)
{
  if (!validDalyFrame(frame))
  {
    return;
  }

  const uint8_t command = frame[2];
  ++monitorSnapshot.responseCount;
  monitorSnapshot.lastResponseCommand = command;
  if (command == 0x95)
  {
    // This balancer numbers 0x95 cell frames from 1, unlike the common
    // zero-based DALY BMS format. Convert to a zero-based local index.
    const uint8_t responseFrameNumber = frame[4];
    if (responseFrameNumber == 0 || responseFrameNumber > DALY_CELL_FRAME_COUNT)
    {
      return;
    }
    const uint8_t frameIndex = responseFrameNumber - 1;

    monitorSnapshot.cellFrameMask |= (uint8_t)(1U << frameIndex);

    for (uint8_t offset = 0; offset < 3; ++offset)
    {
      const uint8_t cellIndex = (uint8_t)(frameIndex * 3 + offset);
      if (cellIndex >= DALY_CELL_COUNT)
      {
        break;
      }
      const uint8_t dataIndex = (uint8_t)(5 + offset * 2);
      const uint16_t millivolts = (uint16_t)((frame[dataIndex] << 8) | frame[dataIndex + 1]);
      if (millivolts >= 500 && millivolts <= 6000)
      {
        monitorSnapshot.cellMillivolts[cellIndex] = millivolts;
      }
    }

    receivedCellFrames |= (uint8_t)(1U << frameIndex);
    if (receivedCellFrames == (uint8_t)((1U << DALY_CELL_FRAME_COUNT) - 1U))
    {
      monitorSnapshot.cellCount = DALY_CELL_COUNT;
      monitorSnapshot.cellsValid = true;
      monitorSnapshot.cellUpdateMs = millis();
      receivedCellFrames = 0;
    }
  }
  else if (command == 0x97)
  {
    memcpy(monitorSnapshot.balanceRaw, frame + 4, sizeof(monitorSnapshot.balanceRaw));
    // This DALY active balancer uses the standard 0x97 per-cell balance bitmap.
    // Keep only the installed 15 cells; the remaining protocol bits are reserved.
    monitorSnapshot.balancingCellsMask = (uint16_t)frame[4] | ((uint16_t)frame[5] << 8);
    monitorSnapshot.balanceStateValid = true;
    monitorSnapshot.balanceRawValid = true;
    monitorSnapshot.balanceUpdateMs = millis();
    monitorSnapshot.balanceStateUpdateMs = monitorSnapshot.balanceUpdateMs;
  }
  else if (command == 0x5F)
  {
    static bool loggedSettings = false;
    static uint16_t lastLoggedStartMillivolts = 0;
    static uint16_t lastLoggedDeltaMillivolts = 0;
    monitorSnapshot.balanceStartMillivolts = (uint16_t)((frame[4] << 8) | frame[5]);
    monitorSnapshot.balanceDeltaMillivolts = (uint16_t)((frame[6] << 8) | frame[7]);
    monitorSnapshot.settingsValid = monitorSnapshot.balanceStartMillivolts >= 1000 && monitorSnapshot.balanceStartMillivolts <= 5000 &&
                                    monitorSnapshot.balanceDeltaMillivolts > 0;
    if (monitorSnapshot.settingsValid)
    {
      monitorSnapshot.settingsUpdateMs = millis();
      if (!loggedSettings || lastLoggedStartMillivolts != monitorSnapshot.balanceStartMillivolts ||
          lastLoggedDeltaMillivolts != monitorSnapshot.balanceDeltaMillivolts)
      {
        debugPrintf("[BAL] Settings read-back: start=%u mV delta=%u mV; 0x5F data=%02X %02X %02X %02X %02X %02X %02X %02X",
                    monitorSnapshot.balanceStartMillivolts, monitorSnapshot.balanceDeltaMillivolts,
                    frame[4], frame[5], frame[6], frame[7], frame[8], frame[9], frame[10], frame[11]);
        loggedSettings = true;
        lastLoggedStartMillivolts = monitorSnapshot.balanceStartMillivolts;
        lastLoggedDeltaMillivolts = monitorSnapshot.balanceDeltaMillivolts;
      }
    }
  }
  else if (command == 0x1F)
  {
    debugPrintf("[BAL] 0x1F write response: %02X %02X %02X %02X %02X %02X %02X %02X",
                frame[4], frame[5], frame[6], frame[7], frame[8], frame[9], frame[10], frame[11]);
  }
}

void notifyCallback(NimBLERemoteCharacteristic *, uint8_t *data, size_t length, bool)
{
  portENTER_CRITICAL(&monitorMux);
  for (size_t i = 0; i < length; ++i)
  {
    const uint8_t value = data[i];
    if (notifyFrameLength == 0 && value != 0xA5)
    {
      continue;
    }
    notifyFrame[notifyFrameLength++] = value;
    if (notifyFrameLength == sizeof(notifyFrame))
    {
      processDalyFrame(notifyFrame);
      notifyFrameLength = 0;
    }
  }
  portEXIT_CRITICAL(&monitorMux);
}

uint16_t readBe16(const uint8_t *data)
{
  return (uint16_t)((data[0] << 8) | data[1]);
}

uint16_t readLe16(const uint8_t *data)
{
  return (uint16_t)(data[0] | (data[1] << 8));
}

uint32_t readLe32(const uint8_t *data)
{
  return (uint32_t)data[0] | ((uint32_t)data[1] << 8) | ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

uint32_t readBe32(const uint8_t *data)
{
  return ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) | ((uint32_t)data[2] << 8) | data[3];
}

void processBmsDalyFrame(const uint8_t *frame)
{
  if (!validDalyFrame(frame))
    return;

  const uint8_t command = frame[2];
  ++bmsBleSnapshot.responseCount;
  if (command == 0x90)
  {
    bmsBleSnapshot.packVoltage = readBe16(frame + 4) / 10.0f;
    bmsBleSnapshot.current = ((int32_t)readBe16(frame + 8) - 30000) / 10.0f;
    bmsBleSnapshot.soc = (uint8_t)(readBe16(frame + 10) / 10U);
  }
  else if (command == 0x93)
  {
    if (frame[4] <= 2 && frame[5] <= 1 && frame[6] <= 1)
    {
      bmsBleSnapshot.dalyOperatingState = frame[4];
      bmsBleSnapshot.dalyChargeMosOn = frame[5] != 0;
      bmsBleSnapshot.dalyDischargeMosOn = frame[6] != 0;
      bmsBleSnapshot.dalyRemainingCapacityMah = readBe32(frame + 8);
      bmsBleSnapshot.dalyStateValid = true;
    }
  }
  else if (command == 0x92)
  {
    bmsBleSnapshot.temperaturesC[0] = (int16_t)frame[4] - 40;
    bmsBleSnapshot.temperaturesC[1] = (int16_t)frame[6] - 40;
  }
  else if (command == 0x94)
  {
    if (frame[4] > 0 && frame[4] <= 32)
      bmsBleSnapshot.cellCount = frame[4];
  }
  else if (command == 0x95)
  {
    const uint8_t frameNumber = frame[4];
    if (frameNumber > 11)
      return;
    if (bmsCellFrameBase < 0)
      bmsCellFrameBase = frameNumber == 0 ? 0 : 1;
    if (frameNumber < bmsCellFrameBase)
      return;
    const uint8_t frameIndex = frameNumber - bmsCellFrameBase;
    for (uint8_t i = 0; i < 3; ++i)
    {
      const uint8_t cellIndex = (uint8_t)(frameIndex * 3 + i);
      const uint16_t mv = readBe16(frame + 5 + i * 2);
      if (cellIndex < 32 && mv >= 500 && mv <= 6000)
        bmsBleSnapshot.cellMillivolts[cellIndex] = mv;
    }
    bmsReceivedCellFrames |= (uint16_t)(1U << frameIndex);
    const uint8_t neededFrames = (uint8_t)((bmsBleSnapshot.cellCount + 2) / 3);
    if (neededFrames > 0 && neededFrames <= 11 && (bmsReceivedCellFrames & (uint16_t)((1U << neededFrames) - 1U)) == (uint16_t)((1U << neededFrames) - 1U))
    {
      bmsBleSnapshot.cellsValid = true;
      bmsBleSnapshot.updateMs = millis();
      bmsReceivedCellFrames = 0;
    }
  }
  else if (command == 0x97)
  {
    // Newer DALY Smart BMS telemetry reports a single balancing-cell number
    // in byte 5 (zero means no cell active).
    const uint8_t cell = frame[5];
    bmsBleSnapshot.dalyBalancingCell = (cell > 0 && cell <= bmsBleSnapshot.cellCount) ? cell : 0;
    bmsBleSnapshot.dalyBalanceStateValid = cell == 0 || (cell <= bmsBleSnapshot.cellCount && bmsBleSnapshot.cellCount > 0);
    if (bmsBleSnapshot.dalyBalancingCell)
    {
      bmsBleSnapshot.dalyLastBalancingCell = bmsBleSnapshot.dalyBalancingCell;
      bmsBleSnapshot.dalyLastBalancingCellAtMs = millis();
    }
    bmsBleSnapshot.dalyBalanceUpdateMs = millis();
  }
  else if (command == 0x9A)
  {
    bmsBleSnapshot.dalyBalanceCurrentMa = readBe16(frame + 4);
    bmsBleSnapshot.dalyBalanceCurrentValid = true;
    bmsBleSnapshot.dalyBalanceUpdateMs = millis();
  }
  else if (command == 0x5F)
  {
    const uint16_t start = readBe16(frame + 4);
    const uint16_t delta = readBe16(frame + 6);
    if (start >= 1000 && start <= 5000 && delta > 0 && delta <= 1000)
    {
      bmsBleSnapshot.dalyBalanceStartMillivolts = start;
      bmsBleSnapshot.dalyBalanceDeltaMillivolts = delta;
      bmsBleSnapshot.dalySettingsValid = true;
      bmsBleSnapshot.dalySettingsUpdateMs = millis();
      if (bmsBleSnapshot.dalySettingsWriteStatus == 1)
        bmsBleSnapshot.dalySettingsWriteStatus = start == bmsBleSnapshot.dalySettingsWriteStartMillivolts && delta == bmsBleSnapshot.dalySettingsWriteDeltaMillivolts ? 2 : 3;
    }
  }
}

void processJkFrame(const uint8_t *frame)
{
  ++bmsBleSnapshot.frameCount;
  if (frame[0] != 0x55 || frame[1] != 0xAA || frame[2] != 0xEB || frame[3] != 0x90)
    return;
  uint8_t checksum = 0;
  for (uint16_t i = 0; i < 299; ++i)
    checksum += frame[i];
  if (checksum != frame[299])
  {
    ++bmsBleSnapshot.checksumFailCount;
    return;
  }

  if (frame[4] == 0x01)
  {
    for (uint8_t command = 1; command <= 34; ++command)
      bmsBleSnapshot.settingsRaw[command] = (int32_t)readLe32(frame + 2 + command * 4);
    const uint32_t triggerMillivolts = (uint32_t)bmsBleSnapshot.settingsRaw[0x06];
    const uint32_t startMillivolts = (uint32_t)bmsBleSnapshot.settingsRaw[0x22];
    if (triggerMillivolts >= 1 && triggerMillivolts <= 1000 && startMillivolts >= 1000 && startMillivolts <= 5000)
    {
      bmsBleSnapshot.balanceTriggerMillivolts = triggerMillivolts;
      bmsBleSnapshot.balanceStartMillivolts = startMillivolts;
      bmsBleSnapshot.settingsValid = true;
      bmsBleSnapshot.settingsUpdateMs = millis();
      if (bmsBleSnapshot.settingsWriteStatus == 2 &&
          bmsBleSnapshot.settingsRaw[pendingJkSettings.command] == pendingJkSettings.value)
      {
        bmsBleSnapshot.settingsWriteStatus = 3;
      }
    }
    return;
  }
  if (frame[4] == 0x03)
  {
    memcpy(bmsBleSnapshot.supportedCommands, frame + 150, sizeof(bmsBleSnapshot.supportedCommands));
    memcpy(bmsBleSnapshot.deviceId, frame + 6, 16);
    bmsBleSnapshot.deviceId[16] = '\0';
    for (uint8_t i = 0; i < 16 && bmsBleSnapshot.deviceId[i] != '\0'; ++i)
      if ((uint8_t)bmsBleSnapshot.deviceId[i] < 0x20 || (uint8_t)bmsBleSnapshot.deviceId[i] > 0x7E)
        bmsBleSnapshot.deviceId[i] = '\0';
    bmsBleSnapshot.deviceInfoValid = true;
    return;
  }
  if (frame[4] != 0x02)
    return;

  uint8_t cellCount = 0;
  for (uint8_t i = 0; i < 32; ++i)
  {
    const uint16_t mv = readLe16(frame + 6 + i * 2);
    if (mv >= 500 && mv <= 6000)
    {
      bmsBleSnapshot.cellMillivolts[i] = mv;
      ++cellCount;
    }
    else
    {
      bmsBleSnapshot.cellMillivolts[i] = 0;
    }
  }
  bmsBleSnapshot.cellCount = cellCount;
  bmsBleSnapshot.packVoltage = readLe32(frame + 150) / 1000.0f;
  bmsBleSnapshot.current = (int32_t)readLe32(frame + 158) / 1000.0f;
  const int16_t rawTemp1 = (int16_t)readLe16(frame + 162);
  const int16_t rawTemp2 = (int16_t)readLe16(frame + 164);
  bmsBleSnapshot.temperaturesC[0] = rawTemp1 == -2000 || rawTemp1 < -400 || rawTemp1 > 1000 ? INT16_MIN : rawTemp1 / 10;
  bmsBleSnapshot.temperaturesC[1] = rawTemp2 == -2000 || rawTemp2 < -400 || rawTemp2 > 1000 ? INT16_MIN : rawTemp2 / 10;
  bmsBleSnapshot.soc = frame[173];
  bmsBleSnapshot.soh = frame[190];
  // JK02 real-time frame: alarm/protection flags are a little-endian
  // 32-bit bitfield at bytes 166..169.
  bmsBleSnapshot.jkAlarmBitmap = readLe32(frame + 166);
  bmsBleSnapshot.jkAlarmValid = true;
  // Per-cell balance-wire resistance warning mask, also little-endian.
  bmsBleSnapshot.jkWireResistanceBitmap = readLe32(frame + 146);
  bmsBleSnapshot.jkWireResistanceValid = true;
  // JK02_32S real-time fields: balance current (mA), action (0 off,
  // 1 charging balance, 2 discharging balance), plus byte 201. Published
  // protocol references disagree about byte 201, so retain it as raw data.
  bmsBleSnapshot.jkBalanceCurrentMa = (int16_t)readLe16(frame + 170);
  bmsBleSnapshot.jkBalanceAction = frame[172];
  bmsBleSnapshot.jkStatusByte201 = frame[201];
  bmsBleSnapshot.jkBalanceStateValid = bmsBleSnapshot.jkBalanceAction <= 2;
  bmsBleSnapshot.updateMs = millis();
  bmsBleSnapshot.cellsValid = cellCount > 0;
  ++bmsBleSnapshot.responseCount;
}

void processJkNotification(const uint8_t *data, size_t length)
{
  static const uint8_t header[4] = {0x55, 0xAA, 0xEB, 0x90};
  for (size_t i = 0; i < length; ++i)
  {
    const uint8_t value = data[i];
    if (jkFrameLength == 0)
    {
      if (value == header[jkHeaderMatch])
      {
        jkFrame[jkHeaderMatch++] = value;
        if (jkHeaderMatch == sizeof(header))
        {
          jkFrameLength = sizeof(header);
          jkHeaderMatch = 0;
        }
      }
      else
      {
        jkHeaderMatch = value == header[0] ? 1 : 0;
        if (jkHeaderMatch)
          jkFrame[0] = value;
      }
      continue;
    }

    jkFrame[jkFrameLength++] = value;
    if (jkFrameLength == sizeof(jkFrame))
    {
      processJkFrame(jkFrame);
      jkFrameLength = 0;
      jkHeaderMatch = 0;
    }
  }
}

void bmsNotifyCallback(NimBLERemoteCharacteristic *, uint8_t *data, size_t length, bool)
{
  portENTER_CRITICAL(&bmsBleMux);
  ++bmsBleSnapshot.notificationCount;
  bmsBleSnapshot.notificationBytes += length;
  if (activeBmsBleModel == BMS_BLE_MODEL_JKONG)
  {
    processJkNotification(data, length);
  }
  else if (activeBmsBleModel == BMS_BLE_MODEL_DALY)
  {
    for (size_t i = 0; i < length; ++i)
    {
      const uint8_t value = data[i];
      if (bmsNotifyFrameLength == 0 && value != 0xA5)
        continue;
      bmsNotifyFrame[bmsNotifyFrameLength++] = value;
      if (bmsNotifyFrameLength == sizeof(bmsNotifyFrame))
      {
        processBmsDalyFrame(bmsNotifyFrame);
        bmsNotifyFrameLength = 0;
      }
    }
  }
  portEXIT_CRITICAL(&bmsBleMux);
}

void scanTask(void *)
{
  // Let both BLE monitor tasks release their connections before discovery starts.
  vTaskDelay(pdMS_TO_TICKS(300));
  NimBLEScanResults results = scanner->start(DALY_BLE_SCAN_DURATION_SECONDS, false);
  DalyBleScanDevice found[DALY_BLE_SCAN_DEVICE_CAPACITY] = {};
  uint8_t foundCount = 0;

  const int resultCount = results.getCount();
  for (int i = 0; i < resultCount && foundCount < DALY_BLE_SCAN_DEVICE_CAPACITY; ++i)
  {
    NimBLEAdvertisedDevice advertised = results.getDevice((uint32_t)i);

    DalyBleScanDevice &device = found[foundCount++];
    const std::string address = advertised.getAddress().toString();
    copyString(device.address, sizeof(device.address), address.c_str());
    device.addressType = advertised.getAddressType();
    device.rssi = (int8_t)advertised.getRSSI();

    if (advertised.haveName())
    {
      const std::string name = advertised.getName();
      copyString(device.name, sizeof(device.name), name.c_str());
    }
    else
    {
      copyString(device.name, sizeof(device.name), "Unnamed BLE device");
    }
  }

  scanner->clearResults();
  portENTER_CRITICAL(&scanStateMux);
  scanState.count = foundCount;
  memcpy(scanState.devices, found, sizeof(found));
  scanState.running = false;
  portEXIT_CRITICAL(&scanStateMux);

  vTaskDelete(nullptr);
}

MonitorControl getMonitorControl()
{
  MonitorControl control = {};
  portENTER_CRITICAL(&monitorMux);
  control = monitorControl;
  portEXIT_CRITICAL(&monitorMux);
  return control;
}

void setMonitorState(const char *state, bool connected)
{
  portENTER_CRITICAL(&monitorMux);
  copyString(monitorSnapshot.state, sizeof(monitorSnapshot.state), state);
  monitorSnapshot.connected = connected;
  portEXIT_CRITICAL(&monitorMux);
}

bool requestDalyCommand(NimBLERemoteCharacteristic *writer, uint8_t command)
{
  // Daly UART frames use 0x40 as the host address in requests. Replies use
  // 0x01; 0x80 here prevents the balancer from recognizing the command.
  uint8_t request[13] = {0xA5, 0x40, command, 0x08, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  for (uint8_t i = 0; i < 12; ++i)
  {
    request[12] += request[i];
  }
  return writer->writeValue(request, sizeof(request), false);
}

bool requestDalyBalancerSettings(NimBLERemoteCharacteristic *writer, uint16_t startMillivolts, uint16_t deltaMillivolts)
{
  uint8_t request[13] = {0xA5, 0x40, 0x1F, 0x08,
                         (uint8_t)(startMillivolts >> 8), (uint8_t)startMillivolts,
                         (uint8_t)(deltaMillivolts >> 8), (uint8_t)deltaMillivolts,
                         0, 0, 0, 0, 0};
  for (uint8_t i = 0; i < 12; ++i)
    request[12] += request[i];
  const bool accepted = writer->writeValue(request, sizeof(request), false);
  debugPrintf("[BAL] 0x1F write %s: %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X",
              accepted ? "accepted" : "failed",
              request[0], request[1], request[2], request[3], request[4], request[5], request[6],
              request[7], request[8], request[9], request[10], request[11], request[12]);
  return accepted;
}

BmsMonitorControl getBmsMonitorControl()
{
  BmsMonitorControl control = {};
  portENTER_CRITICAL(&bmsBleMux);
  control = bmsMonitorControl;
  portEXIT_CRITICAL(&bmsBleMux);
  return control;
}

bool requestJkCommand(NimBLERemoteCharacteristic *writer, uint8_t command)
{
  static uint8_t counter = 0;
  uint8_t request[20] = {0xAA, 0x55, 0x90, 0xEB, command, 0};
  request[16] = counter++;
  for (uint8_t i = 0; i < 19; ++i)
    request[19] += request[i];
  return writer->writeValue(request, sizeof(request), false);
}

bool requestJkCommandTracked(NimBLERemoteCharacteristic *writer, uint8_t command)
{
  const bool ok = requestJkCommand(writer, command);
  portENTER_CRITICAL(&bmsBleMux);
  ++bmsBleSnapshot.requestCount;
  bmsBleSnapshot.lastRequestCommand = command;
  bmsBleSnapshot.lastRequestOk = ok;
  portEXIT_CRITICAL(&bmsBleMux);
  return ok;
}

bool requestJkControl(NimBLERemoteCharacteristic *writer, uint8_t command, bool enabled)
{
  static uint8_t counter = 0;
  uint8_t request[20] = {0xAA, 0x55, 0x90, 0xEB, command, 4};
  request[6] = enabled ? 1 : 0;
  request[16] = counter++;
  for (uint8_t i = 0; i < 19; ++i)
    request[19] += request[i];
  return writer->writeValue(request, sizeof(request), false);
}

bool requestJkValue(NimBLERemoteCharacteristic *writer, uint8_t command, uint32_t value)
{
  static uint8_t counter = 0;
  uint8_t request[20] = {0xAA, 0x55, 0x90, 0xEB, command, 4};
  request[6] = (uint8_t)value;
  request[7] = (uint8_t)(value >> 8);
  request[8] = (uint8_t)(value >> 16);
  request[9] = (uint8_t)(value >> 24);
  request[16] = counter++;
  for (uint8_t i = 0; i < 19; ++i)
    request[19] += request[i];
  return writer->writeValue(request, sizeof(request), false);
}

bool requestDalyControl(NimBLERemoteCharacteristic *writer, uint8_t command, bool enabled)
{
  uint8_t request[13] = {0xA5, 0x40, command, 0x08, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  request[4] = enabled ? 0 : 1;
  for (uint8_t i = 0; i < 12; ++i)
    request[12] += request[i];
  return writer->writeValue(request, sizeof(request), false);
}

void bmsMonitorTask(void *)
{
  NimBLEClient *client = nullptr;
  NimBLERemoteCharacteristic *notifyCharacteristic = nullptr;
  NimBLERemoteCharacteristic *writeCharacteristic = nullptr;
  char connectedAddress[18] = "";
  uint8_t connectedAddressType = 0;
  uint8_t connectedModel = BMS_BLE_MODEL_NONE;
  uint32_t lastDalyRequestMs = 0;
  uint32_t lastJkRequestMs = 0;
  uint32_t jkFrameCountAtConnect = 0;
  uint8_t lastJkSettingLogStatus = 0;
  uint8_t lastDalySettingLogStatus = 0;

  while (true)
  {
    const BmsMonitorControl control = getBmsMonitorControl();
    PendingBmsControl requested = {};
    portENTER_CRITICAL(&bmsBleMux);
    if (pendingBmsControl.pending)
    {
      requested = pendingBmsControl;
      pendingBmsControl.pending = false;
    }
    portEXIT_CRITICAL(&bmsBleMux);
    const bool enabled = control.model != BMS_BLE_MODEL_NONE && control.address[0] != '\0';
    const bool scanning = isDalyBleScanRunning();
    const bool changed = control.model != connectedModel || strcmp(control.address, connectedAddress) != 0 || control.addressType != connectedAddressType;

    if (!enabled || scanning || changed || (client && !client->isConnected()))
    {
      if (client)
      {
        if (client->isConnected())
          client->disconnect();
        NimBLEDevice::deleteClient(client);
        client = nullptr;
        notifyCharacteristic = nullptr;
        writeCharacteristic = nullptr;
      }
      connectedAddress[0] = '\0';
      connectedModel = BMS_BLE_MODEL_NONE;
      activeBmsBleModel = BMS_BLE_MODEL_NONE;

      portENTER_CRITICAL(&bmsBleMux);
      bmsNotifyFrameLength = 0;
      bmsReceivedCellFrames = 0;
      bmsCellFrameBase = -1;
      jkFrameLength = 0;
      jkHeaderMatch = 0;
      bmsBleSnapshot.connected = false;
      bmsBleSnapshot.enabled = control.model != BMS_BLE_MODEL_NONE;
      if (!enabled)
      {
        copyString(bmsBleSnapshot.state, sizeof(bmsBleSnapshot.state), control.model == BMS_BLE_MODEL_NONE ? "disabled" : "select a device");
        bmsBleSnapshot.cellsValid = false;
        bmsBleSnapshot.cellCount = 0;
        bmsBleSnapshot.responseCount = 0;
        memset(bmsBleSnapshot.cellMillivolts, 0, sizeof(bmsBleSnapshot.cellMillivolts));
      }
      else
      {
        copyString(bmsBleSnapshot.state, sizeof(bmsBleSnapshot.state), scanning ? "scanning" : "connecting");
      }
      portEXIT_CRITICAL(&bmsBleMux);

      if (!enabled || scanning)
      {
        vTaskDelay(pdMS_TO_TICKS(200));
        continue;
      }

      NimBLEAddress address(std::string(control.address), control.addressType);
      client = NimBLEDevice::createClient(address);
      if (!client || !client->connect(address))
      {
        if (client)
        {
          NimBLEDevice::deleteClient(client);
          client = nullptr;
        }
        portENTER_CRITICAL(&bmsBleMux);
        copyString(bmsBleSnapshot.state, sizeof(bmsBleSnapshot.state), "connect failed");
        portEXIT_CRITICAL(&bmsBleMux);
        vTaskDelay(pdMS_TO_TICKS(2500));
        continue;
      }

      NimBLERemoteService *service = client->getService(NimBLEUUID((uint16_t)(control.model == BMS_BLE_MODEL_JKONG ? 0xFFE0 : 0xFFF0)));
      if (service)
      {
        if (control.model == BMS_BLE_MODEL_JKONG)
        {
          const NimBLEUUID jkUuid((uint16_t)0xFFE1);
          std::vector<NimBLERemoteCharacteristic *> *characteristics = service->getCharacteristics(true);
          for (NimBLERemoteCharacteristic *characteristic : *characteristics)
          {
            if (characteristic->getUUID() != jkUuid)
              continue;
            if (!notifyCharacteristic && characteristic->canNotify())
              notifyCharacteristic = characteristic;
            if (!writeCharacteristic && (characteristic->canWrite() || characteristic->canWriteNoResponse()))
              writeCharacteristic = characteristic;
          }
        }
        else
        {
          notifyCharacteristic = service->getCharacteristic(NimBLEUUID((uint16_t)0xFFF1));
          writeCharacteristic = service->getCharacteristic(NimBLEUUID((uint16_t)0xFFF2));
        }
      }
      const bool notifySupported = notifyCharacteristic && notifyCharacteristic->canNotify();
      const bool writeSupported = writeCharacteristic && writeCharacteristic->canWrite();
      const bool writeNoResponseSupported = writeCharacteristic && writeCharacteristic->canWriteNoResponse();
      const bool notifyCccdFound = notifyCharacteristic && notifyCharacteristic->getDescriptor(NimBLEUUID((uint16_t)0x2902));
      const bool notifySubscribed = notifySupported && notifyCccdFound && notifyCharacteristic->subscribe(true, bmsNotifyCallback, true);
      portENTER_CRITICAL(&bmsBleMux);
      bmsBleSnapshot.notifyCccdFound = notifyCccdFound;
      bmsBleSnapshot.notifySubscribed = notifySubscribed;
      bmsBleSnapshot.writeSupported = writeSupported;
      bmsBleSnapshot.writeNoResponseSupported = writeNoResponseSupported;
      portEXIT_CRITICAL(&bmsBleMux);
      if (!notifyCharacteristic || !writeCharacteristic || !notifySupported || !writeSupported || !notifySubscribed)
      {
        client->disconnect();
        NimBLEDevice::deleteClient(client);
        client = nullptr;
        notifyCharacteristic = nullptr;
        writeCharacteristic = nullptr;
        portENTER_CRITICAL(&bmsBleMux);
        copyString(bmsBleSnapshot.state, sizeof(bmsBleSnapshot.state), "GATT unsupported");
        portEXIT_CRITICAL(&bmsBleMux);
        vTaskDelay(pdMS_TO_TICKS(2500));
        continue;
      }

      connectedModel = control.model;
      copyString(connectedAddress, sizeof(connectedAddress), control.address);
      connectedAddressType = control.addressType;
      portENTER_CRITICAL(&bmsBleMux);
      bmsNotifyFrameLength = 0;
      bmsReceivedCellFrames = 0;
      bmsCellFrameBase = -1;
      jkFrameLength = 0;
      jkHeaderMatch = 0;
      activeBmsBleModel = control.model;
      bmsBleSnapshot.connected = true;
      copyString(bmsBleSnapshot.state, sizeof(bmsBleSnapshot.state), "connected");
      copyString(bmsBleSnapshot.address, sizeof(bmsBleSnapshot.address), control.address);
      if (control.model == BMS_BLE_MODEL_JKONG)
      {
        bmsBleSnapshot.settingsValid = false;
        bmsBleSnapshot.deviceInfoValid = false;
        bmsBleSnapshot.settingsWriteStatus = 0;
        memset(bmsBleSnapshot.supportedCommands, 0, sizeof(bmsBleSnapshot.supportedCommands));
        lastJkSettingLogStatus = 0;
      }
      else
      {
        bmsBleSnapshot.dalySettingsValid = false;
        bmsBleSnapshot.dalySettingsWriteStatus = 0;
        lastDalySettingLogStatus = 0;
      }
      jkFrameCountAtConnect = bmsBleSnapshot.frameCount;
      portEXIT_CRITICAL(&bmsBleMux);
      if (control.model == BMS_BLE_MODEL_JKONG)
      {
        const bool settingsRequested = requestJkCommandTracked(writeCharacteristic, 0x96);
        // JK02 replies asynchronously; allow the first request's frame and
        // acknowledgement to arrive before asking for device info. Sending
        // both back-to-back can make some firmware drop the cell-data stream.
        vTaskDelay(pdMS_TO_TICKS(600));
        const bool deviceInfoRequested = requestJkCommandTracked(writeCharacteristic, 0x97);
        lastJkRequestMs = millis();
        Serial.printf("[D] [BMS] JK requests 0x96=%u 0x97=%u\n", settingsRequested ? 1 : 0, deviceInfoRequested ? 1 : 0);
      }
      else
      {
        requestDalyCommand(writeCharacteristic, 0x90);
        vTaskDelay(pdMS_TO_TICKS(120));
        requestDalyCommand(writeCharacteristic, 0x93);
        vTaskDelay(pdMS_TO_TICKS(120));
        requestDalyCommand(writeCharacteristic, 0x92);
        vTaskDelay(pdMS_TO_TICKS(120));
        requestDalyCommand(writeCharacteristic, 0x94);
        vTaskDelay(pdMS_TO_TICKS(120));
        requestDalyCommand(writeCharacteristic, 0x95);
        vTaskDelay(pdMS_TO_TICKS(120));
        requestDalyCommand(writeCharacteristic, 0x97);
        vTaskDelay(pdMS_TO_TICKS(120));
        requestDalyCommand(writeCharacteristic, 0x9A);
        vTaskDelay(pdMS_TO_TICKS(120));
        requestDalyCommand(writeCharacteristic, 0x5F);
      }
      lastDalyRequestMs = millis();
    }

    if (client && client->isConnected() && control.model == BMS_BLE_MODEL_DALY && millis() - lastDalyRequestMs >= 2500)
    {
      requestDalyCommand(writeCharacteristic, 0x90);
      vTaskDelay(pdMS_TO_TICKS(120));
      requestDalyCommand(writeCharacteristic, 0x93);
      vTaskDelay(pdMS_TO_TICKS(120));
      requestDalyCommand(writeCharacteristic, 0x92);
      vTaskDelay(pdMS_TO_TICKS(120));
      requestDalyCommand(writeCharacteristic, 0x94);
      vTaskDelay(pdMS_TO_TICKS(120));
      requestDalyCommand(writeCharacteristic, 0x95);
      vTaskDelay(pdMS_TO_TICKS(120));
      requestDalyCommand(writeCharacteristic, 0x97);
      vTaskDelay(pdMS_TO_TICKS(120));
      requestDalyCommand(writeCharacteristic, 0x9A);
      vTaskDelay(pdMS_TO_TICKS(120));
      requestDalyCommand(writeCharacteristic, 0x5F);
      lastDalyRequestMs = millis();
    }
    if (client && client->isConnected() && control.model == BMS_BLE_MODEL_JKONG &&
        millis() - lastJkRequestMs >= 5000 && getBmsBleSnapshot().frameCount == jkFrameCountAtConnect)
    {
      requestJkCommandTracked(writeCharacteristic, 0x96);
      vTaskDelay(pdMS_TO_TICKS(600));
      requestJkCommandTracked(writeCharacteristic, 0x97);
      lastJkRequestMs = millis();
    }
    if (requested.pending && client && client->isConnected() && writeCharacteristic)
    {
      if (control.model == BMS_BLE_MODEL_JKONG)
        requestJkControl(writeCharacteristic, requested.command, requested.enabled);
      else if (control.model == BMS_BLE_MODEL_DALY)
        requestDalyControl(writeCharacteristic, requested.command, requested.enabled);
    }
    PendingJkSettings requestedSettings = {};
    portENTER_CRITICAL(&bmsBleMux);
    if (pendingJkSettings.pending)
    {
      requestedSettings = pendingJkSettings;
      pendingJkSettings.pending = false;
    }
    portEXIT_CRITICAL(&bmsBleMux);
    if (requestedSettings.pending && client && client->isConnected() && control.model == BMS_BLE_MODEL_JKONG && writeCharacteristic)
    {
      const bool settingSent = requestJkValue(writeCharacteristic, requestedSettings.command, (uint32_t)requestedSettings.value);
      portENTER_CRITICAL(&bmsBleMux);
      if (settingSent)
      {
        pendingJkSettings = requestedSettings;
        pendingJkSettings.pending = false;
        bmsBleSnapshot.settingsWriteStatus = 2;
        bmsBleSnapshot.settingsWriteStartedMs = millis();
      }
      else
      {
        bmsBleSnapshot.settingsWriteStatus = 5;
      }
      portEXIT_CRITICAL(&bmsBleMux);
      if (settingSent)
      {
        vTaskDelay(pdMS_TO_TICKS(350));
        requestJkCommandTracked(writeCharacteristic, 0x96);
      }
    }
    else if (requestedSettings.pending)
    {
      portENTER_CRITICAL(&bmsBleMux);
      bmsBleSnapshot.settingsWriteStatus = 5;
      portEXIT_CRITICAL(&bmsBleMux);
    }
    PendingDalyBmsSettings requestedDalySettings = {};
    portENTER_CRITICAL(&bmsBleMux);
    if (pendingDalyBmsSettings.pending)
    {
      requestedDalySettings = pendingDalyBmsSettings;
      pendingDalyBmsSettings.pending = false;
    }
    portEXIT_CRITICAL(&bmsBleMux);
    if (requestedDalySettings.pending && client && client->isConnected() && control.model == BMS_BLE_MODEL_DALY && writeCharacteristic)
    {
      const bool accepted = requestDalyBalancerSettings(writeCharacteristic, requestedDalySettings.startMillivolts, requestedDalySettings.deltaMillivolts);
      portENTER_CRITICAL(&bmsBleMux);
      bmsBleSnapshot.dalySettingsWriteStatus = accepted ? 1 : 4;
      bmsBleSnapshot.dalySettingsWriteStartMillivolts = requestedDalySettings.startMillivolts;
      bmsBleSnapshot.dalySettingsWriteDeltaMillivolts = requestedDalySettings.deltaMillivolts;
      bmsBleSnapshot.dalySettingsWriteStartedMs = millis();
      portEXIT_CRITICAL(&bmsBleMux);
    }
    else if (requestedDalySettings.pending)
    {
      portENTER_CRITICAL(&bmsBleMux);
      bmsBleSnapshot.dalySettingsWriteStatus = 4;
      portEXIT_CRITICAL(&bmsBleMux);
    }
    portENTER_CRITICAL(&bmsBleMux);
    if (control.model == BMS_BLE_MODEL_DALY && bmsBleSnapshot.dalySettingsWriteStatus == 1 && millis() - bmsBleSnapshot.dalySettingsWriteStartedMs > 15000UL)
      bmsBleSnapshot.dalySettingsWriteStatus = 5;
    const uint8_t dalySettingStatus = bmsBleSnapshot.dalySettingsWriteStatus;
    portEXIT_CRITICAL(&bmsBleMux);
    if (dalySettingStatus != lastDalySettingLogStatus)
    {
      if (dalySettingStatus == 2)
        debugPrintf("[BMS] DALY balance settings read-back confirmed");
      else if (dalySettingStatus == 3)
        debugPrintf("[BMS] DALY balance settings read-back mismatch");
      else if (dalySettingStatus == 4)
        debugPrintf("[BMS] DALY balance settings write failed");
      else if (dalySettingStatus == 5)
        debugPrintf("[BMS] DALY balance settings read-back timed out");
      lastDalySettingLogStatus = dalySettingStatus;
    }
    portENTER_CRITICAL(&bmsBleMux);
    if (bmsBleSnapshot.settingsWriteStatus == 2 && millis() - bmsBleSnapshot.settingsWriteStartedMs > 5000)
      bmsBleSnapshot.settingsWriteStatus = bmsBleSnapshot.settingsValid && bmsBleSnapshot.settingsUpdateMs >= bmsBleSnapshot.settingsWriteStartedMs ? 4 : 6;
    const uint8_t settingStatus = bmsBleSnapshot.settingsWriteStatus;
    const uint8_t settingCommand = bmsBleSnapshot.settingsWriteCommand;
    const int32_t settingValue = settingCommand <= 34 ? bmsBleSnapshot.settingsRaw[settingCommand] : 0;
    portEXIT_CRITICAL(&bmsBleMux);
    if (settingStatus != lastJkSettingLogStatus)
    {
      if (settingStatus == 2)
        debugPrintf("[BMS] JK setting 0x%02X write sent; awaiting read-back", settingCommand);
      else if (settingStatus == 3)
        debugPrintf("[BMS] JK setting 0x%02X confirmed: %ld", settingCommand, (long)settingValue);
      else if (settingStatus == 4)
        debugPrintf("[BMS] JK setting 0x%02X read-back mismatch; current=%ld", settingCommand, (long)settingValue);
      else if (settingStatus == 5)
        debugPrintf("[BMS] JK setting 0x%02X write failed", settingCommand);
      else if (settingStatus == 6)
        debugPrintf("[BMS] JK setting 0x%02X read-back timed out", settingCommand);
      lastJkSettingLogStatus = settingStatus;
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

void monitorTask(void *)
{
  NimBLEClient *client = nullptr;
  NimBLERemoteCharacteristic *notifyCharacteristic = nullptr;
  NimBLERemoteCharacteristic *writeCharacteristic = nullptr;
  char connectedAddress[18] = "";
  uint8_t connectedAddressType = 0;

  while (true)
  {
    const MonitorControl control = getMonitorControl();
    const bool scanning = isDalyBleScanRunning();

    const bool addressChanged = strcmp(control.address, connectedAddress) != 0 || control.addressType != connectedAddressType;
    if (!control.enabled || control.address[0] == '\0' || scanning || addressChanged || (client && !client->isConnected()))
    {
      if (client)
      {
        if (client->isConnected())
        {
          client->disconnect();
        }
        NimBLEDevice::deleteClient(client);
        client = nullptr;
        notifyCharacteristic = nullptr;
        writeCharacteristic = nullptr;
        connectedAddress[0] = '\0';
      }

      if (!control.enabled)
      {
        setMonitorState("disabled", false);
        portENTER_CRITICAL(&monitorMux);
        monitorSnapshot.cellsValid = false;
        monitorSnapshot.balanceRawValid = false;
        monitorSnapshot.cellCount = 0;
        monitorSnapshot.cellFrameMask = 0;
        monitorSnapshot.lastResponseCommand = 0;
        monitorSnapshot.responseCount = 0;
        memset(monitorSnapshot.cellMillivolts, 0, sizeof(monitorSnapshot.cellMillivolts));
        memset(monitorSnapshot.balanceRaw, 0, sizeof(monitorSnapshot.balanceRaw));
        portEXIT_CRITICAL(&monitorMux);
      }
      else if (control.address[0] == '\0')
      {
        setMonitorState("select a device", false);
      }
      else if (scanning)
      {
        setMonitorState("scanning", false);
      }
      else
      {
        setMonitorState("connecting", false);
      }

      if (control.enabled && control.address[0] != '\0' && !scanning)
      {
        NimBLEAddress address(std::string(control.address), control.addressType);
        client = NimBLEDevice::createClient(address);
        if (!client || !client->connect(address))
        {
          if (client)
          {
            NimBLEDevice::deleteClient(client);
            client = nullptr;
          }
          setMonitorState("connect failed", false);
          vTaskDelay(pdMS_TO_TICKS(3000));
          continue;
        }

        NimBLERemoteService *service = client->getService(NimBLEUUID((uint16_t)0xFFF0));
        if (service)
        {
          notifyCharacteristic = service->getCharacteristic(NimBLEUUID((uint16_t)0xFFF1));
          writeCharacteristic = service->getCharacteristic(NimBLEUUID((uint16_t)0xFFF2));
        }
        if (!notifyCharacteristic || !writeCharacteristic || !notifyCharacteristic->canNotify() || !writeCharacteristic->canWrite())
        {
          client->disconnect();
          NimBLEDevice::deleteClient(client);
          client = nullptr;
          notifyCharacteristic = nullptr;
          writeCharacteristic = nullptr;
          setMonitorState("GATT unsupported", false);
          vTaskDelay(pdMS_TO_TICKS(3000));
          continue;
        }
        if (!notifyCharacteristic->subscribe(true, notifyCallback, false))
        {
          client->disconnect();
          NimBLEDevice::deleteClient(client);
          client = nullptr;
          notifyCharacteristic = nullptr;
          writeCharacteristic = nullptr;
          setMonitorState("notify failed", false);
          vTaskDelay(pdMS_TO_TICKS(3000));
          continue;
        }

        copyString(connectedAddress, sizeof(connectedAddress), control.address);
        connectedAddressType = control.addressType;
        portENTER_CRITICAL(&monitorMux);
        copyString(monitorSnapshot.address, sizeof(monitorSnapshot.address), control.address);
        portEXIT_CRITICAL(&monitorMux);
        setMonitorState("connected", true);
      }

      if (!control.enabled || control.address[0] == '\0' || scanning)
      {
        vTaskDelay(pdMS_TO_TICKS(200));
        continue;
      }
    }

    static uint32_t lastCellRequestMs = 0;
    static uint32_t lastBalanceRequestMs = 0;
    static uint32_t lastSettingsRequestMs = 0;
    const uint32_t now = millis();
    PendingBalancerSettings requestedSettings = {};
    portENTER_CRITICAL(&monitorMux);
    if (pendingBalancerSettings.pending)
    {
      requestedSettings = pendingBalancerSettings;
      pendingBalancerSettings.pending = false;
    }
    portEXIT_CRITICAL(&monitorMux);
    if (client && client->isConnected() && writeCharacteristic)
    {
      if (now - lastCellRequestMs >= 2000)
      {
        portENTER_CRITICAL(&monitorMux);
        receivedCellFrames = 0;
        monitorSnapshot.cellFrameMask = 0;
        portEXIT_CRITICAL(&monitorMux);
        if (!requestDalyCommand(writeCharacteristic, 0x95))
        {
          setMonitorState("write failed", false);
        }
        lastCellRequestMs = now;
      }
      if (now - lastBalanceRequestMs >= 1500)
      {
        if (!requestDalyCommand(writeCharacteristic, 0x97))
        {
          setMonitorState("write failed", false);
        }
        lastBalanceRequestMs = now;
      }
      if (now - lastSettingsRequestMs >= 5000)
      {
        requestDalyCommand(writeCharacteristic, 0x5F);
        lastSettingsRequestMs = now;
      }
      if (requestedSettings.pending)
      {
        const bool accepted = requestDalyBalancerSettings(writeCharacteristic, requestedSettings.startMillivolts, requestedSettings.deltaMillivolts);
        portENTER_CRITICAL(&monitorMux);
        ++monitorSnapshot.settingsWriteEvent;
        monitorSnapshot.settingsWriteAccepted = accepted;
        monitorSnapshot.settingsWriteStartMs = millis();
        portEXIT_CRITICAL(&monitorMux);
        lastSettingsRequestMs = 0;
      }
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}
} // namespace

void initDalyBleScan()
{
  NimBLEDevice::init("");
  scanner = NimBLEDevice::getScan();
  scanner->setActiveScan(true);
  scanner->setInterval(100);
  scanner->setWindow(80);

  monitorSnapshot.enabled = true;
  copyString(monitorSnapshot.state, sizeof(monitorSnapshot.state), "select a device");
  copyString(bmsBleSnapshot.state, sizeof(bmsBleSnapshot.state), "disabled");
  portENTER_CRITICAL(&scanStateMux);
  scanState.initialized = true;
  portEXIT_CRITICAL(&scanStateMux);

  xTaskCreate(monitorTask, "daly_ble_monitor", 6144, nullptr, 1, nullptr);
  xTaskCreate(bmsMonitorTask, "bms_ble_monitor", 8192, nullptr, 1, nullptr);
}

void configureDalyBleMonitor(bool enabled, const char *address, uint8_t addressType)
{
  portENTER_CRITICAL(&monitorMux);
  monitorControl.enabled = enabled;
  copyString(monitorControl.address, sizeof(monitorControl.address), address);
  monitorControl.addressType = addressType;
  monitorSnapshot.enabled = enabled;
  copyString(monitorSnapshot.address, sizeof(monitorSnapshot.address), address);
  if (!enabled)
  {
    copyString(monitorSnapshot.state, sizeof(monitorSnapshot.state), "disabled");
  }
  portEXIT_CRITICAL(&monitorMux);
}

void configureBmsBleMonitor(uint8_t model, const char *address, uint8_t addressType)
{
  if (model != BMS_BLE_MODEL_DALY && model != BMS_BLE_MODEL_JKONG)
    model = BMS_BLE_MODEL_NONE;
  portENTER_CRITICAL(&bmsBleMux);
  bmsMonitorControl.model = model;
  copyString(bmsMonitorControl.address, sizeof(bmsMonitorControl.address), address);
  bmsMonitorControl.addressType = addressType;
  bmsBleSnapshot.enabled = model != BMS_BLE_MODEL_NONE;
  copyString(bmsBleSnapshot.address, sizeof(bmsBleSnapshot.address), address);
  if (model != BMS_BLE_MODEL_JKONG)
  {
    bmsBleSnapshot.settingsValid = false;
    bmsBleSnapshot.deviceInfoValid = false;
    bmsBleSnapshot.settingsWriteStatus = 0;
    memset(bmsBleSnapshot.supportedCommands, 0, sizeof(bmsBleSnapshot.supportedCommands));
  }
  if (model == BMS_BLE_MODEL_NONE)
    copyString(bmsBleSnapshot.state, sizeof(bmsBleSnapshot.state), "disabled");
  else if (address == nullptr || address[0] == '\0')
    copyString(bmsBleSnapshot.state, sizeof(bmsBleSnapshot.state), "select a device");
  portEXIT_CRITICAL(&bmsBleMux);
}

bool startDalyBleScan()
{
  portENTER_CRITICAL(&scanStateMux);
  const bool initialized = scanState.initialized;
  const bool running = scanState.running;
  if (initialized && !running)
  {
    scanState.running = true;
    scanState.count = 0;
  }
  portEXIT_CRITICAL(&scanStateMux);

  if (!initialized || running)
  {
    return false;
  }

  const BaseType_t created = xTaskCreate(scanTask, "daly_ble_scan", 4096, nullptr, 1, nullptr);
  if (created != pdPASS)
  {
    portENTER_CRITICAL(&scanStateMux);
    scanState.running = false;
    portEXIT_CRITICAL(&scanStateMux);
    return false;
  }
  return true;
}

bool isDalyBleScanRunning()
{
  portENTER_CRITICAL(&scanStateMux);
  const bool running = scanState.running;
  portEXIT_CRITICAL(&scanStateMux);
  return running;
}

uint8_t getDalyBleScanDeviceCount()
{
  portENTER_CRITICAL(&scanStateMux);
  const uint8_t count = scanState.count;
  portEXIT_CRITICAL(&scanStateMux);
  return count;
}

bool getDalyBleScanDevice(uint8_t index, DalyBleScanDevice &device)
{
  portENTER_CRITICAL(&scanStateMux);
  const bool valid = index < scanState.count;
  if (valid)
  {
    device = scanState.devices[index];
  }
  portEXIT_CRITICAL(&scanStateMux);
  return valid;
}

DalyBleSnapshot getDalyBleSnapshot()
{
  portENTER_CRITICAL(&monitorMux);
  const DalyBleSnapshot snapshot = monitorSnapshot;
  portEXIT_CRITICAL(&monitorMux);
  return snapshot;
}

BmsBleSnapshot getBmsBleSnapshot()
{
  portENTER_CRITICAL(&bmsBleMux);
  const BmsBleSnapshot snapshot = bmsBleSnapshot;
  portEXIT_CRITICAL(&bmsBleMux);
  return snapshot;
}

bool queueBmsBleControl(uint8_t command, bool enabled)
{
  portENTER_CRITICAL(&bmsBleMux);
  const bool connected = bmsBleSnapshot.connected && bmsMonitorControl.model != BMS_BLE_MODEL_NONE;
  const bool available = !pendingBmsControl.pending;
  if (connected && available)
  {
    pendingBmsControl.pending = true;
    pendingBmsControl.command = command;
    pendingBmsControl.enabled = enabled;
  }
  portEXIT_CRITICAL(&bmsBleMux);
  return connected && available;
}

bool queueJkSetting(uint8_t command, int32_t value)
{
  portENTER_CRITICAL(&bmsBleMux);
  const bool supported = bmsBleSnapshot.deviceInfoValid &&
                         (bmsBleSnapshot.supportedCommands[command / 8] & (uint8_t)(1U << (command % 8))) != 0;
  const bool connected = bmsBleSnapshot.connected && bmsBleSnapshot.settingsValid && supported && bmsMonitorControl.model == BMS_BLE_MODEL_JKONG;
  const bool available = !pendingJkSettings.pending && bmsBleSnapshot.settingsWriteStatus != 1 && bmsBleSnapshot.settingsWriteStatus != 2;
  if (connected && available)
  {
    pendingJkSettings.pending = true;
    pendingJkSettings.command = command;
    pendingJkSettings.value = value;
    bmsBleSnapshot.settingsWriteStatus = 1;
    bmsBleSnapshot.settingsWriteCommand = command;
  }
  portEXIT_CRITICAL(&bmsBleMux);
  return connected && available;
}

bool queueDalyBalancerSettings(uint16_t startMillivolts, uint16_t deltaMillivolts)
{
  portENTER_CRITICAL(&monitorMux);
  const bool connected = monitorControl.enabled && monitorSnapshot.connected;
  const bool available = !pendingBalancerSettings.pending;
  if (connected && available)
  {
    pendingBalancerSettings.pending = true;
    pendingBalancerSettings.startMillivolts = startMillivolts;
    pendingBalancerSettings.deltaMillivolts = deltaMillivolts;
  }
  portEXIT_CRITICAL(&monitorMux);
  return connected && available;
}

bool queueDalyBmsSettings(uint16_t startMillivolts, uint16_t deltaMillivolts)
{
  portENTER_CRITICAL(&bmsBleMux);
  const bool connected = bmsBleSnapshot.connected && bmsMonitorControl.model == BMS_BLE_MODEL_DALY;
  const bool available = !pendingDalyBmsSettings.pending && bmsBleSnapshot.dalySettingsWriteStatus != 1;
  if (connected && available)
  {
    pendingDalyBmsSettings.pending = true;
    pendingDalyBmsSettings.startMillivolts = startMillivolts;
    pendingDalyBmsSettings.deltaMillivolts = deltaMillivolts;
    bmsBleSnapshot.dalySettingsWriteStatus = 1;
    bmsBleSnapshot.dalySettingsWriteStartMillivolts = startMillivolts;
    bmsBleSnapshot.dalySettingsWriteDeltaMillivolts = deltaMillivolts;
    bmsBleSnapshot.dalySettingsWriteStartedMs = millis();
  }
  portEXIT_CRITICAL(&bmsBleMux);
  return connected && available;
}

