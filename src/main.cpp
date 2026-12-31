#include <Arduino.h>
#include <ArduinoJson.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <driver/twai.h>
#include <stdarg.h>
#include <cstring>
#include <math.h>
#include "build_info_generated.h"
#include "daly_ble_scan.h"

#if CONFIG_IDF_TARGET_ESP32C3
#define BMS_SERIAL Serial1
#else
#define BMS_SERIAL Serial2
#endif

#ifndef BUILD_VERSION_STRING
#define BUILD_VERSION_STRING "unknown"
#define BUILD_VERSION_SOURCE "local"
#define BUILD_VERSION_STAMP "unknown"
#define BUILD_VERSION_TITLE "local unknown"
#endif

constexpr uint8_t BMS_REG_COUNT = 0x24; // 0x0000..0x0023
constexpr size_t BMS_RAW_REGS = BMS_REG_COUNT;
constexpr size_t JSON_DOC_CAPACITY = 16384;
constexpr uint32_t CONFIG_MAGIC = 0x424D5301UL;
constexpr uint16_t CONFIG_VERSION = 1;
constexpr char CONFIG_NAMESPACE[] = "bmscfg";
constexpr char AP_SSID[] = "BMS";
const IPAddress AP_IP(192, 168, 0, 1);
const IPAddress AP_MASK(255, 255, 255, 0);
constexpr unsigned long WIFI_CONNECT_TIMEOUT_MS = 15000UL;
constexpr size_t CUSTOM_CSS_MAX_LEN = 1536;
constexpr size_t DEBUG_LOG_LINE_MAX = 192;
constexpr uint16_t DEBUG_LOG_STORAGE_CAPACITY = 20;
constexpr uint16_t LOG_BUFFER_SIZE_DEFAULT = 10;
constexpr uint16_t LOG_BUFFER_SIZE_BMS_CAN_DEFAULT = 20;
constexpr uint16_t LOG_BUFFER_SIZE_MIN = 1;
constexpr uint16_t LOG_BUFFER_SIZE_MAX = DEBUG_LOG_STORAGE_CAPACITY;
constexpr uint16_t LOG_DOM_LIMIT_MIN = 1;
constexpr uint16_t LOG_DOM_LIMIT_MAX = 5000;

#ifndef ENABLE_DEBUG_SERIAL
constexpr bool ENABLE_DEBUG_SERIAL = true;
#endif

#ifndef ENABLE_DEBUG_RAW_FRAMES
constexpr bool ENABLE_DEBUG_RAW_FRAMES = true;
#endif

enum class BmsFailReason : uint8_t
{
  None = 0,
  ShortFrame,
  SlaveMismatch,
  FunctionMismatch,
  CrcMismatch,
  LengthMismatch,
};

struct RuntimeConfig
{
  char wifiSsid[33];
  char wifiPassword[65];
  bool wifiHidden;

  uint8_t bmsDePin;
  uint8_t bmsRxPin;
  uint8_t bmsTxPin;
  uint8_t canRxPin;
  uint8_t canTxPin;
  bool enableBms;
  bool enableDeyeCan;

  uint8_t preferredBmsId;
  uint8_t bmsIdMin;
  uint8_t bmsIdMax;
  uint8_t jkBmsAddress;
  char bmsTransport[12];
  char bmsBleAddress[18];
  uint8_t bmsBleAddressType;
  char bmsModel[16];

  uint16_t logBufferSizeDefault;
  uint16_t logBufferSizeBmsCan;
  uint16_t logDomLimit;

  bool enableDalyBalancerBt;
  char balancerModel[20];
  char dalyBleAddress[18];
  uint8_t dalyBleAddressType;
  char balancerPassword[17];
  char inverterModel[16];

  char authUsername[33];
  char authPassword[65];
  bool requireLocalPassword;
  bool dashboardAlwaysPublic;

  char customCss[CUSTOM_CSS_MAX_LEN];
};

struct JkSettingDescriptor
{
  uint8_t command;
  const char *label;
  const char *unit;
  float rawPerUnit;
  float minimum;
  float maximum;
  float step;
};

constexpr JkSettingDescriptor JK_SETTING_DESCRIPTORS[] = {
    {0x01, "Smart sleep voltage", "V", 1000.0f, 1.0f, 5.0f, 0.001f},
    {0x02, "Cell undervoltage protection", "V", 1000.0f, 1.0f, 5.0f, 0.001f},
    {0x03, "Cell undervoltage recovery", "V", 1000.0f, 1.0f, 5.0f, 0.001f},
    {0x04, "Cell overvoltage protection", "V", 1000.0f, 1.0f, 5.0f, 0.001f},
    {0x05, "Cell overvoltage recovery", "V", 1000.0f, 1.0f, 5.0f, 0.001f},
    {0x06, "Balance delta threshold", "mV", 1.0f, 1.0f, 1000.0f, 1.0f},
    {0x07, "SOC 100% voltage", "V", 1000.0f, 1.0f, 5.0f, 0.001f},
    {0x08, "SOC 0% voltage", "V", 1000.0f, 1.0f, 5.0f, 0.001f},
    {0x09, "Charge request voltage", "V", 1000.0f, 1.0f, 5.0f, 0.001f},
    {0x0A, "Float request voltage", "V", 1000.0f, 1.0f, 5.0f, 0.001f},
    {0x0B, "Power off voltage", "V", 1000.0f, 1.0f, 5.0f, 0.001f},
    {0x0C, "Maximum charge current", "A", 1000.0f, 0.1f, 1000.0f, 0.1f},
    {0x0D, "Charge overcurrent delay", "s", 1.0f, 0.0f, 3600.0f, 1.0f},
    {0x0E, "Charge overcurrent recovery", "s", 1.0f, 0.0f, 3600.0f, 1.0f},
    {0x0F, "Maximum discharge current", "A", 1000.0f, 0.1f, 1000.0f, 0.1f},
    {0x10, "Discharge overcurrent delay", "s", 1.0f, 0.0f, 3600.0f, 1.0f},
    {0x11, "Discharge overcurrent recovery", "s", 1.0f, 0.0f, 3600.0f, 1.0f},
    {0x12, "Short circuit recovery", "s", 1.0f, 0.0f, 3600.0f, 1.0f},
    {0x13, "Maximum balance current", "A", 1000.0f, 0.1f, 20.0f, 0.1f},
    {0x14, "Charge overtemperature protection", "°C", 10.0f, -50.0f, 150.0f, 0.1f},
    {0x15, "Charge overtemperature recovery", "°C", 10.0f, -50.0f, 150.0f, 0.1f},
    {0x16, "Discharge overtemperature protection", "°C", 10.0f, -50.0f, 150.0f, 0.1f},
    {0x17, "Discharge overtemperature recovery", "°C", 10.0f, -50.0f, 150.0f, 0.1f},
    {0x18, "Charge undertemperature protection", "°C", 10.0f, -100.0f, 100.0f, 0.1f},
    {0x19, "Charge undertemperature recovery", "°C", 10.0f, -100.0f, 100.0f, 0.1f},
    {0x1A, "MOS overtemperature protection", "°C", 10.0f, -50.0f, 150.0f, 0.1f},
    {0x1B, "MOS overtemperature recovery", "°C", 10.0f, -50.0f, 150.0f, 0.1f},
    {0x1C, "Configured cell count", "cells", 1.0f, 4.0f, 32.0f, 1.0f},
    {0x20, "Nominal battery capacity", "Ah", 1000.0f, 0.1f, 10000.0f, 0.1f},
    {0x21, "Short circuit protection delay", "µs", 1.0f, 0.0f, 1000.0f, 1.0f},
    {0x22, "Balance start voltage", "V", 1000.0f, 1.0f, 5.0f, 0.001f},
};

bool jkCommandSupported(const BmsBleSnapshot &snapshot, uint8_t command)
{
  return snapshot.deviceInfoValid && (snapshot.supportedCommands[command / 8] & (uint8_t)(1U << (command % 8))) != 0;
}

const JkSettingDescriptor *findJkSettingDescriptor(uint8_t command)
{
  for (const JkSettingDescriptor &descriptor : JK_SETTING_DESCRIPTORS)
    if (descriptor.command == command)
      return &descriptor;
  return nullptr;
}

RuntimeConfig cfg;
Preferences configPrefs;
DNSServer dnsServer;
bool portalActive = false;
bool configLoaded = false;
bool rebootPending = false;
unsigned long rebootAtMs = 0;
bool balancerWriteAuditPending = false;
uint16_t balancerWriteAuditStartMv = 0;
uint16_t balancerWriteAuditDeltaMv = 0;
uint32_t balancerWriteAuditQueuedMs = 0;
uint32_t balancerWriteAuditEvent = 0;
uint8_t balancerWriteAuditState = 0; // 0 idle, 1 pending, 2 confirmed, 3 mismatch, 4 timeout

struct BmsSnapshot
{
  bool online = false;
  int errorCount = 0;
  unsigned long lastUpdateMs = 0;
  uint8_t activeSlaveId = 0;
  uint8_t lastTriedSlaveId = 0;

  float packV = 0.0f;
  float current = 0.0f;
  int soc = 0;
  int soh = 0;
  int minCellTemp = 0;
  int maxCellTemp = 0;
  int avgCellTemp = 0;
  int tempPCB = 0;
  int tempSensors[4] = {0, 0, 0, 0};
  uint8_t tempSensorCount = 0;
  int batteryTemps[4] = {0, 0, 0, 0};
  uint8_t batteryTempCount = 0;
  uint16_t remainingAh = 0;
  uint16_t maxChargeCurrentLimit = 0;
  uint16_t status = 0;
  uint16_t chargeStatus = 0;
  uint16_t warning = 0;
  uint16_t protect = 0;
  uint16_t cycles = 0;
  uint16_t reservedStatus = 0;
  uint16_t cellCount = 0;
  bool dalyStateValid = false;
  uint8_t dalyOperatingState = 0;
  bool dalyChargeMosOn = false;
  bool dalyDischargeMosOn = false;
  uint32_t dalyRemainingCapacityMah = 0;
  bool dalyBalanceStateValid = false;
  uint8_t dalyBalancingCell = 0;
  uint8_t dalyLastBalancingCell = 0;
  uint32_t dalyLastBalancingCellAtMs = 0;
  bool dalyBalanceCurrentValid = false;
  uint16_t dalyBalanceCurrentMa = 0;
  uint32_t dalyBalanceUpdateMs = 0;
  bool dalySettingsValid = false;
  uint16_t dalyBalanceStartMillivolts = 0;
  uint16_t dalyBalanceDeltaMillivolts = 0;
  uint32_t dalySettingsUpdateMs = 0;
  uint8_t dalySettingsWriteStatus = 0;
  uint16_t dalySettingsWriteStartMillivolts = 0;
  uint16_t dalySettingsWriteDeltaMillivolts = 0;
  uint32_t dalySettingsWriteStartedMs = 0;
  float cellVolts[32] = {0.0f};
  float minCellV = 0.0f;
  float maxCellV = 0.0f;
  float avgCellV = 0.0f;
  float cellDeltaV = 0.0f;

  uint16_t rawRegs[BMS_RAW_REGS] = {0};
  uint8_t rawCount = 0;
  uint8_t rawSlaveId = 0;
  uint8_t rawFunction = 0;
  uint8_t rawByteCount = 0;
  uint16_t crcReceived = 0;
  uint16_t crcCalculated = 0;
};

BmsSnapshot bms;
WebServer server(80);
extern const char UI_THEME_BASE_VARS[] PROGMEM;
extern const char UI_SHARED_CSS[] PROGMEM;
extern const char UI_SHARED_JS[] PROGMEM;
extern const char INDEX_HTML[] PROGMEM;
extern const char DASHBOARD_HTML[] PROGMEM;
extern const char BALANCER_HTML[] PROGMEM;
extern const char INVERTER_HTML[] PROGMEM;
extern const char LOG_HTML[] PROGMEM;
extern const char SETUP_HTML[] PROGMEM;

void handleSetup();
void handleDashboard();
void handleBalancer();
void handleLogs();
String buildTopNavHtml(const char *activePage);
String buildBadgeHtml();
void handleFirmwareUpdate();
void handleFirmwareUpdateUpload();
void handleBmsControl();
void handleDalyBmsSettings();
void handleJkBalancerSettings();

uint8_t configuredBmsBleModel()
{
  if (!cfg.enableBms || strcmp(cfg.bmsTransport, "bluetooth") != 0)
    return BMS_BLE_MODEL_NONE;
  if (strcmp(cfg.bmsModel, "jkong") == 0)
    return BMS_BLE_MODEL_JKONG;
  if (strcmp(cfg.bmsModel, "daly") == 0)
    return BMS_BLE_MODEL_DALY;
  return BMS_BLE_MODEL_NONE;
}

void configureBleMonitors()
{
  configureDalyBleMonitor(cfg.enableDalyBalancerBt, cfg.dalyBleAddress, cfg.dalyBleAddressType);
  configureBmsBleMonitor(configuredBmsBleModel(), cfg.bmsBleAddress, cfg.bmsBleAddressType);
}

struct BmsDebugState
{
  uint32_t pollCount = 0;
  uint32_t successCount = 0;
  uint32_t failCount = 0;
  uint32_t shortFrameCount = 0;
  uint32_t slaveMismatchCount = 0;
  uint32_t functionMismatchCount = 0;
  uint32_t crcMismatchCount = 0;
  uint32_t lengthMismatchCount = 0;
  uint32_t lastPollStartMs = 0;
  uint32_t lastPollDurationMs = 0;
  uint32_t lastSuccessMs = 0;
  uint16_t lastFrameLen = 0;
  BmsFailReason lastFailReason = BmsFailReason::None;
  uint8_t lastResponse[80] = {0};
  uint8_t lastResponseLen = 0;
  bool canDriverInstalled = false;
  bool canStarted = false;
  esp_err_t canInitResult = ESP_FAIL;
  esp_err_t canStartResult = ESP_FAIL;
  uint32_t canTxCount = 0;
  uint32_t canTxFail = 0;
  esp_err_t lastCanTxResult = ESP_OK;
  esp_err_t canStatusResult = ESP_FAIL;
  twai_status_info_t canStatus = {};
  struct CanFrameSnapshot
  {
    uint32_t id = 0;
    uint8_t len = 0;
    uint8_t data[8] = {0};
  };
  static constexpr uint8_t CAN_FRAME_CAPACITY = 8;
  CanFrameSnapshot canFrames[CAN_FRAME_CAPACITY] = {};
  uint8_t canFrameCount = 0;
};

BmsDebugState dbg;

struct DebugLogState
{
  static constexpr uint8_t TAG_BUCKET_COUNT = 12;
  char lines[TAG_BUCKET_COUNT][DEBUG_LOG_STORAGE_CAPACITY][DEBUG_LOG_LINE_MAX] = {};
  uint32_t times[TAG_BUCKET_COUNT][DEBUG_LOG_STORAGE_CAPACITY] = {};
  uint16_t count[TAG_BUCKET_COUNT] = {};
  uint16_t head[TAG_BUCKET_COUNT] = {};
};

DebugLogState logState;

struct LogStreamClient
{
  WiFiClient client;
  bool active = false;
};

constexpr uint8_t LOG_STREAM_CLIENT_CAPACITY = 2;
LogStreamClient logStreamClients[LOG_STREAM_CLIENT_CAPACITY];
unsigned long logStreamHeartbeatAtMs = 0;

bool wifiConnected()
{
  return WiFi.status() == WL_CONNECTED;
}

uint16_t getModbusCRC(const uint8_t *buf, size_t len)
{
  uint16_t crc = 0xFFFF;
  for (size_t pos = 0; pos < len; pos++)
  {
    crc ^= (uint16_t)buf[pos];
    for (int i = 8; i != 0; i--)
    {
      if ((crc & 0x0001) != 0)
      {
        crc >>= 1;
        crc ^= 0xA001;
      }
      else
      {
        crc >>= 1;
      }
    }
  }
  return crc;
}

static inline uint16_t readReg16(const uint8_t *frame, uint8_t regIndex)
{
  size_t bytePos = 3 + (size_t)regIndex * 2;
  return ((uint16_t)frame[bytePos] << 8) | frame[bytePos + 1];
}

static inline float roundTo2(float value)
{
  return roundf(value * 100.0f) / 100.0f;
}

static inline float roundTo3(float value)
{
  return roundf(value * 1000.0f) / 1000.0f;
}

String formatJsonFloat(float value, uint8_t decimals = 3)
{
  if (!isfinite(value))
    value = 0.0f;
  char buf[20];
  snprintf(buf, sizeof(buf), "%.*f", decimals, value);
  return String(buf);
}

String formatHex16(uint16_t value)
{
  char buf[8];
  snprintf(buf, sizeof(buf), "0x%04X", value);
  return String(buf);
}

String formatHex32(uint32_t value)
{
  char buf[11];
  snprintf(buf, sizeof(buf), "0x%08lX", (unsigned long)value);
  return String(buf);
}

String formatIntArray(const int *values, uint8_t count)
{
  String out;
  for (uint8_t i = 0; i < count; i++)
  {
    if (values[i] == INT16_MIN)
      continue;
    if (!out.isEmpty())
      out += ", ";
    out += String(values[i]);
  }
  if (out.isEmpty())
  {
    out = "none";
  }
  return out;
}

String formatByteBuffer(const uint8_t *buf, size_t len)
{
  String out;
  for (size_t i = 0; i < len; i++)
  {
    if (i > 0)
      out += ' ';
    char tmp[4];
    snprintf(tmp, sizeof(tmp), "%02X", buf[i]);
    out += tmp;
  }
  return out;
}

String formatByteBufferDec(const uint8_t *buf, size_t len)
{
  String out;
  for (size_t i = 0; i < len; i++)
  {
    if (i > 0)
      out += ", ";
    out += String(buf[i]);
  }
  if (out.isEmpty())
  {
    out = "none";
  }
  return out;
}

String formatTempPair(uint16_t raw)
{
  return String((uint8_t)(raw >> 8)) + ", " + String((uint8_t)(raw & 0xFF));
}

String htmlEscape(const String &input)
{
  String out;
  out.reserve(input.length() * 2);
  for (size_t i = 0; i < input.length(); i++)
  {
    char ch = input[i];
    switch (ch)
    {
    case '&':
      out += "&amp;";
      break;
    case '<':
      out += "&lt;";
      break;
    case '>':
      out += "&gt;";
      break;
    case '"':
      out += "&quot;";
      break;
    case '\'':
      out += "&#39;";
      break;
    default:
      out += ch;
      break;
    }
  }
  return out;
}

template <size_t N>
void copyStringField(char (&dest)[N], const String &value)
{
  snprintf(dest, N, "%s", value.c_str());
}

uint8_t clampPinValue(int value)
{
  if (value < 0)
    return 0;
  if (value > 39)
    return 39;
  return (uint8_t)value;
}

void setDefaultConfig()
{
  memset(&cfg, 0, sizeof(cfg));
  cfg.wifiHidden = false;
#if CONFIG_IDF_TARGET_ESP32C3
  cfg.bmsDePin = 4;
  cfg.bmsRxPin = 5;
  cfg.bmsTxPin = 6;
  cfg.canRxPin = 7;
  cfg.canTxPin = 10;
#elif CONFIG_IDF_TARGET_ESP32S3
  // Keep the native USB pins (GPIO 19/20) clear on ESP32-S3 SuperMini.
  cfg.bmsDePin = 4;
  cfg.bmsRxPin = 5;
  cfg.bmsTxPin = 6;
  cfg.canRxPin = 7;
  cfg.canTxPin = 10;
#else
  cfg.bmsDePin = 4;
  cfg.bmsRxPin = 16;
  cfg.bmsTxPin = 17;
  cfg.canRxPin = 18;
  cfg.canTxPin = 19;
#endif
  cfg.enableBms = true;
  cfg.enableDeyeCan = true;
  cfg.preferredBmsId = 16;
  cfg.bmsIdMin = 1;
  cfg.bmsIdMax = 16;
  cfg.jkBmsAddress = 1;
  copyStringField(cfg.bmsTransport, "wired");
  cfg.bmsBleAddress[0] = '\0';
  cfg.bmsBleAddressType = 0;
  copyStringField(cfg.bmsModel, "vision_modbus");
  cfg.logBufferSizeDefault = LOG_BUFFER_SIZE_DEFAULT;
  cfg.logBufferSizeBmsCan = LOG_BUFFER_SIZE_BMS_CAN_DEFAULT;
  cfg.logDomLimit = 1000;
  cfg.enableDalyBalancerBt = true;
  copyStringField(cfg.balancerModel, "daly_ble");
  cfg.dalyBleAddress[0] = '\0';
  cfg.dalyBleAddressType = 0;
  copyStringField(cfg.balancerPassword, "123456");
  copyStringField(cfg.inverterModel, "deye_can");
  copyStringField(cfg.authUsername, "admin");
  cfg.authPassword[0] = '\0';
  cfg.requireLocalPassword = false;
  cfg.dashboardAlwaysPublic = false;
  cfg.customCss[0] = '\0';
}

void sanitizeConfig()
{
  cfg.bmsDePin = clampPinValue(cfg.bmsDePin);
  cfg.bmsRxPin = clampPinValue(cfg.bmsRxPin);
  cfg.bmsTxPin = clampPinValue(cfg.bmsTxPin);
  cfg.canRxPin = clampPinValue(cfg.canRxPin);
  cfg.canTxPin = clampPinValue(cfg.canTxPin);

  if (cfg.bmsIdMin == 0)
    cfg.bmsIdMin = 1;
  if (cfg.bmsIdMax == 0)
    cfg.bmsIdMax = 16;
  if (cfg.bmsIdMin > cfg.bmsIdMax)
  {
    uint8_t swapValue = cfg.bmsIdMin;
    cfg.bmsIdMin = cfg.bmsIdMax;
    cfg.bmsIdMax = swapValue;
  }
  if (cfg.jkBmsAddress == 0 || cfg.jkBmsAddress > 247)
    cfg.jkBmsAddress = 1;
  if (strcmp(cfg.bmsTransport, "wired") != 0 && strcmp(cfg.bmsTransport, "bluetooth") != 0)
    copyStringField(cfg.bmsTransport, "wired");
  if (cfg.preferredBmsId < cfg.bmsIdMin || cfg.preferredBmsId > cfg.bmsIdMax)
  {
    cfg.preferredBmsId = cfg.bmsIdMax;
  }
  cfg.bmsBleAddress[sizeof(cfg.bmsBleAddress) - 1] = '\0';
  if (cfg.bmsBleAddressType > 1)
    cfg.bmsBleAddressType = 0;
  if (cfg.logBufferSizeDefault < LOG_BUFFER_SIZE_MIN)
    cfg.logBufferSizeDefault = LOG_BUFFER_SIZE_DEFAULT;
  if (cfg.logBufferSizeDefault > LOG_BUFFER_SIZE_MAX)
    cfg.logBufferSizeDefault = LOG_BUFFER_SIZE_MAX;
  if (cfg.logBufferSizeBmsCan < LOG_BUFFER_SIZE_MIN)
    cfg.logBufferSizeBmsCan = LOG_BUFFER_SIZE_BMS_CAN_DEFAULT;
  if (cfg.logBufferSizeBmsCan > LOG_BUFFER_SIZE_MAX)
    cfg.logBufferSizeBmsCan = LOG_BUFFER_SIZE_MAX;
  if (cfg.logDomLimit < LOG_DOM_LIMIT_MIN)
    cfg.logDomLimit = 1000;
  if (cfg.logDomLimit > LOG_DOM_LIMIT_MAX)
    cfg.logDomLimit = LOG_DOM_LIMIT_MAX;
  if (cfg.dalyBleAddressType > 1)
    cfg.dalyBleAddressType = 0;
  if (strcmp(cfg.bmsModel, "vision_modbus") != 0 && strcmp(cfg.bmsModel, "jkong") != 0 && strcmp(cfg.bmsModel, "daly") != 0)
    copyStringField(cfg.bmsModel, "vision_modbus");
  if (strcmp(cfg.balancerModel, "daly_ble") != 0)
    copyStringField(cfg.balancerModel, "daly_ble");
  if (strcmp(cfg.inverterModel, "deye_can") != 0)
    copyStringField(cfg.inverterModel, "deye_can");
  cfg.dalyBleAddress[sizeof(cfg.dalyBleAddress) - 1] = '\0';
  cfg.balancerPassword[sizeof(cfg.balancerPassword) - 1] = '\0';
  if (cfg.balancerPassword[0] == '\0')
    copyStringField(cfg.balancerPassword, "123456");
  cfg.authUsername[sizeof(cfg.authUsername) - 1] = '\0';
  if (cfg.authUsername[0] == '\0')
    copyStringField(cfg.authUsername, "admin");
  cfg.authPassword[sizeof(cfg.authPassword) - 1] = '\0';
  if (cfg.authPassword[0] == '\0')
    cfg.requireLocalPassword = false;
  cfg.customCss[CUSTOM_CSS_MAX_LEN - 1] = '\0';
}

