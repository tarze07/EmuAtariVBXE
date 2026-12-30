# EmuAtariVBXE

Natywny emulator **Atari XL/XE** z pełną, sprzętowo zgodną emulacją karty **VBXE (VideoBoard XE — rdzeń FX 1.24 / FX 1.26)** napisany od zera w **C++20** z frontendem **SDL2**.

## Funkcjonalności

* **MOS 6502C (SALLY):** cyklowa emulacja procesora z obsługą linii `HALT` (kradzież cykli DMA / `WSYNC`), `NMI`/`IRQ`, trybu BCD NMOS oraz nieudokumentowanych opkodów.
* **Atari XL/XE:** `ANTIC` (Display List, wszystkie tryby `2..F`, `LMS`, `HSCROL`/`VSCROL`, `PMG DMA`, `WSYNC`, `DLI`/`VBI`), `GTIA` (Playfield, PMG, tryby GTIA 9/10/11, priorytety, kolizje, palety PAL/NTSC), `POKEY` (4 kanały audio z polilicznikami 4/5/9/17-bit, timery IRQ, `RANDOM`, klawiatura), `PIA 6520` (`PORTA`/`PORTB`, bankowanie 130XE / RAMBO 320K).
* **VBXE FX 1.24 / FX 1.26:**
  * Konfigurowalny adres bazowy (`$D640` / `$D740`), wersja rdzenia (`FX 1.24` / `FX 1.26`) oraz tryb **RAMBO A-core** (współdzielenie 256 KB VRAM z `PORTB`).
  * `512 KB` VRAM oraz okna **MEMAC A** (`4/8/16/32 KB`, osobne flagi dostępu CPU/ANTIC) i **MEMAC B** (`$4000–$7FFF`, `16 KB`).
  * `4 × 256` palet RGB (7-bit DAC na kanał, Paleta 0 = standardowa paleta Atari).
  * Silnik **XDL** (tryby Overlay: tekstowy 80-kolumnowy, `LR 160 px`, `SR 320 px`, `HR 640 px`, szerokości Narrow/Normal/Wide, `OVSCRL`) oraz **Attribute Map** (`8×1..32×32`, nadpisania PF0–PF2, palety, `CATT`, `P0..P3`).
  * Mikser wideo GTIA + VBXE (`XCOLOR`, `NO_TRANS`, `TRANS15`, `OV_PRI`, `P0..P3`, sprzętowe kolizje `COLDETECT`/`COLMASK`).
  * **Blitter VBXE** (21-bajtowe bloki BCB, wszystkie 7 trybów `0..6` w tym 4-bitowy HR, maski `AND`/`XOR`, kolizje blittera, `ZOOM 1x..8x`, wzorce `PATTERN`, łańcuchy BCB, arbitraż 14 MHz i przerwania `IRQ`).
* **Media i eksport:** ładowanie ROM-ów Atari XL/XE OS i BASIC (w tym otwartego **AltirraOS**), plików binarnych `.XEX` (z pełną obsługą wielosegmentowego `INITAD` `$02E2` i `RUNAD` `$02E0`), obrazów dyskietek `.ATR` (HLE SIO) oraz zrzutów ekranu `.PPM` (`F11` / `--dump-ppm`).
* **Wbudowany debugger live (Dear ImGui, `F12`):**
  * Sterowanie wykonaniem: Pauza/Wznów (`F6`), Krok instrukcji (`F7`), Krok skanlinii (`F8`), Krok ramki (`F9`), Reset (`F5`).
  * Rejestry **6502C** + pełny 256-opkodowy disassembler.
  * **VBXE FX Inspector:** rejestry, aktywne mapowanie **MEMAC A/B**, dekoder listy **XDL**, dekoder łańcucha **Blitter BCB**, wizualny podgląd `4 × 256` palet oraz podgląd hex `512 KB` VRAM.
* **Weryfikacja:** zestaw **20 testów GoogleTest**, w tym pełny, ~96-milionocyklowy **Klaus Dormann 6502 Functional Test**.

## Budowanie (Linux / macOS / Windows)

Wymagania: kompilator C++20 (`g++` / `clang++` / `MSVC`), `CMake 3.20+`, `SDL2`, `GoogleTest`. Dear ImGui pobierane jest automatycznie przez CMake `FetchContent` (można wyłączyć flagą `-DENABLE_DEBUG_UI=OFF`).

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

## Uruchamianie

```bash
# Uruchomienie wbudowanego dema VBXE z otwartym debuggerem (F12 przełącza nakładkę)
./build/emu_atari_vbxe --debug

# Uruchomienie z OS ROM / AltirraOS i programem .XEX lub dyskietką .ATR
./build/emu_atari_vbxe --os altirraos.rom --xex demo_vbxe.xex --vbxe-ver 1.26 --vbxe-base d640

# Tryb FX 1.24 pod $D740 z RAMBO A-core
./build/emu_atari_vbxe --os atarixl.rom --atr disk.atr --vbxe-ver 1.24 --vbxe-base d740 --rambo

# Test wydajności, determinizmu i zrzutu klatki w trybie headless
./build/emu_atari_vbxe --headless 60 --dump-ppm frame.ppm
```
