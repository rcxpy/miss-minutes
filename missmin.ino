/*
 * Miss Minutes - Dynamic HTML-Matched Face Edition (True Orange Fix)
 * Target Board:   YD-ESP32-23 (ESP32-S3)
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
 */

#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <math.h>

// ============================================================================
// Hardware Configuration: YD-ESP32-23 (ESP32-S3) + 1.3" ST7789 7-Pin (240x240)
// ============================================================================
static constexpr int PIN_SCK = 12;
static constexpr int PIN_SDA = 11;
static constexpr int PIN_RES = 6;
static constexpr int PIN_DC  = 7;
static constexpr int PIN_BLK = 8;
static constexpr int PIN_BTN = 0;

static constexpr int SCREEN_W = 240;
static constexpr int SCREEN_H = 240;

class LGFX_ST7789_S3 : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 _panel;
  lgfx::Bus_SPI      _bus;
  lgfx::Light_PWM    _light;

public:
  LGFX_ST7789_S3() {
    {
      auto cfg = _bus.config();
      cfg.spi_host    = SPI2_HOST;
      cfg.spi_mode    = 3;           // Mandatory for 7-pin CS-less ST7789
      cfg.freq_write  = 40000000;
      cfg.freq_read   = 16000000;
      cfg.spi_3wire   = true;
      cfg.use_lock    = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk    = PIN_SCK;
      cfg.pin_mosi    = PIN_SDA;
      cfg.pin_miso    = -1;
      cfg.pin_dc      = PIN_DC;
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs           = -1;     // No CS pin on 7-pin module
      cfg.pin_rst          = PIN_RES;
      cfg.pin_busy         = -1;
      cfg.panel_width      = SCREEN_W;
      cfg.panel_height     = SCREEN_H;
      cfg.offset_x         = 0;
      cfg.offset_y         = 0;
      cfg.offset_rotation  = 0;
      cfg.dummy_read_pixel = 8;
      cfg.dummy_read_bits  = 1;
      cfg.readable         = false;
      cfg.invert           = true;   // IPS ST7789 inversion
      cfg.rgb_order        = true;   // TRUE RGB order -> fixes blue-instead-of-orange!
      cfg.dlen_16bit       = false;
      cfg.bus_shared       = false;
      _panel.config(cfg);
    }
    {
      auto cfg = _light.config();
      cfg.pin_bl      = PIN_BLK;
      cfg.invert      = false;
      cfg.freq        = 44100;
      cfg.pwm_channel = 7;
      _light.config(cfg);
      _panel.setLight(&_light);
    }
    setPanel(&_panel);
  }
};

static LGFX_ST7789_S3 tft;
static LGFX_Sprite baseFace(&tft);
static LGFX_Sprite frame(&tft);

// ============================================================================
// Exact Miss Minutes Color Math & Smooth Radial Gradients
// ============================================================================
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static inline uint16_t rgb565(float r, float g, float b) {
  uint8_t R = (uint8_t)clampf(r, 0.0f, 255.0f);
  uint8_t G = (uint8_t)clampf(g, 0.0f, 255.0f);
  uint8_t B = (uint8_t)clampf(b, 0.0f, 255.0f);
  return ((R & 0xF8) << 8) | ((G & 0xFC) << 3) | (B >> 3);
}

static inline uint16_t blend565(float r1, float g1, float b1, float r2, float g2, float b2, float t) {
  t = clampf(t, 0.0f, 1.0f);
  return rgb565(lerpf(r1, r2, t), lerpf(g1, g2, t), lerpf(b1, b2, t));
}

static const uint16_t COL_BG_DARK     = rgb565(7, 2, 1);
static const uint16_t COL_OUTLINE     = rgb565(74, 24, 6);    // Warm burnt brown
static const uint16_t COL_TICK_MINOR  = rgb565(105, 36, 10);
static const uint16_t COL_PUPIL       = rgb565(50, 18, 8);    // Deep warm brown pupil
static const uint16_t COL_PIE_WHITE   = rgb565(255, 250, 240);
static const uint16_t COL_MOUTH_DARK  = rgb565(74, 22, 6);
static const uint16_t COL_TONGUE      = rgb565(198, 66, 22);
static const uint16_t COL_NOSE_SHINE  = rgb565(178, 106, 52);
static const uint16_t COL_GLITCH_BAR  = rgb565(255, 228, 168);

static constexpr float CLOCK_CX = 120.0f;
static constexpr float CLOCK_CY = 120.0f;
static constexpr float CLOCK_R  = 104.0f;