bool loadConfig()
{
  setDefaultConfig();
  if (!configPrefs.begin(CONFIG_NAMESPACE, true))
  {
    return false;
  }

  const uint32_t magic = configPrefs.getUInt("magic", 0);
  const uint16_t version = configPrefs.getUShort("version", 0);
  if (magic != CONFIG_MAGIC || version != CONFIG_VERSION)
  {
    configPrefs.end();
    sanitizeConfig();
    return false;
  }

  String wifiSsid = configPrefs.getString("wifi_ssid", "");
  String wifiPassword = configPrefs.getString("wifi_password", "");
  String customCss = configPrefs.getString("custom_css", "");
  wifiSsid.trim();
  copyStringField(cfg.wifiSsid, wifiSsid);
  copyStringField(cfg.wifiPassword, wifiPassword);
  copyStringField(cfg.customCss, customCss);
  cfg.wifiHidden = configPrefs.getBool("wifi_hidden", false);
#if CONFIG_IDF_TARGET_ESP32C3
  cfg.bmsDePin = (uint8_t)configPrefs.getUChar("bms_de_pin", 4);
  cfg.bmsRxPin = (uint8_t)configPrefs.getUChar("bms_rx_pin", 5);
  cfg.bmsTxPin = (uint8_t)configPrefs.getUChar("bms_tx_pin", 6);
  cfg.canRxPin = (uint8_t)configPrefs.getUChar("can_rx_pin", 7);
  cfg.canTxPin = (uint8_t)configPrefs.getUChar("can_tx_pin", 10);
#elif CONFIG_IDF_TARGET_ESP32S3
  cfg.bmsDePin = (uint8_t)configPrefs.getUChar("bms_de_pin", 4);
  cfg.bmsRxPin = (uint8_t)configPrefs.getUChar("bms_rx_pin", 5);
  cfg.bmsTxPin = (uint8_t)configPrefs.getUChar("bms_tx_pin", 6);
  cfg.canRxPin = (uint8_t)configPrefs.getUChar("can_rx_pin", 7);
  cfg.canTxPin = (uint8_t)configPrefs.getUChar("can_tx_pin", 10);
#else
  cfg.bmsDePin = (uint8_t)configPrefs.getUChar("bms_de_pin", 4);
  cfg.bmsRxPin = (uint8_t)configPrefs.getUChar("bms_rx_pin", 16);
  cfg.bmsTxPin = (uint8_t)configPrefs.getUChar("bms_tx_pin", 17);
  cfg.canRxPin = (uint8_t)configPrefs.getUChar("can_rx_pin", 18);
  cfg.canTxPin = (uint8_t)configPrefs.getUChar("can_tx_pin", 19);
#endif
  cfg.enableDeyeCan = configPrefs.getBool("enable_can", true);
  cfg.enableBms = configPrefs.getBool("bms_enable", true);
  cfg.preferredBmsId = (uint8_t)configPrefs.getUChar("pref_bms_id", 16);
  cfg.bmsIdMin = (uint8_t)configPrefs.getUChar("bms_id_min", 1);
  cfg.bmsIdMax = (uint8_t)configPrefs.getUChar("bms_id_max", 16);
  cfg.jkBmsAddress = (uint8_t)configPrefs.getUChar("jk_bms_addr", 1);
  copyStringField(cfg.bmsTransport, configPrefs.getString("bms_transport", "wired"));
  copyStringField(cfg.bmsBleAddress, configPrefs.getString("bms_ble_mac", ""));
  cfg.bmsBleAddressType = configPrefs.getUChar("bms_ble_type", 0);
  copyStringField(cfg.bmsModel, configPrefs.getString("bms_model", "vision_modbus"));
  cfg.logBufferSizeDefault = configPrefs.getUShort("log_buf_sz_default", configPrefs.getUShort("log_buf_sz", LOG_BUFFER_SIZE_DEFAULT));
  cfg.logBufferSizeBmsCan = configPrefs.getUShort("log_buf_sz_bms_can", LOG_BUFFER_SIZE_BMS_CAN_DEFAULT);
  cfg.logDomLimit = configPrefs.getUShort("log_dom_lim", 1000);
  cfg.enableDalyBalancerBt = configPrefs.getBool("daly_bt_enable", true);
  copyStringField(cfg.balancerModel, configPrefs.getString("bal_model", "daly_ble"));
  String dalyBleAddress = configPrefs.getString("daly_ble_mac", "");
  copyStringField(cfg.dalyBleAddress, dalyBleAddress);
  cfg.dalyBleAddressType = configPrefs.getUChar("daly_ble_type", 0);
  copyStringField(cfg.balancerPassword, configPrefs.getString("bal_password", "123456"));
  copyStringField(cfg.inverterModel, configPrefs.getString("inv_model", "deye_can"));
  copyStringField(cfg.authUsername, configPrefs.getString("auth_username", "admin"));
  String authPassword = configPrefs.getString("auth_password", "");
  copyStringField(cfg.authPassword, authPassword);
  cfg.requireLocalPassword = configPrefs.getBool("auth_local", false);
  cfg.dashboardAlwaysPublic = configPrefs.getBool("dash_public", false);
  configPrefs.end();

  sanitizeConfig();
  configLoaded = true;
  return true;
}

void saveConfig()
{
  configPrefs.begin(CONFIG_NAMESPACE, false);
  configPrefs.putUInt("magic", CONFIG_MAGIC);
  configPrefs.putUShort("version", CONFIG_VERSION);
  configPrefs.putString("wifi_ssid", cfg.wifiSsid);
  configPrefs.putString("wifi_password", cfg.wifiPassword);
  configPrefs.putBool("wifi_hidden", cfg.wifiHidden);
  configPrefs.putUChar("bms_de_pin", cfg.bmsDePin);
  configPrefs.putUChar("bms_rx_pin", cfg.bmsRxPin);
  configPrefs.putUChar("bms_tx_pin", cfg.bmsTxPin);
  configPrefs.putUChar("can_rx_pin", cfg.canRxPin);
  configPrefs.putUChar("can_tx_pin", cfg.canTxPin);
  configPrefs.putBool("enable_can", cfg.enableDeyeCan);
  configPrefs.putBool("bms_enable", cfg.enableBms);
  configPrefs.putUChar("pref_bms_id", cfg.preferredBmsId);
  configPrefs.putUChar("bms_id_min", cfg.bmsIdMin);
  configPrefs.putUChar("bms_id_max", cfg.bmsIdMax);
  configPrefs.putUChar("jk_bms_addr", cfg.jkBmsAddress);
  configPrefs.putString("bms_transport", cfg.bmsTransport);
  configPrefs.putString("bms_ble_mac", cfg.bmsBleAddress);
  configPrefs.putUChar("bms_ble_type", cfg.bmsBleAddressType);
  configPrefs.putString("bms_model", cfg.bmsModel);
  configPrefs.putUShort("log_buf_sz_default", cfg.logBufferSizeDefault);
  configPrefs.putUShort("log_buf_sz_bms_can", cfg.logBufferSizeBmsCan);
  configPrefs.putUShort("log_dom_lim", cfg.logDomLimit);
  configPrefs.putBool("daly_bt_enable", cfg.enableDalyBalancerBt);
  configPrefs.putString("bal_model", cfg.balancerModel);
  configPrefs.putString("daly_ble_mac", cfg.dalyBleAddress);
  configPrefs.putUChar("daly_ble_type", cfg.dalyBleAddressType);
  configPrefs.putString("bal_password", cfg.balancerPassword);
  configPrefs.putString("inv_model", cfg.inverterModel);
  configPrefs.putString("auth_username", cfg.authUsername);
  configPrefs.putString("auth_password", cfg.authPassword);
  configPrefs.putBool("auth_local", cfg.requireLocalPassword);
  configPrefs.putBool("dash_public", cfg.dashboardAlwaysPublic);
  configPrefs.putString("custom_css", cfg.customCss);
  configPrefs.end();
  configLoaded = true;
}

void clearConfig()
{
  configPrefs.begin(CONFIG_NAMESPACE, false);
  configPrefs.clear();
  configPrefs.end();
  setDefaultConfig();
  configLoaded = false;
}

String failReasonText(BmsFailReason reason)
{
  switch (reason)
  {
  case BmsFailReason::ShortFrame:
    return "short frame";
  case BmsFailReason::SlaveMismatch:
    return "slave id mismatch";
  case BmsFailReason::FunctionMismatch:
    return "function mismatch";
  case BmsFailReason::CrcMismatch:
    return "CRC mismatch";
  case BmsFailReason::LengthMismatch:
    return "length mismatch";
  case BmsFailReason::None:
  default:
    return "none";
  }
}

constexpr const char *LOG_TAG_NAMES[DebugLogState::TAG_BUCKET_COUNT] = {
    "BMS",
    "CAN",
    "BAL",
    "STAT",
    "CFG",
    "BOOT",
    "WIFI",
    "HTTP",
    "OTA",
    "AP",
    "D",
    "GEN",
};

constexpr uint8_t LOG_BUCKET_BMS = 0;
constexpr uint8_t LOG_BUCKET_CAN = 1;

uint8_t logTagBucketIndex(const char *tag)
{
  if (tag == nullptr || tag[0] == '\0')
  {
    return DebugLogState::TAG_BUCKET_COUNT - 1;
  }

  for (uint8_t i = 0; i < DebugLogState::TAG_BUCKET_COUNT; i++)
  {
    const char *ref = LOG_TAG_NAMES[i];
    size_t j = 0;
    for (; tag[j] != '\0' && ref[j] != '\0'; j++)
    {
      char a = tag[j];
      char b = ref[j];
      if (a >= 'a' && a <= 'z')
        a = (char)(a - ('a' - 'A'));
      if (b >= 'a' && b <= 'z')
        b = (char)(b - ('a' - 'A'));
      if (a != b)
        break;
    }
    if (tag[j] == '\0' && ref[j] == '\0')
    {
      return i;
    }
  }

  return DebugLogState::TAG_BUCKET_COUNT - 1;
}

uint16_t logBucketCapacity(uint8_t bucket)
{
  const uint16_t defaultCapacity = cfg.logBufferSizeDefault ? cfg.logBufferSizeDefault : LOG_BUFFER_SIZE_DEFAULT;
  const uint16_t bmsCanCapacity = cfg.logBufferSizeBmsCan ? cfg.logBufferSizeBmsCan : LOG_BUFFER_SIZE_BMS_CAN_DEFAULT;
  if (bucket == LOG_BUCKET_BMS || bucket == LOG_BUCKET_CAN)
    return bmsCanCapacity;
  return defaultCapacity;
}

void trimDebugLogState()
{
  for (uint8_t bucket = 0; bucket < DebugLogState::TAG_BUCKET_COUNT; bucket++)
  {
    const uint16_t capacity = logBucketCapacity(bucket);
    if (logState.count[bucket] > capacity)
    {
      logState.count[bucket] = capacity;
    }
  }
}

void extractLogTag(const char *line, char *tagOut, size_t tagOutSize)
{
  if (tagOut == nullptr || tagOutSize == 0)
  {
    return;
  }

  snprintf(tagOut, tagOutSize, "GEN");
  if (line == nullptr || line[0] != '[')
  {
    return;
  }

  const char *end = strchr(line + 1, ']');
  if (end == nullptr || end <= line + 1)
  {
    return;
  }

  size_t len = (size_t)(end - (line + 1));
  if (len >= tagOutSize)
  {
    len = tagOutSize - 1;
  }
  for (size_t i = 0; i < len; i++)
  {
    char ch = line[1 + i];
    if (ch >= 'a' && ch <= 'z')
      ch = (char)(ch - ('a' - 'A'));
    tagOut[i] = ch;
  }
  tagOut[len] = '\0';
}

void appendDebugLog(const char *line)
{
  if (line == nullptr || line[0] == '\0')
  {
    return;
  }

  char tag[8];
  extractLogTag(line, tag, sizeof(tag));
  const uint8_t bucket = logTagBucketIndex(tag);
  const uint16_t capacity = logBucketCapacity(bucket);
  if (logState.count[bucket] > capacity)
  {
    logState.count[bucket] = capacity;
  }
  snprintf(logState.lines[bucket][logState.head[bucket]], DEBUG_LOG_LINE_MAX, "%s", line);
  logState.times[bucket][logState.head[bucket]] = millis();
  logState.head[bucket] = (uint16_t)((logState.head[bucket] + 1) % DEBUG_LOG_STORAGE_CAPACITY);
  if (logState.count[bucket] < capacity)
  {
    logState.count[bucket]++;
  }
}

void pruneLogStreamClients()
{
  for (uint8_t i = 0; i < LOG_STREAM_CLIENT_CAPACITY; i++)
  {
    if (!logStreamClients[i].active)
      continue;
    if (logStreamClients[i].client.connected())
      continue;
    logStreamClients[i].client.stop();
    logStreamClients[i].active = false;
  }
}

static void appendDebugLogEntryJson(String &json, const char *line, uint32_t tsMs);
static String buildDebugLogEntryJson(const char *line, uint32_t tsMs);
String buildDebugLogJson();

void broadcastLogLineToStream(const char *line)
{
  pruneLogStreamClients();
  const uint32_t ts = millis();
  String payload = buildDebugLogEntryJson(line, ts);
  for (uint8_t i = 0; i < LOG_STREAM_CLIENT_CAPACITY; i++)
  {
    if (!logStreamClients[i].active)
      continue;
    WiFiClient &client = logStreamClients[i].client;
    client.print("event: log\n");
    client.print("data: ");
    client.print(payload);
    client.print("\n\n");
    client.flush();
    if (!client.connected())
    {
      client.stop();
      logStreamClients[i].active = false;
    }
  }
}

static void appendJsonString(String &out, const char *value)
{
  out += '"';
  if (value != nullptr)
  {
    for (const unsigned char *p = (const unsigned char *)value; *p != '\0'; ++p)
    {
      switch (*p)
      {
      case '\\':
        out += "\\\\";
        break;
      case '"':
        out += "\\\"";
        break;
      case '\b':
        out += "\\b";
        break;
      case '\f':
        out += "\\f";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if (*p < 0x20)
        {
          char buf[7];
          snprintf(buf, sizeof(buf), "\\u%04X", *p);
          out += buf;
        }
        else
        {
          out += (char)*p;
        }
        break;
      }
    }
  }
  out += '"';
}

static void appendDebugLogEntryJson(String &json, const char *line, uint32_t tsMs)
{
  json += "{\"ts\":";
  json += tsMs;
  json += ",\"line\":";
  appendJsonString(json, line);
  json += "}";
}

static String buildDebugLogEntryJson(const char *line, uint32_t tsMs)
{
  String json;
  json.reserve(32 + strlen(line ? line : "") + 8);
  appendDebugLogEntryJson(json, line, tsMs);
  return json;
}

String buildDebugLogJson()
{
  String json;
  size_t totalCount = 0;
  for (uint8_t bucket = 0; bucket < DebugLogState::TAG_BUCKET_COUNT; bucket++)
  {
    const uint16_t capacity = logBucketCapacity(bucket);
    totalCount += (logState.count[bucket] < capacity) ? logState.count[bucket] : capacity;
  }
  json.reserve(64 + totalCount * 256);
  json += "[";
  uint16_t capacity[DebugLogState::TAG_BUCKET_COUNT];
  uint16_t remaining[DebugLogState::TAG_BUCKET_COUNT];
  uint16_t cursor[DebugLogState::TAG_BUCKET_COUNT];
  for (uint8_t bucket = 0; bucket < DebugLogState::TAG_BUCKET_COUNT; bucket++)
  {
    capacity[bucket] = logBucketCapacity(bucket);
    remaining[bucket] = (logState.count[bucket] < capacity[bucket]) ? logState.count[bucket] : capacity[bucket];
    cursor[bucket] = (uint16_t)((logState.head[bucket] + DEBUG_LOG_STORAGE_CAPACITY - remaining[bucket]) % DEBUG_LOG_STORAGE_CAPACITY);
  }

  bool first = true;
  while (true)
  {
    int bestBucket = -1;
    uint32_t bestTs = 0;
    for (uint8_t bucket = 0; bucket < DebugLogState::TAG_BUCKET_COUNT; bucket++)
    {
      if (remaining[bucket] == 0)
        continue;
      const uint32_t ts = logState.times[bucket][cursor[bucket]];
      if (bestBucket < 0 || ts < bestTs)
      {
        bestBucket = bucket;
        bestTs = ts;
      }
    }
    if (bestBucket < 0)
    {
      break;
    }
    if (!first)
      json += ",";
    first = false;
    appendDebugLogEntryJson(json, logState.lines[bestBucket][cursor[bestBucket]], logState.times[bestBucket][cursor[bestBucket]]);
    cursor[bestBucket] = (uint16_t)((cursor[bestBucket] + 1) % DEBUG_LOG_STORAGE_CAPACITY);
    remaining[bestBucket]--;
  }
  json += "]";
  return json;
}

void debugPrintf(const char *fmt, ...)
{
  char buffer[256];
  va_list args;
  va_start(args, fmt);
  vsnprintf(buffer, sizeof(buffer), fmt, args);
  va_end(args);
  if ((!cfg.enableBms && strncmp(buffer, "[BMS", 4) == 0) ||
      (!cfg.enableDalyBalancerBt && (strncmp(buffer, "[BAL]", 5) == 0 || strncmp(buffer, "[DALY-BLE]", 10) == 0)) ||
      (!cfg.enableDeyeCan && strncmp(buffer, "[CAN]", 5) == 0))
  {
    return;
  }
  appendDebugLog(buffer);
  broadcastLogLineToStream(buffer);
  if (!ENABLE_DEBUG_SERIAL)
  {
    return;
  }
  Serial.printf("[D] %s\n", buffer);
}

String canStateText(twai_state_t state)
{
  switch (state)
  {
  case TWAI_STATE_STOPPED:
    return "stopped";
  case TWAI_STATE_RUNNING:
    return "running";
  case TWAI_STATE_BUS_OFF:
    return "bus-off";
  case TWAI_STATE_RECOVERING:
    return "recovering";
  default:
    return "unknown";
  }
}

void refreshCanStatus()
{
  if (!cfg.enableDeyeCan || !dbg.canStarted)
  {
    return;
  }

  dbg.canStatusResult = twai_get_status_info(&dbg.canStatus);
  if (dbg.canStatusResult == ESP_OK && ENABLE_DEBUG_SERIAL)
  {
    debugPrintf("[CAN] state=%s tx_err=%u rx_err=%u tx_fail=%u rx_missed=%u bus_err=%u arb_lost=%u queue=%u",
                canStateText(dbg.canStatus.state).c_str(),
                dbg.canStatus.tx_error_counter,
                dbg.canStatus.rx_error_counter,
                dbg.canStatus.tx_failed_count,
                dbg.canStatus.rx_missed_count,
                dbg.canStatus.bus_error_count,
                dbg.canStatus.arb_lost_count,
                dbg.canStatus.msgs_to_tx);
  }
}

const char *rawRegisterName(uint8_t index)
{
  switch (index)
  {
  case 0x00:
    return "pack voltage";
  case 0x01:
    return "current";
  case 0x02:
    return "cell 1";
  case 0x03:
    return "cell 2";
  case 0x04:
    return "cell 3";
  case 0x05:
    return "cell 4";
  case 0x06:
    return "cell 5";
  case 0x07:
    return "cell 6";
  case 0x08:
    return "cell 7";
  case 0x09:
    return "cell 8";
  case 0x0A:
    return "cell 9";
  case 0x0B:
    return "cell 10";
  case 0x0C:
    return "cell 11";
  case 0x0D:
    return "cell 12";
  case 0x0E:
    return "cell 13";
  case 0x0F:
    return "cell 14";
  case 0x10:
    return "cell 15";
  case 0x11:
    return "cell 16";
  case 0x12:
    return "temp pcb";
  case 0x13:
    return "temp min";
  case 0x14:
    return "temp max";
  case 0x15:
    return "remaining Ah";
  case 0x16:
    return "max charge current";
  case 0x17:
    return "SOH";
  case 0x18:
    return "SOC";
  case 0x19:
    return "charge status";
  case 0x1B:
    return "status";
  case 0x1C:
    return "warning";
  case 0x1D:
    return "protect";
  case 0x1E:
    return "cell count";
  case 0x1F:
    return "pack voltage limit";
  case 0x20:
    return "pack max capacity";
  case 0x21:
    return "battery temp 1/2";
  case 0x22:
    return "battery temp 3/4";
  default:
    return "unknown";
  }
}

struct FlagName
{
  uint16_t bit;
  const char *name;
};

const FlagName MAIN_STATUS_FLAGS[] = {
    {0x1000, "Balancing"},
};

const FlagName CHARGE_STATUS_FLAGS[] = {
    {0x0001, "Charge"},
    {0x0002, "Discharge"},
};

const FlagName WARNING_FLAGS[] = {
    {0x0001, "Cell overvoltage"},
    {0x0002, "Cell undervoltage"},
    {0x0004, "Pack overvoltage"},
    {0x0008, "Pack undervoltage"},
    {0x0010, "Charge overtemperature"},
    {0x0020, "Charge undertemperature"},
    {0x0040, "Discharge overtemperature"},
    {0x0080, "Discharge undertemperature"},
    {0x0100, "Charge overcurrent"},
    {0x0200, "Discharge overcurrent"},
    {0x0400, "Short circuit"},
    {0x0800, "IC front-end error"},
    {0x1000, "Mosfet software lock"},
};

const FlagName PROTECT_FLAGS[] = {
    {0x0001, "Single overvoltage"},
    {0x0002, "Single undervoltage"},
    {0x0004, "Whole group overvoltage"},
    {0x0008, "Whole group undervoltage"},
    {0x0010, "Charge overtemperature"},
    {0x0020, "Charge undertemperature"},
    {0x0040, "Discharge overtemperature"},
    {0x0080, "Discharge undertemperature"},
    {0x0100, "Charge overcurrent"},
    {0x0200, "Discharge overcurrent"},
    {0x0400, "Short circuit"},
    {0x0800, "IC front-end error"},
    {0x1000, "Software lock MOS"},
};

String decodeBitmask(uint16_t mask, const FlagName *flags, size_t flagCount)
{
  String out;
  for (size_t i = 0; i < flagCount; i++)
  {
    if ((mask & flags[i].bit) == 0)
      continue;
    if (!out.isEmpty())
      out += ", ";
    out += flags[i].name;
  }
  if (out.isEmpty())
    out = "none";
  return out;
}

