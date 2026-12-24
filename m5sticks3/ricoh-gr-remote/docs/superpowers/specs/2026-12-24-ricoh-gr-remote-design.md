# Ricoh GR remote (M5StickS3): design

Status: approved by George, 2026-12-24

## Intent

A pocket remote for a Ricoh GR III that shows live view, fires the shutter, and
can decide for itself when to shoot. First use: family group photos with the
photographer in the picture. After that: playing with motion-triggered photos.

## Goals

- Shutter button and live view on the GR III (already working, see Evidence).
- **Motion mode:** shoot when something moves in front of the camera.
- **Group mode:** countdown, then shoot once everyone is still. *(Proposed by
  Claude, approved by George.)*
- A trigger layer that later triggers (sound, stick movement) plug into.

## Non-goals

- Sound and stick-movement triggers in this version.
- Freezing fast action (see Limits).
- Testing GR II, GR IIIx or GR IV. Their code stays but is not claimed to work.

## What would make it a failure

- Taking photos nobody asked for.
- Making the plain shutter button slower or less reliable than it is today.
- A group photo with everyone mid-movement.

## Constraints

- Upstream is GPL-3, so this project folder is GPL-3: keep `LICENSE`, credits,
  and the starting commit.
- PlatformIO with upstream's pinned library versions.
- Live view runs at 6.4-7 fps on this camera, and drawing a frame already takes
  50-60 ms, so detection must be cheap.
- A failed shutter write can block the firmware for about 12 s (upstream issue K1).

## Approaches

| Approach | Trade-off |
|---|---|
| Own small firmware | Simple and licence-free, but no live view |
| **Build on RICOH-GR-Live-View-Shooting (chosen)** | Live view and tested pairing; larger codebase, GPL-3 |

George chose the second. Motion detection needs live view, so it also fits best.

## Design

### Project

- Copy upstream commit `8c4fc0f` into `m5sticks3/ricoh-gr-remote`.
- Default build: `sticks3-ricoh-gr3`. Other models' code stays, to ease merging
  upstream fixes.
- English README in the style of the sibling projects, plus a root README row.

### Modes

A side-button click cycles through the modes. The stick always starts in Manual.

| Mode | Front button | Behaviour |
|---|---|---|
| Manual | Take a photo | As today |
| Motion | Arm / disarm | After 3 s to step away, shoots when the picture changes |
| Group | Start / cancel | 10 s countdown, waits for about 1 s of stillness, takes 3 photos |

- Group mode waits at most 10 s for stillness, then shoots anyway.
- Motion mode leaves at least 3 s between photos and disarms after 50.
- Arming or starting locks live view on, so the stick can be held or put down
  at any angle.
- Losing the camera or live view disarms. It never re-arms by itself.
- The screen shows the mode, a clear ARMED or countdown label, and the current
  movement level.

Button changes from upstream: the side-button click used to mirror the picture.
Mirroring becomes automatic, on in Group mode and off elsewhere. Double-click
(lock live view) and the 3 s hold (forget camera) stay the same.

### Motion detection

1. Shrink each decoded frame to a 24x16 brightness grid.
2. Subtract the average brightness change, so exposure shifts don't count.
3. Compare with the previous grid and count the cells that changed noticeably.
4. Enough changed cells means movement; few enough for about 1 s means still.

The comparison restarts after each photo and after any gap in live view.
Thresholds are named constants, tuned from logged values on the real camera.

### Trigger layer

- `MotionDetector`: frames in, movement level out. No hardware dependencies.
- `TriggerController`: modes, arming, countdown, gaps and limits. Takes time and
  movement level, and returns "shoot" or nothing. No hardware dependencies.
- Automatic photos use the same `shoot()` path as the button.
- It waits while the camera reports it is capturing. This needs the capture
  status exposed from the BLE client, which today only counts notifications.

## Limits

- Expect a delay of very roughly a second between movement and photo: up to two
  live view frames plus about half a second for the shutter. Fine for people
  walking in, too slow for sport.
- The camera must stand still, on a tripod or a shelf.
- A flickering light, moving curtains or a TV in view will count as movement.

## Testing

- Host-side tests for both new modules: still scene, moving object, brightness
  change, live view gap, countdown, cancel, gaps, photo limit, disconnect.
- Upstream's 170 host tests keep passing.
- On the camera: 20 photos in a row during live view first, because upstream
  logged a GR IIIx freezing there; then each mode.

## Evidence (2026-12-24, unmodified upstream firmware)

Regular GR III, camera firmware updated that day. Pairing worked on the second
attempt. Both shutter presses were confirmed in about 0.5 s, one of them during
live view, which kept running.

## Left to the builder

Screen layout details, detection thresholds, file placement within `src/`.
