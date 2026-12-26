#include "AotClockActivity.h"

#include <Bitmap.h>
#include <HalClock.h>
#include <HalDisplay.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <I18n.h>

#include <cstdio>
#include <utility>

#include "CrossPointSettings.h"
#include "activities/reader/ReadingStatsUtils.h"
#include "fontIds.h"

namespace {
constexpr uint32_t standbyLimitMs = 60u * 60u * 1000u;
constexpr uint32_t pollPeriodMs = 10000u;
constexpr uint16_t minimumBattery = 25;

// Compact original 5x7 numeral glyphs; scale to the portrait surface.
constexpr uint8_t digits[10][7] = {
    {14, 17, 17, 17, 17, 17, 14}, {4, 12, 4, 4, 4, 4, 14},
    {14, 17, 1, 2, 4, 8, 31},     {30, 1, 1, 14, 1, 1, 30},
    {2, 6, 10, 18, 31, 2, 2},    {31, 16, 16, 30, 1, 1, 30},
    {14, 16, 16, 30, 17, 17, 14}, {31, 1, 2, 4, 8, 8, 8},
    {14, 17, 17, 14, 17, 17, 14}, {14, 17, 17, 15, 1, 1, 14}};
constexpr const char* weekdays[] = {"T2", "T3", "T4", "T5", "T6", "T7", "CN"};

uint32_t currentMinuteKey() {
  ReadingStatsDateTime now;
  if (!getCurrentLocalReadingStatsDateTime(now)) return UINT32_MAX;
  return readingStatsDayIndex(now.date) * 1440u + now.hour * 60u + now.minute;
}

void drawDigit(GfxRenderer& r, char c, int x, int y, int scale) {
  if (c == ':') {
    r.fillRect(x + scale, y + 2 * scale, scale, scale);
    r.fillRect(x + scale, y + 5 * scale, scale, scale);
  } else if (c >= '0' && c <= '9') {
    for (int row = 0; row < 7; ++row) {
      for (int col = 0; col < 5; ++col) {
        if (digits[c - '0'][row] & (16 >> col)) {
          r.fillRect(x + col * scale, y + row * scale, scale, scale);
        }
      }
    }
  } else {
    r.fillRect(x, y + 3 * scale, 5 * scale, scale);
  }
}

void textAt(GfxRenderer& r, int font, const char* text, int x, int centerY,
            bool rightAligned = false, bool centered = false, bool black = true) {
  const auto box = r.getTextVerticalBounds(font, text);
  const int w = r.getTextWidth(font, text);
  if (rightAligned) x -= w;
  if (centered) x -= w / 2;
  r.drawText(font, x, centerY - (box.top + box.bottom) / 2, text, black);
}

void drawClockAndCalendar(GfxRenderer& r, const ReadingStatsDateTime& now, bool valid) {
  const int w = r.getScreenWidth();
  const int h = r.getScreenHeight();
  const int margin = w * 4 / 100;
  const int scale = w / 66;
  char clock[8] = "--:--";
  char date[16] = "--/--/----";
  if (valid) {
    snprintf(clock, sizeof(clock), "%02u:%02u", unsigned(now.hour), unsigned(now.minute));
    snprintf(date, sizeof(date), "%02u/%02u/%04u", unsigned(now.date.day), unsigned(now.date.month),
             unsigned(now.date.year));
  }
  int x = margin;
  const int clockY = h * 61 / 100;
  for (const char* ch = clock; *ch; ++ch) {
    drawDigit(r, *ch, x, clockY, scale);
    x += (*ch == ':' ? 3 : 6) * scale;
  }
  if (valid) {
    textAt(r, UI_12_FONT_ID, weekdays[readingStatsDayOfWeekIndex(now.date)], w - margin, h * 62 / 100, true);
  }
  textAt(r, UI_12_FONT_ID, date, w - margin, h * 66 / 100, true);
  r.fillRect(margin, h * 70 / 100, w - 2 * margin, 2);
  if (!valid) return;

  char month[12];
  snprintf(month, sizeof(month), "%02u / %04u", unsigned(now.date.month), unsigned(now.date.year));
  textAt(r, UI_10_FONT_ID, month, margin, h * 73 / 100);
  const int span = w - 2 * margin;
  const int first = readingStatsDayOfWeekIndex({now.date.year, now.date.month, 1});
  const int count = daysInMonth(now.date.year, now.date.month);
  const int rows = (first + count + 6) / 7;
  const int rowHeight = (h * 21 / 100) / rows;
  for (int col = 0; col < 7; ++col) {
    const int cx = margin + ((2 * col + 1) * span) / 14;
    textAt(r, UI_10_FONT_ID, weekdays[col], cx, h * 76 / 100, false, true);
  }
  for (int day = 1; day <= count; ++day) {
    const int i = first + day - 1;
    const int cx = margin + ((2 * (i % 7) + 1) * span) / 14;
    const int cy = h * 79 / 100 + (i / 7) * rowHeight;
    char number[4];
    snprintf(number, sizeof(number), "%d", day);
    const bool today = day == now.date.day;
    if (today) r.fillRect(cx - 16, cy - 13, 32, 26);
    textAt(r, UI_10_FONT_ID, number, cx, cy, false, true, !today);
  }
}
}  // namespace