String formatUptime()
{
  unsigned long sec = millis() / 1000UL;
  unsigned int days = sec / 86400UL;
  sec %= 86400UL;
  unsigned int hours = sec / 3600UL;
  sec %= 3600UL;
  unsigned int minutes = sec / 60UL;
  unsigned int seconds = sec % 60UL;

  String out;
  if (days > 0)
  {
    out += String(days) + "d ";
  }
  out += String(hours) + "h ";
  out += String(minutes) + "m ";
  out += String(seconds) + "s";
  return out;
}

String batteryStateText()
{
  return bms.online ? "ONLINE" : "OFFLINE";
}

String statusFlagsText();
String statusCategory();
String haStatusCategory();

String healthText()
{
  if (bms.warning != 0)
  {
    return "Warnings: " + decodeBitmask(bms.warning, WARNING_FLAGS, sizeof(WARNING_FLAGS) / sizeof(WARNING_FLAGS[0]));
  }
  if (bms.protect != 0)
  {
    return "Protected: " + decodeBitmask(bms.protect, PROTECT_FLAGS, sizeof(PROTECT_FLAGS) / sizeof(PROTECT_FLAGS[0]));
  }
  return "Normal";
}

String operatingStateText()
{
  return statusCategory();
}

String healthClass()
{
  if (bms.warning != 0)
  {
    return "warn";
  }
  if (bms.protect != 0)
  {
    return "warn";
  }
  return "soft";
}

String chargeStatusText()
{
  return decodeBitmask(bms.chargeStatus, CHARGE_STATUS_FLAGS, sizeof(CHARGE_STATUS_FLAGS) / sizeof(CHARGE_STATUS_FLAGS[0]));
}

String statusCategory()
{
  if (!bms.online)
  {
    return "Offline";
  }
  if (bms.protect != 0)
  {
    return "Protected";
  }
  if (bms.warning != 0)
  {
    return "Warning";
  }
  const bool charging = (bms.chargeStatus & 0x0001) != 0;
  const bool discharging = (bms.chargeStatus & 0x0002) != 0;
  if (charging && discharging)
  {
    return "Charging + Discharging";
  }
  if (charging)
  {
    return "Charging";
  }
  if (discharging)
  {
    return "Discharging";
  }
  return statusFlagsText();
}

String statusFlagsText()
{
  if (!bms.online)
  {
    return "Offline";
  }
  if (bms.status == 0)
  {
    return "Standby";
  }
  const String decoded = decodeBitmask(bms.status, MAIN_STATUS_FLAGS, sizeof(MAIN_STATUS_FLAGS) / sizeof(MAIN_STATUS_FLAGS[0]));
  if (decoded != "none")
  {
    return decoded;
  }
  return "Active";
}

String warningFlagsText()
{
  return decodeBitmask(bms.warning, WARNING_FLAGS, sizeof(WARNING_FLAGS) / sizeof(WARNING_FLAGS[0]));
}

String protectFlagsText()
{
  return decodeBitmask(bms.protect, PROTECT_FLAGS, sizeof(PROTECT_FLAGS) / sizeof(PROTECT_FLAGS[0]));
}

String haStatusCategory()
{
  const String category = statusCategory();
  if (category == "Offline")
    return "offline";
  if (category == "Protected")
    return "protected";
  if (category == "Warning")
    return "warning";
  if (category == "Charging" || category == "Discharging" || category == "Charging + Discharging")
    return "charging";
  return "status";
}

String statusDetailText()
{
  return statusCategory();
}

String statusMessageText()
{
  const String category = statusCategory();
  if (category == "Protected")
    return protectFlagsText();
  if (category == "Warning")
    return warningFlagsText();
  if (category == "Charging" || category == "Discharging" || category == "Charging + Discharging")
    return chargeStatusText();
  return statusFlagsText();
}

String rawRegisterCardClass(uint8_t index)
{
  switch (index)
  {
  case 0x00:
  case 0x01:
    return "reg-card reg-card-pack";
  case 0x02:
  case 0x03:
  case 0x04:
  case 0x05:
  case 0x06:
  case 0x07:
  case 0x08:
  case 0x09:
  case 0x0A:
  case 0x0B:
  case 0x0C:
  case 0x0D:
  case 0x0E:
  case 0x0F:
  case 0x10:
  case 0x11:
    return "reg-card reg-card-cell";
  case 0x12:
  case 0x13:
  case 0x14:
  case 0x21:
  case 0x22:
    return "reg-card reg-card-temp";
  case 0x15:
  case 0x17:
  case 0x18:
    return "reg-card reg-card-metric";
  case 0x19:
  case 0x1B:
  case 0x1C:
  case 0x1D:
    return "reg-card reg-card-status";
  case 0x16:
  case 0x1E:
  case 0x1F:
  case 0x20:
    return "reg-card reg-card-config";
  default:
    return "reg-card reg-card-unknown";
  }
}

String buildDiagRawRegistersHtml()
{
  String html;
  html.reserve(96 + bms.rawCount * 160);
  html += "<div class='card'><h2 style='margin:0'>Raw registers</h2><div class='reg-grid'>";
  for (uint8_t i = 0; i < bms.rawCount; i++)
  {
    html += "<div class='";
    html += rawRegisterCardClass(i);
    html += "'>";
    html += "<div class='reg-line reg-name'>";
    html += rawRegisterName(i);
    html += "</div>";
    html += "<div class='reg-line reg-code'>";
    html += formatHex16(i);
    html += " = ";
    html += formatHex16(bms.rawRegs[i]);
    html += "</div>";
    html += "<div class='reg-line reg-dec'>";
    if (i == 0x21 || i == 0x22)
    {
      html += formatTempPair(bms.rawRegs[i]);
    }
    else if (i == 0x19)
    {
      html += chargeStatusText();
    }
    else if (i == 0x1B)
    {
      html += statusFlagsText();
    }
    else if (i == 0x1C)
    {
      html += warningFlagsText();
    }
    else if (i == 0x1D)
    {
      html += protectFlagsText();
    }
    else
    {
      html += String(bms.rawRegs[i]);
    }
    html += "</div>";
    html += "</div>";
  }
  html += "</div></div>";
  return html;
}

String buildDiagLastBmsFrameHtml()
{
  String html;
  html.reserve(160 + dbg.lastResponseLen * 4);
  html += "<div class='card'><h2 style='margin:0'>Last BMS frame</h2>";
  html += "<div class='soft'>Last UART/Modbus response from the BMS, not CAN.</div>";
  html += "<div class='reg-card reg-card-meta' style='margin-top:12px'>";
  html += "<div class='reg-line reg-name'>Frame</div>";
  html += "<div class='reg-line reg-code'>Len ";
  html += String(dbg.lastResponseLen);
  html += "</div>";
  html += "<div class='reg-line reg-dec' style='word-break:break-all'>";
  html += htmlEscape(formatByteBuffer(dbg.lastResponse, dbg.lastResponseLen));
  html += "</div>";
  html += "</div></div>";
  return html;
}

static String canFrameTitle(uint32_t id)
{
  switch (id)
  {
  case 0x351:
    return "Status";
  case 0x355:
    return "SOC";
  case 0x356:
    return "Pack voltage / current";
  case 0x359:
    return "Node / mode";
  case 0x35E:
    return "Manufacturer";
  case 0x35F:
    return "Capacity / config";
  default:
    return "Unknown frame";
  }
}

static void appendCanField(String &html, const char *name, const String &value)
{
  html += "<div class='can-row'><span class='can-k'>";
  html += name;
  html += "</span><span class='can-v'>";
  html += value;
  html += "</span></div>";
}

String canFrameCardClass(uint32_t id)
{
  switch (id)
  {
  case 0x351:
    return "reg-card reg-card-status";
  case 0x355:
    return "reg-card reg-card-metric";
  case 0x356:
    return "reg-card reg-card-pack";
  case 0x359:
    return "reg-card reg-card-activity";
  case 0x35E:
    return "reg-card reg-card-meta";
  case 0x35F:
    return "reg-card reg-card-config";
  default:
    return "reg-card reg-card-unknown";
  }
}

String buildDiagCanHtml()
{
  String html;
  html.reserve(180 + dbg.canFrameCount * 220);
  html += "<div class='card'><h2 style='margin:0'>CAN frames</h2>";
  html += "<div>CAN init: ";
  html += String((int)dbg.canInitResult);
  html += " | CAN start: ";
  html += String((int)dbg.canStartResult);
  html += " | CAN state: ";
  html += dbg.canStarted ? "started" : (cfg.enableDeyeCan ? "not started" : "disabled");
  html += "</div>";
  html += "<div>CAN TWAI state: ";
  html += dbg.canStatusResult == ESP_OK ? canStateText(dbg.canStatus.state) : "unknown";
  html += " | TX err: ";
  html += String(dbg.canStatus.tx_error_counter);
  html += " | RX err: ";
  html += String(dbg.canStatus.rx_error_counter);
  html += "</div>";
  html += "<div>CAN bus err: ";
  html += String(dbg.canStatus.bus_error_count);
  html += " | Arb lost: ";
  html += String(dbg.canStatus.arb_lost_count);
  html += " | Queue: ";
  html += String(dbg.canStatus.msgs_to_tx);
  html += "</div>";
  html += "<div>CAN tx: ";
  html += String(dbg.canTxCount);
  html += " | CAN tx fail: ";
  html += String(dbg.canTxFail);
  html += "</div>";
  html += "</div>";
  html += "<div class='reg-grid can-grid'>";
  if (dbg.canFrameCount == 0)
  {
    html += "<div class='soft'>No CAN frames captured yet.</div>";
  }
  for (uint8_t i = 0; i < dbg.canFrameCount; i++)
  {
    const auto &frame = dbg.canFrames[i];
    html += "<div class='";
    html += canFrameCardClass(frame.id);
    html += " can-card'>";
    html += "<div class='reg-line reg-name'>";
    html += canFrameTitle(frame.id);
    html += "</div>";
    html += "<div class='reg-line reg-code'>ID ";
    html += formatHex16((uint16_t)frame.id);
    html += " | LEN ";
    html += String(frame.len);
    html += "</div>";
    html += "<div class='reg-line reg-dec' style='word-break:break-all'>";
    html += htmlEscape(formatByteBuffer(frame.data, frame.len));
    html += "</div>";
    switch (frame.id)
    {
    case 0x351:
    {
      uint16_t w0 = (uint16_t)frame.data[0] | ((uint16_t)frame.data[1] << 8);
      uint16_t w1 = (uint16_t)frame.data[2] | ((uint16_t)frame.data[3] << 8);
      uint16_t w2 = (uint16_t)frame.data[4] | ((uint16_t)frame.data[5] << 8);
      uint16_t w3 = (uint16_t)frame.data[6] | ((uint16_t)frame.data[7] << 8);
      appendCanField(html, "Word 0", String(w0));
      appendCanField(html, "Word 1", String(w1));
      appendCanField(html, "Word 2", String(w2));
      appendCanField(html, "Word 3", String(w3));
      break;
    }
    case 0x355:
      appendCanField(html, "SOC", String((uint16_t)frame.data[0] | ((uint16_t)frame.data[1] << 8)) + " %");
      appendCanField(html, "Word 1", String((uint16_t)frame.data[2] | ((uint16_t)frame.data[3] << 8)));
      appendCanField(html, "Word 2", String((uint16_t)frame.data[4] | ((uint16_t)frame.data[5] << 8)));
      appendCanField(html, "Word 3", String((uint16_t)frame.data[6] | ((uint16_t)frame.data[7] << 8)));
      break;
    case 0x356:
    {
      int16_t rawCurrent = (int16_t)(((uint16_t)frame.data[2]) | ((uint16_t)frame.data[3] << 8));
      float packV = ((uint16_t)frame.data[0] | ((uint16_t)frame.data[1] << 8)) / 100.0f;
      float currentA = rawCurrent / 10.0f;
      appendCanField(html, "Pack voltage", formatJsonFloat(packV, 2) + " V (" + String((uint16_t)frame.data[0] | ((uint16_t)frame.data[1] << 8)) + ")");
      appendCanField(html, "Pack current", formatJsonFloat(currentA, 1) + " A (" + String(rawCurrent) + ")");
      appendCanField(html, "Word 2", String((uint16_t)frame.data[4] | ((uint16_t)frame.data[5] << 8)));
      appendCanField(html, "Word 3", String((uint16_t)frame.data[6] | ((uint16_t)frame.data[7] << 8)));
      break;
    }
    case 0x359:
      appendCanField(html, "Byte 0", String(frame.data[0]));
      appendCanField(html, "Byte 1", String(frame.data[1]));
      appendCanField(html, "Byte 2", String(frame.data[2]));
      appendCanField(html, "Byte 3", String(frame.data[3]));
      appendCanField(html, "Byte 4", String((char)frame.data[4]));
      appendCanField(html, "Byte 5", String(frame.data[5]));
      appendCanField(html, "Byte 6", String(frame.data[6]));
      appendCanField(html, "Byte 7", String(frame.data[7]));
      break;
    case 0x35E:
    {
      char text[9] = {0};
      memcpy(text, frame.data, min<uint8_t>(8, frame.len));
      appendCanField(html, "ASCII", String(text));
      break;
    }
    case 0x35F:
      appendCanField(html, "Capacity 0", String((uint16_t)frame.data[0] | ((uint16_t)frame.data[1] << 8)) + " Ah");
      appendCanField(html, "Word 1", String((uint16_t)frame.data[2] | ((uint16_t)frame.data[3] << 8)));
      appendCanField(html, "Capacity 2", String((uint16_t)frame.data[4] | ((uint16_t)frame.data[5] << 8)) + " Ah");
      appendCanField(html, "Word 3", String((uint16_t)frame.data[6] | ((uint16_t)frame.data[7] << 8)));
      break;
    default:
      appendCanField(html, "Hex", htmlEscape(formatByteBuffer(frame.data, frame.len)));
      appendCanField(html, "Dec", htmlEscape(formatByteBufferDec(frame.data, frame.len)));
      break;
    }
    html += "</div>";
  }
  html += "</div></div>";
  return html;
}

void captureCanFrame(uint32_t id, uint8_t len, const uint8_t *data)
{
  for (uint8_t i = 0; i < dbg.canFrameCount; i++)
  {
    if (dbg.canFrames[i].id == id)
    {
      dbg.canFrames[i].len = len;
      memcpy(dbg.canFrames[i].data, data, len);
      return;
    }
  }

  if (dbg.canFrameCount >= BmsDebugState::CAN_FRAME_CAPACITY)
    return;

  auto &frame = dbg.canFrames[dbg.canFrameCount++];
  frame.id = id;
  frame.len = len;
  memcpy(frame.data, data, len);
}

void clearSnapshotData()
{
  bms.online = false;
  bms.rawCount = 0;
  bms.tempSensorCount = 0;
  bms.rawSlaveId = 0;
  bms.rawFunction = 0;
  bms.rawByteCount = 0;
  bms.crcReceived = 0;
  bms.crcCalculated = 0;
  dbg.canFrameCount = 0;
  memset(dbg.canFrames, 0, sizeof(dbg.canFrames));
}

void recordBmsFailure(BmsFailReason reason, const uint8_t *frame = nullptr, uint8_t frameLen = 0)
{
  dbg.failCount++;
  dbg.lastFailReason = reason;
  dbg.lastFrameLen = frameLen;
  if (frame != nullptr && frameLen > 0)
  {
    dbg.lastResponseLen = min<uint8_t>(frameLen, sizeof(dbg.lastResponse));
    memcpy(dbg.lastResponse, frame, dbg.lastResponseLen);
  }
  switch (reason)
  {
  case BmsFailReason::ShortFrame:
    dbg.shortFrameCount++;
    break;
  case BmsFailReason::SlaveMismatch:
    dbg.slaveMismatchCount++;
    break;
  case BmsFailReason::FunctionMismatch:
    dbg.functionMismatchCount++;
    break;
  case BmsFailReason::CrcMismatch:
    dbg.crcMismatchCount++;
    break;
  case BmsFailReason::LengthMismatch:
    dbg.lengthMismatchCount++;
    break;
  case BmsFailReason::None:
  default:
    break;
  }
}

void decodeSnapshot()
{
  bms.packV = roundTo2(bms.rawRegs[0] / 100.0f);
  bms.current = roundTo2((int16_t)bms.rawRegs[1] / 100.0f);

  float minCell = 1000.0f;
  float maxCell = 0.0f;
  float sumCell = 0.0f;
  uint16_t validCells = 0;
  for (int i = 0; i < 16; i++)
  {
    bms.cellVolts[i] = roundTo3(bms.rawRegs[2 + i] / 1000.0f);
    if (bms.cellVolts[i] > 0.0f)
    {
      validCells++;
      if (bms.cellVolts[i] < minCell)
        minCell = bms.cellVolts[i];
      if (bms.cellVolts[i] > maxCell)
        maxCell = bms.cellVolts[i];
      sumCell += bms.cellVolts[i];
    }
  }
  if (minCell == 1000.0f)
    minCell = 0.0f;
  bms.minCellV = roundTo3(minCell);
  bms.maxCellV = roundTo3(maxCell);
  bms.avgCellV = roundTo3(validCells > 0 ? (sumCell / validCells) : 0.0f);
  bms.cellDeltaV = roundTo3(maxCell - minCell);

  bms.tempPCB = (int16_t)bms.rawRegs[0x12];
  bms.tempSensorCount = 0;
  bms.tempSensors[bms.tempSensorCount++] = (int16_t)bms.rawRegs[0x13];
  bms.tempSensors[bms.tempSensorCount++] = (int16_t)bms.rawRegs[0x14];

  bms.batteryTempCount = 0;
  for (uint8_t reg = 0x21; reg <= 0x22; reg++)
  {
    uint16_t raw = bms.rawRegs[reg];
    bms.batteryTemps[bms.batteryTempCount++] = (int16_t)((raw >> 8) & 0xFF);
    bms.batteryTemps[bms.batteryTempCount++] = (int16_t)(raw & 0xFF);
  }

  int tempMin = bms.batteryTemps[0];
  int tempMax = bms.batteryTemps[0];
  int tempSum = 0;
  for (uint8_t i = 0; i < bms.batteryTempCount; i++)
  {
    tempSum += bms.batteryTemps[i];
    if (bms.batteryTemps[i] < tempMin)
      tempMin = bms.batteryTemps[i];
    if (bms.batteryTemps[i] > tempMax)
      tempMax = bms.batteryTemps[i];
  }
  bms.minCellTemp = tempMin;
  bms.maxCellTemp = tempMax;
  bms.avgCellTemp = bms.batteryTempCount > 0 ? (tempSum / bms.batteryTempCount) : 0;
  bms.remainingAh = bms.rawRegs[0x15];
  bms.maxChargeCurrentLimit = bms.rawRegs[0x16];
  bms.soh = bms.rawRegs[0x17];
  bms.soc = bms.rawRegs[0x18];
  // Observed mapping: 0x19 appears to be charge status, bit 0 = charging allowed/active.
  // 0x1B=status, 0x1C=warning, 0x1D=protect remain the main status registers.
  bms.chargeStatus = bms.rawRegs[0x19];
  bms.reservedStatus = bms.chargeStatus;
  bms.cycles = bms.rawRegs[0x1A];
  bms.status = bms.rawRegs[0x1B];
  bms.warning = bms.rawRegs[0x1C];
  bms.protect = bms.rawRegs[0x1D];
  bms.cellCount = bms.rawRegs[0x1E];
  // 0x1F..0x23 are auxiliary/config fields; 0x21..0x22 appear to hold 4 battery temps packed as bytes.
}

bool requestBmsData(uint8_t slaveId)
{
  dbg.pollCount++;
  dbg.lastPollStartMs = millis();
  bms.lastTriedSlaveId = slaveId;

  while (BMS_SERIAL.available())
  {
    BMS_SERIAL.read();
  }

  uint8_t req[8] = {slaveId, 0x03, 0x00, 0x00, 0x00, BMS_REG_COUNT, 0x00, 0x00};
  uint16_t crc = getModbusCRC(req, 6);
  req[6] = crc & 0xFF;
  req[7] = (crc >> 8) & 0xFF;
  debugPrintf("[BMS] poll slave=%u tx=%s", slaveId, formatByteBuffer(req, sizeof(req)).c_str());

  digitalWrite(cfg.bmsDePin, HIGH);
  delayMicroseconds(50);
  BMS_SERIAL.write(req, 8);
  BMS_SERIAL.flush();
  delayMicroseconds(50);
  digitalWrite(cfg.bmsDePin, LOW);

  uint8_t res[80];
  int idx = 0;
  unsigned long start = millis();
  while (millis() - start < 250 && idx < (int)sizeof(res))
  {
    if (BMS_SERIAL.available())
    {
      res[idx++] = BMS_SERIAL.read();
    }
    delay(1);
  }

  dbg.lastPollDurationMs = millis() - dbg.lastPollStartMs;
  dbg.lastFrameLen = idx;
  dbg.lastResponseLen = min<uint8_t>(idx, sizeof(dbg.lastResponse));
  if (dbg.lastResponseLen > 0)
  {
    memcpy(dbg.lastResponse, res, dbg.lastResponseLen);
  }

  if (idx > 0 && ENABLE_DEBUG_RAW_FRAMES)
  {
    debugPrintf("[BMS] rx slave=%u len=%d frame=%s", slaveId, idx, formatByteBuffer(res, idx).c_str());
  }

  if (idx < 5)
  {
    bms.errorCount++;
    recordBmsFailure(BmsFailReason::ShortFrame, res, (uint8_t)idx);
    clearSnapshotData();
    debugPrintf("[BMS] slave=%u fail=short frame len=%d poll=%lu ms", slaveId, idx, dbg.lastPollDurationMs);
    return false;
  }

  bms.rawSlaveId = res[0];
  bms.rawFunction = res[1];
  bms.rawByteCount = res[2];
  bms.crcReceived = ((uint16_t)res[idx - 1] << 8) | res[idx - 2];
  bms.crcCalculated = getModbusCRC(res, idx - 2);

  if (bms.rawSlaveId != slaveId || bms.rawFunction != 0x03)
  {
    bms.errorCount++;
    recordBmsFailure(bms.rawSlaveId != slaveId ? BmsFailReason::SlaveMismatch : BmsFailReason::FunctionMismatch, res, (uint8_t)idx);
    debugPrintf("[BMS] slave=%u fail=%s rx_slave=%u rx_fn=0x%02X len=%d frame=%s",
                slaveId,
                bms.rawSlaveId != slaveId ? "slave id mismatch" : "function mismatch",
                bms.rawSlaveId,
                bms.rawFunction,
                idx,
                ENABLE_DEBUG_RAW_FRAMES ? formatByteBuffer(res, idx).c_str() : "");
    clearSnapshotData();
    return false;
  }

  if (bms.crcReceived != bms.crcCalculated)
  {
    bms.errorCount++;
    recordBmsFailure(BmsFailReason::CrcMismatch, res, (uint8_t)idx);
    debugPrintf("[BMS] slave=%u fail=crc mismatch rx=%s calc=%s len=%d frame=%s",
                slaveId,
                formatHex16(bms.crcReceived).c_str(),
                formatHex16(bms.crcCalculated).c_str(),
                idx,
                ENABLE_DEBUG_RAW_FRAMES ? formatByteBuffer(res, idx).c_str() : "");
    clearSnapshotData();
    return false;
  }

  const int expectedBytes = 3 + (BMS_RAW_REGS * 2) + 2;
  if (idx < expectedBytes)
  {
    bms.errorCount++;
    recordBmsFailure(BmsFailReason::LengthMismatch, res, (uint8_t)idx);
    debugPrintf("[BMS] slave=%u fail=length mismatch rx=%d expected=%d frame=%s",
                slaveId,
                idx,
                expectedBytes,
                ENABLE_DEBUG_RAW_FRAMES ? formatByteBuffer(res, idx).c_str() : "");
    clearSnapshotData();
    return false;
  }

  bms.rawCount = BMS_RAW_REGS;
  for (uint8_t i = 0; i < BMS_RAW_REGS; i++)
  {
    bms.rawRegs[i] = readReg16(res, i);
  }

  decodeSnapshot();
  bms.online = true;
  bms.errorCount = 0;
  bms.lastUpdateMs = millis();
  bms.activeSlaveId = slaveId;
  dbg.successCount++;
  dbg.lastSuccessMs = millis();
  dbg.lastFailReason = BmsFailReason::None;
  if (ENABLE_DEBUG_SERIAL)
  {
    debugPrintf("[BMS] slave=%u ok len=%d poll=%lu ms V=%.2f I=%.2f SOC=%d raw=%s",
                slaveId,
                idx,
                dbg.lastPollDurationMs,
                bms.packV,
                bms.current,
                bms.soc,
                ENABLE_DEBUG_RAW_FRAMES ? formatByteBuffer(res, idx).c_str() : "");
  }
  return true;
}

