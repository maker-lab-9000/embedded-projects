# Ricoh GR Remote (M5StickS3)

A pocket remote for the Ricoh GR III: live view on the stick's screen, a
shutter button, and two automatic modes. **Motion** takes a photo when something
moves in front of the camera. **Group** counts down, waits until everyone is
still, then takes three photos.

It is a modified copy of
[RICOH-GR-Live-View-Shooting](https://github.com/radium-wang/RICOH-GR-Live-View-Shooting)
by TinkerZhang. See [`UPSTREAM.md`](UPSTREAM.md) for what we changed.

**Maintainer:** George Babanau · started December 2026

## Hardware

- M5StickS3. No wiring.
- Ricoh GR III, connected over Bluetooth, plus the camera's own Wi-Fi for live
  view. The code for the GR IIIx, GR II and GR IV is still here but not tested
  in this project, and the default build leaves out the GR II and GR IV.

## Build and flash

Needs [PlatformIO](https://platformio.org/) (`brew install platformio`). Run
from this folder:

```sh
pio test -e native                                       # tests, no hardware needed
pio run                                                  # build
pio run -t upload --upload-port /dev/cu.usbmodemXXX      # flash, keeps the pairing
pio device monitor -b 115200                             # log
```

## Pair the camera (once)

1. On the camera, open the Bluetooth settings and choose **Pairing**.
2. On the stick, press the side button until **GR III** is selected, then press
   the front button.
3. Enter the six-digit code from the camera within 28 seconds. Front button:
   next number. Side button: next digit. Hold the front button: submit.

If it fails, open Pairing on the camera again and retry.

## Use

Hold the stick sideways for live view. Held upright it is a plain Bluetooth
shutter button, which is easier on both batteries.

| Mode | Front button | What happens |
|---|---|---|
| Manual | Take a photo | One photo per press |
| Motion | Arm / disarm | 3 s to step away, then a photo when something moves. Another every 3 s or so while it keeps moving, up to 50 |
| Group | Start / cancel | 10 s countdown, waits up to 10 s for everyone to be still, then 3 photos |

| Button | Action |
|---|---|
| Side button, click | Next mode. Also stops whatever is running |
| Side button, double-click | Keep live view on when the stick is turned upright |
| Side button, hold 3 s | Forget the camera |

The stick always starts in Manual. A red label means an automatic mode is
running. The bar along the bottom shows how much is moving, and turns red when
it is enough to count as movement. The picture is mirrored in Group mode.

An automatic mode stops by itself if the camera or live view is lost, or if the
camera refuses two photos in a row. If that happens, check for a full card.

## Getting good results

- Put the camera on a tripod or a shelf. If the camera moves, everything moves.
- For Motion, turn off Auto Power Off in the camera's menu.
- Expect about a second between the movement and the photo, and up to three when
  the camera struggles to focus. That suits people walking into frame, not sport.
- The stick switches itself off about 30 s after the camera is switched off or
  falls asleep. Switch the camera on first, then the stick.
- Flickering lights, curtains and a TV in view count as movement.

The thresholds are in `src/trigger/TriggerController.h`. In Motion and Group
the log prints the movement level once a second (`TRIGGER: state=… cells=…`).

## Layout

```
src/trigger/   movement detection and the automatic modes (ours)
src/app/       connects buttons, live view and triggers
src/           everything else is mostly upstream
test/          host-side tests
docs/          upstream's notes, plus our design and plan in docs/superpowers/
```

## Licence

GPL-3.0, like the original. See [`LICENSE`](LICENSE). This applies to this
folder only.
