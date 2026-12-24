# Architecture

How this repository is meant to be built. Where the code differs today is listed under
"Known deviations". Change this file in the PR that changes the structure.

## What it does

Kladde brings the health data of a Pebble watch into the user's own HealthLog server:
on Android it reads them from Health Connect and uploads them in the background; later,
on Plasma Mobile, straight from the watch. The app shows the latest values and their
history from HealthLog and lets the user enter values by hand.

## Building blocks

| Path | Its one task |
|---|---|
| `core/` | Everything about HealthLog that needs no user interface (Qt Core and Network, OpenSSL for encryption): the sign-in and session (`session`, `pkce`, `secretstore`), the request and answer reading both HTTP paths share (`http`), what HealthLog's answers and bodies look like, the limits of a manual entry and how a value is written (`api`), the units the account reads its values in (`units`), medication and how a planned dose stands (`medication`), when it is taken (`plan`), a new one (`newmedication`), the packs of its supply (`pack`), its side effects (`sideeffect`), the measurements and check-ups HealthLog reminds of (`reminder`), a training with its pulse (`workout`), single entries as HealthLog lists them and what it takes to change one (`readings`), the order and choice of the tiles on HealthLog's start page (`homelayout`), mapping readings to HealthLog's entries (`sample`, `mapper`), the queue of what the user entered, kept encrypted until HealthLog has it (`outbox`, `seal`), HealthLog's last answers for a start without a connection (`cache`), cutting readings into batches (`batch`), the exchange format a data source delivers (`hcjson`), and the plain upload client of the command line tool (`healthlogclient`). |
| `app/` (C++) | What the QML side sees, one object per topic: account, HealthLog's modules, the account's units (`accountunits`), home (`dashboard`) and how its tiles stand (`arrangement`), history, manual entry, what HealthLog has entry by entry (`entries`), medication with today's doses and what the user changes of one (`medications`), what is recorded of one (`takes`), its supply (`packs`), its side effects (`sideeffects`, in words `symptoms`) and its doses by month (`dosecalendar`), the reminders that are due (`reminders`), the trainings (`workouts`) and theirs by month (`workoutcalendar`), the background sync (`syncbridge`), error texts. Besides that the places for the tokens (desktop keychain, Android vault), a queue for blocking calls and Android's back key (`platform/`). |
| `app/syncbridge*.cpp`, `app/sessionvault_android.cpp` | The two doors between the app and the Android sync module: the bridge for the sync (`_android` calls Kotlin, `_none` is the desktop without sync) and the vault for the tokens, which the module keeps. |
| `app/qml/` | The pages (setup, home, medication, history, log, more) in QML. `Kante/` in it is a synced copy of the design system, never edited here. |
| `app/demo/` | The demo mode: a made-up HealthLog for screenshots. Not in a release build. |
| `android/sync/` | The Android sync module in Kotlin, without Qt: the sources that read Health Connect (day totals with heart rate, single readings, sleep, workouts), which app's entry counts (`Sessions`, `Readings`), the mapping (`Mapper`, `WorkoutMapper`), what of it is new, corrected or deleted since it was sent (`Revisions`), what HealthLog holds of it when the phone does not know (`Held`), batches, the queue on disk (encrypted with `Seal`), the uploader, the background job, the notice when the sync stands still (`StallNotice`), the token vault. `KladdeSync` is its one entry for the app. |
| `app/android/`, `android/` (rest) | The Android package of the app; the Gradle build. |
| `tools/kladde-push.cpp` | A command line tool that uploads a file in the exchange format through `core/`. |
| `tests/` | Tests of `core/` and `app/` against a fake server; `fixtures/` with the shared example day; `contract.yaml` with every call to HealthLog, checked against its OpenAPI file. The Kotlin tests lie in `android/sync/src/test/`. |
| `docs/` | Requirements (`lastenheft.md`), decisions (`entscheidungen.md`), sources, landing page. |
| `demo/`, `scripts/`, `spikes/`, `tools/` (rest) | Demo world and its start; Android build and release notes; the Health Connect probe, kept as record; Kante sync, QML lint, the structure check (synced copy). |

## Layers

Each layer talks only to its neighbour directly below.

```
 app/qml/        pages (QML with Kante)
      │
      ▼
 app/            QML objects: account, home, history, entry, sync
      │                                   │ only on Android: app/syncbridge, token vault
      ▼                                   ▼
 core/           HealthLog: session,   android/sync/  Health Connect ─► mapping ─►
                 reading, mapping,     (Kotlin)       queue ─► upload, in the
                 batches                              background, without the app
      │                                   │
      ▼                                   ▼
            HealthLog server (the user's own)

 tools/kladde-push ─► core/         later: Pebble daemon ─► exchange format ─► core/
```

- QML never speaks HTTP and computes no number it shows; it asks the objects of
  `app/`.
