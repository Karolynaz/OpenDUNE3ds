<h1 align="center">OpenDUNE3ds (Dune II for Nintendo 3DS &amp; Nintendo DSi)</h1>

<p align="center">
  <strong>The 1992 godfather of real-time strategy, rebuilt around Nintendo 3DS and Nintendo DSi dual screens and modern handheld controls.</strong>
</p>

<p align="center">
  <a href="https://github.com/Karolynaz/OpenDUNE3ds/releases/latest"><strong>Download Latest Release (.cia, .3dsx &amp; .nds)</strong></a>
  &nbsp;·&nbsp;
  <a href="#screenshots">Screenshots</a>
  &nbsp;·&nbsp;
  <a href="#installation">Installation</a>
  &nbsp;·&nbsp;
  <a href="#controls">Controls</a>
  &nbsp;·&nbsp;
  <a href="#whats-next">What's Next?</a>
</p>

---

If you grew up conquering Arrakis in *Dune II: The Building of a Dynasty*, you know two things about it: it invented the modern RTS blueprint, and playing it with 1992 single-unit clicks on a tiny cramped screen does *not* age gracefully.

**OpenDUNE3ds** brings Westwood's classic to the Nintendo 3DS (based on [OpenDUNE](https://github.com/OpenDUNE/OpenDUNE)) without forcing a desktop interface onto a handheld. The **top 400 × 240 screen** is dedicated entirely to the battlefield—no clutter, no squeezed sidebars—while the **bottom 320 × 240 touchscreen** becomes a true command dashboard with a live touch-draggable radar, credits and power readouts, squad health cards, unit/building portraits, and redesigned production menus.

Whether you are deploying Atreides Sonic Tanks, sneaking Ordos Deviators, or arming a Harkonnen Death Hand from your Palace on Level 9, everything is tuned so you can command an entire desert army comfortably from the couch.

---

## Screenshots

All screenshots below were captured directly from the Nintendo 3DS build running in emulation (including late-game Level 9 saves).

### Title Screen & House Selection

| Title Screen | House Selection |
| :---: | :---: |
| ![Title Screen](docs/screenshots/title.png) | ![House Selection](docs/screenshots/house_selection.png) |

### Gameplay

| Dual Screen Gameplay | Multi-Unit Selection |
| :---: | :---: |
| ![Dual Screen Gameplay](docs/screenshots/dual_screen_gameplay.png) | ![Multi-Unit Selection](docs/screenshots/gameplay_tanks.png) |

### Building Construction, Buying Tanks & House Palace

| Construction Yard Menu | Heavy Factory | House Palace & Superweapon |
| :---: | :---: | :---: |
| ![Construction Yard Menu](docs/screenshots/construction_menu.png) | ![Heavy Factory Tank Menu](docs/screenshots/factory_tanks.png) | ![Harkonnen Palace](docs/screenshots/palace.png) |
| *Custom dual-screen CHOAM construction UI* | *Ordering Devastator from the Heavy Factory* | *Superweapon* |

---

## Quality-of-Life & 3DS-Native Features

Classic Dune II required selecting and moving units one by one. This port keeps the authentic 1992 gameplay and original art while layering in modern RTS conveniences designed specifically for the 3DS:

- **Multi-Unit & Quick Squad Selection**
  - **Box select** an entire strike force by holding `A` and dragging with the Circle Pad.
  - **Select all visible combat units** at once with a single tap of `X`, `ZL`, or `ZR`—and double-tap `X` to snap the camera back to your selected squad.
  - **Select all visible units of the same type** by double-tapping `A` on any unit (for example, double-tap one Siege Tank to grab every Siege Tank on screen).
  - Manage up to 12 selected units directly on the bottom squad grid (plus `+N` overflow for huge armies), each with its own health bar and tap-to-focus card.
- **Classic Circular Target Reticle & Smooth Aiming**
  - Selecting friendly units switches the pointer to Dune II's iconic circular target reticle—**white** over open ground, turning **red** when hovering over a visible enemy unit or structure (without leaking shrouded enemies under fog of war).
  - **Radial Circle Pad cursor movement** with a blended response curve, frame-pacing smoothing, and **5 cursor speed presets** inside *Settings* makes aiming at small units effortless at any speed.
  - **Fast D-Pad camera scrolling** lets you zip across the map without dragging the pointer to the screen edge.
