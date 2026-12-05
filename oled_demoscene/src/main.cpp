#include <Arduino.h>
#include <Wire.h>
#include <math.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ============================================================================
// ESP32-S3-Zero SSD1306 128x64 Bicolor OLED Demoscene Showcase
// Breadboard wiring:
//   OLED SCL = GPIO1
//   OLED SDA = GPIO2
//   ENC_SW   = GPIO3 (optional: click to skip to next effect)
// ============================================================================

namespace {
constexpr uint8_t  PIN_OLED_SCL = 1;
constexpr uint8_t  PIN_OLED_SDA = 2;
constexpr uint8_t  PIN_NEXT_BTN = 3;

constexpr uint8_t  OLED_W       = 128;
constexpr uint8_t  OLED_H       = 64;
constexpr uint8_t  OLED_ADDR    = 0x3C;
constexpr uint32_t I2C_FAST_HZ  = 800000;  // 800 kHz for ~60+ FPS on breadboard

constexpr uint32_t SCENE_MS     = 7000;
constexpr uint8_t  NUM_SCENES   = 6;

Adafruit_SSD1306 display(OLED_W, OLED_H, &Wire, -1);

// Fast direct framebuffer pixel setter (bypasses drawPixel overhead)
inline void fastPixel(uint8_t* buf, int16_t x, int16_t y) {
    if (x < 0 || x >= OLED_W || y < 0 || y >= OLED_H) return;
    buf[x + (y >> 3) * OLED_W] |= (1U << (y & 7));
}

// 4x4 Bayer ordered dithering threshold matrix (0..15)
constexpr uint8_t BAYER4[4][4] = {
    {  0,  8,  2, 10 },
    { 12,  4, 14,  6 },
    {  3, 11,  1,  9 },
    { 15,  7, 13,  5 }
};

// ----------------------------------------------------------------------------
// Scene 0: 3D Nested Rotating Wireframe Cube (Tesseract-style)
// ----------------------------------------------------------------------------
struct Vec3 { float x, y, z; };

constexpr Vec3 CUBE_VERTS[8] = {
    {-1, -1, -1}, { 1, -1, -1}, { 1,  1, -1}, {-1,  1, -1},
    {-1, -1,  1}, { 1, -1,  1}, { 1,  1,  1}, {-1,  1,  1}
};

constexpr uint8_t CUBE_EDGES[12][2] = {
    {0,1}, {1,2}, {2,3}, {3,0},
    {4,5}, {5,6}, {6,7}, {7,4},
    {0,4}, {1,5}, {2,6}, {3,7}
};

void projectCube(float t, float scale, int16_t outX[8], int16_t outY[8]) {
    const float ax = t * 1.15f;
    const float ay = t * 1.65f;
    const float az = t * 0.70f;
    const float sx = sinf(ax), cx = cosf(ax);
    const float sy = sinf(ay), cy = cosf(ay);
    const float sz = sinf(az), cz = cosf(az);

    for (int i = 0; i < 8; ++i) {
        float x = CUBE_VERTS[i].x * scale;
        float y = CUBE_VERTS[i].y * scale;
        float z = CUBE_VERTS[i].z * scale;

        // Rotate X
        float y1 = y * cx - z * sx;
        float z1 = y * sx + z * cx;
        // Rotate Y
        float x2 = x * cy + z1 * sy;
        float z2 = -x * sy + z1 * cy;
        // Rotate Z
        float x3 = x2 * cz - y1 * sz;
        float y3 = x2 * sz + y1 * cz;

        const float dist = 3.3f + z2;
        const float fov  = 56.0f / dist;
        outX[i] = static_cast<int16_t>(64.0f + x3 * fov);
        outY[i] = static_cast<int16_t>(40.0f + y3 * fov * 0.85f);
    }
}

void drawSceneCube(float t) {
    int16_t ox[8], oy[8], ix[8], iy[8];
    const float pulse = 0.45f + 0.12f * sinf(t * 3.0f);
    projectCube(t, 1.0f, ox, oy);
    projectCube(t * 1.25f, pulse, ix, iy);

    for (int e = 0; e < 12; ++e) {
        const uint8_t a = CUBE_EDGES[e][0];
        const uint8_t b = CUBE_EDGES[e][1];
        display.drawLine(ox[a], oy[a], ox[b], oy[b], SSD1306_WHITE);
        display.drawLine(ix[a], iy[a], ix[b], iy[b], SSD1306_WHITE);
    }
    // Connect outer and inner cube corners (hypercube projection)
    for (int i = 0; i < 8; ++i) {
        display.drawLine(ox[i], oy[i], ix[i], iy[i], SSD1306_WHITE);
    }
}

// ----------------------------------------------------------------------------
// Scene 1: 3D Starfield Warp with Motion Trails
// ----------------------------------------------------------------------------
constexpr int NUM_STARS = 72;
struct Star { float x, y, z, pz; };
Star stars[NUM_STARS];

void resetStar(Star& s, bool randomZ) {
    s.x  = (static_cast<int32_t>(esp_random() % 200) - 100) * 0.02f;
    s.y  = (static_cast<int32_t>(esp_random() % 140) - 70) * 0.02f;
    s.z  = randomZ ? (0.3f + (esp_random() % 250) * 0.01f) : 2.8f;
    s.pz = s.z;
}

void initStars() {
    for (int i = 0; i < NUM_STARS; ++i) resetStar(stars[i], true);
}

void drawSceneStarfield(float dt, float t) {
    const float speed = 1.8f + 1.0f * sinf(t * 1.3f);
    const float cx = 64.0f + 14.0f * sinf(t * 0.9f);
    const float cy = 40.0f + 6.0f * cosf(t * 1.2f);

    for (int i = 0; i < NUM_STARS; ++i) {
        Star& s = stars[i];
        s.pz = s.z;
        s.z -= speed * dt;
        if (s.z <= 0.08f) {
            resetStar(s, false);
            continue;
        }
        const int16_t x1 = static_cast<int16_t>(cx + (s.x / s.z) * 34.0f);
        const int16_t y1 = static_cast<int16_t>(cy + (s.y / s.z) * 26.0f);
        const int16_t x0 = static_cast<int16_t>(cx + (s.x / s.pz) * 34.0f);
        const int16_t y0 = static_cast<int16_t>(cy + (s.y / s.pz) * 26.0f);

        if (x1 < 0 || x1 >= OLED_W || y1 < 16 || y1 >= OLED_H) {
            resetStar(s, false);
            continue;
        }
        if (y0 >= 16) {
            display.drawLine(x0, y0, x1, y1, SSD1306_WHITE);
        } else {
            display.drawPixel(x1, y1, SSD1306_WHITE);
        }
    }
}

// ----------------------------------------------------------------------------
// Scene 2: Bayer 4x4 Dithered Real-Time Plasma (128x48 full pixel shader!)
// ----------------------------------------------------------------------------
float sinLut[256];

void initSinLut() {
    for (int i = 0; i < 256; ++i) {
        sinLut[i] = sinf(i * (2.0f * PI / 256.0f));
    }
}

void drawScenePlasma(float t) {
    uint8_t* buf = display.getBuffer();
    const uint8_t t1 = static_cast<uint8_t>(t * 42.0f);
    const uint8_t t2 = static_cast<uint8_t>(t * 29.0f);
    const uint8_t t3 = static_cast<uint8_t>(t * 53.0f);

    for (int y = 16; y < OLED_H; ++y) {
        const float vy = sinLut[static_cast<uint8_t>(y * 4 + t2)];
        const uint8_t* bayerRow = BAYER4[y & 3];
        for (int x = 0; x < OLED_W; ++x) {
            const float v = sinLut[static_cast<uint8_t>(x * 3 + t1)] +
                            vy +
                            sinLut[static_cast<uint8_t>((x + y) * 2 + t3)] +
                            sinLut[static_cast<uint8_t>((x * 2 - y * 3) + t1)];
            // Normalize [-4..4] -> [0..16]
            const int level = static_cast<int>((v + 4.0f) * 2.0f);
            if (level > bayerRow[x & 3]) {
                fastPixel(buf, x, y);
            }
        }
    }
}

// ----------------------------------------------------------------------------
// Scene 3: Liquid Metaballs (4 Blobs with Bayer Dithering)
// ----------------------------------------------------------------------------
void drawSceneMetaballs(float t) {
    uint8_t* buf = display.getBuffer();
    const float bx[4] = {
        64.0f + 42.0f * sinf(t * 1.4f),
        64.0f + 38.0f * cosf(t * 1.9f + 1.2f),
        64.0f + 46.0f * sinf(t * 0.9f + 2.4f),
        64.0f + 30.0f * cosf(t * 2.3f + 0.5f)
    };
    const float by[4] = {
        40.0f + 15.0f * cosf(t * 1.7f),
        40.0f + 16.0f * sinf(t * 1.3f + 0.7f),
        40.0f + 14.0f * cosf(t * 2.1f + 2.0f),
        40.0f + 15.0f * sinf(t * 1.1f + 1.5f)
    };

    // Render at 2x2 blocks for blazing speed + crisp retro look, or 1x1?
    // ESP32-S3 at 240 MHz easily handles 128x48 1x1!
    for (int y = 16; y < OLED_H; ++y) {
        const float dy0 = (y - by[0]) * (y - by[0]);
        const float dy1 = (y - by[1]) * (y - by[1]);
        const float dy2 = (y - by[2]) * (y - by[2]);
        const float dy3 = (y - by[3]) * (y - by[3]);
        const uint8_t* bayerRow = BAYER4[y & 3];

        for (int x = 0; x < OLED_W; ++x) {
            const float dx0 = x - bx[0];
            const float dx1 = x - bx[1];
            const float dx2 = x - bx[2];
            const float dx3 = x - bx[3];

            const float field = 135.0f / (dx0 * dx0 + dy0 + 1.0f) +
                                120.0f / (dx1 * dx1 + dy1 + 1.0f) +
                                110.0f / (dx2 * dx2 + dy2 + 1.0f) +
                                 95.0f / (dx3 * dx3 + dy3 + 1.0f);

            if (field > 1.05f) {
                fastPixel(buf, x, y);
            } else if (field > 0.65f) {
                // Dithered glow halo around liquid blobs
                const int lvl = static_cast<int>((field - 0.65f) * 38.0f);
                if (lvl > bayerRow[x & 3]) {
                    fastPixel(buf, x, y);
                }
            }
        }
    }
}

// ----------------------------------------------------------------------------
// Scene 4: Synthwave 3D Scrolling Wireframe Terrain
// ----------------------------------------------------------------------------
void drawSceneTerrain(float t) {
    constexpr int ROWS = 8;
    constexpr int COLS = 13;
    int16_t px[ROWS][COLS];
    int16_t py[ROWS][COLS];

    const float zScroll = fmodf(t * 2.2f, 1.0f);

    for (int r = 0; r < ROWS; ++r) {
        const float z = 1.0f + (ROWS - 1 - r) * 0.65f - zScroll * 0.65f;
        const float invZ = 1.0f / z;
        const float worldZ = (r + zScroll) * 0.7f;

        for (int c = 0; c < COLS; ++c) {
            const float worldX = (c - (COLS - 1) * 0.5f) * 1.15f;
            const float h = 0.85f * sinf(worldX * 0.85f + t * 2.4f) * cosf(worldZ - t * 1.8f) +
                            0.45f * sinf(worldX * 1.7f - worldZ * 1.3f);
            px[r][c] = static_cast<int16_t>(64.0f + worldX * 42.0f * invZ);
            py[r][c] = static_cast<int16_t>(26.0f + (1.65f - h) * 26.0f * invZ);
        }
    }

    for (int r = 0; r < ROWS; ++r) {
        for (int c = 0; c < COLS; ++c) {
            if (c + 1 < COLS) {
                if (py[r][c] >= 16 && py[r][c + 1] >= 16) {
                    display.drawLine(px[r][c], py[r][c], px[r][c + 1], py[r][c + 1], SSD1306_WHITE);
                }
            }
            if (r + 1 < ROWS) {
                if (py[r][c] >= 16 && py[r + 1][c] >= 16) {
                    display.drawLine(px[r][c], py[r][c], px[r + 1][c], py[r + 1][c], SSD1306_WHITE);
                }
            }
        }
    }
}

// ----------------------------------------------------------------------------
// Scene 5: Harmonic Lissajous Oscilloscope + Synth Spectrum Bars
// ----------------------------------------------------------------------------
void drawSceneLissajous(float t) {
    // Left half: Morphing Lissajous curve
    constexpr int STEPS = 96;
    const float fx = 3.0f;
    const float fy = 2.0f + 0.5f * sinf(t * 0.7f);
    const float phase = t * 2.2f;

    int16_t prevX = 0, prevY = 0;
    for (int i = 0; i <= STEPS; ++i) {
        const float a = (i * 2.0f * PI) / STEPS;
        const int16_t x = static_cast<int16_t>(36.0f + 28.0f * sinf(fx * a + phase));
        const int16_t y = static_cast<int16_t>(40.0f + 20.0f * sinf(fy * a));
        if (i > 0) {
            display.drawLine(prevX, prevY, x, y, SSD1306_WHITE);
        }
        prevX = x;
        prevY = y;
    }

    // Right half: 10 animated spectrum analyzer bars with falling peak dots
    static float peaks[10] = {};
    for (int b = 0; b < 10; ++b) {
        const float val = 0.5f + 0.5f * sinf(t * (3.5f + b * 0.65f) + b * 1.1f) *
                                         cosf(t * 1.7f - b * 0.4f);
        const float h = 4.0f + val * 36.0f;
        if (h > peaks[b]) peaks[b] = h;
        else peaks[b] = max(peaks[b] - 0.55f, h);

        const int16_t bx = 74 + b * 5;
        const int16_t bh = static_cast<int16_t>(h);
        display.fillRect(bx, 62 - bh, 3, bh, SSD1306_WHITE);
        display.drawFastHLine(bx, 62 - static_cast<int16_t>(peaks[b]) - 2, 3, SSD1306_WHITE);
    }
}

// ----------------------------------------------------------------------------
// Yellow Top Header Bar (Scene Name + Live FPS + Progress Bar)
// ----------------------------------------------------------------------------
const char* SCENE_NAMES[NUM_SCENES] = {
    "3D HYPERCUBE",
    "STARFIELD",
    "BAYER PLASMA",
    "METABALLS",
    "3D TERRAIN",
    "LISSAJOUS+EQ"
};

uint8_t  currentScene   = 0;
uint32_t sceneStartMs   = 0;
uint32_t lastFrameUs    = 0;
uint32_t fpsWindowStart = 0;
uint32_t frameCounter   = 0;
uint16_t measuredFps    = 0;

bool lastBtnRaw = HIGH;
bool stableBtn  = HIGH;
uint32_t lastBtnMs = 0;

void drawHeader(uint32_t nowMs) {
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    display.setCursor(2, 3);
    display.print(SCENE_NAMES[currentScene]);

    char fpsBuf[12];
    snprintf(fpsBuf, sizeof(fpsBuf), "%u FPS", measuredFps);
    int16_t x1 = 0, y1 = 0;
    uint16_t w = 0, h = 0;
    display.getTextBounds(fpsBuf, 0, 3, &x1, &y1, &w, &h);
    display.setCursor(OLED_W - static_cast<int16_t>(w) - 2, 3);
    display.print(fpsBuf);

    // Thin progress line along bottom of yellow zone (y = 14)
    const uint32_t elapsed = nowMs - sceneStartMs;
    const int16_t progW = static_cast<int16_t>(min<uint32_t>(OLED_W, (elapsed * OLED_W) / SCENE_MS));
    display.drawFastHLine(0, 14, progW, SSD1306_WHITE);
}
}  // namespace