- An object of `app/` translates between QML and `core/`: state, lists, texts. A
  calculation or a rule (a mean, a scale, what counts as good) lives in `core/` and
  has a test.
- `core/` stays without Qt GUI and without QML, so it runs in tests and in
  `kladde-push`. It talks to HealthLog in one way: one place builds a request, reads
  an error and decides whether a retry makes sense.
- A call for the app is in two parts: the object of `app/` names the path and sends
  it through `core/session`, or through `core/cache` where the last answer should stay;
  `core/api` knows what the answer and the body look like.
- The app reaches the Android sync module at two places only: `app/syncbridge` for
  the sync, `app/sessionvault_android.cpp` for the tokens, which the module holds. The
  module knows nothing of the app and runs without it.
- In the sync module a source says only what it reads; asking Health Connect for
  changes, reading a range page by page and keeping the cursor are written once and
  used by every source.
- The mapping to HealthLog exists in Kotlin (`Mapper.kt`) and in C++
  (`core/mapper.cpp`). The Kotlin one leads: a change goes there. The C++ one is
  frozen until the work on Plasma Mobile and is then brought up from the Kotlin
  one; `tests/fixtures/pebble-day.expected.json` covers what both do today.
- A list of kinds (sign-in states, kinds of an entry) is defined once, in `core/`,
  and handed on, not copied.
- Demo code lives in `app/demo/` only; the rest of the app calls it at one place.
- Tokens live in the platform's keychain or vault, never in a settings file.

## Where new things go

| Change | Touch |
|---|---|
| A new kind of health data in a source that is there | The source's `TYPES` in `android/sync/`, its record translation in `RecordSamples.kt`, its line in the status (`Topic.kt`), its permission in `app/android/AndroidManifest.xml`, `Sample.kt`, `Mapper.kt`, with tests; the C++ side stays frozen |
| A new source of health data from Health Connect | The same for its kinds, and its `TYPES` in `KladdeSync` (`REQUIRED` or `OPTIONAL`), its `Stream` in `QueueStore.kt`, its run in `SyncRunner.kt` and `SyncWorker.kt`, with tests |
| A change to how a value is mapped (unit, day, id) | `Mapper.kt`, with a test; the C++ side stays frozen |
| Something about how every source asks Health Connect (changes, a range, the cursor) | `HealthReader.kt` (`HealthReader`, `Cursor`), a test; a cursor's format is stored on phones and stays; the run sleep and workouts share is `SessionReader.kt`, their cursor the bare token |
| Something about queueing or uploading on the phone | `android/sync/` (`QueueStore`, `Uploader`, `SyncRunner`), a test |
| A new call to HealthLog for the app | The object of `app/` that sends it through `core/session`; the shape of its answer or body in `core/api`; a line in `tests/contract.yaml`; a test with the fake server |
| An answer that should be there without a connection | Its object of `app/` asks through `core/cache` instead of the session; what the cache holds belongs to the sign-in |
| Something the user enters, changes or deletes | It goes to HealthLog through `core/outbox`, never straight through the session; `app/` says what a list shows of it and `app/pending` puts it into Home and History; its call in `tests/contract.yaml` |
| Something else kept on disk | A few words: `Cache::put`. Else encrypted with `core/seal`, its key in the keychain; gone after signing out |
| A choice about the look that is this device's alone (the size of a tile) | `QSettings` in the object of `app/`; nothing about health |
| Something new on a page | An object in `app/` that offers it, the page in `app/qml/`; a number it needs is computed in `core/` |
| Something that belongs to one of HealthLog's modules | `core/api` (`Module`, `moduleOf`); the objects of `app/` leave it out through `Modules` |
| A new kind of manual entry | The table of kinds in `core/api` (type, unit, limits); its name and icon in `app/qml/Metrics.js` |
| Something about changing or deleting an entry | `core/readings` says which calls it takes, `app/entries` queues them and shows the list; for a dose `core/medication` and `app/takes` |
| A value shown or typed in a unit the account chooses | Kept and sent as HealthLog stores it; `core/units` converts, the objects of `app/` ask it with `AccountUnits` |
| A new error text | `app/errors`, translations in `app/i18n/` |
| A new data source besides Health Connect | It delivers the exchange format (`core/hcjson.h`) to `core/` |
| A design element that is missing | Kante, then `tools/sync-kante.sh`; never `app/qml/Kante/` here |
| A requirement or a decision | `docs/lastenheft.md`, `docs/entscheidungen.md`; the work itself is in the Gitea issues |

## Known deviations

- The account reads the sign-in options itself, in `app/account.cpp`, not in `core/api`
  (not in `AUDIT.md`).
- The sync bridge carries a demo switch of its own (not in `AUDIT.md`).
- `app/main.cpp` keeps demo switches for the secret store, the files on disk, the session renewer and restoring the sign-in, and calls
  the demo twice, before the translation and before the page loads (`AUDIT.md`, finding 6).