- **Smarter Base & Battlefield Controls**
  - Tap **`SELECT`** from anywhere on the map to jump straight to your Construction Yard (and tap again to open its build menu).
  - Tap **`Y`** on a factory or Construction Yard to quick-build or place finished structures, or on a charged Palace to launch your House superweapon without accidental auto-fire.
  - Click any visible **enemy unit or structure** to inspect its damage bar on the bottom screen.
- **Optional Enhanced Balance & Realism Mode (`Settings -> Balance: Enhanced / Classic`)**
  - **Tactical Combat & Realism:** Attack-Move orders, Rock terrain cover (`-25%` damage & `45%` crush dodge), distinct Rock-Paper-Scissors roles across Infantry, Rocket Troopers (`>2` tile rockets / close-range SMG), Light Vehicles, Tanks, and `min-range 3` Launchers, plus subtle House perks.
  - **Superweapons, Stealth & Air:** Dual-perspective stealth (semi-transparent to owner, moving shimmer to enemy; turrets & nearby units reveal), Atreides Fremen (3 stealthed rocket squads + 1 indestructible 10s Sandworm Thumper per wave), Ordos Saboteur safe Move vs target-detonation + Outpost radar blackout/reveal, Harkonnen accurate Death Hand & 5s Devastator fuse, and Ornithopters with 6 rockets & High Tech Factory rearming.
  - **Economy & Base QoL:** Smart Harvester danger avoidance, manual Carryall dispatch/repair button, one-time Sandworm warning & emergency Harvester loan, instant Concrete Slabs, `2000`-credit Silos, cheaper Starport, `550`-credit MCV deployable on bare rock, 5-tile Wall line drag, and a full in-game **Mentat** changelog—100% optional and toggleable back to original 1992 `Classic` rules anytime.
- **Hand-Crafted Dual-Screen UI & Polish**
  - Full-screen **400 × 240** battlefield up top and a dedicated **320 × 240** tactical dashboard below with a **touch-draggable minimap** and live power/credit indicators.
  - Redesigned **CHOAM Construction Yard, Factory, and Starport** screens, centered **Settings / Options / Save & Load** dialogs, and improved **Mentat** help pages.
  - Native Nintendo 3DS system keyboard (`swkbd`) for save descriptions and Hall of Fame names.
  - **Hardware 3DS NDSP audio** with General MIDI music (`gm.sf2`) and classic `.VOC` voice lines.
  - Built-in **English & Lithuanian** localization (with full Lithuanian diacritic rendering).
  - Custom **Nintendo 3DS HOME Menu icon and banner** baked into both `.cia` and `.3dsx` builds.
- **Stereoscopic 3D Mode (Nintendo 3DS — Slide Up the 3D Slider!)**
  - Simply slide the hardware **3D slider** up at any time to transform the top screen into a **tilted 3D tabletop diorama**: distant desert recedes smoothly while buildings and ground units stay firmly grounded with solid vertical relief, turrets/smoke/explosions rise above them, and Ornithopters, Carryalls, Frigates, and rockets soar high above their shadows on the sand.
  - Includes an auto-depth targeting cursor, plus layered 3D depth on the **Title Screen, House Selection, Save/Load, CHOAM/Factory, and Strategic Campaign Map**. Slide the 3D slider back down to `0` at any time to return instantly to classic 2D with zero extra overhead.

---

## Installation

You need a homebrew-capable **Nintendo 3DS / 2DS** (CFW / Luma3DS) or **Nintendo DSi / DSi XL** (TWiLightMenu++ / unlaunch) and **your own copy of the original *Dune II* data files**. Copyrighted game assets are **not included** in this repository or in releases.

### Nintendo 3DS / 2DS

