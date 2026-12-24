# Upstream

This project is a modified copy of **RICOH-GR-Live-View-Shooting** by
TinkerZhang (radium-wang) and contributors, licensed under GPL-3.0. The licence
is in [`LICENSE`](LICENSE) and covers our changes too.

- Source: https://github.com/radium-wang/RICOH-GR-Live-View-Shooting
- Imported commit: `8c4fc0f`, on 2026-12-24

## Not imported

`.github/`, `logs/`, `cad/` (3D-printable hot shoe adapters), `README.md`,
`README_EN.md`, `CLAUDE.md` and `src/CLAUDE.md`. Some files in `docs/` link to them.

## Our changes

- 2026-12-24: the default build is `sticks3-ricoh-gr3`.
- 2026-12-24: added `src/trigger/` (movement detection, Motion and Group modes)
  and connected it in `src/app/`, `src/ui/`, `src/display.*`,
  `src/jpeg_decoder.*` and `src/main.cpp`.
- 2026-12-24: a side-button click changes the mode. Upstream used it to mirror
  the picture and saved that setting; mirroring now follows the mode.
- 2026-12-24: the Bluetooth client reports whether the camera is taking a photo
  (`captureBusy`).
