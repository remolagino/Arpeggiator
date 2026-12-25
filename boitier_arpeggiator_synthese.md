# Synthèse — Boîtier `Arpeggiator_Boitier` (Fusion 360 & Impression 3D)

> Compilation issue des conversations :
> - [Fusion360](conversation://5c312db1-93d6-4772-9dbd-96e76cad1cf1) *(conception complète dans Fusion 360, exports 3MF, slicing Cura, correction du bug `X0 Y0`)*
> - [Réparation Hotend Sidewinder X1](conversation://7398917b-7b6d-444c-afe1-02874ef2f961) *(retours d'impression PETG et bouchage sur les supports de `Capot_Superieur`)*
> - [Reprise Boitier Fusion 360](conversation://a012bc8a-5072-48b3-8d70-09f874317857) *(nouvelle conversation dédiée pour la suite)*
> - [Midi USB Et PCB](conversation://8d679328-fb0d-49de-8185-be1b4809a199) *(avancées PCB / firmware à garder en cohérence)*

---

## 1. Source PCB (EasyEDA Pro)
- **Projet EasyEDA Pro** : `Personal/Arpeggiator`
- **PCB** : **`100 × 100 mm`** (coins arrondis `R = 1,27 mm`), 4 trous de fixation **M3** aux coins (`SCREW1..4`).
- **Face arrière (bord haut)** :
  - 2 prises **MIDI DIN 5 broches** (`CN1`, `CN2` — `DIN-504-M10`)
  - **ESP32-S3-Zero** (`U4`) avec son port **USB-C**
- **Façade supérieure** :
  - **Écran OLED 0,96"** déporté sur connecteur 4 broches (`H1` à `X = 54,36 mm`, `Y = -25,40 mm`)
  - **Encodeur rotatif avec poussoir** (`U3` — `PEC11R-4215K-S0024`), bouton **`Ø 14,5 mm`**
  - **3 switches Cherry MX** (`PLAY_STOP_SW`, `REC_SW`, `REST_TIE_SW`, pas `19,3 mm`) avec **keycaps profil MA** (`18,1 × 18,1 × 12,5 mm`)
  - **4 LEDs 5 mm** (`LED_PWR`, `LED_TEMPO`, `LED_REC_HOLD`, `LED_PLAY`)

---

## 2. Architecture Fusion 360 (`Arpeggiator_Boitier`)
- **Encombrement global** : **`108 × 108 × 31 mm`**, couleurs unies sans texture, **0 interférence** entre pièces.
- **Composants séparés** :
  1. **`Coque_Inferieure`** *(bleu ardoise, `108 × 108 × 15,6 mm`, ~`42 cm³`)*
     - Parois `2,8 mm`, fond `2,4 mm`, coins `R = 5 mm`, chanfrein inférieur `0,8 mm` anti-« pied d'éléphant ».
     - Paroi arrière rapprochée à **`0,5 mm`** du bord du PCB (épaisseur **`2,5 mm`**).
     - **4 colonnettes M3** (`H = 4,0 mm` sous le PCB) aux cotes de `SCREW1..4`, trous traversants `Ø 3,4 mm`, **lamages `Ø 6,4 × 3,2 mm`** dessous.
     - Lèvre périphérique d'emboîtement (`1,6 mm`, jeu FDM **`0,25 mm`**).
     - Découpes arrière inférieures débouchantes à cheval sur le plan de joint (`Z = 12,5 mm`).
  2. **`Capot_Superieur`** *(gris clair, 1 seul solide propre, ~`42,8 cm³`)*
     - Feuillure d'alignement avec jeu **`0,25 mm`**.
     - **4 bossages M3** descendant en appui sur le dessus du PCB (`avant-trous Ø 2,75 mm` sur `16 mm`).
     - **Profil ergonomique en 3 zones** :
       - **Plat arrière (`Z = 31,0 mm`)** au-dessus des prises MIDI DIN (`20 mm`).
       - **Pente douce (`12,1°`, ramenée depuis `15,3°` après relèvement de l'avant)** :
         - Fenêtre **OLED 0,96"** (`24,5 × 13,5 mm`) perpendiculaire à la pente.
         - **Réceptacle clipsable OLED** intégré sous le capot (`28 × 28,6 mm`, passage câble `14 mm` vers `H1`). Adapté pour **PLA** : parois latérales souples **`1,2 mm`**, ergots de retenue **`0,5 mm`**.
       - **Plat avant (`Z = 22,0 mm`, relevé depuis `19,5 mm`)** + **zone plate horizontale autour de l'encodeur** au même niveau `22,0 mm`.
         - Base des keycaps MA (`Z = 19,5 mm`) : rentre de **`2,5 mm`** sous la façade (`10,0 mm` de dépassement au repos, `6,0 mm` en fin de course).
         - **Fenêtre 3 touches Cherry MX** : rectangle à **angles droits (sans arrondi)**, jeu réduit à **`0,5 mm`** par côté (**`57,7 × 19,1 mm`**).
         - **Grand congé bord gauche** : **`R = 12 mm`** entre la transition arrière (`Y = -21 mm`) et la marche/pente.
         - **Congés d'adoucissement** : transitions de pente `R = 3 mm`, pourtour supérieur `R = 2 mm`.
     - **Ouverture encodeur `U3`** : **`Ø 16,5 mm`** (pour bouton **`Ø 14,5 mm`**, jeu radial `1,0 mm`).
     - **Découpes arrière débouchantes** : 2× **MIDI DIN** (`Ø 17,5 mm`) + **USB-C** (`14 × 8,5 mm`).
     - **4 cheminées LED anti-fuite intégrées** : `Ø ext 8,4 mm` (paroi `1,6 mm`), alésage **`Ø 5,2 mm`**, descendant jusqu'à **`Z = 15,0 mm`** (`7,0 mm` au-dessus du PCB) pour coiffer les dômes LED (`8,6 mm`).
     - **2 jupes anti-pollution lumineuse** :
       - `Jupe_AntiLumiere_Encodeur` : `Ø int 16,0 mm` / `Ø ext 19,0 mm` (paroi `1,5 mm`), descend de `4,6 mm` jusqu'à `Z = 15,0 mm`.
       - `Jupe_AntiLumiere_CherryMX` : paroi `1,4 mm` autour de la fenêtre `57,7 × 19,1 mm`, descend de `8,1 mm` jusqu'à `Z = 11,5 mm`.
  3. **`PCB_Arpeggiator_Ref`** & **`Guides_Lumiere_Ref`** *(composants de référence à masquer avant export)*

---

## 3. Visserie & Guides de lumière (BOM mécanique)
- **Fixation du boîtier (`Coque_Inferieure` → `Capot_Superieur`)** : **4× M3 × 20 mm** (ou M3 × 25 mm) tête cylindrique, vissées par le dessous à travers `SCREW1..4`.
- **Guides de lumière (`Ø 5,0 mm` PMMA / polycarbonate, à couper à longueur)** :
  - `LED_REC_HOLD` & `LED_PLAY` : **`5,4 mm`** *(ou `6–6,5 mm` si tu veux les faire dépasser)*
  - `LED_TEMPO` : **`9,4 mm`** *(léger biseau à `12°`)*
  - `LED_PWR` : **`14,4 mm`**
  - Finition : bas côté LED poncé à l'eau **`800 → 1500 → 2000`** (+ polish), haut visible dépoli *frosty* au **`400`**.

---

## 4. Fichiers exportés
- **3MF source** :
  - [Coque_Inferieure.3mf](file:///C:/Users/remol/Downloads/Coque_Inferieure.3mf) / [scratch/arpeggiator/Coque_Inferieure.3mf](file:///C:/Users/remol/.gemini/antigravity/scratch/arpeggiator/Coque_Inferieure.3mf) (`42,5 Ko`)
  - [Capot_Superieur.3mf](file:///C:/Users/remol/Downloads/Capot_Superieur.3mf) / [scratch/arpeggiator/Capot_Superieur.3mf](file:///C:/Users/remol/.gemini/antigravity/scratch/arpeggiator/Capot_Superieur.3mf) (`283,6 Ko`)
- **G-codes** :
  - [ASX1_Arpeggiator_Boitier.gcode](file:///C:/Users/remol/Documents/Cura/ASX1_Arpeggiator_Boitier.gcode) *(PLA optimisé : `14 h 30 min`, `124,5 g` vs `20 h 53 min` avant optimisation)*
  - [ASX1_Capot_Superieur.gcode](file:///c:/Users/remol/Downloads/ASX1_Capot_Superieur.gcode) *(PETG, `10 h`, `27,1 m`)*

---

## 5. Retours d'impression & réglages Cura (Sidewinder X1 + Titan All-Metal)
- **Incident PETG / bouchage** : un bouchage survenu à la **18e couche** de `Capot_Superieur` (beaucoup de supports → beaucoup de petites rétractions). Sur heatbreak Titan all-metal, garder une rétraction courte (`0,4–0,7 mm`), température suffisante (`240 °C` PETG / `210–215 °C` PLA) et vérifier le refroidissement du radiateur.
- **Bug de grands trajets vers `X0.00 Y0.00` (corrigé)** :
  - Causé dans Cura 5.14.1 par la combinaison `retraction_hop_enabled = True` + `support_z_distance = 0,3 mm` (non multiple de `0,2 mm`) + `retraction_combing = noskin`.
  - **Fix appliqué** dans le profil **`Standard Quality Black PETG`** : `retraction_hop_enabled = False`.
- **Cible fabrication finale** : **JLC3DP** (Nylon **PA12 SLS / MJF** recommandé, ou résine) après validation finale du montage à blanc avec le vrai PCB reçu.

---

## 6. Points restants à vérifier après montage à blanc avec le vrai PCB
- Vérifier l'alignement réel **USB-C / MIDI DIN**, le maintien des **4 vis M3×20/25** et le clipsage de l'**OLED 0,96"** dans son réceptacle.
- Vérifier la hauteur/jeu réel des **3 keycaps MA** (`57,7 × 19,1 mm`) et du **bouton d'encodeur `Ø 14,5 mm`** (`Ø 16,5 mm`).
- Éventuel ajout de **gravures / marquages façade** (`PLAY`, `REC`, `REST/TIE`, `MIDI IN/OUT`, `USB`) et d'emplacements de **patins caoutchouc** sous `Coque_Inferieure` avant l'export `.step` final pour **JLC3DP**.
