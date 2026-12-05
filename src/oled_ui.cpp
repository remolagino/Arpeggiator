#include "oled_ui.h"

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "pins.h"

namespace {
Adafruit_SSD1306 display(OLED_WIDTH, OLED_HEIGHT, &Wire, -1);
}  // namespace

void OledUi::begin(uint8_t sdaPin, uint8_t sclPin, uint32_t i2cFreqHz) {
    sdaPin_ = sdaPin;
    sclPin_ = sclPin;
    i2cFreqHz_ = i2cFreqHz;

    xTaskCreatePinnedToCore(taskEntry, "OLED", 4096, this, 1, &taskHandle_, 0);
}

void OledUi::push(const UiSnapshot& snap, UiAnim anim) {
    if (taskHandle_ == nullptr) {
        return;
    }

    portENTER_CRITICAL(&mux_);
    sharedSnap_ = snap;
    sharedAnim_ = anim;
    portEXIT_CRITICAL(&mux_);

    xTaskNotifyGive(taskHandle_);
}

void OledUi::taskEntry(void* param) {
    auto* self = static_cast<OledUi*>(param);
    self->runTask();
}

void OledUi::drawCenteredTextOffset(const char* text, int16_t y, uint8_t textSize,
                                    int16_t dx, int16_t dy) {
    if (text[0] == '\0') {
        return;
    }
    display.setTextSize(textSize);
    int16_t x1 = 0, y1 = 0;
    uint16_t w = 0, h = 0;
    display.getTextBounds(text, 0, 0, &x1, &y1, &w, &h);
    const int16_t x = (OLED_WIDTH - static_cast<int16_t>(w)) / 2 + dx;
    display.setCursor(x, y + dy);
    display.print(text);
}

void OledUi::drawGateBarOffset(uint8_t percent, int16_t dx, int16_t dy) {
    const int16_t barX = 10 + dx;
    const int16_t barY = 53 + dy;
    constexpr int16_t barW = 108;
    constexpr int16_t barH = 7;

    display.drawRect(barX, barY, barW, barH, SSD1306_WHITE);
    const int16_t fillW = ((barW - 4) * percent) / 100;
    if (fillW > 0) {
        display.fillRect(barX + 2, barY + 2, fillW, barH - 4, SSD1306_WHITE);
    }
}

void OledUi::drawStatusBar(const UiSnapshot& snap) {
    // Clear yellow band (y = 0..15) so vertical slides are cleanly masked underneath
    display.fillRect(0, 0, OLED_WIDTH, 16, SSD1306_BLACK);
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);

    display.setCursor(2, 4);
    display.print(snap.statusLeft);

    int16_t x1 = 0, y1 = 0;
    uint16_t w = 0, h = 0;
    display.getTextBounds(snap.statusRight, 0, 4, &x1, &y1, &w, &h);
    display.setCursor(OLED_WIDTH - static_cast<int16_t>(w) - 2, 4);
    display.print(snap.statusRight);
}

void OledUi::drawBlueZone(const UiSnapshot& snap, int16_t dx, int16_t dy) {
    display.setTextColor(SSD1306_WHITE);
    if (snap.gateBar >= 0) {
        drawCenteredTextOffset(snap.main, 22, 3, dx, dy);
        drawGateBarOffset(static_cast<uint8_t>(snap.gateBar), dx, dy);
    } else if (snap.sub[0] != '\0') {
        drawCenteredTextOffset(snap.title, 18, 1, dx, dy);
        drawCenteredTextOffset(snap.main, 30, snap.mainSize, dx, dy);
        drawCenteredTextOffset(snap.sub, 52, 1, dx, dy);
    } else {
        drawCenteredTextOffset(snap.title, 19, 1, dx, dy);
        drawCenteredTextOffset(snap.main, 34, snap.mainSize, dx, dy);
    }
}

void OledUi::renderStatic(const UiSnapshot& snap) {
    display.clearDisplay();
    drawBlueZone(snap, 0, 0);
    drawStatusBar(snap);
    display.display();
}

void OledUi::runTask() {
    Wire.begin(sdaPin_, sclPin_, i2cFreqHz_);
    if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_I2C_ADDR)) {
        Serial.println(F("ERROR: SSD1306 init failed on Core 0!"));
        vTaskDelete(nullptr);
        return;
    }

    display.setTextWrap(false);
    ready_ = true;

    UiSnapshot prevSnap{};
    bool hasPrev = false;

    for (;;) {
        // Sleep at 0% CPU until Core 1 signals a UI update
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        UiSnapshot nextSnap;
        UiAnim anim;
        portENTER_CRITICAL(&mux_);
        nextSnap = sharedSnap_;
        anim = sharedAnim_;
        sharedAnim_ = UiAnim::NONE;
        portEXIT_CRITICAL(&mux_);

        if (!hasPrev || anim == UiAnim::NONE) {
            renderStatic(nextSnap);
            prevSnap = nextSnap;
            hasPrev = true;
            continue;
        }

        // Smooth cubic ease-out transition (~85-100 ms total at 800 kHz I2C)
        constexpr int ANIM_STEPS = 6;
        for (int step = 1; step <= ANIM_STEPS; ++step) {
            const float t = static_cast<float>(step) / static_cast<float>(ANIM_STEPS);
            const float inv = 1.0f - t;
            const float eased = 1.0f - inv * inv * inv;  // ease-out cubic

            display.clearDisplay();

            if (anim == UiAnim::SLIDE_UP) {
                const int16_t off = static_cast<int16_t>(eased * 48.0f + 0.5f);
                drawBlueZone(prevSnap, 0, -off);
                drawBlueZone(nextSnap, 0, 48 - off);
            } else if (anim == UiAnim::SLIDE_DOWN) {
                const int16_t off = static_cast<int16_t>(eased * 48.0f + 0.5f);
                drawBlueZone(prevSnap, 0, off);
                drawBlueZone(nextSnap, 0, off - 48);
            } else if (anim == UiAnim::SLIDE_LEFT) {
                const int16_t off = static_cast<int16_t>(eased * 128.0f + 0.5f);
                drawBlueZone(prevSnap, -off, 0);
                drawBlueZone(nextSnap, 128 - off, 0);
            } else if (anim == UiAnim::SLIDE_RIGHT) {
                const int16_t off = static_cast<int16_t>(eased * 128.0f + 0.5f);
                drawBlueZone(prevSnap, off, 0);
                drawBlueZone(nextSnap, off - 128, 0);
            }

            drawStatusBar(nextSnap);
            display.display();

            // If Core 1 queued a fresher update mid-animation, jump straight to it!
            if (step < ANIM_STEPS && ulTaskNotifyTake(pdTRUE, 0) > 0) {
                xTaskNotifyGive(taskHandle_);
                break;
            }
        }

        prevSnap = nextSnap;
        hasPrev = true;
    }
}