uint32_t configuredBmsBaudRate()
{
  return strcmp(cfg.bmsModel, "jkong") == 0 && strcmp(cfg.bmsTransport, "wired") == 0 ? 115200UL : 9600UL;
}

uint16_t readBmsBe16(const uint8_t *data)
{
  return (uint16_t)((data[0] << 8) | data[1]);
}

bool readJkModbusBlock(uint8_t slaveId, uint16_t address, uint16_t count, uint16_t *registers)
{
  if (count == 0 || count > 100 || registers == nullptr)
    return false;
  while (BMS_SERIAL.available())
    BMS_SERIAL.read();

  uint8_t request[8] = {slaveId, 0x03, (uint8_t)(address >> 8), (uint8_t)address, (uint8_t)(count >> 8), (uint8_t)count, 0, 0};
  const uint16_t requestCrc = getModbusCRC(request, 6);
  request[6] = requestCrc & 0xFF;
  request[7] = requestCrc >> 8;
  digitalWrite(cfg.bmsDePin, HIGH);
  delayMicroseconds(50);
  BMS_SERIAL.write(request, sizeof(request));
  BMS_SERIAL.flush();
  delayMicroseconds(50);
  digitalWrite(cfg.bmsDePin, LOW);

  uint8_t response[210] = {};
  size_t received = 0;
  size_t expected = 5 + count * 2;
  const uint32_t started = millis();
  while (millis() - started < 250 && received < sizeof(response))
  {
    if (BMS_SERIAL.available())
    {
      response[received++] = BMS_SERIAL.read();
      if (received == 3 && response[2] != count * 2)
      {
        expected = 0;
        break;
      }
      if (expected > 0 && received >= expected)
        break;
    }
    delay(1);
  }
  dbg.lastPollDurationMs = millis() - started;
  dbg.lastFrameLen = received;
  dbg.lastResponseLen = min<uint8_t>(received, sizeof(dbg.lastResponse));
  if (dbg.lastResponseLen)
    memcpy(dbg.lastResponse, response, dbg.lastResponseLen);

  if (received != expected || expected == 0 || response[0] != slaveId || response[1] != 0x03)
    return false;
  const uint16_t receivedCrc = (uint16_t)((response[received - 1] << 8) | response[received - 2]);
  const uint16_t calculatedCrc = getModbusCRC(response, received - 2);
  bms.crcReceived = receivedCrc;
  bms.crcCalculated = calculatedCrc;
  bms.rawSlaveId = response[0];
  bms.rawFunction = response[1];
  bms.rawByteCount = response[2];
  if (receivedCrc != calculatedCrc)
    return false;
  for (uint16_t i = 0; i < count; ++i)
    registers[i] = (uint16_t)((response[3 + i * 2] << 8) | response[4 + i * 2]);
  return true;
}

bool writeJkModbusU32(uint8_t slaveId, uint16_t address, uint32_t value)
{
  uint8_t request[13] = {slaveId, 0x10, (uint8_t)(address >> 8), (uint8_t)address,
                         0x00, 0x02, 0x04, (uint8_t)(value >> 24), (uint8_t)(value >> 16),
                         (uint8_t)(value >> 8), (uint8_t)value, 0, 0};
  const uint16_t crc = getModbusCRC(request, 11);
  request[11] = crc & 0xFF;
  request[12] = crc >> 8;
  while (BMS_SERIAL.available()) BMS_SERIAL.read();
  digitalWrite(cfg.bmsDePin, HIGH);
  delayMicroseconds(50);
  BMS_SERIAL.write(request, sizeof(request));
  BMS_SERIAL.flush();
  delayMicroseconds(50);
  digitalWrite(cfg.bmsDePin, LOW);
  uint8_t response[8] = {};
  size_t received = 0;
  const uint32_t started = millis();
  while (millis() - started < 250 && received < sizeof(response))
  {
    if (BMS_SERIAL.available()) response[received++] = BMS_SERIAL.read();
    else delay(1);
  }
  if (received != sizeof(response) || response[0] != slaveId || response[1] != 0x10 ||
      response[2] != request[2] || response[3] != request[3] || response[4] != 0 || response[5] != 2)
    return false;
  return getModbusCRC(response, 6) == (uint16_t)(response[6] | (response[7] << 8));
}