// Rich golden-tangerine Miss Minutes radial gradient (exact HTML match)
static uint16_t sampleClockFaceColor(float x, float y, bool withInternalScan) {
  float gx = CLOCK_CX - CLOCK_R * 0.08f;
  float gy = CLOCK_CY - CLOCK_R * 0.22f;
  float dist = hypotf(x - gx, y - gy) / (CLOCK_R * 1.12f);
  dist = clampf(dist, 0.0f, 1.0f);

  float r, g, b;
  if (dist < 0.50f) {
    float t = dist / 0.50f;
    r = lerpf(255.0f, 248.0f, t);
    g = lerpf(168.0f, 126.0f, t);
    b = lerpf(34.0f,  14.0f,  t);
  } else if (dist < 0.88f) {
    float t = (dist - 0.50f) / 0.38f;
    r = lerpf(248.0f, 224.0f, t);
    g = lerpf(126.0f, 94.0f,  t);
    b = lerpf(14.0f,  8.0f,   t);
  } else {
    float t = (dist - 0.88f) / 0.12f;
    r = lerpf(224.0f, 192.0f, t);
    g = lerpf(94.0f,  68.0f,  t);
    b = lerpf(8.0f,   4.0f,   t);
  }

  // Soft upper-right luminous specular sheen
  float sx = CLOCK_CX + CLOCK_R * 0.34f;
  float sy = CLOCK_CY - CLOCK_R * 0.60f;
  float sd = hypotf(x - sx, y - sy) / (CLOCK_R * 0.44f);
  if (sd < 1.0f) {
    float a = (1.0f - sd) * (1.0f - sd) * 0.28f;
    r = lerpf(r, 255.0f, a);
    g = lerpf(g, 232.0f, a);
    b = lerpf(b, 168.0f, a);
  }

  // Subtle hologram horizontal texture inside clock face
  if (withInternalScan && (((int)y) % 4 == 0)) {
    r *= 0.94f;
    g *= 0.92f;
    b *= 0.90f;
  }

  return rgb565(r, g, b);
}

static void buildBaseClockSprite() {
  const float rimCx = CLOCK_CX - 3.6f;
  const float rimCy = CLOCK_CY;

  for (int y = 0; y < SCREEN_H; y++) {
    for (int x = 0; x < SCREEN_W; x++) {
      float fx = (float)x + 0.5f;
      float fy = (float)y + 0.5f;

      float dFace = hypotf(fx - CLOCK_CX, fy - CLOCK_CY);
      float dRim  = hypotf(fx - rimCx,    fy - rimCy);

      if (dFace <= CLOCK_R - 1.8f) {
        baseFace.drawPixel(x, y, sampleClockFaceColor(fx, fy, true));
      } else if (dFace <= CLOCK_R + 1.8f) {
        baseFace.drawPixel(x, y, COL_OUTLINE);
      } else if (dRim <= CLOCK_R - 1.2f) {
        float t = clampf((fy - (CLOCK_CY - CLOCK_R)) / (2.0f * CLOCK_R), 0.0f, 1.0f);
        if (t < 0.45f) {
          baseFace.drawPixel(x, y, blend565(255, 240, 196, 255, 188, 86, t / 0.45f));
        } else {
          baseFace.drawPixel(x, y, blend565(255, 188, 86, 218, 92, 10, (t - 0.45f) / 0.55f));
        }
      } else if (dRim <= CLOCK_R + 1.8f) {
        baseFace.drawPixel(x, y, COL_OUTLINE);
      } else {
        float t = clampf((dFace - CLOCK_R) / 46.0f, 0.0f, 1.0f);
        float glow = (1.0f - t) * (1.0f - t);
        baseFace.drawPixel(x, y, rgb565(7.0f + glow * 155.0f, 2.0f + glow * 58.0f, 1.0f + glow * 8.0f));
      }
    }
  }

  // 12 crisp clock hour ticks
  for (int i = 0; i < 12; i++) {
    float a = ((float)i / 12.0f) * (float)M_PI * 2.0f - (float)M_PI * 0.5f;
    bool cardinal = (i % 3 == 0);
    float rIn  = cardinal ? 0.68f : 0.80f;
    float rOut = 0.91f;
    float x1 = CLOCK_CX + cosf(a) * CLOCK_R * rIn;
    float y1 = CLOCK_CY + sinf(a) * CLOCK_R * rIn;
    float x2 = CLOCK_CX + cosf(a) * CLOCK_R * rOut;
    float y2 = CLOCK_CY + sinf(a) * CLOCK_R * rOut;
    baseFace.drawWideLine(x1, y1, x2, y2, cardinal ? 5.6f : 2.5f, cardinal ? COL_OUTLINE : COL_TICK_MINOR);
  }
}

