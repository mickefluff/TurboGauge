#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>

#define TFT_CS   6
#define TFT_DC   7
#define TFT_RST  8
#define BUTTON_PIN 4

Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);
GFXcanvas16 canvas(240, 240);

const int ADC_PIN = 3;
const float ADC_REF = 3.3f;
const int ADC_MAX = 4095;
const float SENSOR_VMIN = 0.5f;
const float SENSOR_VMAX = 4.5f;
const float PRESSURE_MIN_BAR = -2.0f;
const float PRESSURE_MAX_BAR = 2.0f;
const float DIVIDER_K = 0.729f;

float filteredBar = 0.0f;
const float alpha = 0.15f;

const int cx = 120;
const int cy = 120;
const int radiusOuter = 115;
const int radiusInner = 85;
const int needleRadius = 8;
const int centerDotRadius = 8;

const float START_ANGLE = 135.0f;
const float END_ANGLE = 405.0f;

float lastBarValue = 999;
float lastNeedleX = cx, lastNeedleY = cy;

uint16_t needleColor;
uint16_t tickColor;
uint16_t centerDotColor;
uint16_t counterColor;

// Store theme colors as 24-bit RGB values (0xRRGGBB). Convert to 16-bit RGB565
// at runtime using the display's color helper to avoid narrowing conversion
// errors at compile time.
struct Theme {
  uint32_t needle;   // 0xRRGGBB
  uint32_t tick;     // 0xRRGGBB
  uint32_t centerDot;// 0xRRGGBB
  uint32_t counter;  // 0xRRGGBB
};

Theme themes[] = {
  {0x64C8FF, 0x00FF00, 0x00FF00, 0x64C8FF},
  {0xFF6464, 0xFFFF00, 0x00FF00, 0xFF6464},
  {0xFFFFFF, 0x00C8C8, 0x00FF00, 0xFFFFFF}
};
int currentTheme = 0;

void doResetPulse() {
  pinMode(TFT_RST, OUTPUT);
  digitalWrite(TFT_RST, LOW);
  delay(50);
  digitalWrite(TFT_RST, HIGH);
  delay(50);
}

// Helper: convert 24-bit RGB (0xRRGGBB) to 16-bit RGB565 using the tft helper.
// Must be called after tft.begin().
uint16_t rgb24_to_565(uint32_t rgb24) {
  uint8_t r = (rgb24 >> 16) & 0xFF;
  uint8_t g = (rgb24 >> 8) & 0xFF;
  uint8_t b = rgb24 & 0xFF;
  return tft.color565(r, g, b);
}

float readSensorVoltage() {
  int raw = analogRead(ADC_PIN);
  float v_adc = (raw / (float)ADC_MAX) * ADC_REF;
  return v_adc / DIVIDER_K;
}

float voltageToBar(float v) {
  float bar = (v - SENSOR_VMIN) / (SENSOR_VMAX - SENSOR_VMIN) *
              (PRESSURE_MAX_BAR - PRESSURE_MIN_BAR) + PRESSURE_MIN_BAR;
  return constrain(bar, PRESSURE_MIN_BAR, PRESSURE_MAX_BAR);
}

float barToAngle(float bar) {
  return START_ANGLE + ((bar - PRESSURE_MIN_BAR) /
                        (PRESSURE_MAX_BAR - PRESSURE_MIN_BAR)) * (END_ANGLE - START_ANGLE);
}

void drawDialCanvas() {
  canvas.fillScreen(tft.color565(0,0,0));
  uint16_t yellow = tft.color565(220, 220, 0);
  uint16_t red    = tft.color565(220, 0, 0);

  float vacuumLabels[] = {-2.0, -1.5, -1.0, -0.5, 0.0};
  const char* vacuumText[] = {".8", ".6", ".4", ".2", ".0"};

  float boostLabels[] = {0.0, 1.0, 2.0};
  const char* boostText[] = {"0.0", "1.0", "2.0"};

  for (int i = 0; i <= 20; i++) {
    float value = PRESSURE_MIN_BAR + i * 0.2f;
    float angle = barToAngle(value);
    float rad = angle * PI / 180.0f;

    int x1 = cx + (int)(radiusInner * cos(rad));
    int y1 = cy + (int)(radiusInner * sin(rad));
    int x2 = cx + (int)((radiusOuter - 5) * cos(rad));
    int y2 = cy + (int)((radiusOuter - 5) * sin(rad));

    uint16_t color = tickColor;
    if (value > 1.5f) color = red;
    else if (value > 0.5f) color = yellow;

    canvas.drawLine(x1, y1, x2, y2, color);
  }

  for (int i = 0; i < 5; i++) {
    float angle = barToAngle(vacuumLabels[i]);
    float rad = angle * PI / 180.0f;
    int lx = cx + (int)((radiusInner - 22) * cos(rad));
    int ly = cy + (int)((radiusInner - 22) * sin(rad));

    int16_t x1_txt, y1_txt;
    uint16_t w, h;
    canvas.setTextSize(2);
    canvas.getTextBounds(vacuumText[i], lx, ly, &x1_txt, &y1_txt, &w, &h);
    canvas.setTextColor(tickColor, tft.color565(0,0,0));
    canvas.setCursor(lx - w / 2, ly - h / 2);
    canvas.print(vacuumText[i]);
  }

  for (int i = 0; i < 3; i++) {
    float angle = barToAngle(boostLabels[i]);
    float rad = angle * PI / 180.0f;
    int lx = cx + (int)((radiusInner - 22) * cos(rad));
    int ly = cy + (int)((radiusInner - 22) * sin(rad));

    int16_t x1_txt, y1_txt;
    uint16_t w, h;
    canvas.setTextSize(2);
    canvas.getTextBounds(boostText[i], lx, ly, &x1_txt, &y1_txt, &w, &h);
    canvas.setTextColor(tickColor, tft.color565(0,0,0));
    canvas.setCursor(lx - w / 2, ly - h / 2);
    canvas.print(boostText[i]);
  }
}

