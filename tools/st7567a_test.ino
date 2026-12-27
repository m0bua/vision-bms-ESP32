// Простий тест 128x64 ST7567A (4-wire SPI), ESP32 DevKit / Arduino framework.
// Усі використані контакти знаходяться на правому боці плати ESP32.

#include <Arduino.h>
#include <SPI.h>

// ESP32 DevKit V1: назви на платі та GPIO.
static constexpr int LCD_SCL = 18;  // D18 / SCL / SPI clock
static constexpr int LCD_SDA = 23;  // D23 / SDA / SPI MOSI
static constexpr int LCD_CS  = 21;  // D21 / CS
static constexpr int LCD_DC  = 19;  // D19 / DC / A0
static constexpr int LCD_RST = 4;   // D4  / RST

static SPIClass lcdSpi(VSPI);

static void lcdCommand(uint8_t value) {
  digitalWrite(LCD_DC, LOW);
  digitalWrite(LCD_CS, LOW);
  lcdSpi.transfer(value);
  digitalWrite(LCD_CS, HIGH);
}

static void lcdData(const uint8_t *data, size_t length) {
  digitalWrite(LCD_DC, HIGH);
  digitalWrite(LCD_CS, LOW);
  while (length--) lcdSpi.transfer(*data++);
  digitalWrite(LCD_CS, HIGH);
}

static void lcdReset() {
  digitalWrite(LCD_RST, LOW);
  delay(20);
  digitalWrite(LCD_RST, HIGH);
  delay(20);
}

static void lcdInit() {
  lcdReset();

  // Базова 4-wire SPI ініціалізація ST7567A, 1/65 duty, 1/9 bias.
  lcdCommand(0xE2);       // software reset
  delay(5);
  lcdCommand(0xA2);       // LCD bias 1/9
  lcdCommand(0xA0);       // ADC normal
  lcdCommand(0xC8);       // common output reverse (часто правильна орієнтація)
  lcdCommand(0x2F);       // booster, regulator, follower ON
  lcdCommand(0x25);       // resistor ratio; за потреби спробуйте 0x24..0x27
  lcdCommand(0x81);       // electronic volume
  lcdCommand(0x18);       // contrast; змінюється в межах 0x00..0x3F
  lcdCommand(0x40);       // display start line 0
  lcdCommand(0xAF);       // display ON
}

static void lcdClear(bool on) {
  const uint8_t byte = on ? 0xFF : 0x00;
  for (uint8_t page = 0; page < 8; ++page) {
    lcdCommand(0xB0 | page);
    lcdCommand(0x10);     // column high nibble
    lcdCommand(0x00);     // column low nibble
    for (uint8_t col = 0; col < 128; ++col) lcdData(&byte, 1);
  }
}

static void lcdPattern() {
  // Шахівниця + рамка: добре видно, чи працюють усі сторінки/колонки.
  for (uint8_t page = 0; page < 8; ++page) {
    lcdCommand(0xB0 | page);
    lcdCommand(0x10);
    lcdCommand(0x00);
    for (uint8_t col = 0; col < 128; ++col) {
      uint8_t value = 0;
      if (page == 0 || page == 7 || col == 0 || col == 127) value = 0xFF;
      else if (((col / 8) + page) & 1) value = 0xAA;
      lcdData(&value, 1);
    }
  }
}

void setup() {
  pinMode(LCD_CS, OUTPUT);
  pinMode(LCD_DC, OUTPUT);
  pinMode(LCD_RST, OUTPUT);
  digitalWrite(LCD_CS, HIGH);
  digitalWrite(LCD_DC, LOW);
  digitalWrite(LCD_RST, HIGH);

  // MOSI = SDA, SCK = SCL; MISO не використовується.
  lcdSpi.begin(LCD_SCL, -1, LCD_SDA, LCD_CS);
  lcdSpi.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  lcdInit();
  lcdClear(false);
  lcdPattern();
  lcdSpi.endTransaction();
}

void loop() {
  // Якщо дисплей працює, кожні 2 секунди інвертуємо зображення.
  static bool inverted = false;
  delay(2000);
  lcdSpi.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  lcdCommand(inverted ? 0xA6 : 0xA7); // normal / inverse display
  inverted = !inverted;
  lcdSpi.endTransaction();
}