// ============================================================================
// Dynamic Expressions & Personality State
// ============================================================================
static constexpr uint8_t MOUTH_SMILE      = 0;
static constexpr uint8_t MOUTH_SMILE_OPEN = 1;
static constexpr uint8_t MOUTH_FLAT       = 2;
static constexpr uint8_t MOUTH_WORRIED    = 3;
static constexpr uint8_t MOUTH_SURPRISED  = 4;
static constexpr uint8_t MOUTH_SMIRK      = 5;

struct ExprDef {
  const char* name;
  float lEyeOpen;
  float rEyeOpen;
  float browTilt;
  float cheekSquint;
  uint8_t mouthMode;
};

static const ExprDef EXPRS[] = {
  { "HAPPY",     1.00f, 1.00f,  0.00f, 0.00f, MOUTH_SMILE      },
  { "CHEERFUL",  1.00f, 1.00f,  0.00f, 0.16f, MOUTH_SMILE_OPEN },
  { "WINK",      1.00f, 0.05f,  0.02f, 0.14f, MOUTH_SMILE_OPEN },
  { "CURIOUS",   1.05f, 1.05f,  0.05f, 0.00f, MOUTH_SMILE      },
  { "SKEPTICAL", 0.76f, 0.84f, -0.12f, 0.00f, MOUTH_FLAT       },
  { "CONCERNED", 1.00f, 1.00f,  0.24f, 0.00f, MOUTH_WORRIED    },
  { "SURPRISED", 1.08f, 1.08f,  0.00f, 0.00f, MOUTH_SURPRISED  },
  { "SMIRK",     0.92f, 0.86f, -0.06f, 0.06f, MOUTH_SMIRK      }
};

static constexpr int NUM_EXPRS = sizeof(EXPRS) / sizeof(EXPRS[0]);

struct AnimState {
  int   exprIdx       = 0;
  bool  autoCycle     = true;
  bool  showScanlines = false;
  bool  invertState   = true;
  float autoTimer     = 4.5f;

  float eyeLookX = 0.0f, eyeLookY = 0.0f;
  float targetLookX = 0.0f, targetLookY = 0.0f;
  float lookTimer = 1.2f;

  float lEyeOpen = 1.0f, rEyeOpen = 1.0f;
  float browTilt = 0.0f, cheekSquint = 0.0f;

  float blinkTimer = 2.6f;
  float blinkProg  = 0.0f;
  bool  isBlinking = false;
  bool  doubleBlinkPending = false;

  float talkRemaining = 0.0f;
  float talkPhase     = 0.0f;
  float glitchAmount  = 0.0f;
  float bounceEnergy  = 0.0f;
  float timeSec       = 0.0f;
} st;

// ============================================================================
// Exact Cubic-Bezier Arch-Egg Eye Renderer
// ============================================================================
static inline void evalCubic(float x0, float y0, float x1, float y1,
                             float x2, float y2, float x3, float y3,
                             float t, float& ox, float& oy) {
  float u = 1.0f - t;
  float u2 = u * u, u3 = u2 * u;
  float t2 = t * t, t3 = t2 * t;
  ox = u3 * x0 + 3.0f * u2 * t * x1 + 3.0f * u * t2 * x2 + t3 * x3;
  oy = u3 * y0 + 3.0f * u2 * t * y1 + 3.0f * u * t2 * y2 + t3 * y3;
}

static void drawQuadCurveStroke(LGFX_Sprite& g, float x0, float y0, float cx, float cy, float x1, float y1,
                                float w, uint16_t col, int steps = 8) {
  float px = x0, py = y0;
  for (int i = 1; i <= steps; i++) {
    float t = (float)i / steps;
    float u = 1.0f - t;
    float nx = u * u * x0 + 2.0f * u * t * cx + t * t * x1;
    float ny = u * u * y0 + 2.0f * u * t * cy + t * t * y1;
    g.drawWideLine(px, py, nx, ny, w, col);
    px = nx;
    py = ny;
  }
}

static inline float triSign(float px, float py, float x1, float y1, float x2, float y2) {
  return (px - x2) * (y1 - y2) - (x1 - x2) * (py - y2);
}

