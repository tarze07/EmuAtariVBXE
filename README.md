# EmuAtariVBXE

Natywny emulator **Atari XL/XE** z pełną, sprzętowo zgodną emulacją karty **VBXE (VideoBoard XE — rdzeń FX 1.24 / FX 1.26)** napisany od zera w **C++20** z frontendem **SDL2**.

## Funkcjonalności

* **MOS 6502C (SALLY):** cyklowa emulacja procesora z obsługą linii `HALT` (kradzież cykli DMA / `WSYNC`), `NMI`/`IRQ`, trybu BCD NMOS oraz nieudokumentowanych opkodów.
* **Układy bazowe i rozszerzenia Atari:** `ANTIC` (Display List, wszystkie tryby `2..F`, `LMS`, `HSCROL`/`VSCROL`, `PMG DMA`, `WSYNC`, `DLI`/`VBI`), `GTIA` (Playfield, PMG, tryby GTIA 9/10/11, priorytety, kolizje, `RD5`/`TRIG3`, **głośnik konsolowy `CONSOL` bit 3** miksowany w POKEY, palety PAL/NTSC), `POKEY` + opcjonalne **Stereo POKEY** (`$D210–$D21F`), **Covox 4-kanałowy 8-bitowy DAC Stereo** (`$D600–$D603`), **R-Time 8** (zegar czasu rzeczywistego M3002 `$D5B8–$D5BF` + 8 B bateryjnego RAM-u), `PIA 6520` (`PORTA`/`PORTB`, bankowanie 130XE / RAMBO 320K / RAMBO 576K (32 banki, `--memory 576k`), linie `COMMAND` i `MOTOR`), **sprzętowa magistrala SIO 19200 baud** (`SERIN`/`SEROUT` `$D20D` + `COMMAND` dla `D1:`, z opcjonalnym przyspieszeniem HLE SIO `$E459`).
* **VBXE FX 1.24 / FX 1.26:**
  * Konfigurowalny adres bazowy (`$D640` / `$D740`), wersja rdzenia (`FX 1.24` / `FX 1.26`) oraz tryb **RAMBO A-core** (współdzielenie 256 KB VRAM z `PORTB`).
  * `512 KB` VRAM oraz okna **MEMAC A** (`4/8/16/32 KB`, osobne flagi dostępu CPU/ANTIC) i **MEMAC B** (`$4000–$7FFF`, `16 KB`).
  * `4 × 256` palet RGB (7-bit DAC na kanał, Paleta 0 = standardowa paleta Atari).
  * Silnik **XDL** (tryby Overlay: tekstowy 80-kolumnowy, `LR 160 px`, `SR 320 px`, `HR 640 px`, szerokości Narrow/Normal/Wide, `OVSCRL`) oraz **Attribute Map** (`8×1..32×32`, nadpisania PF0–PF2, palety, `CATT`, lokalny przełącznik **`RES` HiRes ↔ CCR**, `P0..P3`).
  * Mikser wideo GTIA + VBXE (`XCOLOR`, `NO_TRANS`, `TRANS15`, `OV_PRI`, `P0..P3`, sprzętowe kolizje `COLDETECT`/`COLMASK`).
  * **Blitter VBXE** (21-bajtowe bloki BCB, wszystkie 7 trybów `0..6` w tym 4-bitowy HR, maski `AND`/`XOR`, kolizje blittera, `ZOOM 1x..8x`, wzorce `PATTERN`, łańcuchy BCB, arbitraż 14 MHz i przerwania `IRQ`).