bool sendDalyControl(uint8_t command, bool enabled)
{
  uint8_t request[13] = {0xA5, 0x80, command, 0x08, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  request[4] = enabled ? 0 : 1;
  for (uint8_t i = 0; i < 12; ++i) request[12] += request[i];
  while (BMS_SERIAL.available()) BMS_SERIAL.read();
  digitalWrite(cfg.bmsDePin, HIGH);
  delayMicroseconds(50);
  BMS_SERIAL.write(request, sizeof(request));
  BMS_SERIAL.flush();
  delayMicroseconds(50);
  digitalWrite(cfg.bmsDePin, LOW);
  return true;
}

bool requestJkongWiredBms()
{
  dbg.pollCount++;
  dbg.lastPollStartMs = millis();
  bms.lastTriedSlaveId = cfg.jkBmsAddress;
  uint16_t cellRegisters[32] = {};
  uint16_t telemetry[21] = {};
  if (!readJkModbusBlock(cfg.jkBmsAddress, 0x1200, 32, cellRegisters) || !readJkModbusBlock(cfg.jkBmsAddress, 0x1290, 21, telemetry))
  {
    ++dbg.failCount;
    ++bms.errorCount;
    bms.online = false;
    return false;
  }

  uint8_t cellCount = 0;
  for (uint8_t i = 0; i < 32; ++i)
  {
    const uint16_t mv = cellRegisters[i];
    bms.cellVolts[i] = mv >= 500 && mv <= 6000 ? roundTo3(mv / 1000.0f) : 0.0f;
    if (bms.cellVolts[i] > 0.0f)
      ++cellCount;
  }
  bms.cellCount = cellCount;
  const uint32_t packMv = ((uint32_t)telemetry[0] << 16) | telemetry[1];
  const uint32_t currentRaw = ((uint32_t)telemetry[4] << 16) | telemetry[5];
  const uint16_t socPacked = telemetry[11];
  const uint16_t sohPacked = telemetry[20];
  bms.packV = roundTo2(packMv / 1000.0f);
  bms.current = roundTo2((int32_t)currentRaw / 1000.0f);
  bms.soc = (socPacked & 0xFF) <= 100 ? (socPacked & 0xFF) : (socPacked >> 8);
  bms.soh = (sohPacked >> 8) <= 100 ? (sohPacked >> 8) : (sohPacked & 0xFF);
  bms.tempSensorCount = 2;
  bms.batteryTempCount = 2;
  bms.tempSensors[0] = (int16_t)telemetry[6] / 10;
  bms.tempSensors[1] = (int16_t)telemetry[7] / 10;
  bms.batteryTemps[0] = bms.tempSensors[0];
  bms.batteryTemps[1] = bms.tempSensors[1];
  bms.minCellTemp = min(bms.tempSensors[0], bms.tempSensors[1]);
  bms.maxCellTemp = max(bms.tempSensors[0], bms.tempSensors[1]);
  bms.avgCellTemp = (bms.tempSensors[0] + bms.tempSensors[1]) / 2;
  const uint32_t cycles = ((uint32_t)telemetry[16] << 16) | telemetry[17];
  bms.cycles = min<uint32_t>(cycles, 65535);
  bms.minCellV = 1000.0f;
  bms.maxCellV = 0.0f;
  float sum = 0.0f;
  for (uint8_t i = 0; i < cellCount; ++i)
  {
    bms.minCellV = min(bms.minCellV, bms.cellVolts[i]);
    bms.maxCellV = max(bms.maxCellV, bms.cellVolts[i]);
    sum += bms.cellVolts[i];
  }
  if (cellCount == 0)
    bms.minCellV = 0;
  bms.avgCellV = cellCount ? roundTo3(sum / cellCount) : 0;
  bms.cellDeltaV = roundTo3(bms.maxCellV - bms.minCellV);
  bms.online = cellCount > 0;
  bms.errorCount = bms.online ? 0 : 1;
  bms.lastUpdateMs = millis();
  bms.activeSlaveId = cfg.jkBmsAddress;
  bms.rawCount = 0;
  ++dbg.successCount;
  dbg.lastSuccessMs = millis();
  dbg.lastFailReason = BmsFailReason::None;
  return bms.online;
}

bool requestDalyUartFrame(uint8_t command, uint8_t *frame)
{
  while (BMS_SERIAL.available())
    BMS_SERIAL.read();
  uint8_t request[13] = {0xA5, 0x80, command, 0x08, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  for (uint8_t i = 0; i < 12; ++i)
    request[12] += request[i];
  digitalWrite(cfg.bmsDePin, HIGH);
  delayMicroseconds(50);
  BMS_SERIAL.write(request, sizeof(request));
  BMS_SERIAL.flush();
  delayMicroseconds(50);
  digitalWrite(cfg.bmsDePin, LOW);

  size_t received = 0;
  const uint32_t started = millis();
  while (millis() - started < 200 && received < 13)
  {
    if (BMS_SERIAL.available())
    {
      const uint8_t value = BMS_SERIAL.read();
      if (received == 0 && value != 0xA5)
        continue;
      frame[received++] = value;
    }
    delay(1);
  }
  dbg.lastPollDurationMs = millis() - started;
  dbg.lastFrameLen = received;
  dbg.lastResponseLen = min<uint8_t>(received, sizeof(dbg.lastResponse));
  if (dbg.lastResponseLen)
    memcpy(dbg.lastResponse, frame, dbg.lastResponseLen);
  if (received != 13 || frame[2] != command)
    return false;
  uint8_t checksum = 0;
  for (uint8_t i = 0; i < 12; ++i)
    checksum += frame[i];
  return checksum == frame[12];
}

bool sendDalyBmsSettings(uint16_t startMillivolts, uint16_t deltaMillivolts)
{
  uint8_t request[13] = {0xA5, 0x80, 0x1F, 0x08,
                         (uint8_t)(startMillivolts >> 8), (uint8_t)startMillivolts,
                         (uint8_t)(deltaMillivolts >> 8), (uint8_t)deltaMillivolts,
                         0, 0, 0, 0, 0};
  for (uint8_t i = 0; i < 12; ++i)
    request[12] += request[i];
  while (BMS_SERIAL.available()) BMS_SERIAL.read();
  digitalWrite(cfg.bmsDePin, HIGH);
  delayMicroseconds(50);
  BMS_SERIAL.write(request, sizeof(request));
  BMS_SERIAL.flush();
  delayMicroseconds(50);
  digitalWrite(cfg.bmsDePin, LOW);
  return true;
}

bool readDalyUartResponseFrame(uint8_t command, uint8_t *frame, uint32_t timeoutMs)
{
  size_t received = 0;
  const uint32_t started = millis();
  while (millis() - started < timeoutMs && received < 13)
  {
    if (BMS_SERIAL.available())
    {
      const uint8_t value = BMS_SERIAL.read();
      if (received == 0 && value != 0xA5)
        continue;
      frame[received++] = value;
    }
    delay(1);
  }
  if (received != 13 || frame[2] != command)
    return false;
  uint8_t checksum = 0;
  for (uint8_t i = 0; i < 12; ++i)
    checksum += frame[i];
  return checksum == frame[12];
}

bool requestDalyWiredBms()
{
  dbg.pollCount++;
  dbg.lastPollStartMs = millis();
  uint8_t frame[13] = {};
  if (!requestDalyUartFrame(0x90, frame))
  {
    ++dbg.failCount;
    ++bms.errorCount;
    bms.online = false;
    return false;
  }
  const float packVoltage = readBmsBe16(frame + 4) / 10.0f;
  const float current = ((int32_t)readBmsBe16(frame + 8) - 30000) / 10.0f;
  const uint8_t soc = (uint8_t)(readBmsBe16(frame + 10) / 10U);
  if (!requestDalyUartFrame(0x94, frame) || frame[4] == 0 || frame[4] > 32)
  {
    ++dbg.failCount;
    ++bms.errorCount;
    bms.online = false;
    return false;
  }
  const uint8_t cellCount = frame[4];
  if (!requestDalyUartFrame(0x92, frame))
  {
    ++dbg.failCount;
    ++bms.errorCount;
    bms.online = false;
    return false;
  }
  bms.tempSensors[0] = (int16_t)frame[4] - 40;
  bms.tempSensors[1] = (int16_t)frame[6] - 40;
  bms.tempSensorCount = 2;
  bms.batteryTempCount = 2;
  bms.batteryTemps[0] = bms.tempSensors[0];
  bms.batteryTemps[1] = bms.tempSensors[1];

  uint8_t frameBase = 0xFF;
  bool receivedCells[11] = {};
  const uint8_t neededFrames = (uint8_t)((cellCount + 2) / 3);
  for (uint8_t i = 0; i < neededFrames; ++i)
  {
    const bool frameRead = i == 0 ? requestDalyUartFrame(0x95, frame) : readDalyUartResponseFrame(0x95, frame, 120);
    if (!frameRead)
      continue;
    if (frameBase == 0xFF)
      frameBase = frame[4] == 0 ? 0 : 1;
    if (frame[4] < frameBase || frame[4] - frameBase >= 11)
      continue;
    const uint8_t frameIndex = frame[4] - frameBase;
    receivedCells[frameIndex] = true;
    for (uint8_t cell = 0; cell < 3; ++cell)
    {
      const uint8_t index = frameIndex * 3 + cell;
      const uint16_t mv = readBmsBe16(frame + 5 + cell * 2);
      if (index < cellCount && mv >= 500 && mv <= 6000)
        bms.cellVolts[index] = roundTo3(mv / 1000.0f);
    }
  }
  for (uint8_t i = 0; i < neededFrames; ++i)
  {
    if (!receivedCells[i])
    {
      ++dbg.failCount;
      ++bms.errorCount;
      bms.online = false;
      return false;
    }
  }
  if (requestDalyUartFrame(0x93, frame) && frame[4] <= 2 && frame[5] <= 1 && frame[6] <= 1)
  {
    bms.dalyOperatingState = frame[4];
    bms.dalyChargeMosOn = frame[5] != 0;
    bms.dalyDischargeMosOn = frame[6] != 0;
    bms.dalyRemainingCapacityMah = ((uint32_t)frame[8] << 24) | ((uint32_t)frame[9] << 16) | ((uint32_t)frame[10] << 8) | frame[11];
    bms.dalyStateValid = true;
  }
  if (requestDalyUartFrame(0x97, frame))
  {
    const uint8_t cell = frame[5];
    bms.dalyBalancingCell = cell > 0 && cell <= cellCount ? cell : 0;
    bms.dalyBalanceStateValid = cell == 0 || (cell <= cellCount && cellCount > 0);
    if (bms.dalyBalancingCell)
    {
      bms.dalyLastBalancingCell = bms.dalyBalancingCell;
      bms.dalyLastBalancingCellAtMs = millis();
    }
    bms.dalyBalanceUpdateMs = millis();
  }
  if (requestDalyUartFrame(0x9A, frame))
  {
    bms.dalyBalanceCurrentMa = readBmsBe16(frame + 4);
    bms.dalyBalanceCurrentValid = true;
    bms.dalyBalanceUpdateMs = millis();
  }
  if (requestDalyUartFrame(0x5F, frame))
  {
    const uint16_t start = readBmsBe16(frame + 4);
    const uint16_t delta = readBmsBe16(frame + 6);
    if (start >= 1000 && start <= 5000 && delta > 0 && delta <= 1000)
    {
      bms.dalyBalanceStartMillivolts = start;
      bms.dalyBalanceDeltaMillivolts = delta;
      bms.dalySettingsValid = true;
      bms.dalySettingsUpdateMs = millis();
      if (bms.dalySettingsWriteStatus == 1)
      {
        bms.dalySettingsWriteStatus = start == bms.dalySettingsWriteStartMillivolts && delta == bms.dalySettingsWriteDeltaMillivolts ? 2 : 3;
        if (bms.dalySettingsWriteStatus == 2)
          debugPrintf("[BMS] DALY balance limits read-back confirmed");
        else
          debugPrintf("[BMS] DALY balance limits read-back mismatch: got %u mV / %u mV", start, delta);
      }
    }
  }
  if (bms.dalySettingsWriteStatus == 1 && millis() - bms.dalySettingsWriteStartedMs > 15000UL)
    bms.dalySettingsWriteStatus = 5;
  bms.packV = roundTo2(packVoltage);
  bms.current = roundTo2(current);
  bms.soc = soc;
  bms.cellCount = cellCount;
  bms.minCellTemp = min(bms.tempSensors[0], bms.tempSensors[1]);
  bms.maxCellTemp = max(bms.tempSensors[0], bms.tempSensors[1]);
  bms.avgCellTemp = (bms.tempSensors[0] + bms.tempSensors[1]) / 2;
  bms.minCellV = 1000.0f;
  bms.maxCellV = 0.0f;
  float sum = 0.0f;
  for (uint8_t i = 0; i < cellCount; ++i)
  {
    bms.minCellV = min(bms.minCellV, bms.cellVolts[i]);
    bms.maxCellV = max(bms.maxCellV, bms.cellVolts[i]);
    sum += bms.cellVolts[i];
  }
  bms.avgCellV = roundTo3(sum / cellCount);
  bms.cellDeltaV = roundTo3(bms.maxCellV - bms.minCellV);
  bms.online = true;
  bms.errorCount = 0;
  bms.lastUpdateMs = millis();
  bms.activeSlaveId = 1;
  bms.rawCount = 0;
  ++dbg.successCount;
  dbg.lastSuccessMs = millis();
  dbg.lastFailReason = BmsFailReason::None;
  return true;
}

void sendCanFrame(uint32_t id, uint8_t len, uint8_t *data)
{
  if (!cfg.enableDeyeCan)
  {
    return;
  }
  captureCanFrame(id, len, data);
  dbg.canTxCount++;
  twai_message_t message = {};
  message.identifier = id;
  message.extd = 0;
  message.data_length_code = len;
  for (int i = 0; i < len; i++)
  {
    message.data[i] = data[i];
  }
  dbg.lastCanTxResult = twai_transmit(&message, pdMS_TO_TICKS(10));
  if (ENABLE_DEBUG_SERIAL)
  {
    debugPrintf("[CAN] tx id=0x%03lX len=%u data=%s",
                (unsigned long)id,
                len,
                formatByteBuffer(data, len).c_str());
  }
  if (dbg.lastCanTxResult != ESP_OK)
  {
    dbg.canTxFail++;
    if (ENABLE_DEBUG_SERIAL)
    {
      debugPrintf("[CAN] tx fail id=0x%03lX err=%d", (unsigned long)id, (int)dbg.lastCanTxResult);
    }
    refreshCanStatus();
    if (dbg.canStatusResult == ESP_OK && dbg.canStatus.state == TWAI_STATE_BUS_OFF)
    {
      esp_err_t recovery = twai_initiate_recovery();
      debugPrintf("[CAN] bus-off recovery start: %d", (int)recovery);
    }
  }
}

void sendDeyeCanTelemetry()
{
  if (!cfg.enableDeyeCan || !bms.online)
  {
    return;
  }

  debugPrintf("[CAN] telemetry packV=%.2f current=%.2f SOC=%d SOH=%d",
              bms.packV,
              bms.current,
              bms.soc,
              bms.soh);

  uint16_t avgSoc = (uint16_t)bms.soc;
  uint16_t outV = (uint16_t)(bms.packV * 100.0f);
  int16_t outI = (int16_t)(bms.current * 10.0f);
  uint16_t totalCap = 100;

  uint8_t d351[8] = {0x1C, 0x02, 0xF4, 0x01, 0xF4, 0x01, 0xD6, 0x01};
  sendCanFrame(0x351, 8, d351);

  uint8_t d355[8] = {(uint8_t)(avgSoc & 0xFF), (uint8_t)(avgSoc >> 8), 0x64, 0x00, 0x00, 0x00, 0x00, 0x00};
  sendCanFrame(0x355, 8, d355);

  uint8_t d356[8] = {(uint8_t)(outV & 0xFF), (uint8_t)(outV >> 8), (uint8_t)(outI & 0xFF), (uint8_t)(outI >> 8), 0x00, 0x00, 0x00, 0x00};
  sendCanFrame(0x356, 8, d356);

  uint8_t d359[8] = {0x00, 0x00, 0x00, 0x01, (uint8_t)('0' + 1), 0x00, 0x00, 0x00};
  sendCanFrame(0x359, 8, d359);

  uint8_t d35E[8] = {'P', 'Y', 'L', 'O', 'N', ' ', '0', '1'};
  sendCanFrame(0x35E, 8, d35E);

  uint8_t d35F[8] = {(uint8_t)(totalCap & 0xFF), (uint8_t)(totalCap >> 8), 0x00, 0x00, (uint8_t)(totalCap & 0xFF), (uint8_t)(totalCap >> 8), 0x01, 0x00};
  sendCanFrame(0x35F, 8, d35F);
}

String buildSetupHtml()
{
  String html;
  html.reserve(30000);
  html = FPSTR(SETUP_HTML);
  html.replace("__CUSTOM_CSS__", String(cfg.customCss));
  html.replace("__STATUS__", portalActive
                                   ? String("Access point is active on ") + AP_SSID + " (" + AP_IP.toString() + ")"
                                   : String("Wi-Fi state: ") + (WiFi.status() == WL_CONNECTED ? String("connected as ") + WiFi.SSID() : String("not connected")));
  html.replace("__TOP_ACTION__", buildTopNavHtml("setup"));
  html.replace("__BUILD_BADGE__", buildBadgeHtml());
  html.replace("__WIFI_SSID__", htmlEscape(String(cfg.wifiSsid)));
  html.replace("__WIFI_HIDDEN_CHECKED__", cfg.wifiHidden ? "checked" : "");
  html.replace("__AUTH_LOCAL_CHECKED__", cfg.requireLocalPassword ? "checked" : "");
  html.replace("__DASH_PUBLIC_CHECKED__", cfg.dashboardAlwaysPublic ? "checked" : "");
  html.replace("__AUTH_USERNAME__", htmlEscape(String(cfg.authUsername)));
  html.replace("__AUTH_PASSWORD_STATE__", cfg.authPassword[0] ? "Configured" : "Not set; remote access is blocked");
  html.replace("__ENABLE_BMS_CHECKED__", cfg.enableBms ? "checked" : "");
  html.replace("__ENABLE_CAN_CHECKED__", cfg.enableDeyeCan ? "checked" : "");
  html.replace("__ENABLE_DALY_BT_CHECKED__", cfg.enableDalyBalancerBt ? "checked" : "");
  html.replace("__BMS_MODEL_VISION_SELECTED__", strcmp(cfg.bmsModel, "vision_modbus") == 0 ? "selected" : "");
  html.replace("__BMS_MODEL_JKONG_SELECTED__", strcmp(cfg.bmsModel, "jkong") == 0 ? "selected" : "");
  html.replace("__BMS_MODEL_DALY_SELECTED__", strcmp(cfg.bmsModel, "daly") == 0 ? "selected" : "");
  html.replace("__BMS_MODEL_DATA__", cfg.bmsModel);
  html.replace("__BMS_BT_DISABLED__", strcmp(cfg.bmsModel, "vision_modbus") == 0 ? "disabled hidden" : "");
  html.replace("__BMS_TRANSPORT_BLUETOOTH_SELECTED__", strcmp(cfg.bmsTransport, "bluetooth") == 0 ? "selected" : "");
  html.replace("__BMS_TRANSPORT_WIRED_SELECTED__", strcmp(cfg.bmsTransport, "wired") == 0 ? "selected" : "");
  html.replace("__JK_BMS_ADDRESS__", String(cfg.jkBmsAddress));
  html.replace("__BMS_BLE_SELECTED__", cfg.bmsBleAddress[0] == '\0' ? String("No device selected") : htmlEscape(String(cfg.bmsBleAddress)));
  html.replace("__BALANCER_MODEL_DALY_SELECTED__", "selected");
  html.replace("__INVERTER_MODEL_DEYE_SELECTED__", "selected");
  html.replace("__BMS_DE_PIN__", String(cfg.bmsDePin));
  html.replace("__BMS_RX_PIN__", String(cfg.bmsRxPin));
  html.replace("__BMS_TX_PIN__", String(cfg.bmsTxPin));
  html.replace("__CAN_RX_PIN__", String(cfg.canRxPin));
  html.replace("__CAN_TX_PIN__", String(cfg.canTxPin));
  html.replace("__PREFERRED_BMS_ID__", String(cfg.preferredBmsId));
  html.replace("__BMS_ID_MIN__", String(cfg.bmsIdMin));
  html.replace("__BMS_ID_MAX__", String(cfg.bmsIdMax));
  html.replace("__LOG_BUFFER_SIZE_DEFAULT__", String(cfg.logBufferSizeDefault));
  html.replace("__LOG_BUFFER_SIZE_BMS_CAN__", String(cfg.logBufferSizeBmsCan));
  html.replace("__LOG_BUFFER_SIZE_MAX__", String(LOG_BUFFER_SIZE_MAX));
  html.replace("__LOG_DOM_LIMIT__", String(cfg.logDomLimit));
  html.replace("__DALY_BLE_SELECTED__", cfg.dalyBleAddress[0] == '\0' ? String("No device selected") : htmlEscape(String(cfg.dalyBleAddress)));
  html.replace("__BALANCER_PASSWORD__", htmlEscape(String(cfg.balancerPassword)));
  html.replace("__CUSTOM_CSS_TEXT__", htmlEscape(String(cfg.customCss)));
  return html;
}

void sendHtmlWithInsertion(const String &html, const char *marker, const String &insertion)
{
  const int markerPosition = html.indexOf(marker);
  if (markerPosition < 0)
  {
    server.send(500, "text/plain", "HTML insertion marker missing");
    return;
  }

  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/html", "");
  server.sendContent(html.substring(0, markerPosition));
  server.sendContent(insertion);
  server.sendContent(html.substring(markerPosition + (int)strlen(marker)));
}

struct HtmlReplacement
{
  const char *marker;
  const String *value;
};

const char *findProgmemMarker(const char *cursor, const char *marker)
{
  const size_t markerLength = strlen(marker);
  for (const char *candidate = cursor; pgm_read_byte(candidate) != 0; ++candidate)
  {
    if (pgm_read_byte(candidate) != (uint8_t)marker[0])
      continue;
    size_t matched = 1;
    while (matched < markerLength && pgm_read_byte(candidate + matched) == (uint8_t)marker[matched])
      ++matched;
    if (matched == markerLength)
      return candidate;
  }
  return nullptr;
}

void sendProgmemHtmlRange(const char *start, size_t length)
{
  char chunk[384];
  while (length > 0)
  {
    const size_t chunkLength = min(length, sizeof(chunk));
    memcpy_P(chunk, start, chunkLength);
    server.sendContent(chunk, chunkLength);
    start += chunkLength;
    length -= chunkLength;
  }
}

void sendProgmemHtmlWithReplacements(const char *html, const HtmlReplacement *replacements, size_t replacementCount)
{
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/html", "");
  const char *cursor = html;
  while (true)
  {
    const char *nextMarker = nullptr;
    size_t nextReplacement = replacementCount;
    for (size_t i = 0; i < replacementCount; ++i)
    {
      const char *candidate = findProgmemMarker(cursor, replacements[i].marker);
      if (candidate && (!nextMarker || candidate < nextMarker))
      {
        nextMarker = candidate;
        nextReplacement = i;
      }
    }
    if (!nextMarker)
    {
      sendProgmemHtmlRange(cursor, strlen_P(cursor));
      break;
    }
    sendProgmemHtmlRange(cursor, nextMarker - cursor);
    const String &value = *replacements[nextReplacement].value;
    if (value.length() > 0)
      server.sendContent(value.c_str(), value.length());
    cursor = nextMarker + strlen(replacements[nextReplacement].marker);
  }
}

void updateBmsFromBleSnapshot()
{
  if (!cfg.enableBms)
  {
    bms.online = false;
    return;
  }
  const BmsBleSnapshot snapshot = getBmsBleSnapshot();
  if (snapshot.enabled && snapshot.cellsValid && snapshot.cellCount > 0)
  {
    const uint32_t ageMs = millis() - snapshot.updateMs;
    bms.online = snapshot.connected && ageMs < 10000;
    bms.lastUpdateMs = snapshot.updateMs;
    bms.packV = roundTo2(snapshot.packVoltage);
    bms.current = roundTo2(snapshot.current);
    bms.soc = snapshot.soc;
    bms.soh = snapshot.soh;
    bms.cellCount = snapshot.cellCount;
    bms.batteryTempCount = 2;
    bms.tempSensorCount = 2;
    bms.tempPCB = INT16_MIN;
    bms.tempSensors[0] = snapshot.temperaturesC[0];
    bms.tempSensors[1] = snapshot.temperaturesC[1];
    bms.batteryTemps[0] = snapshot.temperaturesC[0];
    bms.batteryTemps[1] = snapshot.temperaturesC[1];
    int validTemperatureCount = 0;
    int temperatureSum = 0;
    int minimumTemperature = 1000;
    int maximumTemperature = -1000;
    for (uint8_t i = 0; i < 2; ++i)
    {
      if (snapshot.temperaturesC[i] == INT16_MIN)
        continue;
      const int temperature = snapshot.temperaturesC[i];
      minimumTemperature = min(minimumTemperature, temperature);
      maximumTemperature = max(maximumTemperature, temperature);
      temperatureSum += temperature;
      ++validTemperatureCount;
    }
    float minCell = 1000.0f;
    float maxCell = 0.0f;
    float sumCell = 0.0f;
    for (uint8_t i = 0; i < 32; ++i)
    {
      bms.cellVolts[i] = i < snapshot.cellCount ? roundTo3(snapshot.cellMillivolts[i] / 1000.0f) : 0.0f;
      if (i < snapshot.cellCount && bms.cellVolts[i] > 0.0f)
      {
        minCell = min(minCell, bms.cellVolts[i]);
        maxCell = max(maxCell, bms.cellVolts[i]);
        sumCell += bms.cellVolts[i];
      }
    }
    bms.minCellV = minCell == 1000.0f ? 0.0f : roundTo3(minCell);
    bms.maxCellV = roundTo3(maxCell);
    bms.avgCellV = maxCell > 0.0f ? roundTo3(sumCell / snapshot.cellCount) : 0.0f;
    bms.cellDeltaV = roundTo3(maxCell - bms.minCellV);
    bms.minCellTemp = validTemperatureCount ? minimumTemperature : INT16_MIN;
    bms.maxCellTemp = validTemperatureCount ? maximumTemperature : INT16_MIN;
    bms.avgCellTemp = validTemperatureCount ? temperatureSum / validTemperatureCount : INT16_MIN;
    bms.errorCount = bms.online ? 0 : 1;
    bms.activeSlaveId = 0;
    bms.rawCount = 0;
  }
  else if (snapshot.enabled && !snapshot.connected)
  {
    bms.online = false;
  }
}

void handleDashboard()
{
  String html = FPSTR(DASHBOARD_HTML);
  html.replace("__UI_THEME_BASE_VARS__", String(FPSTR(UI_THEME_BASE_VARS)));
  html.replace("__UI_SHARED_CSS__", String(FPSTR(UI_SHARED_CSS)));
  html.replace("__CUSTOM_CSS__", String(cfg.customCss));
  const char *modelLabel = strcmp(cfg.bmsModel, "jkong") == 0 ? "JKong Bluetooth" : (strcmp(cfg.bmsModel, "daly") == 0 ? "DALY Bluetooth BMS" : "Vision V-LFP48100");
  html.replace("__BMS_MODEL_LABEL__", modelLabel);
  html.replace("__TOP_ACTION__", buildTopNavHtml("dashboard"));
  html.replace("__BUILD_BADGE__", buildBadgeHtml());
  server.send(200, "text/html", html);
}

void handleBms()
{
  if (!cfg.enableBms)
  {
    server.send(404, "text/plain", "BMS is disabled");
    return;
  }
  const char *modelLabel = strcmp(cfg.bmsModel, "jkong") == 0 ? "JKong Bluetooth" : (strcmp(cfg.bmsModel, "daly") == 0 ? "DALY Bluetooth BMS" : "Vision V-LFP48100");
  String controls;
  if (strcmp(cfg.bmsModel, "jkong") == 0 || strcmp(cfg.bmsModel, "daly") == 0)
  {
    controls = "<details class='card tech bms-control-spoiler'><summary>BMS controls</summary><div class='control-actions'>";
    const char *items[] = {"charge", "discharge", "balance"};
    const char *labels[] = {"Charge", "Discharge", "BMS balancing"};
    const uint8_t count = strcmp(cfg.bmsModel, "jkong") == 0 ? 3 : 2;
    for (uint8_t i = 0; i < count; ++i)
    {
      controls += String("<button class='btn secondary' type='button' data-bms-control='") + items[i] + "' data-enabled='1'>Enable " + labels[i] + "</button>";
      controls += String("<button class='btn secondary' type='button' data-bms-control='") + items[i] + "' data-enabled='0'>Disable " + labels[i] + "</button>";
    }
    controls += "</div>";
    if (strcmp(cfg.bmsModel, "daly") == 0)
    {
      controls += "<section id='dalyBalanceInfo' class='settings-form' style='display:none'><h3>DALY operating and balancing state</h3><div class='stats'><div class='stat'><div class='label'>Operating</div><div class='value' id='dalyOperatingState'>-</div></div><div class='stat'><div class='label'>MOS</div><div class='value' id='dalyMosState'>-</div></div><div class='stat'><div class='label'>Balancing</div><div class='value' id='dalyBalancingState'>-</div></div><div class='stat'><div class='label'>Balance current</div><div class='value' id='dalyBalanceCurrent'>-</div></div></div></section>";
      controls += "<section id='dalySettings' class='settings-form' style='display:none'><h3>DALY balancing limits</h3><form id='dalySettingsForm'><div class='form-grid'><label>Balance start voltage (mV)<input id='dalyBmsStartMv' type='number' min='1000' max='5000' step='1' required></label><label>Balance delta (mV)<input id='dalyBmsDeltaMv' type='number' min='1' max='1000' step='1' required></label></div><button class='btn secondary' type='submit'>Save BMS limits</button><div id='dalySettingsStatus' class='muted' style='margin-top:10px'></div></form></section>";
    }
    if (strcmp(cfg.bmsModel, "jkong") == 0 && strcmp(cfg.bmsTransport, "bluetooth") == 0)
    {
      controls += "<section class='settings-form' style='margin-top:16px'><h3>Supported JK settings</h3><div id='jkSettingsFields' class='jk-settings-grid'></div><div class='muted' id='jkSettingsMessage' style='margin-top:10px'>Waiting for JK model capabilities and settings.</div></section>";
    }
    controls += "<div class='muted' id='controlMessage' style='margin-top:10px'>Commands are sent to the selected BMS. Check its reported state after each change.</div></details>";
  }
  String technical = "<details class='card tech'><summary>Technical diagnostics</summary>";
  technical.reserve(3072);
  if (strcmp(cfg.bmsModel, "jkong") == 0 && strcmp(cfg.bmsTransport, "bluetooth") == 0)
    technical += "<div class='card' id='jkBleDiagnostics'><h3>JK Bluetooth diagnostics</h3><div>BLE state: <strong id='jkBleState'>-</strong> | link: <strong id='jkBleLink'>-</strong> | latest valid data: <strong id='jkBleAge'>-</strong></div><div>Valid frames / checksum failures: <strong id='jkBleFrames'>-</strong></div><div>Notifications / bytes: <strong id='jkBleNotifications'>-</strong> | notify: <strong id='jkBleNotify'>-</strong></div><div>Last request: <strong id='jkBleLastRequest'>-</strong> | last JK errors bitmap: <strong id='jkBleAlarmBitmap'>-</strong></div></div>";
  technical += String("<div class='card'><h3>BMS state and flags</h3><div>CPU temperature: ") + String(temperatureRead(), 1) + " C | Active ID: " + String(bms.activeSlaveId) + " | Last tried: " + String(bms.lastTriedSlaveId) + "</div><div>Operating: " + operatingStateText() + " | Health: " + healthText() + " | Errors: " + String(bms.errorCount) + "</div><div>Status: " + formatHex16(bms.status) + " (" + statusFlagsText() + ") | Warning: " + formatHex16(bms.warning) + " (" + warningFlagsText() + ") | Protect: " + formatHex16(bms.protect) + " (" + protectFlagsText() + ")</div><div>Cycles: " + String(bms.cycles) + " | Cells: " + String(bms.cellCount) + " | Temp sensors: " + String(bms.tempSensorCount) + " | Raw temperatures: " + formatIntArray(bms.tempSensors, bms.tempSensorCount) + "</div></div>";
  technical += String("<div class='card'><h3>Polling and CRC</h3><div>Polls: ") + String(dbg.pollCount) + " | Success: " + String(dbg.successCount) + " | Fail: " + String(dbg.failCount) + " | Last error: " + failReasonText(dbg.lastFailReason) + "</div><div>Last poll: " + String(dbg.lastPollDurationMs) + " ms | Last frame length: " + String(dbg.lastFrameLen) + " | CRC received: " + formatHex16(bms.crcReceived) + " | calculated: " + formatHex16(bms.crcCalculated) + "</div></div>";
  technical += buildDiagRawRegistersHtml() + buildDiagLastBmsFrameHtml() + "</details>";
  technical += controls;

  String themeBaseVars = String(FPSTR(UI_THEME_BASE_VARS));
  String sharedCss = String(FPSTR(UI_SHARED_CSS));
  String customCss = String(cfg.customCss);
  String modelLabelText = String(modelLabel);
  String sharedJs = String(FPSTR(UI_SHARED_JS));
  String topAction = buildTopNavHtml("bms");
  String buildBadge = buildBadgeHtml();
  const HtmlReplacement replacements[] = {
      {"__UI_THEME_BASE_VARS__", &themeBaseVars},
      {"__UI_SHARED_CSS__", &sharedCss},
      {"__CUSTOM_CSS__", &customCss},
      {"__BMS_MODEL_LABEL__", &modelLabelText},
      {"__UI_SHARED_JS__", &sharedJs},
      {"__TOP_ACTION__", &topAction},
      {"__BUILD_BADGE__", &buildBadge},
      {"__BMS_TECHNICAL__", &technical}};
  server.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate");
  server.sendHeader("Pragma", "no-cache");
  sendProgmemHtmlWithReplacements(INDEX_HTML, replacements, sizeof(replacements) / sizeof(replacements[0]));
}

void handleBmsControl()
{
  if (!cfg.enableBms)
  {
    server.send(503, "application/json", "{\"ok\":false,\"error\":\"BMS is disabled.\"}");
    return;
  }
  if (server.method() != HTTP_POST || !server.hasArg("control") || !server.hasArg("enabled"))
  {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"control and enabled are required\"}");
    return;
  }
  const String control = server.arg("control");
  const bool enabled = server.arg("enabled") == "1";
  if (strcmp(cfg.bmsModel, "jkong") != 0 && strcmp(cfg.bmsModel, "daly") != 0)
  {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"selected BMS does not support remote controls\"}");
    return;
  }
  const bool jk = strcmp(cfg.bmsModel, "jkong") == 0;
  uint8_t command = 0;
  if (control == "charge") command = jk ? 0x1D : 0xDA;
  else if (control == "discharge") command = jk ? 0x1E : 0xD9;
  else if (control == "balance" && jk) command = 0x1F;
  else
  {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"control is not supported by selected BMS\"}");
    return;
  }

  bool sent = false;
  if (strcmp(cfg.bmsTransport, "bluetooth") == 0)
    sent = queueBmsBleControl(command, enabled);
  else if (jk)
  {
    const uint16_t byteOffset = control == "charge" ? 112 : control == "discharge" ? 116 : 120;
    sent = writeJkModbusU32(cfg.jkBmsAddress, (uint16_t)(0x1000 + byteOffset / 2), enabled ? 1 : 0);
  }
  else
    sent = sendDalyControl(command, enabled);

  DynamicJsonDocument response(192);
  response["ok"] = sent;
  response["control"] = control;
  response["enabled"] = enabled;
  response["message"] = sent ? "Command sent. Confirm the resulting state on the BMS." : "BMS is disconnected or did not accept the command.";
  String json;
  serializeJson(response, json);
  server.send(sent ? 200 : 409, "application/json", json);
}

void handleDalyBmsSettings()
{
  if (!cfg.enableBms || strcmp(cfg.bmsModel, "daly") != 0)
  {
    server.send(503, "application/json", "{\"ok\":false,\"error\":\"DALY BMS settings are unavailable for the selected model.\"}");
    return;
  }
  if (server.method() != HTTP_POST || !server.hasArg("start_mv") || !server.hasArg("delta_mv"))
  {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"Start voltage and delta are required.\"}");
    return;
  }
  const String startText = server.arg("start_mv");
  const String deltaText = server.arg("delta_mv");
  char *startEnd = nullptr;
  char *deltaEnd = nullptr;
  const long startMv = strtol(startText.c_str(), &startEnd, 10);
  const long deltaMv = strtol(deltaText.c_str(), &deltaEnd, 10);
  if (startEnd == startText.c_str() || !startEnd || *startEnd || deltaEnd == deltaText.c_str() || !deltaEnd || *deltaEnd ||
      startMv < 1000 || startMv > 5000 || deltaMv < 1 || deltaMv > 1000)
  {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"Start voltage must be 1000–5000 mV and delta 1–1000 mV.\"}");
    return;
  }

  bool sent = false;
  if (strcmp(cfg.bmsTransport, "bluetooth") == 0)
  {
    const BmsBleSnapshot snapshot = getBmsBleSnapshot();
    if (!snapshot.dalySettingsValid || millis() - snapshot.dalySettingsUpdateMs > 15000UL)
    {
      server.send(409, "application/json", "{\"ok\":false,\"error\":\"Current DALY BMS limits are unavailable.\"}");
      return;
    }
    sent = queueDalyBmsSettings((uint16_t)startMv, (uint16_t)deltaMv);
  }
  else
  {
    if (!bms.online || !bms.dalySettingsValid || millis() - bms.dalySettingsUpdateMs > 15000UL)
    {
      server.send(409, "application/json", "{\"ok\":false,\"error\":\"Current DALY BMS limits are unavailable.\"}");
      return;
    }
    sent = sendDalyBmsSettings((uint16_t)startMv, (uint16_t)deltaMv);
    if (sent)
    {
      bms.dalySettingsWriteStatus = 1;
      bms.dalySettingsWriteStartMillivolts = (uint16_t)startMv;
      bms.dalySettingsWriteDeltaMillivolts = (uint16_t)deltaMv;
      bms.dalySettingsWriteStartedMs = millis();
    }
  }
  if (!sent)
  {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"DALY BMS is disconnected or another write is pending.\"}");
    return;
  }
  debugPrintf("[BMS] DALY balance limits requested: start=%ld mV delta=%ld mV", startMv, deltaMv);
  server.send(202, "application/json", "{\"ok\":true,\"message\":\"Limits queued; waiting for device read-back.\"}");
}

void handleJkBalancerSettings()
{
  if (!cfg.enableBms || strcmp(cfg.bmsModel, "jkong") != 0 || strcmp(cfg.bmsTransport, "bluetooth") != 0)
  {
    server.send(503, "application/json", "{\"ok\":false,\"error\":\"JK Bluetooth settings are unavailable for the selected BMS.\"}");
    return;
  }
  if (server.method() != HTTP_POST || !server.hasArg("command") || !server.hasArg("value"))
  {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"A setting command and value are required.\"}");
    return;
  }
  const int commandValue = server.arg("command").toInt();
  if (commandValue < 0 || commandValue > 255)
  {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"Invalid JK setting command.\"}");
    return;
  }
  const uint8_t command = (uint8_t)commandValue;
  const JkSettingDescriptor *descriptor = findJkSettingDescriptor(command);
  const BmsBleSnapshot snapshot = getBmsBleSnapshot();
  const String valueText = server.arg("value");
  char *parseEnd = nullptr;
  const float value = strtof(valueText.c_str(), &parseEnd);
  if (!descriptor || !jkCommandSupported(snapshot, command) || parseEnd == valueText.c_str() || !parseEnd || *parseEnd != '\0' ||
      !isfinite(value) || value < descriptor->minimum || value > descriptor->maximum)
  {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"That setting is unavailable or its value is out of range.\"}");
    return;
  }
  const int32_t rawValue = (int32_t)lroundf(value * descriptor->rawPerUnit);
  const bool queued = queueJkSetting(command, rawValue);
  if (queued)
    debugPrintf("[BMS] JK setting requested: command=0x%02X value=%ld", command, (long)rawValue);
  DynamicJsonDocument response(192);
  response["ok"] = queued;
  response["message"] = queued ? "Setting queued. Waiting for JK read-back." : "JK has not reported settings, is disconnected, or another write is pending.";
  String json;
  serializeJson(response, json);
  server.send(queued ? 202 : 409, "application/json", json);
}

void handleRoot()
{
  if (WiFi.status() != WL_CONNECTED || cfg.wifiSsid[0] == '\0')
  {
    handleSetup();
    return;
  }
  handleDashboard();
}

void handleSetup()
{
  server.send(200, "text/html", buildSetupHtml());
}

void scheduleReboot(unsigned long delayMs = 1500UL)
{
  rebootPending = true;
  rebootAtMs = millis() + delayMs;
}