static inline bool pointInTri(float px, float py, float x1, float y1, float x2, float y2, float x3, float y3) {
  float d1 = triSign(px, py, x1, y1, x2, y2);
  float d2 = triSign(px, py, x2, y2, x3, y3);
  float d3 = triSign(px, py, x3, y3, x1, y1);
  bool hasNeg = (d1 < 0.0f) || (d2 < 0.0f) || (d3 < 0.0f);
  bool hasPos = (d1 > 0.0f) || (d2 > 0.0f) || (d3 > 0.0f);
  return !(hasNeg && hasPos);
}

static void drawExactBezierEye(LGFX_Sprite& g, float ex, float ey, float ew, float eh, int side, float openAmt, float faceOffX, float faceOffY) {
  float blinkAmt = st.isBlinking ? sinf(st.blinkProg * (float)M_PI) : 0.0f;
  float effOpen  = clampf(openAmt * (1.0f - blinkAmt), 0.02f, 1.08f);
  float s = (float)side;

  static constexpr int SEG = 14;
  static constexpr int N   = SEG * 3;
  float vx[N], vy[N];

  float p0x = ex - s * ew * 0.08f, p0y = ey - eh;
  float p1x = ex + s * ew * 0.96f, p1y = ey + eh * 0.66f;
  float p2x = ex - s * ew * 0.86f, p2y = ey + eh * 0.72f;

  float minY = 999.0f, maxY = -999.0f;
  for (int i = 0; i < SEG; i++) {
    float t = (float)i / SEG;
    evalCubic(p0x, p0y,
              ex + s * ew * 0.58f, ey - eh * 0.98f,
              ex + s * ew * 1.06f, ey - eh * 0.18f,
              p1x, p1y, t, vx[i], vy[i]);
    evalCubic(p1x, p1y,
              ex + s * ew * 0.88f, ey + eh * 0.98f,
              ex - s * ew * 0.66f, ey + eh * 1.02f,
              p2x, p2y, t, vx[SEG + i], vy[SEG + i]);
    evalCubic(p2x, p2y,
              ex - s * ew * 1.02f, ey + eh * 0.18f,
              ex - s * ew * 0.72f, ey - eh * 0.96f,
              p0x, p0y, t, vx[2 * SEG + i], vy[2 * SEG + i]);
  }
  for (int i = 0; i < N; i++) {
    if (vy[i] < minY) minY = vy[i];
    if (vy[i] > maxY) maxY = vy[i];
  }

  // 4 quadratic-curved fanning eyelashes along crown
  const float lashT[4]   = { -0.56f, -0.18f,  0.22f,  0.56f };
  const float lashAng[4] = { -2.14f, -1.76f, -1.42f, -1.08f };
  const float lashLen[4] = { 11.5f,  15.0f,  15.0f,  11.0f  };
  for (int i = 0; i < 4; i++) {
    float lx0 = ex + lashT[i] * ew * 0.78f * s;
    float ly0 = ey - eh * (0.97f - lashT[i] * lashT[i] * 0.34f) + (1.0f - effOpen) * eh * 0.42f;
    float a   = (side > 0) ? lashAng[i] : (-(float)M_PI - lashAng[i]);
    float len = lashLen[i];
    drawQuadCurveStroke(g,
                        lx0, ly0,
                        lx0 + cosf(a) * len * 0.55f, ly0 + sinf(a) * len * 0.55f - 1.5f,
                        lx0 + cosf(a) * len,         ly0 + sinf(a) * len,
                        2.3f, COL_OUTLINE, 5);
  }

  // Pupil geometry
  float px  = ex - s * ew * 0.12f + st.eyeLookX * ew * 0.34f;
  float py  = ey + eh * 0.10f     + st.eyeLookY * eh * 0.24f;
  float prx = ew * 0.44f;
  float pry = eh * 0.61f;
  float pRot = s * 0.04f;
  float pCos = cosf(pRot), pSin = sinf(pRot);
  float invPrx = 1.0f / prx, invPry = 1.0f / pry;

  float w0x = px + prx * 0.08f, w0y = py - pry * 0.12f;
  float w1x = px + prx * 0.90f, w1y = py - pry * 0.50f;
  float w2x = px + prx * 0.44f, w2y = py - pry * 0.96f;

  float lidDrop   = clampf(1.0f - effOpen, 0.0f, 1.0f);
  bool  hasUpper  = (lidDrop > 0.02f || fabsf(st.browTilt) > 0.03f);
  float upperBase = ey - eh * 1.08f + lidDrop * (eh * 2.12f);
  bool  hasLower  = (st.cheekSquint > 0.03f);
  float lowerBase = ey + eh * 1.06f - st.cheekSquint * eh * 0.48f;

  int yStart = max(0, (int)floorf(minY));
  int yEnd   = min(SCREEN_H - 1, (int)ceilf(maxY));

  for (int y = yStart; y <= yEnd; y++) {
    float fy = (float)y + 0.5f;
    float xMin = 999.0f, xMax = -999.0f;
    for (int i = 0; i < N; i++) {
      int j = (i + 1) % N;
      float y1 = vy[i], y2 = vy[j];
      if ((y1 <= fy && y2 > fy) || (y2 <= fy && y1 > fy)) {
        float xi = vx[i] + (fy - y1) * (vx[j] - vx[i]) / (y2 - y1);
        if (xi < xMin) xMin = xi;
        if (xi > xMax) xMax = xi;
      }
    }
    if (xMin > xMax) continue;

    int ix0 = max(0, (int)ceilf(xMin));
    int ix1 = min(SCREEN_W - 1, (int)floorf(xMax));

    for (int x = ix0; x <= ix1; x++) {
      float fx = (float)x + 0.5f;
      float nx = (fx - ex) / ew;

      if (hasUpper) {
        float lidY = upperBase + nx * s * st.browTilt * eh * 0.40f + (1.0f - nx * nx) * eh * 0.06f;
        if (fy < lidY) {
          g.drawPixel(x, y, sampleClockFaceColor(fx - faceOffX, fy - faceOffY, true));
          continue;
        }
      }
      if (hasLower) {
        float sqY = lowerBase - (1.0f - nx * nx) * eh * 0.14f;
        if (fy > sqY) {
          g.drawPixel(x, y, sampleClockFaceColor(fx - faceOffX, fy - faceOffY, true));
          continue;
        }
      }

      float dx = fx - px;
      float dy = fy - py;
      float rx = (dx * pCos - dy * pSin) * invPrx;
      float ry = (dx * pSin + dy * pCos) * invPry;
      if (rx * rx + ry * ry <= 1.0f) {
        if (pointInTri(fx, fy, w0x, w0y, w1x, w1y, w2x, w2y)) {
          g.drawPixel(x, y, COL_PIE_WHITE);
        } else {
          g.drawPixel(x, y, COL_PUPIL);
        }
      } else {
        float sd = hypotf(fx - (ex - ew * 0.12f), fy - (ey - eh * 0.22f)) / (eh * 1.30f);
        if (sd < 0.75f) {
          g.drawPixel(x, y, blend565(255, 253, 248, 248, 239, 226, sd / 0.75f));
        } else {
          g.drawPixel(x, y, blend565(248, 239, 226, 234, 219, 198, (sd - 0.75f) / 0.25f));
        }
      }
    }
  }

  if (hasUpper) {
    float xL = ex - ew * 0.92f, xR = ex + ew * 0.92f;
    float yL = upperBase - s * st.browTilt * eh * 0.36f;
    float yR = upperBase + s * st.browTilt * eh * 0.36f;
    g.setClipRect((int)(ex - ew - 1), (int)(ey - eh - 1), (int)(ew * 2 + 2), (int)(eh * 2 + 2));
    drawQuadCurveStroke(g, xL, yL, ex, upperBase + eh * 0.08f, xR, yR, 2.5f, COL_OUTLINE, 6);
    g.clearClipRect();
  }
  if (hasLower) {
    g.setClipRect((int)(ex - ew - 1), (int)(ey - eh - 1), (int)(ew * 2 + 2), (int)(eh * 2 + 2));
    drawQuadCurveStroke(g, ex - ew * 0.9f, lowerBase, ex, lowerBase - eh * 0.16f, ex + ew * 0.9f, lowerBase, 2.2f, COL_OUTLINE, 6);
    g.clearClipRect();
  }

  for (int i = 0; i < N; i++) {
    int j = (i + 1) % N;
    g.drawWideLine(vx[i], vy[i], vx[j], vy[j], 2.6f, COL_OUTLINE);
  }
}

