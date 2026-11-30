# Panduan Pemasangan — World Rise Iai LS (MHGU Recomp)

## Bahasa Indonesia

Mod ini adalah fork dari moveset Long Sword Akumi-xu v1.1 yang diporting ke gaya Rise. Berbeda dengan paket **World Style v1.2** dari Akumi, mod ini **tidak menambah gaya baru**; gerakan Long Sword ditimpa di semua Hunter Style yang didukung fork ini.

## Requirement

### Runtime
- **Monster Hunter Generations Ultimate 1.4.0**.
- **MHGU Recomp** untuk PC/Mobile, dengan dukungan folder `mods/` aktif.
- Forge **2.0.0** hanya diperlukan jika kamu build ulang plugin dari source.
- Gunakan **save data terpisah** atau backup save sebelum mencoba. Pengujian dilakukan offline dengan save baru.
- Jangan menumpuk dengan mod Long Sword lain atau plugin `mhw_ls_rebuild.nro` duplikat. Aktifkan **hanya satu** varian mod ini.

### Status pengujian
- Teruji: MHGU Recomp Android 1.0.2 by Khorne + Forge 2.0.0, offline.
- Belum teruji: Recomp PC, emulator, konsol, multiplayer/online.

## Langkah pemasangan

1. Buka folder penyimpanan data MHGU Recomp yang berisi folder `mods/`.
2. Backup atau pindahkan mod Long Sword lama atau yang lain dari folder `mods/`.
3. Ekstrak folder `RISE-LS-MHGU-ZR-VERSION-V1.0` (varian ZR) atau `RISE-LS-MHGU-R-VERSION-V1.0` (varian R) ke folder `mods/`.

Struktur akhir harus seperti ini (ganti `ZR` dengan `R` untuk varian R):

```text
mods/RISE-LS-MHGU-ZR-VERSION-V1.0/
└── romfs/
    └── nativeNX/
        ├── plugins/
        │   └── mhw_ls_rebuild.nro
        └── arc/
            ├── forge/
            │   ├── world_audio.arc
            │   ├── world_effects.arc
            │   └── world_simple_fx.arc
            ├── player/quest/w07.arc
            └── weapon/w07/...
```

4. Aktifkan mod tersebut di Recomp. Nonaktifkan varian lain dan mod Long Sword lain.
5. Jalankan game. Pakai Long Sword seperti biasa; tidak perlu memilih gaya khusus.

Valor juga didukung: saat V-Gauge penuh, chord `ZR/R + B/A/X` ditahan sebelum parry native, jadi Special Sheathe, Foresight Slash, dan Spirit Thrust tetap bisa dipakai. Spirit Helm Breaker mengonsumsi 10% V-Gauge penuh saat Valor aktif; motion value tidak diubah. `R/ZR` boleh ditekan lebih dulu: parry native Valor ditahan beberapa frame sambil menunggu `B/A/X`, lalu diputar ulang kalau tidak ada tombol partner. Pada gaya Aerial, tekan `R/ZR` lebih dulu atau bersamaan dengan `B`; `B` saja tetap menjadi vault native.

## Kontrol

### Varian ZR
- `ZR + A` — Foresight Slash
- `ZR + B` — Special Sheathe
- `ZR + X` — Spirit Thrust
- Setelah Special Sheathe: `X` — Small Iai, `ZR` — Big Iai
- Setelah Iai Spirit Slash counter sukses: `ZR+B`, `ZR+A`, `ZR+X`, atau `ZR → ZR` — Valor Spirit Blade III → Spirit Reckoning Slash

### Varian R
Sama seperti di atas, tetapi `ZR` diganti `R`:
- `R + A` — Foresight Slash
- `R + B` — Special Sheathe
- `R + X` — Spirit Thrust
- Setelah Special Sheathe: `X` — Small Iai, `R` — Big Iai
- Setelah counter sukses: `R+B`, `R+A`, `R+X`, atau `R → R`

Setelah Spirit Thrust hit — Spirit Helm Breaker.

### Catatan skill Quick Sheathe

Kecepatan Special Sheathe bergantung pada skill **Quick Sheathe**:

- **Dengan Quick Sheathe** — memakai animasi sheathe cepat gaya Rise dan transisi lebih cepat ke iai stance.
- **Tanpa Quick Sheathe** — memakai klip Special Sheathe World yang lebih lama.

Jadi kalau Special Sheathe terasa lambat, cek equipment skill kamu dulu.

## Mencopot