void handleSave()
{
  if (server.method() != HTTP_POST)
  {
    server.send(405, "text/plain", "POST only");
    return;
  }

  const String newAuthUsername = server.arg("auth_username");
  const String newAuthPassword = server.arg("auth_password");
  const String confirmAuthPassword = server.arg("auth_password_confirm");
  const bool clearAuthPassword = server.hasArg("clear_auth_password");
  const bool requireLocalPassword = !clearAuthPassword && server.hasArg("require_local_password");
  const String balancerPassword = server.arg("balancer_password");
  if (server.hasArg("balancer_password") && (balancerPassword.length() == 0 || balancerPassword.length() > 16))
  {
    server.send(400, "text/plain", "DALY parameter password must contain 1 to 16 characters.");
    return;
  }
  if (!clearAuthPassword && newAuthPassword.length() > 0 && (newAuthPassword.length() < 8 || newAuthPassword.length() > 64))
  {
    server.send(400, "text/plain", "Password must be 8 to 64 characters.");
    return;
  }
  if (newAuthUsername.length() > 32)
  {
    server.send(400, "text/plain", "Username must contain 1 to 32 characters.");
    return;
  }
  if (!clearAuthPassword && newAuthPassword.length() > 0 && newAuthPassword != confirmAuthPassword)
  {
    server.send(400, "text/plain", "Password confirmation does not match.");
    return;
  }
  if (requireLocalPassword && newAuthPassword.length() == 0 && cfg.authPassword[0] == '\0')
  {
    server.send(400, "text/plain", "Set a password before requiring it on the local network.");
    return;
  }

  copyStringField(cfg.wifiSsid, server.arg("wifi_ssid"));
  if (server.hasArg("wifi_password") && server.arg("wifi_password").length() > 0)
  {
    copyStringField(cfg.wifiPassword, server.arg("wifi_password"));
  }
  cfg.wifiHidden = server.hasArg("wifi_hidden");
  if (clearAuthPassword)
    cfg.authPassword[0] = '\0';
  else if (newAuthPassword.length() > 0)
    copyStringField(cfg.authPassword, newAuthPassword);
  if (newAuthUsername.length() > 0)
    copyStringField(cfg.authUsername, newAuthUsername);
  cfg.requireLocalPassword = requireLocalPassword;
  cfg.dashboardAlwaysPublic = server.hasArg("dashboard_always_public");
  cfg.enableBms = server.hasArg("enable_bms");
  cfg.enableDeyeCan = server.hasArg("enable_deye_can");
  cfg.enableDalyBalancerBt = server.hasArg("enable_daly_ble");
  if (server.hasArg("balancer_password"))
    copyStringField(cfg.balancerPassword, balancerPassword);
  String bmsModel = server.arg("bms_model");
  if (bmsModel == "jkong" || bmsModel == "daly")
    copyStringField(cfg.bmsModel, bmsModel);
  else
    copyStringField(cfg.bmsModel, "vision_modbus");
  copyStringField(cfg.bmsTransport, strcmp(cfg.bmsModel, "vision_modbus") == 0 ? "wired" : (server.arg("bms_transport") == "wired" ? "wired" : "bluetooth"));
  copyStringField(cfg.balancerModel, "daly_ble");
  copyStringField(cfg.inverterModel, "deye_can");
  cfg.bmsDePin = clampPinValue(server.arg("bms_de_pin").toInt());
  cfg.bmsRxPin = clampPinValue(server.arg("bms_rx_pin").toInt());
  cfg.bmsTxPin = clampPinValue(server.arg("bms_tx_pin").toInt());
  cfg.canRxPin = clampPinValue(server.arg("can_rx_pin").toInt());
  cfg.canTxPin = clampPinValue(server.arg("can_tx_pin").toInt());
  cfg.preferredBmsId = (uint8_t)server.arg("preferred_bms_id").toInt();
  cfg.bmsIdMin = (uint8_t)server.arg("bms_id_min").toInt();
  cfg.bmsIdMax = (uint8_t)server.arg("bms_id_max").toInt();
  cfg.jkBmsAddress = (uint8_t)server.arg("jk_bms_address").toInt();
  cfg.logBufferSizeDefault = (uint16_t)server.arg("log_buffer_size_default").toInt();
  cfg.logBufferSizeBmsCan = (uint16_t)server.arg("log_buffer_size_bms_can").toInt();
  cfg.logDomLimit = (uint16_t)server.arg("log_dom_limit").toInt();
  copyStringField(cfg.customCss, server.arg("custom_css"));
  sanitizeConfig();
  trimDebugLogState();
  saveConfig();
  configureBleMonitors();
  if (!cfg.enableBms)
  {
    BMS_SERIAL.end();
    pinMode(cfg.bmsDePin, OUTPUT);
    digitalWrite(cfg.bmsDePin, LOW);
    bms = BmsSnapshot{};
  }
  if (!cfg.enableDeyeCan)
  {
    if (dbg.canStarted)
      twai_stop();
    if (dbg.canDriverInstalled)
      twai_driver_uninstall();
    dbg.canStarted = false;
    dbg.canDriverInstalled = false;
  }
  debugPrintf("[CFG] saved ssid='%s' can=%d bms=%u range=%u..%u",
              cfg.wifiSsid,
              cfg.enableDeyeCan ? 1 : 0,
              cfg.preferredBmsId,
              cfg.bmsIdMin,
              cfg.bmsIdMax);

  String html;
  html.reserve(512);
  html += "<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width, initial-scale=1'>";
  html += "<meta http-equiv='refresh' content='2;url=/setup'>";
  html += "<title>Saved</title><style>body{font-family:Arial,Helvetica,sans-serif;background:#121212;color:#f2f2f2;padding:24px}</style></head><body>";
  html += "<h1>Saved</h1><p>Settings were saved. Rebooting now...</p></body></html>";
  server.send(200, "text/html", html);
  scheduleReboot();
}

void handleDalyBleScanStart()
{
  if (!cfg.enableBms && !cfg.enableDalyBalancerBt)
  {
    server.send(503, "application/json", "{\"error\":\"BMS and balancer are disabled\"}");
    return;
  }
  if (server.method() != HTTP_POST)
  {
    server.send(405, "application/json", "{\"error\":\"POST only\"}");
    return;
  }

  if (!startDalyBleScan())
  {
    server.send(409, "application/json", "{\"error\":\"Scan is already running or BLE is unavailable\"}");
    return;
  }

  server.send(202, "application/json", "{\"started\":true}");
}

void handleDalyBleScanStatus()
{
  if (!cfg.enableBms && !cfg.enableDalyBalancerBt)
  {
    server.send(503, "application/json", "{\"running\":false,\"devices\":[],\"error\":\"BMS and balancer are disabled\"}");
    return;
  }
  DynamicJsonDocument doc(3072);
  doc["running"] = isDalyBleScanRunning();
  doc["selected"] = cfg.dalyBleAddress;
  doc["bms_selected"] = cfg.bmsBleAddress;
  JsonArray devices = doc.createNestedArray("devices");
  const uint8_t count = getDalyBleScanDeviceCount();
  for (uint8_t i = 0; i < count; ++i)
  {
    DalyBleScanDevice device = {};
    if (!getDalyBleScanDevice(i, device))
    {
      continue;
    }
    JsonObject item = devices.createNestedObject();
    item["name"] = device.name;
    item["address"] = device.address;
    item["address_type"] = device.addressType;
    item["rssi"] = device.rssi;
    item["daly_like"] = strncmp(device.name, "DL-", 3) == 0 || strncmp(device.name, "DALY", 4) == 0;
    item["jk_like"] = strncmp(device.name, "JK-", 3) == 0 || strncmp(device.name, "JK_", 3) == 0 || strncmp(device.name, "JK", 2) == 0;
  }

  String json;
  json.reserve(measureJson(doc) + 1);
  serializeJson(doc, json);
  server.send(200, "application/json", json);
}

void handleDalyBleSelect()
{
  if (!cfg.enableDalyBalancerBt)
  {
    server.send(503, "application/json", "{\"error\":\"Balancer is disabled\"}");
    return;
  }
  if (server.method() != HTTP_POST)
  {
    server.send(405, "application/json", "{\"error\":\"POST only\"}");
    return;
  }

  String address = server.arg("address");
  address.trim();
  if (address.length() != 17)
  {
    server.send(400, "application/json", "{\"error\":\"Invalid BLE address\"}");
    return;
  }

  bool found = false;
  uint8_t addressType = 0;
  const uint8_t count = getDalyBleScanDeviceCount();
  for (uint8_t i = 0; i < count; ++i)
  {
    DalyBleScanDevice device = {};
    if (getDalyBleScanDevice(i, device) && address.equalsIgnoreCase(device.address))
    {
      address = device.address;
      addressType = device.addressType;
      found = true;
      break;
    }
  }
  if (!found)
  {
    server.send(400, "application/json", "{\"error\":\"Scan and choose a visible device first\"}");
    return;
  }

  copyStringField(cfg.dalyBleAddress, address);
  cfg.dalyBleAddressType = addressType;
  saveConfig();
  configureBleMonitors();
  debugPrintf("[DALY-BLE] selected device=%s", cfg.dalyBleAddress);

  DynamicJsonDocument doc(256);
  doc["selected"] = cfg.dalyBleAddress;
  doc["enabled"] = cfg.enableDalyBalancerBt;
  String json;
  json.reserve(measureJson(doc) + 1);
  serializeJson(doc, json);
  server.send(200, "application/json", json);
}

void handleBmsBleSelect()
{
  if (!cfg.enableBms)
  {
    server.send(503, "application/json", "{\"error\":\"BMS is disabled\"}");
    return;
  }
  if (server.method() != HTTP_POST)
  {
    server.send(405, "application/json", "{\"error\":\"POST only\"}");
    return;
  }

  String address = server.arg("address");
  address.trim();
  if (address.length() != 17)
  {
    server.send(400, "application/json", "{\"error\":\"Invalid BLE address\"}");
    return;
  }
  bool found = false;
  uint8_t addressType = 0;
  for (uint8_t i = 0; i < getDalyBleScanDeviceCount(); ++i)
  {
    DalyBleScanDevice device = {};
    if (getDalyBleScanDevice(i, device) && address.equalsIgnoreCase(device.address))
    {
      address = device.address;
      addressType = device.addressType;
      found = true;
      break;
    }
  }
  if (!found)
  {
    server.send(400, "application/json", "{\"error\":\"Scan and choose a visible device first\"}");
    return;
  }

  copyStringField(cfg.bmsBleAddress, address);
  cfg.bmsBleAddressType = addressType;
  saveConfig();
  configureBleMonitors();
  DynamicJsonDocument doc(256);
  doc["selected"] = cfg.bmsBleAddress;
  doc["model"] = cfg.bmsModel;
  String json;
  json.reserve(measureJson(doc) + 1);
  serializeJson(doc, json);
  server.send(200, "application/json", json);
}

void handleBalancer()
{
  if (!cfg.enableDalyBalancerBt)
  {
    server.send(404, "text/plain", "Balancer is disabled");
    return;
  }
  String html = FPSTR(BALANCER_HTML);
  html.replace("__UI_THEME_BASE_VARS__", String(FPSTR(UI_THEME_BASE_VARS)));
  html.replace("__UI_SHARED_CSS__", String(FPSTR(UI_SHARED_CSS)));
  html.replace("__UI_SHARED_JS__", String(FPSTR(UI_SHARED_JS)));
  html.replace("__CUSTOM_CSS__", String(cfg.customCss));
  html.replace("__TOP_ACTION__", buildTopNavHtml("balancer"));
  html.replace("__BUILD_BADGE__", buildBadgeHtml());
  String technical = String("<details class='card tech'><summary>Technical diagnostics</summary><div class='card'><div class='label'>DALY 0x97 response payload</div><div class='value' id='balanceRaw' style='font-family:Consolas,monospace;font-size:16px'>-</div><div class='muted' id='rxDiagnostics' style='margin-top:8px;font-family:Consolas,monospace'>BLE response diagnostics: -</div><div class='muted' style='margin-top:8px'>0x97 raw age: <span id='balanceAge'>-</span></div></div></details>");
  const String settings = "<details class='card tech' id='balancerSettings' style='display:none'><summary>Balancer settings</summary><form id='balancerSettingsForm' class='settings-form'><div class='form-grid'><label>Balance start voltage (mV)<input id='balancerStartMv' type='number' min='1000' max='5000' step='1' required></label><label>Balance delta (mV)<input id='balancerDeltaMv' type='number' min='1' max='1000' step='1' required></label></div><button class='btn' type='submit'>Save balancer settings</button><div id='balancerSettingsStatus' class='muted' style='margin-top:10px'></div></form></details>";
  html.replace("__BALANCER_SETTINGS__", settings);
  sendHtmlWithInsertion(html, "__BALANCER_TECHNICAL__", technical);
}

void handleInverter()
{
  if (!cfg.enableDeyeCan)
  {
    server.send(404, "text/plain", "Inverter is disabled");
    return;
  }
  String html = FPSTR(INVERTER_HTML);
  html.replace("__UI_THEME_BASE_VARS__", String(FPSTR(UI_THEME_BASE_VARS)));
  html.replace("__UI_SHARED_CSS__", String(FPSTR(UI_SHARED_CSS)));
  html.replace("__CUSTOM_CSS__", String(cfg.customCss));
  html.replace("__TOP_ACTION__", buildTopNavHtml("inverter"));
  html.replace("__BUILD_BADGE__", buildBadgeHtml());
  String technical = String("<details class='card tech'><summary>Technical diagnostics</summary>") + buildDiagCanHtml() + "</details>";
  sendHtmlWithInsertion(html, "__INVERTER_TECHNICAL__", technical);
}

void handleDalyBleData()
{
  if (!cfg.enableDalyBalancerBt)
  {
    server.send(503, "application/json", "{\"enabled\":false,\"error\":\"Balancer is disabled\"}");
    return;
  }
  const DalyBleSnapshot snapshot = getDalyBleSnapshot();
  if (snapshot.settingsWriteEvent != balancerWriteAuditEvent)
  {
    balancerWriteAuditEvent = snapshot.settingsWriteEvent;
    debugPrintf("[BAL] BLE write accepted=%u", snapshot.settingsWriteAccepted ? 1 : 0);
  }
  if (balancerWriteAuditPending && snapshot.settingsValid && snapshot.settingsUpdateMs > balancerWriteAuditQueuedMs)
  {
    if (snapshot.balanceStartMillivolts == balancerWriteAuditStartMv && snapshot.balanceDeltaMillivolts == balancerWriteAuditDeltaMv)
    {
      balancerWriteAuditState = 2;
      debugPrintf("[BAL] Settings read-back confirmed: start=%u mV delta=%u mV", balancerWriteAuditStartMv, balancerWriteAuditDeltaMv);
    }
    else
    {
      balancerWriteAuditState = 3;
      debugPrintf("[BAL] Read-back mismatch: requested start=%u mV delta=%u mV; device reports start=%u mV delta=%u mV",
                  balancerWriteAuditStartMv, balancerWriteAuditDeltaMv,
                  snapshot.balanceStartMillivolts, snapshot.balanceDeltaMillivolts);
    }
    balancerWriteAuditPending = false;
  }
  else if (balancerWriteAuditPending && millis() - balancerWriteAuditQueuedMs > 15000UL)
  {
    balancerWriteAuditState = 4;
    debugPrintf("[BAL] Settings write not confirmed by read-back");
    balancerWriteAuditPending = false;
  }
  DynamicJsonDocument doc(1536);
  doc["enabled"] = snapshot.enabled;
  doc["connected"] = snapshot.connected;
  doc["state"] = snapshot.state;
  doc["address"] = snapshot.address;
  doc["cells_valid"] = snapshot.cellsValid;
  doc["cell_count"] = snapshot.cellCount;
  doc["last_response_command"] = snapshot.lastResponseCommand;
  doc["cell_frame_mask"] = snapshot.cellFrameMask;
  doc["response_count"] = snapshot.responseCount;
  doc["cell_age_ms"] = snapshot.cellsValid ? (uint32_t)(millis() - snapshot.cellUpdateMs) : 0;
  doc["balance_raw_valid"] = snapshot.balanceRawValid;
  doc["balance_age_ms"] = snapshot.balanceRawValid ? (uint32_t)(millis() - snapshot.balanceUpdateMs) : 0;
  // Publish the parsed 0x97 state to the page as well as the raw frame.
  // Keep stale state out of the UI after disconnects or missed responses.
  const uint32_t balanceStateAgeMs = (uint32_t)(millis() - snapshot.balanceStateUpdateMs);
  const bool balanceStateRecent = snapshot.connected && snapshot.balanceStateValid && balanceStateAgeMs < 10000UL;
  doc["balance_state_valid"] = balanceStateRecent;
  doc["balance_state_age_ms"] = balanceStateRecent ? balanceStateAgeMs : 0;
  doc["balancing_cells_mask"] = balanceStateRecent ? snapshot.balancingCellsMask : 0;
  JsonArray balancingCells = doc.createNestedArray("balancing_cells");
  if (balanceStateRecent)
    for (uint8_t i = 0; i < 15; ++i)
      if (snapshot.balancingCellsMask & (uint16_t)(1U << i)) balancingCells.add(i + 1);
  doc["balancing_active"] = balanceStateRecent && snapshot.balancingCellsMask != 0;
  doc["settings_valid"] = snapshot.settingsValid;
  doc["balance_start_mv"] = snapshot.balanceStartMillivolts;
  doc["balance_delta_mv"] = snapshot.balanceDeltaMillivolts;
  doc["settings_age_ms"] = snapshot.settingsValid ? (uint32_t)(millis() - snapshot.settingsUpdateMs) : 0;
  doc["write_status"] = balancerWriteAuditState == 1 ? "pending" : balancerWriteAuditState == 2 ? "confirmed" : balancerWriteAuditState == 3 ? "mismatch" : balancerWriteAuditState == 4 ? "timeout" : "idle";

  JsonArray cells = doc.createNestedArray("cells_mv");
  uint16_t minCell = 0;
  uint16_t maxCell = 0;
  if (snapshot.cellsValid)
  {
    for (uint8_t i = 0; i < snapshot.cellCount; ++i)
    {
      const uint16_t value = snapshot.cellMillivolts[i];
      cells.add(value);
      if (value > 0 && (minCell == 0 || value < minCell))
        minCell = value;
      if (value > maxCell)
        maxCell = value;
    }
  }
  doc["min_mv"] = minCell;
  doc["max_mv"] = maxCell;
  doc["delta_mv"] = maxCell >= minCell ? (uint16_t)(maxCell - minCell) : 0;

  char balanceRawHex[24] = "";
  if (snapshot.balanceRawValid)
  {
    snprintf(balanceRawHex, sizeof(balanceRawHex), "%02X %02X %02X %02X %02X %02X %02X %02X",
             snapshot.balanceRaw[0], snapshot.balanceRaw[1], snapshot.balanceRaw[2], snapshot.balanceRaw[3],
             snapshot.balanceRaw[4], snapshot.balanceRaw[5], snapshot.balanceRaw[6], snapshot.balanceRaw[7]);
  }
  doc["balance_raw_hex"] = balanceRawHex;

  String json;
  json.reserve(measureJson(doc) + 1);
  serializeJson(doc, json);
  server.send(200, "application/json", json);
}

void handleDalyBalancerSettings()
{
  if (!cfg.enableDalyBalancerBt)
  {
    server.send(503, "application/json", "{\"ok\":false,\"error\":\"Balancer is disabled.\"}");
    return;
  }
  if (server.method() != HTTP_POST || !server.hasArg("start_mv") || !server.hasArg("delta_mv"))
  {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"Start voltage and delta are required.\"}");
    return;
  }
  const String startText = server.arg("start_mv");
  const String deltaText = server.arg("delta_mv");
  char *startEnd = nullptr;
  char *deltaEnd = nullptr;
  const long startMv = strtol(startText.c_str(), &startEnd, 10);
  const long deltaMv = strtol(deltaText.c_str(), &deltaEnd, 10);
  if (startEnd == startText.c_str() || !startEnd || *startEnd || deltaEnd == deltaText.c_str() || !deltaEnd || *deltaEnd ||
      startMv < 1000 || startMv > 5000 || deltaMv < 1 || deltaMv > 1000)
  {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"Start voltage must be 1000–5000 mV and delta 1–1000 mV.\"}");
    return;
  }
  const DalyBleSnapshot snapshot = getDalyBleSnapshot();
  if (!snapshot.connected || !snapshot.settingsValid || millis() - snapshot.settingsUpdateMs > 15000UL)
  {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"Current balancer settings are unavailable.\"}");
    return;
  }
  if (!queueDalyBalancerSettings((uint16_t)startMv, (uint16_t)deltaMv))
  {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"A settings write is already pending.\"}");
    return;
  }
  balancerWriteAuditStartMv = (uint16_t)startMv;
  balancerWriteAuditDeltaMv = (uint16_t)deltaMv;
  balancerWriteAuditQueuedMs = millis();
  balancerWriteAuditEvent = snapshot.settingsWriteEvent;
  balancerWriteAuditPending = true;
  balancerWriteAuditState = 1;
  debugPrintf("[BAL] Settings write requested: start=%ld mV delta=%ld mV", startMv, deltaMv);
  server.send(202, "application/json", "{\"ok\":true,\"message\":\"Settings queued; waiting for device read-back.\"}");
}

void handleReset()
{
  if (server.method() != HTTP_POST)
  {
    server.send(405, "text/plain", "POST only");
    return;
  }
  clearConfig();
  debugPrintf("[CFG] cleared");
  server.send(200, "text/plain", "Configuration cleared. Rebooting...");
  scheduleReboot();
}

void handleReboot()
{
  if (server.method() != HTTP_POST)
  {
    server.send(405, "text/plain", "POST only");
    return;
  }
  server.send(200, "text/plain", "Rebooting...");
  scheduleReboot();
}

void handleFirmwareUpdate()
{
  const bool updateFailed = Update.hasError();
  String html;
  html.reserve(768);
  html += "<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width, initial-scale=1'>";
  html += "<meta http-equiv='refresh' content='4;url=/setup'>";
  html += "<title>Firmware update</title><style>body{font-family:Arial,Helvetica,sans-serif;background:#121212;color:#f2f2f2;padding:24px;line-height:1.5}a{color:#557700}</style></head><body>";
  if (updateFailed)
  {
    html += "<h1>Update failed</h1><p>The firmware image was not accepted. Please try again with a valid `firmware.bin`.</p>";
  }
  else
  {
    html += "<h1>Update complete</h1><p>Firmware uploaded successfully. Rebooting now...</p>";
    scheduleReboot(2000UL);
  }
  html += "<p><a href='/setup'>Back to setup</a></p></body></html>";
  server.send(updateFailed ? 500 : 200, "text/html", html);
}

void handleFirmwareUpdateUpload()
{
  HTTPUpload &upload = server.upload();

  switch (upload.status)
  {
  case UPLOAD_FILE_START:
    debugPrintf("[OTA] start filename='%s' size=%u", upload.filename.c_str(), (unsigned)upload.totalSize);
    if (!Update.begin(UPDATE_SIZE_UNKNOWN))
    {
      debugPrintf("[OTA] begin failed");
      Update.printError(Serial);
    }
    break;
  case UPLOAD_FILE_WRITE:
    if (Update.write(upload.buf, upload.currentSize) != upload.currentSize)
    {
      debugPrintf("[OTA] write failed at %u bytes", (unsigned)upload.currentSize);
      Update.printError(Serial);
    }
    break;
  case UPLOAD_FILE_END:
    if (Update.end(true))
    {
      debugPrintf("[OTA] success size=%u", (unsigned)upload.totalSize);
    }
    else
    {
      debugPrintf("[OTA] end failed");
      Update.printError(Serial);
    }
    break;
  case UPLOAD_FILE_ABORTED:
    debugPrintf("[OTA] aborted");
    Update.abort();
    break;
  default:
    break;
  }
}