// ============================================================================
// Expressive Curved Mouth & Dynamic Lip-Sync
// ============================================================================
static void drawExactMouth(LGFX_Sprite& g, float mx, float my, uint8_t mode) {
  if (st.talkRemaining > 0.0f) {
    float openAmt = 0.22f + 0.78f * fabsf(sinf(st.talkPhase * 12.0f) * cosf(st.talkPhase * 4.7f));
    float mw = 22.0f + openAmt * 11.0f;
    float mh = 6.0f + openAmt * 19.0f;
    for (int ix = (int)(-mw); ix <= (int)mw; ix++) {
      float t = ((float)ix + mw) / (2.0f * mw);
      float u = 1.0f - t;
      float yTop = my - 2.0f * (u * u + t * t) + 4.0f * (2.0f * u * t);
      float yBot = my - 2.0f * (u * u + t * t) + mh * (2.0f * u * t);
      if (yBot > yTop) {
        g.drawFastVLine((int)roundf(mx + ix), (int)roundf(yTop), (int)roundf(yBot - yTop), COL_MOUTH_DARK);
        int teethH = min((int)roundf(yBot - yTop), 4);
        if (teethH > 0) g.drawFastVLine((int)roundf(mx + ix), (int)roundf(yTop), teethH, COL_PIE_WHITE);
      }
    }
    g.fillEllipse((int)roundf(mx), (int)roundf(my + mh * 0.42f), (int)(mw * 0.44f), (int)(mh * 0.16f), COL_TONGUE);
    drawQuadCurveStroke(g, mx - mw, my - 2.0f, mx, my + 4.0f, mx + mw, my - 2.0f, 2.5f, COL_OUTLINE, 10);
    drawQuadCurveStroke(g, mx - mw, my - 2.0f, mx, my + mh,   mx + mw, my - 2.0f, 2.5f, COL_OUTLINE, 10);
    return;
  }

  if (mode == MOUTH_SMIRK) {
    float mw = 29.0f;
    drawQuadCurveStroke(g, mx - mw * 0.85f, my + 2.0f, mx + mw * 0.10f, my + 8.0f, mx + mw, my - 5.0f, 3.2f, COL_OUTLINE, 10);
  } else if (mode == MOUTH_FLAT) {
    float mw = 30.0f;
    for (int ix = (int)(-mw); ix <= (int)mw; ix++) {
      float t = ((float)ix + mw) / (2.0f * mw);
      float u = 1.0f - t;
      float yTop = my - 1.5f * (2.0f * u * t);
      float yBot = my + 6.5f * (2.0f * u * t);
      if (yBot > yTop) g.drawFastVLine((int)roundf(mx + ix), (int)roundf(yTop), (int)roundf(yBot - yTop), COL_PIE_WHITE);
    }
    drawQuadCurveStroke(g, mx - mw, my, mx, my - 1.5f, mx + mw, my, 2.4f, COL_OUTLINE, 10);
    drawQuadCurveStroke(g, mx - mw, my, mx, my + 6.5f, mx + mw, my, 2.4f, COL_OUTLINE, 10);
  } else if (mode == MOUTH_WORRIED) {
    float mw = 23.0f;
    drawQuadCurveStroke(g, mx - mw, my + 4.5f, mx, my - 4.5f, mx + mw, my + 4.5f, 3.6f, COL_OUTLINE, 10);
  } else if (mode == MOUTH_SURPRISED) {
    g.fillEllipse((int)roundf(mx), (int)roundf(my + 5.0f), 13, 16, COL_OUTLINE);
    g.fillEllipse((int)roundf(mx), (int)roundf(my + 5.0f), 10, 13, COL_MOUTH_DARK);
    g.fillEllipse((int)roundf(mx), (int)roundf(my + 12.0f), 6, 4, COL_TONGUE);
  } else {
    float mw    = (mode == MOUTH_SMILE_OPEN) ? 37.0f : 34.0f;
    float depth = (mode == MOUTH_SMILE_OPEN) ? 17.5f : 13.5f;
    for (int ix = (int)(-mw); ix <= (int)mw; ix++) {
      float t = ((float)ix + mw) / (2.0f * mw);
      float u = 1.0f - t;
      float yTop = my - 2.0f * (u * u + t * t) + 3.5f  * (2.0f * u * t);
      float yBot = my - 2.0f * (u * u + t * t) + depth * (2.0f * u * t);
      if (yBot > yTop) {
        g.drawFastVLine((int)roundf(mx + ix), (int)roundf(yTop), (int)roundf(yBot - yTop), COL_PIE_WHITE);
      }
    }
    drawQuadCurveStroke(g, mx - mw, my - 2.0f, mx, my + 3.5f,  mx + mw, my - 2.0f, 2.5f, COL_OUTLINE, 12);
    drawQuadCurveStroke(g, mx - mw, my - 2.0f, mx, my + depth, mx + mw, my - 2.0f, 2.6f, COL_OUTLINE, 12);
  }
}

