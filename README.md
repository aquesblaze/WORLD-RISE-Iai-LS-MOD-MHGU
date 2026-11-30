# Rise Iai LS Mod for MHGU

## Overview

This project is a **fork of Akumi-xu v1.1** ([MHW-Long-Sword-Moveset-for-MHGU](https://github.com/Akumi-xu/MHW-Long-Sword-Moveset-for-MHGU)). Its goal is to recreate the **Monster Hunter Rise Long Sword experience** inside **Monster Hunter Generations Ultimate (MHGU) Recomp** by porting Rise-style animations, timing, and weapon handling into the existing Akumi-xu moveset.

This is an experimental, work-in-progress fork. It works with **all Hunter Styles** (Guild, Striker, Adept, Aerial, Valor, Alchemy). The ready-to-install bundle is under `Rise-LS-MHGU/`.

## Implemented Features

Bring the Long Sword closer to its Rise counterpart:

- Iai Spirit Slash mechanics follow Rise's rule set.
- Rise-style Quick Special Sheathe animation and blade direction.
- Smooth transition from the sheath swing into the iai stance.
- Skill-aware behavior: Quick Sheathe skill uses the Rise clip; without the skill, the older World special sheathe clip is used.
- Familiar Rise-like flow for Foresight Slash, iai counters, Spirit Helm Breaker, and camera presentation.

## To Do

- Rebalance the damage values of this Long Sword moveset to follow MHGU damage values, since the mechanics already follow Rise.

## Current experimental flag

The Rise quick sheathe work is isolated behind:

```sh
ML_WORLD_QUICK_SHEATHE_RISE=1
```

Full experimental build:

```sh
cd 01_plugins/mhw_ls_rebuild
ML_WORLD_COMBAT=1 ML_WORLD_INPUT_VM=1 ML_WORLD_PRESENTATION=1 ML_WORLD_QUICK_SHEATHE_RISE=1 cargo forge build --release
```

A normal build without `ML_WORLD_QUICK_SHEATHE_RISE` keeps the original Akumi v1.1 behavior and hash.

## Installation

1. Copy the `Rise-LS-MHGU` folder into the game's `mods/` directory.
2. Use Long Sword in any Hunter Style, including Valor. During Valor State the `ZR/R + B/A/X` chords are reserved before the native parry, so Special Sheathe, Foresight Slash, and Spirit Thrust still work with a full V-Gauge. Spirit Helm Breaker spends 10% of a full V-Gauge in Valor State; its motion values are unchanged. `R/ZR` may be pressed first: its native Valor parry is held for a few frames while waiting for `B/A/X`, then replayed if no partner follows. In Aerial Style, press `R/ZR` first or together with `B`; a bare `B` remains the native vault.

Do not stack this mod with another Long Sword Mod or duplicate plugin build.

## Controls

- `R/ZR + A` — Foresight Slash
- `R/ZR + B` — Special Sheathe
- `R/ZR + X` — Spirit Thrust
- After Special Sheathe: `X` — Small Iai Slash, `R/ZR` — Big Iai Slash
- After a successful Iai Spirit Slash counter: `R/ZR + B` — Special Sheathe, `R/ZR + A` — Foresight Slash, `R/ZR + X` — Spirit Thrust, or `R/ZR` → `R/ZR` — Valor Spirit Blade III → Spirit Reckoning Slash
- After a successful Spirit Thrust hit — Spirit Helm Breaker

## Credits

- Original project and design: **Akumi-xu**.
- Port and experimental changes in this fork: repository contributors.
- Original game assets and characters belong to **CAPCOM**.