void handleNotFound()
{
  if (WiFi.status() != WL_CONNECTED || cfg.wifiSsid[0] == '\0')
  {
    handleSetup();
    return;
  }
  server.send(404, "text/plain", "Not found");
}

bool ipInSubnet(const IPAddress &remote, const IPAddress &local, const IPAddress &mask)
{
  if (local == IPAddress(0, 0, 0, 0))
    return false;
  for (uint8_t octet = 0; octet < 4; ++octet)
  {
    if ((remote[octet] & mask[octet]) != (local[octet] & mask[octet]))
      return false;
  }
  return true;
}

bool requestIsLocal()
{
  const IPAddress remote = server.client().remoteIP();
  if (WiFi.status() == WL_CONNECTED && ipInSubnet(remote, WiFi.localIP(), WiFi.subnetMask()))
    return true;
  return portalActive && ipInSubnet(remote, WiFi.softAPIP(), AP_MASK);
}

bool requestIsAuthorized()
{
  const bool requiresPassword = !requestIsLocal() || cfg.requireLocalPassword;
  if (!requiresPassword)
    return true;
  return cfg.authPassword[0] != '\0' && server.authenticate(cfg.authUsername, cfg.authPassword);
}

bool dashboardMayBePublic()
{
  return cfg.dashboardAlwaysPublic && WiFi.status() == WL_CONNECTED && cfg.wifiSsid[0] != '\0';
}

bool requireRequestAuthorization()
{
  if (requestIsAuthorized())
    return true;
  if (cfg.authPassword[0] == '\0')
  {
    server.send(403, "text/plain", "Remote access is disabled until an admin password is set in local Settings.");
  }
  else
  {
    server.requestAuthentication(BASIC_AUTH, "BMS");
  }
  return false;
}

void onAuthenticated(const char *uri, WebServer::THandlerFunction handler)
{
  server.on(uri, [handler]() {
    if (requireRequestAuthorization())
      handler();
  });
}

void onAuthenticated(const char *uri, HTTPMethod method, WebServer::THandlerFunction handler)
{
  server.on(uri, method, [handler]() {
    if (requireRequestAuthorization())
      handler();
  });
}

void startPortal()
{
  if (portalActive)
  {
    return;
  }
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAPConfig(AP_IP, AP_IP, AP_MASK);
  const bool apStarted = WiFi.softAP(AP_SSID, nullptr, 1, false, 4);
  if (!apStarted)
  {
    debugPrintf("[AP] start failed mode=%d status=%d", (int)WiFi.getMode(), (int)WiFi.status());
    return;
  }
  dnsServer.start(53, "*", AP_IP);
  portalActive = true;
  debugPrintf("[AP] started ssid=%s ip=%s channel=1", AP_SSID, AP_IP.toString().c_str());
}

void stopPortal()
{
  if (!portalActive)
  {
    return;
  }
  dnsServer.stop();
  WiFi.softAPdisconnect(true);
  portalActive = false;
  debugPrintf("[AP] stopped");
}

String buildTopNavHtml(const char *activePage)
{
  String html = "<div class='top-nav'>";
  const auto addItem = [&](const char *label, const char *href, const char *page) {
    if (activePage && strcmp(activePage, page) == 0)
    {
      html += "<span class='active'>";
      html += label;
      html += "</span>";
    }
    else
    {
      html += "<a href='";
      html += href;
      html += "'>";
      html += label;
      html += "</a>";
    }
  };
  addItem("Dashboard", "/", "dashboard");
  if (cfg.enableBms)
    addItem("BMS", "/bms", "bms");
  if (cfg.enableDalyBalancerBt)
    addItem("Balancer", "/balancer", "balancer");
  if (cfg.enableDeyeCan)
    addItem("Inverter", "/inverter", "inverter");
  addItem("Settings", "/setup", "setup");
  addItem("Logs", "/logs", "logs");
  addItem("JSON", "/json", "json");
  html += "</div>";
  return html;
}

String buildBadgeHtml()
{
  String html = "<div class='build-badge' title='";
  html += htmlEscape(String(BUILD_VERSION_TITLE));
  html += "'>";
  html += htmlEscape(String(BUILD_VERSION_STRING));
  html += "</div>";
  return html;
}

void handleLogs()
{
  String html = FPSTR(LOG_HTML);
  html.reserve(24000);
  html.replace("__UI_THEME_BASE_VARS__", String(FPSTR(UI_THEME_BASE_VARS)));
  html.replace("__UI_SHARED_CSS__", String(FPSTR(UI_SHARED_CSS)));
  html.replace("__CUSTOM_CSS__", String(cfg.customCss));
  html.replace("__TOP_ACTION__", buildTopNavHtml("logs"));
  html.replace("__BUILD_BADGE__", buildBadgeHtml());
  html.replace("__LOG_DOM_LIMIT__", String(cfg.logDomLimit));
  server.send(200, "text/html", html);
}

void handleLog()
{
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "application/json", "");
  server.sendContent("[");

  uint16_t capacity[DebugLogState::TAG_BUCKET_COUNT];
  uint16_t remaining[DebugLogState::TAG_BUCKET_COUNT];
  uint16_t cursor[DebugLogState::TAG_BUCKET_COUNT];
  for (uint8_t bucket = 0; bucket < DebugLogState::TAG_BUCKET_COUNT; bucket++)
  {
    capacity[bucket] = logBucketCapacity(bucket);
    remaining[bucket] = (logState.count[bucket] < capacity[bucket]) ? logState.count[bucket] : capacity[bucket];
    cursor[bucket] = (uint16_t)((logState.head[bucket] + DEBUG_LOG_STORAGE_CAPACITY - remaining[bucket]) % DEBUG_LOG_STORAGE_CAPACITY);
  }

  bool first = true;
  while (true)
  {
    int bestBucket = -1;
    uint32_t bestTs = 0;
    for (uint8_t bucket = 0; bucket < DebugLogState::TAG_BUCKET_COUNT; bucket++)
    {
      if (remaining[bucket] == 0)
        continue;
      const uint32_t ts = logState.times[bucket][cursor[bucket]];
      if (bestBucket < 0 || ts < bestTs)
      {
        bestBucket = bucket;
        bestTs = ts;
      }
    }
    if (bestBucket < 0)
    {
      break;
    }
    if (!first)
      server.sendContent(",");
    first = false;

    String payload = buildDebugLogEntryJson(logState.lines[bestBucket][cursor[bestBucket]], logState.times[bestBucket][cursor[bestBucket]]);
    server.sendContent(payload);
    cursor[bestBucket] = (uint16_t)((cursor[bestBucket] + 1) % DEBUG_LOG_STORAGE_CAPACITY);
    remaining[bestBucket]--;
  }

  server.sendContent("]");
}

void handleLogStream()
{
  WiFiClient client = server.client();
  client.print("HTTP/1.1 200 OK\r\n");
  client.print("Content-Type: text/event-stream\r\n");
  client.print("Cache-Control: no-cache\r\n");
  client.print("Connection: keep-alive\r\n");
  client.print("Access-Control-Allow-Origin: *\r\n\r\n");
  client.print(": connected\n\n");
  client.flush();
  pruneLogStreamClients();
  for (uint8_t i = 0; i < LOG_STREAM_CLIENT_CAPACITY; i++)
  {
    if (logStreamClients[i].active)
      continue;
    logStreamClients[i].client = client;
    logStreamClients[i].active = true;
    logStreamHeartbeatAtMs = millis();
    return;
  }
  logStreamClients[0].client.stop();
  logStreamClients[0].client = client;
  logStreamClients[0].active = true;
  logStreamHeartbeatAtMs = millis();
}

void maintainLogStreamClients()
{
  pruneLogStreamClients();
  unsigned long now = millis();
  if (now - logStreamHeartbeatAtMs < 15000UL)
    return;
  logStreamHeartbeatAtMs = now;
  for (uint8_t i = 0; i < LOG_STREAM_CLIENT_CAPACITY; i++)
  {
    if (!logStreamClients[i].active)
      continue;
    WiFiClient &client = logStreamClients[i].client;
    client.print(": ping\n\n");
    client.flush();
    if (!client.connected())
    {
      client.stop();
      logStreamClients[i].active = false;
    }
  }
}

const char *safeBalancerState(const char *state)
{
  static const char *const validStates[] = {"disabled", "select a device", "scanning", "connecting", "connected", "connect failed", "GATT unsupported", "notify failed", "write failed"};
  for (const char *valid : validStates)
  {
    if (state != nullptr && strncmp(state, valid, 24) == 0)
      return valid;
  }
  return "unknown";
}

bool isValidBleAddress(const char *address)
{
  if (address == nullptr || strlen(address) != 17)
    return false;
  for (uint8_t i = 0; i < 17; ++i)
  {
    if (i % 3 == 2)
    {
      if (address[i] != ':')
        return false;
    }
    else
    {
      const char ch = address[i];
      if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F')))
        return false;
    }
  }
  return true;
}

void fillTelemetryJson(JsonObject root)
{
  JsonObject system = root.createNestedObject("system");
  JsonObject wifi = system.createNestedObject("wifi");
  wifi["connected"] = wifiConnected();
  wifi["ip"] = wifiConnected() ? WiFi.localIP().toString() : "n/a";
  system["uptime_ms"] = millis();
  system["errors"] = bms.errorCount;
  system["active_slave_id"] = bms.activeSlaveId;
  system["last_tried_slave_id"] = bms.lastTriedSlaveId;
  system["last_update_ms"] = bms.lastUpdateMs;

  JsonObject status = root.createNestedObject("status");
  status["online"] = bms.online;
  status["health_text"] = healthText();
  status["operating_text"] = operatingStateText();
  status["category"] = haStatusCategory();
  status["message"] = statusMessageText();
  status["text"] = statusDetailText();
  JsonObject statusRaw = status.createNestedObject("raw");
  statusRaw["status"] = bms.status;
  statusRaw["charge_status"] = bms.chargeStatus;
  statusRaw["warning"] = bms.warning;
  statusRaw["protect"] = bms.protect;
  statusRaw["cycles"] = bms.cycles;
  statusRaw["reserved_status"] = bms.reservedStatus;
  JsonObject statusHex = status.createNestedObject("hex");
  statusHex["status"] = formatHex16(bms.status);
  statusHex["charge_status"] = formatHex16(bms.chargeStatus);
  statusHex["warning"] = formatHex16(bms.warning);
  statusHex["protect"] = formatHex16(bms.protect);
  JsonObject diagnostics = root.createNestedObject("diagnostics");
  JsonObject crc = diagnostics.createNestedObject("crc");
  crc["received"] = bms.crcReceived;
  crc["calculated"] = bms.crcCalculated;
  JsonObject debug = diagnostics.createNestedObject("debug");
  debug["poll_count"] = dbg.pollCount;
  debug["success_count"] = dbg.successCount;
  debug["fail_count"] = dbg.failCount;
  debug["short_frame_count"] = dbg.shortFrameCount;
  debug["slave_mismatch_count"] = dbg.slaveMismatchCount;
  debug["function_mismatch_count"] = dbg.functionMismatchCount;
  debug["crc_mismatch_count"] = dbg.crcMismatchCount;
  debug["length_mismatch_count"] = dbg.lengthMismatchCount;
  debug["last_poll_duration_ms"] = dbg.lastPollDurationMs;
  debug["last_success_ms"] = dbg.lastSuccessMs;
  debug["last_frame_len"] = dbg.lastFrameLen;
  debug["last_fail_reason"] = failReasonText(dbg.lastFailReason);
  debug["last_frame_hex"] = ENABLE_DEBUG_RAW_FRAMES ? formatByteBuffer(dbg.lastResponse, dbg.lastResponseLen) : "";
  debug["can_driver_installed"] = dbg.canDriverInstalled;
  debug["can_started"] = dbg.canStarted;
  debug["can_init_result"] = (int)dbg.canInitResult;
  debug["can_start_result"] = (int)dbg.canStartResult;
  debug["can_tx_count"] = dbg.canTxCount;
  debug["can_tx_fail"] = dbg.canTxFail;
  debug["can_last_tx_result"] = (int)dbg.lastCanTxResult;
  debug["can_status_result"] = (int)dbg.canStatusResult;
  debug["can_state"] = dbg.canStatusResult == ESP_OK ? canStateText(dbg.canStatus.state) : "unknown";
  debug["can_tx_error_counter"] = dbg.canStatus.tx_error_counter;
  debug["can_rx_error_counter"] = dbg.canStatus.rx_error_counter;
  debug["can_bus_error_count"] = dbg.canStatus.bus_error_count;
  debug["can_arb_lost_count"] = dbg.canStatus.arb_lost_count;
  debug["can_msgs_to_tx"] = dbg.canStatus.msgs_to_tx;

  JsonObject pack = root.createNestedObject("pack");
  pack["voltage_v"] = isfinite(bms.packV) ? bms.packV : 0.0f;
  pack["current_a"] = isfinite(bms.current) ? bms.current : 0.0f;
  pack["soc_pct"] = bms.soc;
  pack["soh_pct"] = bms.soh;

  JsonObject temperatures = root.createNestedObject("temperatures");
  if (bms.tempPCB == INT16_MIN)
    temperatures["pcb_c"] = nullptr;
  else
    temperatures["pcb_c"] = bms.tempPCB;
  if (bms.avgCellTemp == INT16_MIN)
    temperatures["temp_avg_c"] = nullptr;
  else
    temperatures["temp_avg_c"] = bms.avgCellTemp;
  if (bms.minCellTemp == INT16_MIN)
    temperatures["cell_min_c"] = nullptr;
  else
    temperatures["cell_min_c"] = bms.minCellTemp;
  if (bms.maxCellTemp == INT16_MIN)
    temperatures["cell_max_c"] = nullptr;
  else
    temperatures["cell_max_c"] = bms.maxCellTemp;
  temperatures["raw_count"] = bms.tempSensorCount;
  JsonArray tempSensors = temperatures.createNestedArray("raw_c");
  for (uint8_t i = 0; i < bms.tempSensorCount; i++)
  {
    if (bms.tempSensors[i] == INT16_MIN)
      tempSensors.add(nullptr);
    else
      tempSensors.add(bms.tempSensors[i]);
  }
  temperatures["sensor_count"] = bms.batteryTempCount;
  JsonArray batteryTemps = temperatures.createNestedArray("cell_sensors_c");
  for (uint8_t i = 0; i < bms.batteryTempCount; i++)
  {
    if (bms.batteryTemps[i] == INT16_MIN)
      batteryTemps.add(nullptr);
    else
      batteryTemps.add(bms.batteryTemps[i]);
  }

  JsonObject limits = root.createNestedObject("limits");
  limits["remaining_ah"] = bms.remainingAh;
  limits["max_charge_current_limit"] = bms.maxChargeCurrentLimit;
  limits["pack_voltage_limit"] = bms.rawRegs[0x1F];

  JsonObject cells = root.createNestedObject("cells");
  cells["count"] = bms.cellCount ? bms.cellCount : 15;
  cells["min_v"] = isfinite(bms.minCellV) ? bms.minCellV : 0.0f;
  cells["avg_v"] = isfinite(bms.avgCellV) ? bms.avgCellV : 0.0f;
  cells["max_v"] = isfinite(bms.maxCellV) ? bms.maxCellV : 0.0f;
  cells["delta_v"] = isfinite(bms.cellDeltaV) ? bms.cellDeltaV : 0.0f;
  JsonArray cellVoltages = cells.createNestedArray("voltages_v");
  for (int i = 0; i < 32; i++)
  {
    cellVoltages.add(isfinite(bms.cellVolts[i]) ? bms.cellVolts[i] : 0.0f);
  }

  JsonArray rawRegs = diagnostics.createNestedArray("raw_regs");
  for (uint8_t i = 0; i < bms.rawCount; i++)
  {
    rawRegs.add(bms.rawRegs[i]);
  }

  JsonObject build = root.createNestedObject("build");
  build["version"] = BUILD_VERSION_STRING;
  build["source"] = BUILD_VERSION_SOURCE;
  build["stamp"] = BUILD_VERSION_STAMP;

  // Keep the original top-level fields for existing clients, and expose the
  // same telemetry under explicit device sections for newer integrations.
  JsonObject bmsSection = root.createNestedObject("bms");
  bmsSection["model"] = cfg.bmsModel;
  bmsSection["transport"] = cfg.bmsTransport;
  bmsSection["enabled"] = cfg.enableBms;
  bmsSection["online"] = bms.online;
  const BmsBleSnapshot bmsBle = getBmsBleSnapshot();
  const bool bmsBleTransport = configuredBmsBleModel() != BMS_BLE_MODEL_NONE;
  bmsSection["connected"] = bmsBleTransport ? bmsBle.connected : bms.online;
  bmsSection["ble_state"] = String(bmsBleTransport ? bmsBle.state : "not used");
  bmsSection["ble_address"] = bmsBleTransport && isValidBleAddress(cfg.bmsBleAddress) ? cfg.bmsBleAddress : "";
  bmsSection["ble_response_count"] = bmsBle.responseCount;
  bmsSection["ble_notification_count"] = bmsBle.notificationCount;
  bmsSection["ble_notification_bytes"] = bmsBle.notificationBytes;
  bmsSection["ble_frame_count"] = bmsBle.frameCount;
  bmsSection["ble_checksum_fail_count"] = bmsBle.checksumFailCount;
  bmsSection["ble_data_valid"] = bmsBle.cellsValid;
  bmsSection["ble_data_age_ms"] = bmsBle.cellsValid ? (uint32_t)(millis() - bmsBle.updateMs) : 0;
  bmsSection["ble_notify_cccd_found"] = bmsBle.notifyCccdFound;
  bmsSection["ble_notify_subscribed"] = bmsBle.notifySubscribed;
  bmsSection["ble_write_supported"] = bmsBle.writeSupported;
  bmsSection["ble_write_no_response_supported"] = bmsBle.writeNoResponseSupported;
  bmsSection["ble_request_count"] = bmsBle.requestCount;
  bmsSection["ble_last_request_command"] = bmsBle.lastRequestCommand;
  bmsSection["ble_last_request_ok"] = bmsBle.lastRequestOk;
  bmsSection["settings_valid"] = bmsBle.settingsValid;
  bmsSection["balance_trigger_mv"] = bmsBle.settingsValid ? bmsBle.balanceTriggerMillivolts : 0;
  bmsSection["balance_start_mv"] = bmsBle.settingsValid ? bmsBle.balanceStartMillivolts : 0;
  bmsSection["settings_age_ms"] = bmsBle.settingsValid ? (uint32_t)(millis() - bmsBle.settingsUpdateMs) : 0;
  bmsSection["settings_write_status"] = bmsBle.settingsWriteStatus;
  bmsSection["settings_write_command"] = bmsBle.settingsWriteCommand;
  bmsSection["device_info_valid"] = bmsBle.deviceInfoValid;
  bmsSection["device_id"] = String(bmsBle.deviceInfoValid ? bmsBle.deviceId : "");
  const bool jkBmsConfigured = strcmp(cfg.bmsModel, "jkong") == 0;
  const bool jkAlarmRecent = jkBmsConfigured && bmsBleTransport && bmsBle.connected && bmsBle.cellsValid &&
                             bmsBle.jkAlarmValid && millis() - bmsBle.updateMs < 10000UL;
  bmsSection["jk_alarm_valid"] = jkAlarmRecent;
  bmsSection["jk_alarm_frame_valid"] = jkBmsConfigured && bmsBleTransport && bmsBle.jkAlarmValid;
  bmsSection["jk_alarm_bitmap"] = jkAlarmRecent ? bmsBle.jkAlarmBitmap : 0;
  bmsSection["jk_alarm_hex"] = jkAlarmRecent ? formatHex32(bmsBle.jkAlarmBitmap) : "";
  bmsSection["jk_alarm_last_hex"] = jkBmsConfigured && bmsBleTransport && bmsBle.jkAlarmValid ? formatHex32(bmsBle.jkAlarmBitmap) : "";
  const bool jkWireResistanceRecent = jkBmsConfigured && bmsBleTransport && bmsBle.connected && bmsBle.cellsValid &&
                                      bmsBle.jkWireResistanceValid && millis() - bmsBle.updateMs < 10000UL;
  bmsSection["jk_wire_resistance_valid"] = jkWireResistanceRecent;
  bmsSection["jk_wire_resistance_bitmap"] = jkWireResistanceRecent ? bmsBle.jkWireResistanceBitmap : 0;
  bmsSection["jk_wire_resistance_hex"] = jkWireResistanceRecent ? formatHex32(bmsBle.jkWireResistanceBitmap) : "";
  const bool jkBalanceRecent = jkBmsConfigured && bmsBleTransport && bmsBle.connected && bmsBle.cellsValid &&
                               bmsBle.jkBalanceStateValid && millis() - bmsBle.updateMs < 10000UL;
  bmsSection["jk_balance_state_valid"] = jkBalanceRecent;
  bmsSection["jk_balance_action"] = jkBalanceRecent ? bmsBle.jkBalanceAction : 0;
  bmsSection["jk_balance_current_a"] = jkBalanceRecent ? (float)bmsBle.jkBalanceCurrentMa / 1000.0f : 0.0f;
  bmsSection["jk_status_byte_201"] = jkBalanceRecent ? bmsBle.jkStatusByte201 : 0;
  bmsSection["jk_balance_last_action"] = jkBmsConfigured && bmsBleTransport && bmsBle.jkBalanceStateValid ? bmsBle.jkBalanceAction : 0;
  bmsSection["jk_balance_last_current_a"] = jkBmsConfigured && bmsBleTransport && bmsBle.jkBalanceStateValid ? (float)bmsBle.jkBalanceCurrentMa / 1000.0f : 0.0f;
  bmsSection["jk_status_byte_201_last"] = jkBmsConfigured && bmsBleTransport && bmsBle.jkBalanceStateValid ? bmsBle.jkStatusByte201 : 0;
  bmsSection["jk_balancer_enabled_setting_valid"] = jkBmsConfigured && bmsBleTransport && bmsBle.settingsValid;
  bmsSection["jk_balancer_enabled_setting"] = jkBmsConfigured && bmsBleTransport && bmsBle.settingsValid && bmsBle.settingsRaw[0x1F] != 0;
  bmsSection["jk_balance_start_mv"] = jkBmsConfigured && bmsBleTransport && bmsBle.settingsValid ? bmsBle.balanceStartMillivolts : 0;
  bmsSection["jk_balance_trigger_mv"] = jkBmsConfigured && bmsBleTransport && bmsBle.settingsValid ? bmsBle.balanceTriggerMillivolts : 0;
  bmsSection["jk_status_age_ms"] = bmsBle.jkAlarmValid ? (uint32_t)(millis() - bmsBle.updateMs) : 0;
  JsonArray jkAlarms = bmsSection.createNestedArray("jk_alarms");
  static const char *const JK_ALARM_NAMES[] = {
      "Balance wire resistance alarm", "MOSFET over-temperature", "Cell count differs from configured count", nullptr,
      "Battery fully charged", "Battery pack over-voltage", "Charge over-current", "Charge short circuit",
      "Charge over-temperature", "Charge under-temperature", "Auxiliary CPU communication fault",
      "Cell under-voltage", "Battery pack under-voltage", "Discharge over-current", "Discharge short circuit",
      "Discharge over-temperature", "Charging MOSFET abnormal", "Discharging MOSFET abnormal", "GPS disconnected",
      "Password change reminder", "Discharge activation failure", "Battery over-temperature",
      "Temperature sensor anomaly", "Parallel module anomaly", "Short-circuit protection release failed",
      "Discharge over-current protection II", "Discharge over-current protection III",
      "Discharge under-temperature", "GPS remote lock", nullptr, nullptr, nullptr};
  if (jkBmsConfigured && bmsBleTransport && bmsBle.jkAlarmValid)
    for (uint8_t bit = 0; bit < sizeof(JK_ALARM_NAMES) / sizeof(JK_ALARM_NAMES[0]); ++bit)
      if (JK_ALARM_NAMES[bit] != nullptr && (bmsBle.jkAlarmBitmap & (1UL << bit)))
      {
        JsonObject alarm = jkAlarms.createNestedObject();
        alarm["bit"] = bit;
        alarm["name"] = JK_ALARM_NAMES[bit];
      }
      else if (JK_ALARM_NAMES[bit] == nullptr && (bmsBle.jkAlarmBitmap & (1UL << bit)))
      {
        JsonObject alarm = jkAlarms.createNestedObject();
        alarm["bit"] = bit;
        alarm["name"] = String("Unmapped/reserved JK alarm bit ") + String(bit);
      }
  const bool dalyBmsConfigured = strcmp(cfg.bmsModel, "daly") == 0;
  const uint32_t dalyStateAge = bmsBleTransport ? (uint32_t)(millis() - bmsBle.updateMs) : (uint32_t)(millis() - bms.lastUpdateMs);
  const uint32_t dalyBalanceAge = bmsBleTransport ? (uint32_t)(millis() - bmsBle.dalyBalanceUpdateMs) : (uint32_t)(millis() - bms.dalyBalanceUpdateMs);
  const bool dalyRecent = bmsBleTransport ? bmsBle.connected && dalyStateAge < 10000UL : bms.online && dalyStateAge < 10000UL;
  const bool dalyBalanceRecent = bmsBleTransport ? bmsBle.connected && dalyBalanceAge < 10000UL : bms.online && dalyBalanceAge < 10000UL;
  bmsSection["daly_state_valid"] = dalyBmsConfigured && dalyRecent && (bmsBleTransport ? bmsBle.dalyStateValid : bms.dalyStateValid);
  bmsSection["daly_operating_state"] = dalyBmsConfigured ? (bmsBleTransport ? bmsBle.dalyOperatingState : bms.dalyOperatingState) : 0;
  bmsSection["daly_charge_mos_on"] = dalyBmsConfigured && (bmsBleTransport ? bmsBle.dalyChargeMosOn : bms.dalyChargeMosOn);
  bmsSection["daly_discharge_mos_on"] = dalyBmsConfigured && (bmsBleTransport ? bmsBle.dalyDischargeMosOn : bms.dalyDischargeMosOn);
  bmsSection["daly_remaining_capacity_ah"] = dalyBmsConfigured ? (bmsBleTransport ? bmsBle.dalyRemainingCapacityMah : bms.dalyRemainingCapacityMah) / 1000.0f : 0.0f;
  bmsSection["daly_balance_state_valid"] = dalyBmsConfigured && dalyBalanceRecent && (bmsBleTransport ? bmsBle.dalyBalanceStateValid : bms.dalyBalanceStateValid);
  bmsSection["daly_balancing_cell"] = dalyBmsConfigured ? (bmsBleTransport ? bmsBle.dalyBalancingCell : bms.dalyBalancingCell) : 0;
  const uint8_t dalyLastCell = bmsBleTransport ? bmsBle.dalyLastBalancingCell : bms.dalyLastBalancingCell;
  const uint32_t dalyLastCellAt = bmsBleTransport ? bmsBle.dalyLastBalancingCellAtMs : bms.dalyLastBalancingCellAtMs;
  const bool dalyRecentlyBalanced = dalyBmsConfigured && dalyBalanceRecent && dalyLastCell > 0 && millis() - dalyLastCellAt < 6000UL;
  bmsSection["daly_recent_balance_valid"] = dalyRecentlyBalanced;
  bmsSection["daly_recent_balance_cell"] = dalyRecentlyBalanced ? dalyLastCell : 0;
  bmsSection["daly_recent_balance_age_ms"] = dalyRecentlyBalanced ? (uint32_t)(millis() - dalyLastCellAt) : 0;
  bmsSection["daly_balance_current_valid"] = dalyBmsConfigured && dalyBalanceRecent && (bmsBleTransport ? bmsBle.dalyBalanceCurrentValid : bms.dalyBalanceCurrentValid);
  bmsSection["daly_balance_current_ma"] = dalyBmsConfigured ? (bmsBleTransport ? bmsBle.dalyBalanceCurrentMa : bms.dalyBalanceCurrentMa) : 0;
  bmsSection["daly_balance_age_ms"] = dalyBalanceRecent ? dalyBalanceAge : 0;
  const bool dalySettingsRecent = dalyBmsConfigured && dalyRecent && (bmsBleTransport ? bmsBle.dalySettingsValid && millis() - bmsBle.dalySettingsUpdateMs < 15000UL : bms.dalySettingsValid && millis() - bms.dalySettingsUpdateMs < 15000UL);
  bmsSection["daly_settings_valid"] = dalySettingsRecent;
  bmsSection["daly_balance_start_mv"] = dalySettingsRecent ? (bmsBleTransport ? bmsBle.dalyBalanceStartMillivolts : bms.dalyBalanceStartMillivolts) : 0;
  bmsSection["daly_balance_delta_mv"] = dalySettingsRecent ? (bmsBleTransport ? bmsBle.dalyBalanceDeltaMillivolts : bms.dalyBalanceDeltaMillivolts) : 0;
  bmsSection["daly_settings_write_status"] = dalyBmsConfigured ? (bmsBleTransport ? bmsBle.dalySettingsWriteStatus : bms.dalySettingsWriteStatus) : 0;
  JsonArray supportedCommands = bmsSection.createNestedArray("supported_commands");
  if (bmsBle.deviceInfoValid)
    for (uint16_t command = 0; command < 256; ++command)
      if (jkCommandSupported(bmsBle, (uint8_t)command))
        supportedCommands.add(command);
  JsonArray settingsValues = bmsSection.createNestedArray("settings_values_raw");
  for (uint8_t command = 0; command <= 34; ++command)
    settingsValues.add(bmsBle.settingsValid ? bmsBle.settingsRaw[command] : 0);
  JsonArray settingDefinitions = bmsSection.createNestedArray("settings_definitions");
  if (bmsBle.settingsValid && bmsBle.deviceInfoValid)
    for (const JkSettingDescriptor &descriptor : JK_SETTING_DESCRIPTORS)
      if (jkCommandSupported(bmsBle, descriptor.command))
      {
        JsonObject setting = settingDefinitions.createNestedObject();
        setting["command"] = descriptor.command;
        setting["label"] = descriptor.label;
        setting["unit"] = descriptor.unit;
        setting["raw_per_unit"] = descriptor.rawPerUnit;
        setting["minimum"] = descriptor.minimum;
        setting["maximum"] = descriptor.maximum;
        setting["step"] = descriptor.step;
      }
  bmsSection["last_update_ms"] = bms.lastUpdateMs;
  bmsSection["status"] = root["status"];
  bmsSection["pack"] = root["pack"];
  bmsSection["temperatures"] = root["temperatures"];
  bmsSection["limits"] = root["limits"];
  bmsSection["cells"] = root["cells"];
  bmsSection["diagnostics"] = root["diagnostics"];

  const DalyBleSnapshot bal = getDalyBleSnapshot();
  JsonObject balancer = root.createNestedObject("balancer");
  balancer["model"] = cfg.balancerModel;
  balancer["enabled"] = bal.enabled;
  balancer["connected"] = bal.connected;
  balancer["state"] = String(safeBalancerState(bal.state));
  // The BLE task's snapshot text may be transient while the device is
  // disconnected. Only publish the validated configured address here.
  balancer["address"] = isValidBleAddress(cfg.dalyBleAddress) ? cfg.dalyBleAddress : "";
  balancer["cells_valid"] = bal.cellsValid;
  balancer["cell_count"] = bal.cellCount;
  balancer["cell_age_ms"] = bal.cellsValid ? (uint32_t)(millis() - bal.cellUpdateMs) : 0;
  JsonArray balVoltages = balancer.createNestedArray("voltages_v");
  uint16_t balMin = 0, balMax = 0;
  if (bal.cellsValid)
  {
    for (uint8_t i = 0; i < bal.cellCount; ++i)
    {
      const uint16_t mv = bal.cellMillivolts[i];
      balVoltages.add(mv / 1000.0f);
      if (mv > 0 && (balMin == 0 || mv < balMin)) balMin = mv;
      if (mv > balMax) balMax = mv;
    }
  }
  balancer["min_v"] = balMin / 1000.0f;
  balancer["max_v"] = balMax / 1000.0f;
  balancer["delta_v"] = balMax >= balMin ? (balMax - balMin) / 1000.0f : 0.0f;
  balancer["last_response_command"] = bal.lastResponseCommand;
  balancer["cell_frame_mask"] = bal.cellFrameMask;
  balancer["response_count"] = bal.responseCount;
  balancer["balance_raw_valid"] = bal.balanceRawValid;
  balancer["balance_age_ms"] = bal.balanceRawValid ? (uint32_t)(millis() - bal.balanceUpdateMs) : 0;
  balancer["settings_valid"] = bal.settingsValid;
  balancer["balance_start_mv"] = bal.balanceStartMillivolts;
  balancer["balance_delta_mv"] = bal.balanceDeltaMillivolts;
  balancer["settings_age_ms"] = bal.settingsValid ? (uint32_t)(millis() - bal.settingsUpdateMs) : 0;
  balancer["write_status"] = balancerWriteAuditState == 1 ? "pending" : balancerWriteAuditState == 2 ? "confirmed" : balancerWriteAuditState == 3 ? "mismatch" : balancerWriteAuditState == 4 ? "timeout" : "idle";
  char balRaw[24] = "";
  if (bal.balanceRawValid)
    snprintf(balRaw, sizeof(balRaw), "%02X %02X %02X %02X %02X %02X %02X %02X", bal.balanceRaw[0], bal.balanceRaw[1], bal.balanceRaw[2], bal.balanceRaw[3], bal.balanceRaw[4], bal.balanceRaw[5], bal.balanceRaw[6], bal.balanceRaw[7]);
  balancer["balance_raw_hex"] = String(balRaw);
  const uint32_t balStateAgeMs = (uint32_t)(millis() - bal.balanceStateUpdateMs);
  const bool balStateRecent = bal.connected && bal.balanceStateValid && balStateAgeMs < 10000UL;
  balancer["balance_state_valid"] = balStateRecent;
  balancer["balance_state_age_ms"] = balStateRecent ? balStateAgeMs : 0;
  balancer["balancing_cells_mask"] = balStateRecent ? bal.balancingCellsMask : 0;
  JsonArray balancingCells = balancer.createNestedArray("balancing_cells");
  if (balStateRecent)
    for (uint8_t i = 0; i < 15; ++i)
      if (bal.balancingCellsMask & (uint16_t)(1U << i)) balancingCells.add(i + 1);

  JsonObject inverter = root.createNestedObject("inverter");
  inverter["model"] = cfg.inverterModel;
  inverter["enabled"] = cfg.enableDeyeCan;
  inverter["transport"] = "can";
  inverter["connected"] = cfg.enableDeyeCan && dbg.canStarted;
  inverter["tx_count"] = cfg.enableDeyeCan ? dbg.canTxCount : 0;
  inverter["tx_fail_count"] = cfg.enableDeyeCan ? dbg.canTxFail : 0;
}