// ============================================================================
// Main Dynamic Frame Renderer
// ============================================================================
static void renderFrame() {
  // Dynamic floating hover + talking bounce + subtle horizontal sway
  float talkHop = (st.talkRemaining > 0.0f) ? fabsf(sinf(st.talkPhase * 9.0f)) * -3.0f : 0.0f;
  float moodBounce = sinf(st.bounceEnergy * (float)M_PI) * -5.0f;
  float floatX = sinf(st.timeSec * 1.4f) * 3.5f;
  float floatY = sinf(st.timeSec * 2.5f) * 4.5f + talkHop + moodBounce;

  if (st.glitchAmount > 0.04f) {
    floatX += ((float)random(-100, 101) / 100.0f) * 9.0f * st.glitchAmount;
  }

  int dx = (int)roundf(floatX);
  int dy = (int)roundf(floatY);

  frame.fillScreen(COL_BG_DARK);
  baseFace.pushSprite(&frame, dx, dy);

  // Subtle 3D face parallax when eyes look around
  float faceX = CLOCK_CX + dx + st.eyeLookX * 6.5f;
  float faceY = CLOCK_CY + dy + st.eyeLookY * 4.0f;

  float eyeSpacing = CLOCK_R * 0.355f;
  float eyeY       = faceY - CLOCK_R * 0.10f;
  float eyeW       = CLOCK_R * 0.260f;
  float eyeH       = CLOCK_R * 0.320f;

  drawExactBezierEye(frame, faceX - eyeSpacing, eyeY, eyeW, eyeH, -1, st.lEyeOpen, (float)dx, (float)dy);
  drawExactBezierEye(frame, faceX + eyeSpacing, eyeY, eyeW, eyeH,  1, st.rEyeOpen, (float)dx, (float)dy);

  // Center clock-pin nose dot with subtle specular highlight
  float nx = faceX;
  float ny = faceY + CLOCK_R * 0.02f;
  frame.fillSmoothCircle(nx, ny, 6.8f, COL_OUTLINE);
  frame.fillSmoothCircle(nx - 1.6f, ny - 1.6f, 2.0f, COL_NOSE_SHINE);

  // Expressive animated mouth
  drawExactMouth(frame, faceX, faceY + CLOCK_R * 0.33f, EXPRS[st.exprIdx].mouthMode);

  // Optional scanlines & hologram glitch bars
  if (st.showScanlines) {
    int phase = ((int)(st.timeSec * 14.0f)) % 4;
    for (int y = phase; y < SCREEN_H; y += 4) {
      frame.drawFastHLine(0, y, SCREEN_W, rgb565(22, 8, 2));
    }
  }
  if (st.glitchAmount > 0.08f) {
    for (int i = 0; i < 4; i++) {
      int gy = random(18, SCREEN_H - 18);
      int gh = random(2, 5);
      frame.fillRect(0, gy, SCREEN_W, gh, COL_GLITCH_BAR);
    }
  }

  frame.pushSprite(0, 0);
}

