# X3 clock/calendar standby — test build

Personal CrossInk fork, based on release commit 2cdd6117568c8877c3180d5fac8d5b20e55d1ac7.

This feature is opt-in and only for the X3 profile with working RTC. It is not a change to power-latch hardware, bootloader, partitions, or OTA logic.

1. Use the exact X3-specific compatible app firmware from a successful CI build; preserve a backup and recovery route. **Do not flash an unverified build or a locked device without a verified recovery method.**
2. Put an exact-screen-size 1-bit uncompressed BMP at `/aot-clock.bmp` on your SD card (the application renders the numbers itself); keep artwork local to the SD card.
3. Set the display sleep mode to Custom, sync the X3 RTC, set the local clock offset, and turn off Quick Resume on Timeout if you want timeout sleep to enter the clock.
4. From Home or a reader, the normal sleep action displays an active standby. The time is polled every ten seconds and rendered only when the minute changes. Back/Confirm returns to Home or the book. Power again enters the original deep sleep.
5. Standby auto-ends after one hour or below 25% battery. During real deep sleep the displayed clock freezes. Removing the named file or changing the sleep mode restores the original behavior.

The standby screen consumes more energy than real power-off. A successful compile is not a physical X3 test. Validate the screen, Back/Confirm, second Power, low-battery guard, RTC date rollover, book position, and normal sleep/wake on an X3 with recovery available before considering the build verified. No private/user artwork is embedded in the public fork.
