#pragma once

#include <cstdint>
#include <string>

#include "activities/Activity.h"

namespace aotclock {
inline constexpr const char* backdropPath = "/aot-clock.bmp";
inline constexpr const char* activityName = "AotClock";

// The deliberately named SD-card asset opts into this feature on X3 only.
bool enabled();
bool renderFrame(GfxRenderer& renderer, bool turnOffScreen);
}  // namespace aotclock

class AotClockActivity final : public Activity {
 public:
  AotClockActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string returnBookPath);
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override;

 private:
  std::string returnBookPath;
  GfxRenderer::Orientation previousOrientation = GfxRenderer::Portrait;
  uint32_t startedAt = 0;
  uint32_t lastPoll = 0;
  uint32_t minuteKey = UINT32_MAX;
  bool batteryOkay = false;
};