// ============================================================================
// Input Handling (BOOT Button + USB Serial)
// ============================================================================
static bool btnLast = HIGH;
static unsigned long btnDownMs = 0;

static void triggerMood(int idx) {
  st.exprIdx = idx % NUM_EXPRS;
  st.bounceEnergy = 1.0f;
  Serial.printf("Mood -> %s\n", EXPRS[st.exprIdx].name);
}

static void handleInputs() {
  bool btnNow = digitalRead(PIN_BTN);
  if (btnLast == HIGH && btnNow == LOW) {
    btnDownMs = millis();
  } else if (btnLast == LOW && btnNow == HIGH) {
    unsigned long held = millis() - btnDownMs;
    if (held > 450) {
      st.talkRemaining = 2.8f;
      st.bounceEnergy = 1.0f;
    } else if (held > 35) {
      triggerMood(st.exprIdx + 1);
      st.autoTimer = 6.0f;
    }
  }
  btnLast = btnNow;

  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c >= '1' && c <= '8') {
      triggerMood(c - '1');
      st.autoCycle = false;
    } else if (c == 't' || c == 'T') {
      st.talkRemaining = 3.0f;
      st.bounceEnergy = 1.0f;
    } else if (c == 'g' || c == 'G') {
      st.glitchAmount = 1.0f;
    } else if (c == 'b' || c == 'B') {
      st.isBlinking = true;
      st.blinkProg = 0.0f;
    } else if (c == 'a' || c == 'A') {
      st.autoCycle = !st.autoCycle;
    } else if (c == 's' || c == 'S') {
      st.showScanlines = !st.showScanlines;
    } else if (c == 'i' || c == 'I') {
      st.invertState = !st.invertState;
      tft.invertDisplay(st.invertState);
      Serial.printf("Invert -> %s\n", st.invertState ? "ON" : "OFF");
    }
  }
}