bool sendJsonValue(JsonVariantConst value)
{
  const size_t expectedLength = measureJson(value);
  String json;
  if (!json.reserve(expectedLength + 1))
  {
    server.send(503, "application/json", "{\"error\":\"JSON response allocation failed\"}");
    return false;
  }
  const size_t writtenLength = serializeJson(value, json);
  if (writtenLength != expectedLength || json.length() != expectedLength)
  {
    server.send(500, "application/json", "{\"error\":\"JSON response was incomplete\"}");
    return false;
  }
  server.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate");
  server.send(200, "application/json", json);
  return true;
}

void handleJson()
{
  DynamicJsonDocument doc(JSON_DOC_CAPACITY);
  JsonObject root = doc.to<JsonObject>();
  fillTelemetryJson(root);

  if (doc.overflowed())
  {
    server.send(500, "application/json", "{\"error\":\"JSON document capacity exceeded\"}");
    return;
  }

  sendJsonValue(doc.as<JsonVariantConst>());
}

void handleJsonPath()
{
  DynamicJsonDocument doc(JSON_DOC_CAPACITY);
  JsonObject root = doc.to<JsonObject>();
  fillTelemetryJson(root);

  if (doc.overflowed())
  {
    server.send(500, "application/json", "{\"error\":\"JSON document capacity exceeded\"}");
    return;
  }

  String path = server.uri();
  path.remove(0, 6); // /json/
  JsonVariantConst value = doc.as<JsonVariantConst>();
  while (path.length() > 0)
  {
    const int slash = path.indexOf('/');
    String part = slash < 0 ? path : path.substring(0, slash);
    if (part.length() == 0)
    {
      server.send(400, "application/json", "{\"error\":\"Empty path segment\"}");
      return;
    }
    if (value.is<JsonArrayConst>())
    {
      char *end = nullptr;
      const unsigned long index = strtoul(part.c_str(), &end, 10);
      if (!end || *end != '\0' || end == part.c_str())
      {
        server.send(400, "application/json", "{\"error\":\"Array path segment must be an index\"}");
        return;
      }
      value = value[index];
    }
    else if (value.is<JsonObjectConst>())
      value = value[part.c_str()];
    else
    {
      server.send(404, "application/json", "{\"error\":\"Path not found\"}");
      return;
    }
    if (value.isNull())
    {
      server.send(404, "application/json", "{\"error\":\"Path not found\"}");
      return;
    }
    if (slash < 0) break;
    path = path.substring(slash + 1);
  }

  sendJsonValue(value);
}

void setup()
{
  Serial.begin(115200);
  delay(200);
  setDefaultConfig();
  loadConfig();
  sanitizeConfig();
  debugPrintf("[CFG] loaded=%d ssid='%s'", configLoaded ? 1 : 0, cfg.wifiSsid);
  debugPrintf("[BOOT] starting");
  if (cfg.enableBms)
  {
    debugPrintf("[BOOT] BMS RX=%u TX=%u DE=%u", cfg.bmsRxPin, cfg.bmsTxPin, cfg.bmsDePin);
    BMS_SERIAL.begin(configuredBmsBaudRate(), SERIAL_8N1, cfg.bmsRxPin, cfg.bmsTxPin);
  }
  if (cfg.enableDalyBalancerBt || configuredBmsBleModel() != BMS_BLE_MODEL_NONE)
    initDalyBleScan();
  configureBleMonitors();
  if (cfg.enableBms)
  {
    pinMode(cfg.bmsDePin, OUTPUT);
    digitalWrite(cfg.bmsDePin, LOW);
  }

  if (cfg.enableDeyeCan)
  {
    twai_general_config_t g_config = TWAI_GENERAL_CONFIG_DEFAULT((gpio_num_t)cfg.canTxPin, (gpio_num_t)cfg.canRxPin, TWAI_MODE_NORMAL);
    twai_timing_config_t t_config = TWAI_TIMING_CONFIG_500KBITS();
    twai_filter_config_t f_config = TWAI_FILTER_CONFIG_ACCEPT_ALL();
    dbg.canInitResult = twai_driver_install(&g_config, &t_config, &f_config);
    dbg.canDriverInstalled = (dbg.canInitResult == ESP_OK);
    debugPrintf("[CAN] driver install: %d", (int)dbg.canInitResult);
    if (dbg.canDriverInstalled)
    {
      dbg.canStartResult = twai_start();
      dbg.canStarted = (dbg.canStartResult == ESP_OK);
      debugPrintf("[CAN] start: %d", (int)dbg.canStartResult);
      refreshCanStatus();
    }
  }
  else
  {
    debugPrintf("[CAN] disabled in config");
  }

  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  // Keep the local setup access point available while attempting to join
  // the configured Wi-Fi network. This is especially useful on compact C3
  // boards where USB serial diagnostics may not be connected.
  startPortal();
  if (cfg.wifiSsid[0] != '\0')
  {
    if (cfg.wifiHidden)
    {
      WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
    }
    else
    {
      WiFi.setScanMethod(WIFI_FAST_SCAN);
    }
    WiFi.begin(cfg.wifiSsid, cfg.wifiPassword);
    debugPrintf("[WIFI] connecting to SSID='%s' hidden=%d", cfg.wifiSsid, cfg.wifiHidden ? 1 : 0);
    unsigned long wifiStart = millis();
    while (millis() - wifiStart < WIFI_CONNECT_TIMEOUT_MS && WiFi.status() != WL_CONNECTED)
    {
      delay(250);
      server.handleClient();
    }
    if (WiFi.status() != WL_CONNECTED)
    {
      debugPrintf("[WIFI] connect timeout, enabling AP fallback");
    }
  }
  else
  {
    debugPrintf("[WIFI] no saved SSID, starting AP");
  }

  server.on("/", []() {
    if (dashboardMayBePublic() || requireRequestAuthorization())
      handleRoot();
  });
  onAuthenticated("/bms", handleBms);
  onAuthenticated("/setup", handleSetup);
  onAuthenticated("/save", HTTP_POST, handleSave);
  onAuthenticated("/daly/scan", HTTP_POST, handleDalyBleScanStart);
  onAuthenticated("/daly/scan-status", handleDalyBleScanStatus);
  onAuthenticated("/daly/select", HTTP_POST, handleDalyBleSelect);
  onAuthenticated("/bms/ble/select", HTTP_POST, handleBmsBleSelect);
  onAuthenticated("/bms/control", HTTP_POST, handleBmsControl);
  onAuthenticated("/bms/settings", HTTP_POST, handleJkBalancerSettings);
  onAuthenticated("/bms/daly-settings", HTTP_POST, handleDalyBmsSettings);
  onAuthenticated("/daly/data", handleDalyBleData);
  onAuthenticated("/daly/settings", HTTP_POST, handleDalyBalancerSettings);
  onAuthenticated("/balancer", handleBalancer);
  onAuthenticated("/inverter", handleInverter);
  onAuthenticated("/reboot", HTTP_POST, handleReboot);
  onAuthenticated("/reset", HTTP_POST, handleReset);
  server.on("/update", HTTP_POST,
            []() {
              if (requireRequestAuthorization())
                handleFirmwareUpdate();
            },
            []() {
              const HTTPUpload &upload = server.upload();
              if (requestIsAuthorized())
                handleFirmwareUpdateUpload();
              else if (upload.status == UPLOAD_FILE_START)
                Update.abort();
            });
  onAuthenticated("/logs", handleLogs);
  onAuthenticated("/log", handleLog);
  onAuthenticated("/log-stream", handleLogStream);
  server.on("/json", []() {
    if (dashboardMayBePublic() || requireRequestAuthorization())
      handleJson();
  });
  server.onNotFound([]() {
    const bool isJsonPath = server.uri().startsWith("/json/");
    if ((isJsonPath && dashboardMayBePublic()) || requireRequestAuthorization())
    {
      if (isJsonPath)
        handleJsonPath();
      else
        handleNotFound();
    }
  });
  server.begin();
  debugPrintf("[HTTP] server started");
}

void loop()
{
  static unsigned long lastPoll = 0;
  static unsigned long lastLog = 0;
  static unsigned long lastWifiLog = 0;
  static unsigned long lastCanTelemetry = 0;
  static uint8_t scanId = cfg.preferredBmsId;

  if (rebootPending && millis() >= rebootAtMs)
  {
    ESP.restart();
  }

  if (portalActive)
  {
    dnsServer.processNextRequest();
  }

  if (cfg.enableBms && strcmp(cfg.bmsModel, "vision_modbus") != 0 && strcmp(cfg.bmsTransport, "bluetooth") == 0)
    updateBmsFromBleSnapshot();
  else if (!cfg.enableBms)
    bms.online = false;

  if (cfg.enableBms && millis() - lastPoll >= 3000)
  {
    if (strcmp(cfg.bmsModel, "vision_modbus") == 0)
    {
      bool ok = requestBmsData(bms.online ? bms.activeSlaveId : scanId);
      if (!ok && !bms.online)
      {
        scanId++;
        if (scanId > cfg.bmsIdMax)
        {
          scanId = cfg.bmsIdMin;
        }
      }
    }
    else if (strcmp(cfg.bmsTransport, "wired") == 0 && strcmp(cfg.bmsModel, "jkong") == 0)
    {
      requestJkongWiredBms();
    }
    else if (strcmp(cfg.bmsTransport, "wired") == 0 && strcmp(cfg.bmsModel, "daly") == 0)
    {
      requestDalyWiredBms();
    }
    lastPoll = millis();
  }

  if (millis() - lastLog >= 3000)
  {
    lastLog = millis();
    refreshCanStatus();
    if (cfg.enableBms && cfg.enableDeyeCan)
      debugPrintf("[STAT] bms=%s active=%u tried=%u err=%d polls=%lu ok=%lu fail=%lu last_fail=%s can=%s tx=%lu/%lu",
                  bms.online ? "ONLINE" : "OFFLINE", bms.activeSlaveId, bms.lastTriedSlaveId, bms.errorCount,
                  dbg.pollCount, dbg.successCount, dbg.failCount, failReasonText(dbg.lastFailReason).c_str(),
                  dbg.canStarted ? "started" : "init-failed", dbg.canTxCount, dbg.canTxFail);
    else if (cfg.enableBms)
      debugPrintf("[STAT] bms=%s active=%u tried=%u err=%d polls=%lu ok=%lu fail=%lu last_fail=%s",
                  bms.online ? "ONLINE" : "OFFLINE", bms.activeSlaveId, bms.lastTriedSlaveId, bms.errorCount,
                  dbg.pollCount, dbg.successCount, dbg.failCount, failReasonText(dbg.lastFailReason).c_str());
    else if (cfg.enableDeyeCan)
      debugPrintf("[STAT] inverter CAN=%s tx=%lu fail=%lu", dbg.canStarted ? "started" : "init-failed", dbg.canTxCount, dbg.canTxFail);
  }

  if (millis() - lastWifiLog >= 5000)
  {
    lastWifiLog = millis();
    debugPrintf("[WIFI] mode=%d sta=%d ap=%d ap_ip=%s clients=%u",
                (int)WiFi.getMode(), (int)WiFi.status(), portalActive ? 1 : 0,
                WiFi.softAPIP().toString().c_str(), WiFi.softAPgetStationNum());
    if (configuredBmsBleModel() != BMS_BLE_MODEL_NONE)
    {
      const BmsBleSnapshot snapshot = getBmsBleSnapshot();
      debugPrintf("[BMS] BLE state=%s link=%d cccd=%d notify=%d write=%d/%d req=%lu last=0x%02X/%d notifications=%lu bytes=%lu frames=%lu crc_fail=%lu",
                  snapshot.state, snapshot.connected ? 1 : 0, snapshot.notifyCccdFound ? 1 : 0,
                  snapshot.notifySubscribed ? 1 : 0, snapshot.writeSupported ? 1 : 0,
                  snapshot.writeNoResponseSupported ? 1 : 0, (unsigned long)snapshot.requestCount,
                  snapshot.lastRequestCommand, snapshot.lastRequestOk ? 1 : 0,
                  (unsigned long)snapshot.notificationCount, (unsigned long)snapshot.notificationBytes,
                  (unsigned long)snapshot.frameCount, (unsigned long)snapshot.checksumFailCount);
    }
  }

  if (cfg.enableBms && cfg.enableDeyeCan && bms.online && millis() - lastCanTelemetry >= 1000)
  {
    sendDeyeCanTelemetry();
    lastCanTelemetry = millis();
  }

  maintainLogStreamClients();
  server.handleClient();
  delay(1);
}