1. Tutup game dan Recomp.
2. Nonaktifkan/hapus folder mod tersebut dari `mods/`.
3. Kembalikan backup mod Long Sword lama jika ada.

## Kredit

- Moveset asli & desain: **Akumi-xu**.
- Port dan eksperimen fork ini: kontributor repository.
- Asistensi implementasi & dokumentasi: **OpenCode**.
- Pengujian & dokumentasi: **aquesblaze**.
- Aset dan karakter original: **CAPCOM**.

---

## English

This mod is a fork of Akumi-xu's Long Sword moveset v1.1, ported to the Rise style. Unlike Akumi's **World Style v1.2** package, this mod **does not add a new style**; Long Sword moves are overridden across every Hunter Style supported by this fork.

### Requirements

#### Runtime
- **Monster Hunter Generations Ultimate 1.4.0**.
- **MHGU Recomp** for PC/Mobile, with an active `mods/` folder.
- Forge **2.0.0** is only needed if you rebuild the plugin from source.
- Use a **separate save file** or back up your save before trying. Testing was done offline with a fresh save.
- Do not stack this with another Long Sword mod or a duplicate `mhw_ls_rebuild.nro` plugin. Enable **only one** variant of this mod.

#### Test status
- Tested: MHGU Recomp Android 1.0.2 by Khorne + Forge 2.0.0, offline.
- Untested: Recomp PC, emulators, console, multiplayer/online.

### Installation

1. Open the MHGU Recomp data folder that contains `mods/`.
2. Back up or move any old/other Long Sword mod out of `mods/`.
3. Extract the `RISE-LS-MHGU-ZR-VERSION-V1.0` folder (ZR variant) or `RISE-LS-MHGU-R-VERSION-V1.0` folder (R variant) into `mods/`.

The final structure should look like this (replace `ZR` with `R` for the R variant):

```text
mods/RISE-LS-MHGU-ZR-VERSION-V1.0/
└── romfs/
    └── nativeNX/
        ├── plugins/
        │   └── mhw_ls_rebuild.nro
        └── arc/
            ├── forge/
            │   ├── world_audio.arc
            │   ├── world_effects.arc
            │   └── world_simple_fx.arc
            ├── player/quest/w07.arc
            └── weapon/w07/...
```

4. Enable the mod in Recomp. Disable the other variant and any other Long Sword mod.
5. Launch the game. Use Long Sword normally; no special style selection is required.

Valor is supported too: while the V-Gauge is active, the `ZR/R + B/A/X` chords are reserved ahead of the native parry, so Special Sheathe, Foresight Slash, and Spirit Thrust keep working. Spirit Helm Breaker spends 10% of a full V-Gauge in Valor State; its motion values are unchanged. `R/ZR` may be pressed first: its native Valor parry is held for a few frames while waiting for `B/A/X`, then replayed if no partner follows. In Aerial Style, press `R/ZR` first or together with `B`; a bare `B` remains the native vault.

### Controls

#### ZR variant
- `ZR + A` — Foresight Slash
- `ZR + B` — Special Sheathe
- `ZR + X` — Spirit Thrust
- After Special Sheathe: `X` — Small Iai, `ZR` — Big Iai
- After a successful Iai Spirit Slash counter: `ZR+B`, `ZR+A`, `ZR+X`, or `ZR → ZR` — Valor Spirit Blade III → Spirit Reckoning Slash

#### R variant
Same as above, but `ZR` is replaced with `R`:
- `R + A` — Foresight Slash
- `R + B` — Special Sheathe
- `R + X` — Spirit Thrust
- After Special Sheathe: `X` — Small Iai, `R` — Big Iai
- After a successful counter: `R+B`, `R+A`, `R+X`, or `R → R`

After a Spirit Thrust hit — Spirit Helm Breaker.

#### Quick Sheathe skill note

Special Sheathe speed depends on the **Quick Sheathe** skill:

- **With Quick Sheathe** — uses the faster Rise-style sheathe clip and transitions into the iai stance more quickly.
- **Without Quick Sheathe** — uses the older World Special Sheathe clip.

If Special Sheathe feels slow, check your equipment skills first.

### Uninstall

1. Close the game and Recomp.
2. Disable or remove the mod folder from `mods/`.
3. Restore your old Long Sword mod backup if you have one.

### Credits

- Original moveset & design: **Akumi-xu**.
- Port and experimental changes in this fork: repository contributors.
- Implementation & docs assistance: **OpenCode**.
- Testing & docs: **aquesblaze**.
- Original game assets and characters: **CAPCOM**.

