# Contrôleur MIDI Arpégiateur / Séquenceur (ESP32-S3-Zero)

## 1. Vue d'ensemble du projet
Contrôleur MIDI autonome (format PCB 100 × 100 mm) conçu pour piloter des synthétiseurs **monophoniques et duophoniques** via MIDI DIN-5 standard.
Il combine un **arpégiateur** (avec mode HOLD/Latch) et un **séquenceur pas-à-pas** (avec gestion des silences et des liaisons/glides), le tout piloté par une interface minimaliste centrée sur le réglage rapide du **Gate %**.

---

## 2. Architecture Matérielle & Brochage (Validé sur PCB V1.0)

* **MCU :** Waveshare ESP32-S3-Zero (`ESP32-S3FH4R2` : Dual-Core 240 MHz, 4 Mo Flash, **2 Mo QSPI PSRAM**, USB-C natif).
* **Écran :** OLED 0,96" SSD1306 I2C (128 × 64 px, adresse `0x3C`), **bicolore** :
  * Bandeau supérieur : **16 pixels jaunes** (barre d'état).
  * Zone inférieure : **48 pixels bleus** (affichage principal).
* **MIDI :** DIN-5 IN (isolation galvanique via `H11L1SM` + diode `1N4148` + pull-up `4,7 kΩ`) et DIN-5 OUT (3,3 V avec `10 Ω` / `33 Ω`).

### Table de brochage (ESP32-S3-Zero — PCB V1.0 commandé le 2026-12-04)

| Signal | GPIO | Direction / Mode | Détails matériels |
| :--- | :---: | :--- | :--- |
| `PLAY_STOP_SW` | **GPIO1** | `INPUT_PULLUP` | Switch Cherry MX (`PLAY / STOP`), **Active LOW** vers `GND` |
| `ENC_B` | **GPIO2** | `INPUT` | Encodeur EC11 voie B (filtre RC matériel `10 kΩ` pull-up + `1 kΩ` / `100 nF`) |
| `ENC_SW` | **GPIO3** | `INPUT_PULLUP` | Bouton poussoir EC11, **Active LOW** vers `GND` |
| `ENC_A` | **GPIO4** | `INPUT` | Encodeur EC11 voie A (filtre RC matériel `10 kΩ` pull-up + `1 kΩ` / `100 nF`) |
| `OLED_SCL` | **GPIO5** | `I2C SCL` | Bus I2C 400 kHz |
| `OLED_SDA` | **GPIO6** | `I2C SDA` | Bus I2C 400 kHz |
| `LED_REC_HOLD` | **GPIO7** | `OUTPUT` | Active HIGH, résistance série `470 Ω` vers `GND` |
| `REC_SW` | **GPIO8** | `INPUT_PULLUP` | Switch Cherry MX (`REC / HOLD`), **Active LOW** vers `GND` |
| `LED_PLAY` | **GPIO9** | `OUTPUT` | Active HIGH, résistance série `470 Ω` vers `GND` |
| `REST_TIE_SW` | **GPIO10** | `INPUT_PULLUP` | Switch Cherry MX (`REST / TIE`), **Active LOW** vers `GND` |
| `LED_TEMPO` | **GPIO11** | `OUTPUT` | Active HIGH, résistance série `470 Ω` vers `GND` |
| `MIDI_OUT` | **GPIO12** | `UART1 TX` | Vers DIN-5 pin 5 via `33 Ω` (pin 4 au `3V3` via `10 Ω`) |
| `MIDI_IN` | **GPIO13** | `UART1 RX` | Sortie `H11L1SM` (`VO`) avec pull-up externe `4,7 kΩ` |

*(Note : `GPIO21` pilote la LED RGB WS2812 intégrée à la carte Waveshare, non utilisée par défaut).*

---

## 3. Environnement de développement (PlatformIO / Arduino)

Configuration recommandée pour `platformio.ini` :
* **Platform :** `espressif32`
* **Framework :** `arduino`
* **Board :** `esp32-s3-devkitc-1` (ou définition compatible ESP32-S3FH4R2)
* **Build flags critiques :**
  * `-DARDUINO_USB_MODE=1`
  * `-DARDUINO_USB_CDC_ON_BOOT=1` (pour le port série de debug sur USB-C)
  * `-DBOARD_HAS_PSRAM` avec `board_build.arduino.memory_type = qio_qspi` (**impératif** : PSRAM QSPI sur le `FH4R2`, ne pas utiliser OPI).
* **Bibliothèques suggérées :** `Adafruit SSD1306`, `Adafruit GFX Library` (MIDI géré directement sur `Serial1` à `31250` bauds, `SERIAL_8N1`, `RX=1`, `TX=2`).

---

## 4. Interface Utilisateur (OLED & Contrôles)

### Hiérarchie "Gate-First" sur l'OLED bicolore
* **Bandeau jaune (0–15 px, petite police) :**
  * Gauche : Mode actif (`ARP` ou `SEQ`) + état (`HOLD`, `REC`, `PLAY`, ou compteur de pas `04/16`).
  * Droite : Tempo permanent en petit (`120 BPM`).
* **Zone bleue (16–63 px, grande police) :**
  * Par défaut : affiche le **Gate %** en très gros (`10%` à `95%`, ou `LEGATO` à `100%`).
  * Lors de la navigation dans le menu : affiche le paramètre en cours d'édition.

### Navigation à l'encodeur EC11
* **Écran par défaut (`UI_GATE`) :** La rotation ajuste le `Gate %` (par pas de 5%, de 10% à 100%/LEGATO).
* **Clic 1 (`UI_BPM`) :** La rotation ajuste le `BPM` (`40` à `240`).
* **Clic 2 (`UI_ARP_DIR`) :** Uniquement en mode `ARP` (sauté en mode `SEQ`). La rotation choisit la direction : `UP`, `DOWN`, `UP/DOWN EXCL`, `UP/DOWN INCL`, `DOWN/UP EXCL`, `DOWN/UP INCL`, `RANDOM`.
* **Clic 3 (`UI_MODE_SELECT`) :** La rotation bascule entre `ARP` et `SEQ` (coupe impérativement toute note active via `Note Off` lors du changement de mode).
* **Auto-retour :** Après **2500 ms** d'inactivité (aucune rotation ni clic), l'interface revient automatiquement sur `UI_GATE`.

### Rôle des 3 Switches Cherry MX (tous Active LOW)
1. **`REC_SW` (`GPIO9`) :**
   * En mode `ARP` : Active/désactive **HOLD (Latch)**.
   * En mode `SEQ` : Appui court = arme/désarme l'enregistrement pas-à-pas ; appui long (~1 s) = efface la séquence.
2. **`PLAY_STOP_SW` (`GPIO10`) :**
   * Lance ou arrête la lecture (envoie un `Note Off` immédiat sur les notes actives à l'arrêt pour éviter les notes bloquées).
3. **`REST_TIE_SW` (`GPIO11`) :**
   * En enregistrement `SEQ` : Appui court = insère un silence (`REST`) ; appui long = lie le pas précédent au suivant (`TIE` / glide).

### Comportement des 3 LEDs de statut
* **`LED_REC_HOLD` (`GPIO12`) :** Allumée fixe si `REC` (SEQ) ou `HOLD` (ARP) est actif.
* **`LED_PLAY` (`GPIO13`) :** Allumée fixe pendant la lecture (`PLAY`).
* **`LED_TEMPO` (`GPIO3`) :** Impulsion brève non-bloquante (~25 ms) à chaque **noire** (tous les 4 pas de double-croche).

---

## 5. Contraintes techniques & Architecture logicielle
1. **Zéro `delay()` dans `loop()` :** Tout le timing MIDI, les impulsions LED et les timeouts UI doivent être non-bloquants (basés sur `micros()` pour l'horloge MIDI/Gate et `millis()` pour l'UI/debounce).
2. **Décodage EC11 :** Utiliser une **table d'états en quadrature (Code Gray)** sur interruption (`CHANGE` sur `GPIO6`/`GPIO7`) ou le périphérique matériel `PCNT` de l'ESP32-S3, en comptant 4 transitions par cran mécanique.
3. **Gestion Mono/Duophonique & Legato :**
   * En mode `LEGATO` (Gate = 100%) ou sur un pas `TIE`, envoyer le nouveau `Note On` **avant** le `Note Off` de la note précédente afin de déclencher le glide/portamento des synthés analogiques sans redéclencher l'enveloppe.
   * Prévoir un suivi propre des notes actives (buffer de 1 à 2 notes pour le duophonique) afin de garantir qu'aucune note ne reste bloquée lors d'un `STOP`, d'un changement de mode ou d'un relâchement de `HOLD`.
4. **MIDI IN :** Lire `Serial1` en continu (parsing temps réel des `Note On` / `Note Off` et éventuellement `MIDI Clock` si besoin plus tard).