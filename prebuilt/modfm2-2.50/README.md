# ModFM2 2.50 (FM1 Phase 2 2.49's sound): install files (pre-release)

Built 2 Dec 2026 with fm1-base `0a31f39` (29 Nov 2026), which accepts **both FM-1 flash parts**: the Puya P25Q80 (JEDEC `0x856014`) and the UC25HQ80 (`0xB36014`) in units sold since autumn 2026. Earlier packages were built on fm1-base `2d8ed74`, which only knew `0x856014`: on a newer FM-1 their saves stayed in RAM ("flash error") and they refused updates. This build also gets fm1-base's setup for the newer units' screen panel. The sound and features are unchanged from the previous release.

| File | What |
| --- | --- |
| `fm1ph2-2.50.fwsc` | The package, identity FM-1_79025000, with the update loader |
| `fm1ph2-2.50.fwsc.sha256` | SHA-256 `3d834f39d59f637a67355a47a647bc25291d053e68c5fd32fe45a97604e4e0d5` |
| `install_modfm2-2.50.sh` | Mac / Linux install script (checks the SHA-256, installs with fm1-base's installer at `0a31f39`) |

Browser installer: https://joshcowley.github.io/FM1-Phase-2/install/ (Chrome or Edge).

**Not yet run on an FM-1** (old or new flash). Built and checked on a computer: fm1-base's build checks pass.

Known: the engine check that already failed in 2.49 (a two-core render with reverb and notes differs from one core) still fails; it does not involve fm1-base.