1. **Download the latest release** from the [Releases page](https://github.com/Karolynaz/OpenDUNE3ds/releases/latest):
   - **`dune3ds.cia`** — install directly onto your 3DS HOME Menu using **FBI** (recommended, includes the custom 3DS banner and icon).
   - **`dune3ds.3dsx`** (+ `dune3ds.smdh`) — launch via the **Homebrew Launcher**; place both files in `sdmc:/3ds/dune3ds/`.
2. **Copy your original *Dune II* data files** onto your SD card into:
   ```text
   sdmc:/3ds/dune3ds/
   ```
   *(You can also place them inside `sdmc:/3ds/dune3ds/data/`.)*
   Copy the `.PAK` files from your Dune II v1.07 installation (`DUNE.PAK`, `ENGLISH.PAK`, `ATRE.PAK`, `HARK.PAK`, `ORDOS.PAK`, `SCENARIO.PAK`, `MENTAT.PAK`, `INTRO.PAK`, `INTROVOC.PAK`, `FINALE.PAK`, `MERC.PAK`, `SOUND.PAK`, `VOC.PAK`, etc.).
   - Game saves (`_SAVE*.DAT`) and settings are stored automatically in `sdmc:/3ds/dune3ds/`.
3. **Launch Dune II** from the 3DS HOME Menu (CIA) or Homebrew Launcher (3DSX) and enjoy!

### Nintendo DSi / DSi XL (TWL Mode)

1. **Download `dunedsi.nds`** from the [Releases page](https://github.com/Karolynaz/OpenDUNE3ds/releases/latest) and place it in a folder on your SD card (for example `sd:/roms/nds/dune/`).
2. **Copy your original *Dune II* v1.07 `.PAK` files** into the **same folder as `dunedsi.nds`** (or into a `data/` subfolder right next to it):
   ```text
   sd:/roms/nds/dune/
   ├── dunedsi.nds
   ├── DUNE.PAK
   ├── ENGLISH.PAK
   ├── ATRE.PAK
   ├── HARK.PAK
   ├── ORDOS.PAK
   ├── SCENARIO.PAK
   ├── MENTAT.PAK
   ├── INTRO.PAK
   ├── INTROVOC.PAK
   ├── FINALE.PAK
   ├── MERC.PAK
   ├── SOUND.PAK
   └── VOC.PAK
   ```
   - **Alternative supported `.PAK` locations** (probed automatically if not next to `dunedsi.nds`): `./data/`, `sd:/nds/dunedsi/`, `sd:/nds/dunedsi/data/`, `sd:/dunedsi/`, `sd:/dunedsi/data/`, or `sd:/dune2/`.
   - Game saves (`_SAVE*.DAT`) and settings are stored automatically in the same folder.
   - Music works **100% out of the box** via the built-in 16-bit SoundFont synthesizer — no extra music files are needed.
   - *(Optional)* To show the Dune II cover image in **TWiLightMenu++**, copy `dunedsi.nds.png` from the release into `sd:/_nds/TWiLightMenu/boxart/dunedsi.nds.png`.
3. **Launch `dunedsi.nds`** via **TWiLightMenu++** (runs natively in DSi TWL mode with 133 MHz CPU & 16 MB RAM).

---

## Controls

| Input | Battlefield | Menus / Production |
| --- | --- | --- |
| **Circle Pad (3DS) / D-Pad (DSi)** | Move cursor (adjustable speed in *Settings*; DSi also supports screen-edge scroll) | Navigate menu items |
| **D-Pad (3DS) / L + D-Pad (DSi)** | Fast camera scroll across the map | Navigate lists & 4×3 build grid |
| **A (Tap)** | Select unit/building, move, attack, harvest, or place structure | Confirm / Buy item |
| **A (Double-Tap)** | Select all visible friendly units of the same type on screen | — |
| **A (Hold + Move)** | Drag box selection to command a squad | — |
| **B** | Cancel target/placement, clear selection | Back / Resume game |
| **X (or ZL / ZR on 3DS)** | Select all visible friendly units on screen (double-tap `X` to recall camera to squad) | Upgrade structure (in factory menu) |
| **Y** | Quick-build / Place ready building / Open Starport / Launch Palace superweapon; Units: **Guard** | Decrease Starport order quantity |
| **R** | Building: **Repair**; Units: **Retreat** | — |
| **L + Y** | Building: **Cancel Build**; Units: **Area Guard** | — |
| **L + X** | Building: **Upgrade**; Units: **Deploy** (MCV) | — |
| **L + R** | Harvester: **Return to Refinery** | — |
| **L + A** | Units: **Ambush** | — |
| **SELECT** | Jump to Construction Yard (press again to open build menu / active factory) | — |
| **START** | Open Options / Pause menu | Close menu / Dismiss popup |
| **Touchscreen** | Tap/drag radar to move camera; tap tactical action buttons, Mentat, Options, or squad cards | Tap menu buttons & production grid items |

---

## Building from Source & Testing

Requires **devkitPro** (`devkitARM`, `libctru`, `3dstools`, `bannertool`, `makerom` for 3DS; `libnds 2.0`, `calico`, `ndstool` for DSi).

```bash
export DEVKITPRO=/path/to/devkitpro
export DEVKITARM=$DEVKITPRO/devkitARM
export PATH=$DEVKITPRO/tools/bin:$DEVKITARM/bin:$PATH

# Nintendo 3DS (.3dsx, .cia, .smdh)
make -f Makefile.3ds -j4

# Nintendo DSi (.nds, TWL mode)
make -f Makefile.dsi -j4
```

To run the host regression test suite (9 suites compiled with AddressSanitizer and UndefinedBehaviorSanitizer covering UI composition, MIDI synthesis, speech queue, unit lifecycle/selection, SD/ROMFS paths, native keyboard/saves, harvester economy, enhanced balance, and stereoscopic 3D):

```bash
bash scripts/test_3ds.sh
```

*(For historical Lithuanian development notes, see [README_3DS.md](README_3DS.md). Upstream OpenDUNE credits and licensing remain in [README.txt](README.txt).)*

---

## Enhanced Balance & Realism Mode (Toggleable)

Alongside the authentic 1992 gameplay, **Dune3ds** includes an optional **Enhanced Balance & Realism Mode** designed to make every unit, structure, and House superweapon tactically rewarding without breaking classic Dune II's feel.

- **Toggle On / Off Anytime:** Open **Settings / Game Controls** and switch **`Balance: Enhanced`** ↔ **`Balance: Classic`** (persisted automatically in `OPTIONS.CFG` and mission saves).
- **In-Game Changelog:** Open **Mentat → Enhanced Balance** (*Patobulintas balansas*) at any time to read the full list of changes in English or Lithuanian.

### Summary of Balance Changes

- **Tactical Combat & Rock-Paper-Scissors Roles**
  - **Attack-Move:** Units engage enemies along their path instead of marching blindly under fire.
  - **Rock Terrain Cover:** Units positioned on rock take **`-25%` incoming damage**, and infantry on rock have a **`45%` chance to dodge vehicle crushing**.
  - **Distinct Infantry & Armor Roles:** Light Infantry excels against Troopers and Saboteurs; **Rocket Troopers** fire rockets at range (`> 2` tiles) and against aircraft while switching to SMG at close range (`<= 2` tiles); **Launchers** enforce a `min-range 3` artillery role; Trike, Raider, Quad, Combat Tank, and Siege Tank each fill clear counter roles.
  - **House Perks:** **Atreides** (`+20%` sight range for units & structures), **Ordos** (`+20%` speed for all units & harvesters), **Harkonnen** (`+18%` tank HP & damage, slightly slower & costlier).
- **Superweapons, Stealth & Air Power**
  - **Dual-Perspective Stealth:** Stealthed units appear semi-transparent to their owner and as a moving shimmer to enemies (turrets and adjacent units reveal them).
  - **Atreides Fremen:** Drops 3 stealthed rocket squads (`+20%` damage) that can plant **1 indestructible 10-second Thumper** per wave (visible on radar) to summon a Sandworm.
  - **Ordos Saboteur & Outpost:** Saboteurs move safely across the map without accidental self-detonation until ordered onto a target building or unit; paired with Outpost radar reveal/blackout.
  - **Harkonnen Death Hand & Devastator:** Improved Death Hand accuracy and a visible **5-second countdown** on Devastator self-destruct.
  - **Ornithopters:** Carry **6 rockets** and automatically return to the **High Tech Factory** to rearm and repair.
- **Economy & Base Building Quality-of-Life**
  - **Smart Harvesters & Emergency Loan:** Harvesters avoid immediate danger, can be manually recalled/repaired via a Carryall dispatch button, trigger a one-time Sandworm warning, and—once per mission—grant an emergency Harvester on credit loan if you lose all harvesters with no Heavy Factory or funds.
  - **Faster Base Building:** Instant Concrete Slabs, `2000`-credit Spice Silos, cheaper Starport, `550`-credit MCV deployable on any bare rock, and **5-tile Wall line dragging** with live minimap updates.

---

## Also Check Out: Diablo 1 for Nintendo 3DS

If you love classic 90s PC games rebuilt properly for Nintendo 3DS dual screens, make sure to also check out **[Devil-3Ds](https://github.com/Karolynaz/devil-3ds)** — a **Diablo 1** port for Nintendo 3DS that makes full use of **both the top and bottom screens** with a custom touch-friendly HUD, belt, inventory panels, and comfortable console controls!