* **Media, stany, konfiguracja i eksport:** ładowanie ROM-ów Atari XL/XE OS i BASIC (w tym otwartego **AltirraOS**), plików binarnych `.XEX` (z pełną obsługą wielosegmentowego `INITAD` `$02E2` i `RUNAD` `$02E0`; wczytywanie w chwili rozruchu z `D1:` jak pod DOS-em, a długie procedury `INIT` — np. intra — działają w trakcie normalnej emulacji z obrazem i dźwiękiem), obrazów dyskietek `.ATR` (HLE SIO oraz sprzętowy SIO 19200 baud), **taśm magnetofonowych `.CAS`** (`FUJI`/`baud`/`data` sterowane linią PIA `MOTOR`), kartridży `.CAR` / `.ROM` (`8K`, `16K`, **OSS 034M / M091 / 8K**, `Williams 64K`, **SpartaDOS X 64K/128K**, `XEGS 32–128K`, **MegaCart 16K–1MB**, `Atarimax 128K/1MB`, `SIC! 128–512K`), zapis/odczyt konfiguracji **`emu_atari_vbxe.ini`** (`--config`), deterministyczny zapis/odczyt stanów `.avxs` (`F1`/`F10`, `--save-state`/`--load-state`), nagrywanie audio `.WAV` 16-bit 44.1 kHz stereo (`--dump-wav` / menu `File`) oraz zrzuty ekranu `.PPM` (`F11` / `--dump-ppm`).
* **Interfejs GUI, kontrolery, wideo i debugger live (Dear ImGui):**
  * Górny pasek menu (`File`, `System`, `VBXE`, `Video`, `Debug`, przełączany `Alt+M`) oraz wbudowana wieloplatformowa przeglądarka plików (`.XEX`, `.ATR`, `.CAS`, `.CAR`/`.ROM`, ROM-y OS/BASIC, `.avxs`).
  * Przełączanie w locie (bez restartu): PAL/NTSC, pamięć 64K/128K/320K/576K, BASIC, Stereo POKEY, **Covox**, **R-Time 8**, HLE/Hardware SIO, **Mouse as Paddle 0**, wersja i adres bazowy VBXE (`FX 1.24`/`1.26`, `$D640`/`$D740`, RAMBO A-core).
  * Tryb pełnoekranowy (**`Alt+Enter`**, `--fullscreen`), nakładka **CRT Scanlines** (`--scanlines` + suwak przezroczystości) oraz wybór filtrowania **Nearest (pixel-perfect) / Linear**.
  * Kontrolery: klawiatura Atari, **2 joysticki** (Port 0: strzałki + `R-Ctrl` / Pad 1; Port 1: Numpad `8/2/4/6` + `0` / Pad 2) oraz **Paddles `POT0–POT3`** (opcjonalne sterowanie Paddle 0 myszą: `Mouse X + LPM`, `--mouse-paddle`).
  * Debugger (`F12`): Pauza/Wznów (`F6`), Krok instrukcji (`F7`), Krok skanlinii (`F8`), Krok ramki (`F9`), Reset (`F5`), Quick Save/Load (`F1`/`F10`), rejestry **6502C** + pełny 256-opkodowy disassembler z klikalnymi **breakpointami wykonania**, **watchpointami pamięci (Read/Write)** z automatyczną pauzą, **edytor hex 64 KB RAM** z edycją bajtów w locie oraz **VBXE FX Inspector** (rejestry, MEMAC A/B, dekoder XDL, dekoder BCB, palety `4 × 256`, hex `512 KB` VRAM).
* **Weryfikacja i CI:** zestaw **42 testy GoogleTest** (w tym pełny, ~96-milionocyklowy **Klaus Dormann 6502 Functional Test**, bankowanie RAMBO 576K, bity zniekształcenia POKEY AUDC i miks stereo/mono z Covox, przerwanie POKEY „transmisja zakończona”, pobieranie danych w wysokich trybach bitmapowych ANTIC, koniec DMA obrazu ANTIC przed cyklem 105 i przewijanie pionowe, długie `INIT` w `.XEX`, deterministyczny test Save State, VBXE AttrMap `RES`, sprzętowy SIO 19200 baud + `.CAS`, głośnik GTIA, Covox 4-ch stereo, R-Time 8 RTC, mappery OSS/MegaCart/SDX, breakpointy/watchpointy, 2. joystick/Paddles i `config.ini`) uruchamiany automatycznie przez GitHub Actions (`.github/workflows/ci.yml`).

## Budowanie (Linux / macOS / Windows)

Wymagania: kompilator C++20 (`g++` / `clang++` / `MSVC`), `CMake 3.20+`, `SDL2`, `GoogleTest`. Dear ImGui pobierane jest automatycznie przez CMake `FetchContent` (można wyłączyć flagą `-DENABLE_DEBUG_UI=OFF`).

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