// ============================================================================
// Setup & Main Loop
// ============================================================================
void setup() {
  Serial.begin(115200);
  pinMode(PIN_BTN, INPUT_PULLUP);

  tft.init();
  tft.setRotation(0);       // Adjust 0..3 if mounted rotated
  tft.setBrightness(240);
  tft.fillScreen(COL_BG_DARK);

  baseFace.setColorDepth(16);
  frame.setColorDepth(16);

  if (!baseFace.createSprite(SCREEN_W, SCREEN_H) || !frame.createSprite(SCREEN_W, SCREEN_H)) {
    Serial.println("ERROR: Sprite allocation failed!");
    return;
  }

  buildBaseClockSprite();
  Serial.println("Miss Minutes Dynamic True-Orange Edition ready.");
}

void loop() {
  static unsigned long lastMs = millis();
  unsigned long nowMs = millis();
  float dt = (nowMs - lastMs) / 1000.0f;
  if (dt > 0.06f) dt = 0.06f;
  lastMs = nowMs;
  st.timeSec += dt;

  handleInputs();

  // Lively autonomous Miss Minutes mood & chatter loop
  if (st.autoCycle) {
    st.autoTimer -= dt;
    if (st.autoTimer <= 0.0f) {
      int nextMood = random(0, NUM_EXPRS);
      if (nextMood == st.exprIdx) nextMood = (nextMood + 1) % NUM_EXPRS;
      triggerMood(nextMood);
      st.autoTimer = 3.2f + ((float)random(0, 2600)) / 1000.0f;
      if (nextMood == 1 || nextMood == 3) st.talkRemaining = 2.0f;
      if (random(0, 5) == 0) st.glitchAmount = 0.65f;
    }
  }

  // Lively eye saccades (quick natural darts + holds)
  st.lookTimer -= dt;
  if (st.lookTimer <= 0.0f) {
    st.targetLookX = ((float)random(-85, 86)) / 100.0f;
    st.targetLookY = ((float)random(-55, 56)) / 100.0f;
    st.lookTimer   = 0.8f + ((float)random(0, 1800)) / 1000.0f;
  }

  // Natural blinking with occasional lively double-blink
  if (st.isBlinking) {
    st.blinkProg += dt * 7.2f;
    if (st.blinkProg >= 1.0f) {
      st.isBlinking = false;
      st.blinkProg = 0.0f;
      if (st.doubleBlinkPending) {
        st.doubleBlinkPending = false;
        st.blinkTimer = 0.14f;
      }
    }
  } else {
    st.blinkTimer -= dt;
    if (st.blinkTimer <= 0.0f) {
      st.isBlinking = true;
      st.blinkProg = 0.0f;
      st.doubleBlinkPending = (random(0, 4) == 0);
      st.blinkTimer = 2.0f + ((float)random(0, 2800)) / 1000.0f;
    }
  }

  if (st.talkRemaining > 0.0f) {
    st.talkRemaining = fmaxf(0.0f, st.talkRemaining - dt);
    st.talkPhase += dt;
  }
  if (st.glitchAmount > 0.0f) {
    st.glitchAmount = fmaxf(0.0f, st.glitchAmount - dt * 3.5f);
  }
  if (st.bounceEnergy > 0.0f) {
    st.bounceEnergy = fmaxf(0.0f, st.bounceEnergy - dt * 3.2f);
  }

  const ExprDef& ex = EXPRS[st.exprIdx];
  float k = 1.0f - expf(-9.5f * dt);

  st.eyeLookX    = lerpf(st.eyeLookX,    st.targetLookX, k * 1.4f);
  st.eyeLookY    = lerpf(st.eyeLookY,    st.targetLookY, k * 1.4f);
  st.lEyeOpen    = lerpf(st.lEyeOpen,    ex.lEyeOpen, k);
  st.rEyeOpen    = lerpf(st.rEyeOpen,    ex.rEyeOpen, k);
  st.browTilt    = lerpf(st.browTilt,    ex.browTilt, k);
  st.cheekSquint = lerpf(st.cheekSquint, ex.cheekSquint, k);

  renderFrame();
}