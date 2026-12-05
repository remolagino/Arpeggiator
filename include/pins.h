#pragma once

#include <Arduino.h>

// ============================================================================
// Table de brochage - Waveshare ESP32-S3-Zero (PCB V1.0 - Schéma 2026-12-04)
// ============================================================================

// Switches Cherry MX (tous Active LOW vers GND)
constexpr uint8_t PIN_PLAY_STOP_SW  = 1;   // IO1  - INPUT_PULLUP (PLAY / STOP)
constexpr uint8_t PIN_REC_SW        = 8;   // IO8  - INPUT_PULLUP (REC / HOLD)
constexpr uint8_t PIN_REST_TIE_SW   = 10;  // IO10 - INPUT_PULLUP (REST / TIE)

// Encodeur rotatif EC11 (PEC11R, filtre RC matériel 10k/1k/100nF sur A/B)
constexpr uint8_t PIN_ENC_B         = 2;   // IO2  - INPUT
constexpr uint8_t PIN_ENC_SW        = 3;   // IO3  - INPUT_PULLUP (Active LOW)
constexpr uint8_t PIN_ENC_A         = 4;   // IO4  - INPUT

// Écran OLED SSD1306 128x64 I2C (bicolore : 16px jaune + 48px bleu)
constexpr uint8_t PIN_OLED_SCL      = 5;   // IO5  - I2C SCL (400 kHz)
constexpr uint8_t PIN_OLED_SDA      = 6;   // IO6  - I2C SDA (400 kHz)

// LEDs de statut (Active HIGH, 470 Ohm vers GND)
constexpr uint8_t PIN_LED_REC_HOLD  = 7;   // IO7  - OUTPUT
constexpr uint8_t PIN_LED_PLAY      = 9;   // IO9  - OUTPUT
constexpr uint8_t PIN_LED_TEMPO     = 11;  // IO11 - OUTPUT

// MIDI DIN-5 (UART1 @ 31250 bauds)
constexpr uint8_t PIN_MIDI_OUT      = 12;  // IO12 - UART1 TX (DIN-5 pin 5 via 33 Ohm)
constexpr uint8_t PIN_MIDI_IN       = 13;  // IO13 - UART1 RX (H11L1SM VO + pull-up 4.7k)

// LED RGB intégrée à la carte Waveshare (WS2812, non utilisée par défaut)
constexpr uint8_t PIN_ONBOARD_RGB   = 21;

// ============================================================================
// Constantes matérielles
// ============================================================================

constexpr uint32_t MIDI_BAUD_RATE   = 31250;
constexpr uint8_t  OLED_WIDTH       = 128;
constexpr uint8_t  OLED_HEIGHT      = 64;
constexpr uint8_t  OLED_I2C_ADDR    = 0x3C;
constexpr uint32_t OLED_I2C_FREQ    = 400000;

// ============================================================================
// Broches actives selon l'environnement (Breadboard USB-MIDI vs PCB V1.0)
// ============================================================================
#if defined(USE_USB_MIDI)
constexpr uint8_t ACTIVE_OLED_SCL     = 1;
constexpr uint8_t ACTIVE_OLED_SDA     = 2;
constexpr uint8_t ACTIVE_ENC_SW       = 3;
constexpr uint8_t ACTIVE_REC_SW       = 4;
constexpr uint8_t ACTIVE_PLAY_STOP_SW = 5;
constexpr uint8_t ACTIVE_REST_TIE_SW  = 6;
constexpr uint8_t ACTIVE_ENC_A        = 7;
constexpr uint8_t ACTIVE_ENC_B        = 8;
constexpr uint8_t ACTIVE_LED_PLAY     = 9;
constexpr uint8_t ACTIVE_LED_REC_HOLD = 10;
constexpr uint8_t ACTIVE_LED_TEMPO    = 11;
constexpr bool    ACTIVE_ENC_PULLUP   = true;   // Breadboard sans pull-up externe
#else
constexpr uint8_t ACTIVE_OLED_SCL     = PIN_OLED_SCL;
constexpr uint8_t ACTIVE_OLED_SDA     = PIN_OLED_SDA;
constexpr uint8_t ACTIVE_ENC_SW       = PIN_ENC_SW;
constexpr uint8_t ACTIVE_REC_SW       = PIN_REC_SW;
constexpr uint8_t ACTIVE_PLAY_STOP_SW = PIN_PLAY_STOP_SW;
constexpr uint8_t ACTIVE_REST_TIE_SW  = PIN_REST_TIE_SW;
constexpr uint8_t ACTIVE_ENC_A        = PIN_ENC_A;
constexpr uint8_t ACTIVE_ENC_B        = PIN_ENC_B;
constexpr uint8_t ACTIVE_LED_PLAY     = PIN_LED_PLAY;
constexpr uint8_t ACTIVE_LED_REC_HOLD = PIN_LED_REC_HOLD;
constexpr uint8_t ACTIVE_LED_TEMPO    = PIN_LED_TEMPO;
constexpr bool    ACTIVE_ENC_PULLUP   = false;  // PCB V1.0 a des pull-up 10k + filtre RC
#endif