void setup() {
    Serial.begin(115200);
    pinMode(PIN_NEXT_BTN, INPUT_PULLUP);

    Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL, I2C_FAST_HZ);
    if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
        Serial.println(F("SSD1306 init failed!"));
        return;
    }

    display.setTextWrap(false);
    initStars();
    initSinLut();

    sceneStartMs   = millis();
    fpsWindowStart = sceneStartMs;
    lastFrameUs    = micros();
}

void loop() {
    const uint32_t nowMs = millis();
    const uint32_t nowUs = micros();
    const float dt = min(0.05f, (nowUs - lastFrameUs) * 1e-6f);
    lastFrameUs = nowUs;
    const float t = nowUs * 1e-6f;

    // Optional button on GPIO3 to skip to next effect
    const bool raw = digitalRead(PIN_NEXT_BTN);
    if (raw != lastBtnRaw) {
        lastBtnRaw = raw;
        lastBtnMs = nowMs;
    }
    if ((nowMs - lastBtnMs) >= 35 && raw != stableBtn) {
        stableBtn = raw;
        if (stableBtn == LOW) {
            currentScene = (currentScene + 1) % NUM_SCENES;
            sceneStartMs = nowMs;
        }
    }

    if ((nowMs - sceneStartMs) >= SCENE_MS) {
        currentScene = (currentScene + 1) % NUM_SCENES;
        sceneStartMs = nowMs;
    }

    display.clearDisplay();

    switch (currentScene) {
        case 0: drawSceneCube(t);            break;
        case 1: drawSceneStarfield(dt, t);   break;
        case 2: drawScenePlasma(t);          break;
        case 3: drawSceneMetaballs(t);       break;
        case 4: drawSceneTerrain(t);         break;
        case 5: drawSceneLissajous(t);       break;
    }

    drawHeader(nowMs);
    display.display();

    ++frameCounter;
    if ((nowMs - fpsWindowStart) >= 500) {
        measuredFps = static_cast<uint16_t>((frameCounter * 1000UL) / (nowMs - fpsWindowStart));
        frameCounter = 0;
        fpsWindowStart = nowMs;
    }
}
