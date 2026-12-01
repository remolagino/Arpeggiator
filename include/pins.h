#pragma once

#include <Arduino.h>

// ============================================================================
// Table de brochage - Waveshare ESP32-S3-Zero (PCB V1.0)
// ============================================================================

// MIDI DIN-5 (UART1 @ 31250 bauds)
constexpr uint8_t PIN_MIDI_IN       = 1;   // UART1 RX (H11L1SM VO + pull-up 4.7k)
constexpr uint8_t PIN_MIDI_OUT      = 2;   // UART1 TX (DIN-5 pin 5 via 33 Ohm)

// Écran OLED SSD1306 128x64 I2C (bicolore : 16px jaune + 48px bleu)
constexpr uint8_t PIN_OLED_SDA      = 4;   // I2C SDA (400 kHz)
constexpr uint8_t PIN_OLED_SCL      = 5;   // I2C SCL (400 kHz)

// Encodeur rotatif EC11 (filtre RC matériel sur A/B)
constexpr uint8_t PIN_ENC_A         = 6;   // INPUT
constexpr uint8_t PIN_ENC_B         = 7;   // INPUT
constexpr uint8_t PIN_ENC_SW        = 8;   // INPUT_PULLUP (Active LOW)

// Switches Cherry MX (tous Active LOW vers GND)
constexpr uint8_t PIN_REC_SW        = 9;   // INPUT_PULLUP (REC / HOLD)
constexpr uint8_t PIN_PLAY_STOP_SW  = 10;  // INPUT_PULLUP (PLAY / STOP)
constexpr uint8_t PIN_REST_TIE_SW   = 11;  // INPUT_PULLUP (REST / TIE)

// LEDs de statut (Active HIGH, 470 Ohm vers GND)
constexpr uint8_t PIN_LED_TEMPO     = 3;   // OUTPUT
constexpr uint8_t PIN_LED_REC_HOLD  = 12;  // OUTPUT
constexpr uint8_t PIN_LED_PLAY      = 13;  // OUTPUT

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
