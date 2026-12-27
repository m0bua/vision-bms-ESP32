#include <Arduino.h>
#include <U8g2lib.h>

// GM12864-01A / ST7567A у 4-wire SPI mode.
// Якщо дроти підключені до інших GPIO, змініть тільки ці п'ять чисел.
constexpr uint8_t LCD_SCL = 18;
constexpr uint8_t LCD_SDA = 23;
constexpr uint8_t LCD_CS = 19;
constexpr uint8_t LCD_DC = 16;
constexpr uint8_t LCD_RST = 17;

U8G2_ST7567_PI_132X64_F_4W_SW_SPI lcd(
    U8G2_R0,
    LCD_SCL,
    LCD_SDA,
    LCD_CS,
    LCD_DC,
    LCD_RST);

void drawScreen()
{
  lcd.clearBuffer();

  // Atomux logo: nucleus and three electron orbits.
  const int cx = 25;
  const int cy = 30;
  lcd.drawCircle(cx, cy, 4, U8G2_DRAW_ALL);
  lcd.drawEllipse(cx, cy, 21, 8, U8G2_DRAW_ALL);
  lcd.drawEllipse(cx, cy, 8, 21, U8G2_DRAW_ALL);
  lcd.drawLine(cx - 17, cy - 13, cx + 17, cy + 13);
  lcd.drawDisc(cx + 18, cy + 7, 2, U8G2_DRAW_ALL);
  lcd.drawDisc(cx - 7, cy - 20, 2, U8G2_DRAW_ALL);

  lcd.setFont(u8g2_font_10x20_tf);
  lcd.drawStr(52, 36, "Atomux");
  lcd.setFont(u8g2_font_6x10_tf);
  lcd.drawStr(53, 51, "ESP32 DISPLAY");
  lcd.drawStr(37, 63, "ST7567A 128x64");
  lcd.sendBuffer();
}

void setup()
{
  Serial.begin(115200);
  delay(100);
  lcd.begin();
  // Для GM12864-01A великі значення роблять весь фон чорним.
  lcd.setContrast(25);
  drawScreen();
  Serial.println("ST7920 LCD initialized");
}

void loop()
{
  delay(1000);
}
