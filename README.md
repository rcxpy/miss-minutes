# miss-minutes
Miss minutes Gui for Esp32S3
 * Miss Minutes - Dynamic HTML-Matched Face Edition (True Orange Fix)
 * Target Board:   ESP32-S3
 * Target Display: 1.3" IPS ST7789 240x240 (7-pin, no CS pin, SPI Mode 3)
 *
 * Wiring:
 *   GND -> GND
 *   VCC -> 3V3
 *   SCK -> GPIO 12
 *   SDA -> GPIO 11
 *   RES -> GPIO 6
 *   DC  -> GPIO 7
 *   BLK -> GPIO 8
 *
 * Controls:
 *   - BOOT button (GPIO 0): Short press cycles moods, long press triggers talking
 *   - USB Serial (115200 baud):
 *       '1'..'8' : Happy, Cheerful, Wink, Curious, Skeptical, Concerned, Surprised, Smirk
 *       't'      : Trigger animated talking lip-sync
 *       'g'      : Trigger hologram glitch pulse
 *       'b'      : Blink now
 *       'a'      : Toggle automatic mood cycling
 *       's'      : Toggle hologram scanlines
 *       'i'      : Toggle display color inversion (if ever needed)
