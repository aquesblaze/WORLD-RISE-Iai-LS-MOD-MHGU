# Rise Iai LS Mod for MHGU

## Overview

This project is a **fork of Akumi-xu v1.1** ([MHW-Long-Sword-Moveset-for-MHGU](https://github.com/Akumi-xu/MHW-Long-Sword-Moveset-for-MHGU)). Its goal is to recreate the **Monster Hunter Rise Long Sword experience** inside **Monster Hunter Generations Ultimate (MHGU) Recomp** by porting Rise-style animations, timing, and weapon handling into the existing Akumi-xu moveset.

This is an experimental, work-in-progress fork. It works with **all Hunter Styles** (Guild, Striker, Adept, Aerial, Valor, Alchemy). The current release is **v1.1**.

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

The Hunter Art → Special Sheathe pre-input buffer from v1.2 Rise-Enhanced is isolated behind:

```sh
ML_WORLD_ART_SHEATHE_BUFFER=1
```

It requires `ML_WORLD_COMBAT=1 ML_WORLD_INPUT_VM=1`. The ZR variant build:

```sh
cd 01_plugins/mhw_ls_rebuild
ML_WORLD_COMBAT=1 ML_WORLD_INPUT_VM=1 ML_WORLD_PRESENTATION=1 ML_WORLD_QUICK_SHEATHE_RISE=1 ML_WORLD_ART_SHEATHE_BUFFER=1 cargo forge build --release
```

This transition uses the same skill rule as an ordinary R+B sheathe: Quick Sheathe skill selects the Rise `0x5FB` clip; without it, the older World clip is used.

The same flag also pins the resting camera FOV during Sakura Slash, so its native lens pull-back cannot leave the camera stuck zoomed out when the art is cancelled into Special Sheathe.

Small ledges no longer interrupt Special Sheathe, Iai Slash, or Iai Spirit Slash within the allowed 120-unit drop, and the weapon follows the scabbard's authored mount while the native Special Sheathe timeout clip plays.

Spirit Thrust keeps its original motion value and deals HP damage without building flinch or tail-sever damage; the 1.4× speed change is not applied.

The packaged variant is `variants/zr_art_sheathe/romfs`; its NRO SHA256 is `c88b5ef8f046a904690ed980096e8905b0b8724e5d751bfe2df391ff0aa06490`.

A normal build without these experimental flags keeps hash `b58896160e163925ebe300b40fc41384675871737084790137eb8db2064f7b40`.

## Installation

1. Open the MHGU Recomp data folder that contains `mods/`.
2. Back up or move any old/other Long Sword mod out of `mods/`.
3. Extract the `RISE-LS-MHGU-ZR-VERSION-V1.1` folder (ZR variant) or `RISE-LS-MHGU-R-VERSION-V1.1` folder (R variant) into `mods/`.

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