void drawNeedleDot(float bar) {
  int oldX = lastNeedleX;
  int oldY = lastNeedleY;
  for (int x = -needleRadius - 1; x <= needleRadius + 1; x++) {
    for (int y = -needleRadius - 1; y <= needleRadius + 1; y++) {
      int px = oldX + x;
      int py = oldY + y;
      if (px >= 0 && px < 240 && py >= 0 && py < 240) {
        uint16_t bg = canvas.getPixel(px, py);
        tft.drawPixel(px, py, bg);
      }
    }
  }

  float angle = barToAngle(bar);
  float rad = angle * PI / 180.0f;
  int dx = cx + (int)(radiusOuter * 0.75 * cos(rad));
  int dy = cy + (int)(radiusOuter * 0.75 * sin(rad));

  tft.fillCircle(dx, dy, needleRadius, needleColor);
  tft.fillCircle(cx, cy, centerDotRadius, centerDotColor);

  lastNeedleX = dx;
  lastNeedleY = dy;
}

void drawNumeric(float bar) {
  if (fabs(bar - lastBarValue) >= 0.05f) {
    // Use a larger text size for the numeric counter and clear a bigger area
    // to avoid clipping. Text size 3 on Adafruit_GFX is roughly 3x pixel scale.
    tft.setTextSize(3);
    tft.setTextColor(counterColor, tft.color565(0,0,0));

    char buf[16];
    if (bar > 0.05f) sprintf(buf, "+%.1f", bar);
    else if (bar < -0.05f) sprintf(buf, "%.1f", bar);
    else sprintf(buf, " 0.0");

    // Measure text bounds at current size so we can center it at (cx, cy+...)
    int16_t x1, y1;
    uint16_t w, h;
    tft.getTextBounds(buf, 0, 0, &x1, &y1, &w, &h);

    int rectW = w + 12; // padding left/right
    int rectH = h + 8;  // padding top/bottom
    int rectX = cx - rectW / 2;
    int rectY = cy + 66; // keep same vertical baseline roughly

    tft.fillRect(rectX, rectY, rectW, rectH, tft.color565(0,0,0));

    // Position cursor so the text is centered inside the rectangle
    int cursorX = cx - w / 2;
    int cursorY = rectY + (rectH - h) / 2;
    tft.setCursor(cursorX, cursorY);

    tft.print(buf);
    lastBarValue = bar;
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  delay(100);
  SPI.begin(10, -1, 9, 6);
  doResetPulse();

  tft.begin();
  tft.setRotation(0);
  tft.setTextWrap(false);

  // Convert theme color definitions (24-bit) to display RGB565 values
  needleColor = rgb24_to_565(themes[currentTheme].needle);
  tickColor = rgb24_to_565(themes[currentTheme].tick);
  centerDotColor = rgb24_to_565(themes[currentTheme].centerDot);
  counterColor = rgb24_to_565(themes[currentTheme].counter);

  drawDialCanvas();
  filteredBar = voltageToBar(readSensorVoltage());
  tft.drawRGBBitmap(0, 0, (uint16_t*)canvas.getBuffer(), 240, 240);
  drawNeedleDot(filteredBar);
  drawNumeric(filteredBar);
}

void loop() {
  static bool lastButtonState = HIGH;
  bool buttonState = digitalRead(BUTTON_PIN);

  if (lastButtonState == HIGH && buttonState == LOW) {
    currentTheme++;
    if (currentTheme >= sizeof(themes)/sizeof(themes[0])) currentTheme = 0;
    needleColor = rgb24_to_565(themes[currentTheme].needle);
    tickColor = rgb24_to_565(themes[currentTheme].tick);
    centerDotColor = rgb24_to_565(themes[currentTheme].centerDot);
    counterColor = rgb24_to_565(themes[currentTheme].counter);
    drawDialCanvas();
  }
  lastButtonState = buttonState;

  float v_sensor = readSensorVoltage();
  float bar = voltageToBar(v_sensor);
  filteredBar += alpha * (bar - filteredBar);

  drawNeedleDot(filteredBar);
  drawNumeric(filteredBar);

  delay(30);
}