## Uruchamianie

```bash
# Uruchomienie wbudowanego dema VBXE z nakładką CRT Scanlines i debuggerem (F12)
./build/emu_atari_vbxe --scanlines --debug

# Uruchomienie z OS ROM / AltirraOS, pamięcią 576 KB (RAMBO 512K) i programem .XEX
./build/emu_atari_vbxe --os altirraos.rom --memory 576k --xex demo_vbxe.xex --vbxe-ver 1.26 --vbxe-base d640

# Uruchomienie kartridża .CAR/.ROM (np. SpartaDOS X + R-Time 8) lub taśmy .CAS
./build/emu_atari_vbxe --os atarixl.rom --cart sdx128.car
./build/emu_atari_vbxe --os atarixl.rom --cas game.cas --no-hle-sio

# Tryb FX 1.24 pod $D740 z RAMBO A-core, dyskietką .ATR, myszą jako Paddle 0 i pełnym ekranem
./build/emu_atari_vbxe --os atarixl.rom --atr disk.atr --vbxe-ver 1.24 --vbxe-base d740 --rambo --mouse-paddle --fullscreen

# Test wydajności, zapisu stanu, WAV i zrzutu klatki w trybie headless
./build/emu_atari_vbxe --headless 60 --dump-ppm frame.ppm --dump-wav audio.wav --save-state state.avxs
```

## Paczki do pobrania (Windows & Debian / Raspberry Pi OS)

Gotowe paczki dostępne są w zakładce [Releases](https://github.com/tarze07/EmuAtariVBXE/releases):

* **`emu-atari-vbxe-0.8.0-win64.zip`** — **Windows 10 / 11 (64-bit, wersja portable — pojedynczy plik `emu_atari_vbxe.exe` ze statycznym SDL2 i Dear ImGui)**
* **`emu-atari-vbxe_0.8.0_arm64.deb`** — **Raspberry Pi 3 / 4 / 5 / Zero 2 W (64-bit Raspberry Pi OS)**
* **`emu-atari-vbxe_0.8.0_armhf.deb`** — **Raspberry Pi 2 / 3 / 4 / Zero 2 W (32-bit Raspberry Pi OS)**
* **`emu-atari-vbxe_0.8.0_amd64.deb`** — **Debian / Ubuntu Linux (`x86_64`)**

### Uruchamianie na Windows (10 / 11 x64)

1. Pobierz i rozpakuj `emu-atari-vbxe-0.8.0-win64.zip` z [Releases](https://github.com/tarze07/EmuAtariVBXE/releases).
2. Uruchom `emu_atari_vbxe.exe` (lub `Run_Debug.bat`, aby otworzyć od razu z panelem debuggera VBXE `F12`), albo z PowerShell/CMD:

```powershell
.\emu_atari_vbxe.exe --os altirraos.rom --xex demo_vbxe.xex --stereo --scanlines
```

Samodzielne zbudowanie na Windows (Visual Studio 2022 / CMake — SDL2, Dear ImGui i GoogleTest pobierają się automatycznie):

```powershell
cmake -B build -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
cpack --config build\CPackConfig.cmake -C Release -B dist
```

### Instalacja na Raspberry Pi

```bash
# 64-bit Raspberry Pi OS (arm64)
wget https://github.com/tarze07/EmuAtariVBXE/releases/latest/download/emu-atari-vbxe_0.8.0_arm64.deb
sudo apt install ./emu-atari-vbxe_0.8.0_arm64.deb

# 32-bit Raspberry Pi OS (armhf)
wget https://github.com/tarze07/EmuAtariVBXE/releases/latest/download/emu-atari-vbxe_0.8.0_armhf.deb
sudo apt install ./emu-atari-vbxe_0.8.0_armhf.deb

# Uruchomienie (również z menu Gry / Emulator)
emu_atari_vbxe
```

### Cross-kompilacja paczek lokalnie (Linux)

```bash
./scripts/build_rpi_deb.sh  # buduje .deb (arm64, armhf, amd64) w ./dist/
./scripts/build_win64.sh    # buduje portable win64 .zip (MinGW-w64) w ./dist/
```