namespace aotclock {
bool enabled() {
  return gpio.deviceIsX3() && halClock.isAvailable() &&
         SETTINGS.sleepScreen == CrossPointSettings::SLEEP_SCREEN_MODE::CUSTOM &&
         Storage.exists(backdropPath);
}

bool renderFrame(GfxRenderer& r, bool turnOffScreen) {
  r.setOrientation(GfxRenderer::Portrait);
  display.setInverted(false);
  const int width = r.getScreenWidth();
  const int height = r.getScreenHeight();
  FsFile file;
  if (!Storage.openFileForRead("AOT", backdropPath, file)) {
    LOG_ERR("AOT", "Cannot open clock backdrop");
    return false;
  }
  Bitmap bitmap(file);
  if (bitmap.parseHeaders() != BmpReaderError::Ok || !bitmap.is1Bit() ||
      bitmap.getWidth() != width || bitmap.getHeight() != height) {
    LOG_ERR("AOT", "Backdrop must be an exact-size 1-bit BMP");
    file.close();
    return false;
  }
  r.setRenderMode(GfxRenderer::BW);
  r.clearScreen();
  const bool success = r.drawBitmap(bitmap, 0, 0, width, height);
  file.close();
  if (!success) {
    LOG_ERR("AOT", "Could not render clock backdrop");
    return false;
  }
  ReadingStatsDateTime now;
  const bool valid = getCurrentLocalReadingStatsDateTime(now);
  drawClockAndCalendar(r, now, valid);
  r.displayBuffer(HalDisplay::HALF_REFRESH, turnOffScreen);
  return true;
}
}  // namespace aotclock

AotClockActivity::AotClockActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string bookPath)
    : Activity(aotclock::activityName, renderer, mappedInput), returnBookPath(std::move(bookPath)) {}

void AotClockActivity::onEnter() {
  Activity::onEnter();
  previousOrientation = renderer.getOrientation();
  renderer.setOrientation(GfxRenderer::Portrait);
  startedAt = millis();
  lastPoll = startedAt;
  batteryOkay = powerManager.getBatteryPercentage() >= minimumBattery;
  minuteKey = currentMinuteKey();
  requestUpdate();
}

void AotClockActivity::onExit() {
  renderer.setOrientation(previousOrientation);
  display.setInverted(SETTINGS.screenInverted != 0);
  Activity::onExit();
}

bool AotClockActivity::preventAutoSleep() {
  return batteryOkay && millis() - startedAt < standbyLimitMs;
}

void AotClockActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (returnBookPath.empty()) activityManager.goHome();
    else activityManager.goToReader(returnBookPath);
    return;
  }
  if (millis() - lastPoll < pollPeriodMs) return;
  lastPoll = millis();
  RenderLock lock(RenderLock::Mode::Try);
  if (!lock.ownsLock()) {
    lastPoll -= pollPeriodMs;
    return;
  }
  batteryOkay = powerManager.getBatteryPercentage() >= minimumBattery;
  const uint32_t key = currentMinuteKey();
  const bool changed = key != minuteKey;
  minuteKey = key;
  lock.unlock();
  if (changed) requestUpdate();
}

void AotClockActivity::render(RenderLock&&) {
  if (!aotclock::renderFrame(renderer, false)) {
    renderer.clearScreen();
    renderer.drawCenteredText(UI_12_FONT_ID, renderer.getScreenHeight() / 2, tr(STR_FAILED_LOWER));
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
  }
}
