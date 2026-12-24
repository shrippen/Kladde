<p align="center"><img src="docs/icon.svg" alt="Kladde" width="96" height="96"></p>

# Kladde

_Your health data in your own HealthLog_

Kladde brings your health data into your own [HealthLog](https://healthlog.dev) instance, in the background, and shows
your values on the phone. On **Android** the data comes from **Health Connect**; on **Plasma Mobile** (later) it comes
straight from the **Pebble**. One Qt/Kirigami app in the [Kante](https://github.com/shrippen/Kante)
design for both. [Deutsch](docs/README.de.md) · [Landing page](https://shrippen.github.io/Kladde/)

## What it syncs

On Android Kladde reads Health Connect from every app. Day totals and heart-rate blocks are Health Connect's own sums,
which take each app in the order set in Health Connect, so phone and watch never count twice. Sleep comes from every
app; where two saw the same night, the first in Kladde's order wins (Pebble app, Sleep as Android, Google Fit; changeable under More). HealthLog's batch endpoint speaks HealthKit, so the values arrive in Apple's units and with the source
"Apple Health".

| Health Connect | In HealthLog | How |
|---|---|---|
| Steps | Steps | one total per local day, the whole day on every run |
| Distance | Walking + running distance | one total per local day, in metres |
| Active calories, floors climbed | Active energy, flights climbed | one total per local day (if allowed) |
| Heart rate | Pulse | 10-minute blocks with average, minimum and maximum |
| Resting heart rate, weight, body fat, lean body mass, blood pressure, blood glucose, oxygen saturation, HRV (RMSSD), respiratory rate, VO₂ max, body temperature | the same | one entry per reading, from every app |
| Sleep session with stages | Sleep | minutes per stage (awake, core, deep, REM); sent four hours after the night ended, so the watch's night is in |
| Exercise session (Freeletics, Pebble app, Google Fit …) | Workout | sport, time, pause, heart rate with its course, steps, distance, active energy, without it the total one (if both are allowed); sections of one training (Freeletics) as one; on overlap the app first in the order wins (Freeletics, Pebble app, Google Fit; changeable under More); sent two hours after it ended |

## The app

- **Sign-in** like the iOS app: the server is checked first, then password with a second factor (TOTP or recovery code)
  or single sign-on in the browser. Kladde keeps only a renewable sign-in, encrypted with a key in the Android Keystore.
- **Background sync** every 60 minutes (from 15 on), 30 days back on the first run (adjustable), then only what changed;
  "Sync now" and "Read everything again" by hand.
- **Medication** (with HealthLog's module on): doses due, taken or skipped, also offline; plans, supply, side effects
  and a calendar.
- **Units and targets** as set in HealthLog; the history draws its target ranges and limits.
- **Queue:** what could not be sent waits and goes out later, strictly in order and without duplicates.
- **Status:** last run, entries waiting, errors, a warning when a kind of data has been silent for two days;
  a notification when the sync stands still (if allowed).
- **Home** (latest value and last seven days per metric), **History** (from a day to all there is, with scale, legend and figures),
  **Log** (every kind HealthLog takes by hand, the last used first), single entries to change, delete and bring back. English and German.

## How it works (short)

```
app/          Kirigami UI (QML with Kante)
  ↓
core/         HealthLog client (sign-in, values, log), mapping, batches
              (Qt Core + Network only; also kladde-push, later the Pebble daemon)

android/sync  Kotlin, Android only: the background sync from Health Connect
```

On Android the Kotlin module `android/sync` reads Health Connect in a WorkManager job, maps the records
(this mapping leads; `core/mapper.cpp` is frozen until the work on Plasma Mobile), queues them and sends them to `/api/measurements/batch`, workouts to `/api/workouts/batch`.
`core/` maps and sends for `kladde-push` (no queue: it stops at the first error) and, later, the Pebble daemon.
Requirements: [docs/lastenheft.md](docs/lastenheft.md), decisions: [docs/entscheidungen.md](docs/entscheidungen.md) (both in German).

## Install

The APK from the [latest release](https://github.com/shrippen/Kladde/releases/latest). Needs Android 14 or newer on
a 64-bit ARM phone, at least one app writing to Health Connect (the Pebble app, Sleep as Android, Freeletics …), and
HealthLog 1.46 or newer. In the app: enter the server, sign in, allow Health Connect.

## Development

```sh
cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build   # desktop, tests
scripts/build-android.sh debug     # "Kladde Dev" (de.arianw.kladde.dev), installs next to a release
adb install -r dist/android/kladde-debug.apk
```

- Desktop: Qt 6 (Core, Network, Quick, QuickControls2, Test, LinguistTools), QtKeychain, OpenSSL 3 or newer, Kirigami at run time.
  `-DKLADDE_APP=OFF` builds only the core, the tests and `kladde-push`.
- Android: `scripts/build-android.sh` installs what is missing (NDK, Qt via aqtinstall, KF6, QtKeychain, OpenSSL).
- Demo mode for screenshots (no server, demo data "Studio Weber"): `demo/start.sh [de|en]`.
- Releases: built, signed and attached only by GitHub Actions (`.github/workflows/release.yml`); steps in
  [RELEASE.md](RELEASE.md). Changes: [CHANGELOG.md](CHANGELOG.md).
- Phase 0 tools: `spikes/hc-probe` shows and exports what is in Health Connect, `kladde-push` uploads such an export
  (`--dry-run` shows the batches). Exports are real health data: never into the repository.

## License

GPL-3.0-or-later, see [LICENSE](LICENSE), like the Pebble app. HealthLog is PolyForm Noncommercial: Kladde only talks
to its API and contains none of its code.

## Credits

[HealthLog](https://healthlog.dev), the [Pebble app](https://github.com/coredevices/mobileapp) by Core Devices,
[Qt](https://www.qt.io/), [Kirigami](https://invent.kde.org/frameworks/kirigami),
[QtKeychain](https://github.com/frankosterfeld/qtkeychain), [Health Connect](https://developer.android.com/health-and-fitness/guides/health-connect).
