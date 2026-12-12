---
name: test-with-home-smart
description: Build, flash, and collect real-device HomeKit diagnostics for this ESP8266 library through the local home-smart PlatformIO project and Home.app.
---

# Home Smart ESP8266 Debug

Use this skill when changing this HomeKit library and validating it on the `opple-fe6300` ESP8266 firmware in the local `home-smart` project.

## Workspace defaults

- Library repository: `~/Workspace/git/Arduino-HomeKit-ESP8266` (the repository containing this skill).
- Firmware test project: `~/Workspace/git/home-smart`.
- PlatformIO environment: `opple-fe6300` (`nodemcuv2`, ESP8266).
- Device port: `COM3`; serial baud: `115200`; upload speed: `460800`.
- The current test environment enables `HOMEKIT_LOG_LEVEL=3`; preserve it when comparing diagnostics.
- PlatformIO CLI: `~/.platformio/penv/Scripts/pio.exe`.
- PlatformIO Python with PySerial: `~/.platformio/penv/Scripts/python.exe`.
- Local library dependency copy: `~/Workspace/git/home-smart/.pio/libdeps/opple-fe6300/HomeKit-ESP8266`.

Treat these as defaults; use paths or ports supplied by the user when they differ. The library repository is the source of truth. `.pio` is generated, ignored build state.

## Workflow

### 1. Check both repositories

Before editing or syncing, inspect `git status` in `~/Workspace/git/Arduino-HomeKit-ESP8266` and `~/Workspace/git/home-smart`. Preserve unrelated changes. Read `~/Workspace/git/home-smart/platformio.ini` and its PlatformIO scripts for the selected environment. Its pre-script redirects sources to `apps/opple-fe6300/src`; its post-script builds LittleFS assets when `uploadfs` runs.

### 2. Sync library changes into PlatformIO's dependency copy

PlatformIO compiles the copy under `.pio\libdeps`, not the checked-out library directly. Copy each changed file from the library repository to the same relative path under:

```text
~/Workspace/git/home-smart/.pio/libdeps/opple-fe6300/HomeKit-ESP8266
```

For example, a change to `src\wolfcrypt\src\integer.c` must be copied to the matching path in that dependency directory. Keep the dependency folder and `.pio` tree intact; do not recursively delete or mirror over `.pio`. If PlatformIO reinstalls the dependency, sync the modified files again before building. Check that source and dependency copies match (for example with `Get-FileHash`).

### 3. Build, then flash only the needed target

Run commands from `~/Workspace/git/home-smart`. In PowerShell, use `$HOME` to expand the home directory in executable paths:

```powershell
& "$HOME/.platformio/penv/Scripts/pio.exe" run -e opple-fe6300
```

Only upload after the build succeeds:

```powershell
& "$HOME/.platformio/penv/Scripts/pio.exe" run -e opple-fe6300 -t upload
```

`upload` flashes firmware and normally resets the module through RTS. Use this only when the user has requested or authorized hardware testing. Use `uploadfs` only when filesystem assets need updating; it invokes the project's `yarn build-fs` post-script and can change LittleFS contents:

```powershell
& "$HOME/.platformio/penv/Scripts/pio.exe" run -e opple-fe6300 -t uploadfs
```

Record build success, static RAM and Flash usage, upload result, and whether the device hash was verified. Static RAM reported by PlatformIO is not the same as runtime free heap or stack headroom.

### 4. Capture serial diagnostics before triggering the test

Start the capture before a manual reboot or Home.app action so boot, SRP preinitialization, pairing, and connection events are not missed. Use the bundled redacting capture helper:

```powershell
& "$HOME/.platformio/penv/Scripts/python.exe" `
  "$HOME/Workspace/git/Arduino-HomeKit-ESP8266/.agents/skills/test-with-home-smart/scripts/capture_serial.py" `
  --port COM3 --baud 115200 `
  --output "$HOME/Workspace/git/home-smart/.pio/debug-snapshots/opple-fe6300-<step>-serial.log"
```

Stop capture with Ctrl+C after the relevant transaction finishes. Opening the serial port or uploading can reset the ESP8266; check for fresh boot lines before asking the user to press the module button. Ask the user to perform a manual button reset or Home.app operation only when the test needs it.

The helper redacts HomeKit setup-code formats and common password log lines. Still review logs before sharing them. The PlatformIO configuration contains a setup credential; avoid verbose build output that echoes all build flags, and redact credentials before saving or sharing output. Do not copy setup codes, private keys, or other credentials into summaries, commits, or chat. Keep raw logs and summaries under `.pio\debug-snapshots` unless the user asks to version them; this directory is ignored build/test data.

### 5. Run the matching Home.app scenario

- To measure **Pair Setup** (first pairing), the accessory must be unpaired. Have the user remove it from Home.app and add it again. After removing the last admin pairing, this firmware can spend about 20 seconds preparing its SRP context before Pair Setup starts; wait for the serial log rather than treating that delay as an app timeout.
- To measure **Pair Verify** (reconnect), keep the existing pairing. Reboot the module if needed and let Home.app reconnect. Pair Verify runs on every secure reconnection; do not remove the pairing for this test.
- An upload-triggered or button-triggered module reboot is not a factory reset. Do not factory-reset the accessory or erase pairing storage unless the user explicitly requests that operation.
- If Home.app shows “No Response” or “Connection Lost”, use the serial events to determine whether the device is still paired, Pair Setup started, pairing was added, and Pair Verify established a secure session. A stale Home.app tile alone does not prove the device's storage state.

### 6. Compare measurements by protocol stage

Keep a short step-specific summary with firmware revision, environment, test scenario, build memory, and the relevant timings. Distinguish these measurements:

- `SRP preinit verifier` and `SRP preinit public key`: work done after boot or after the last admin pairing is removed.
- `Pair Setup Step 2/3`: SRP shared-secret work; the two exponentiations are the dominant measured cost on this device.
- `Pair Setup Step 3/3`: controller signature verification.
- `Pair Verify Step 2/2`: signature verification performed during secure reconnects.

Compare the same stage under the same environment and log level. Report both the sub-step improvement and end-to-end pairing time; a faster sub-step may barely change total setup time if SRP still dominates. Note sample count and run-to-run variation. Include free-heap boundary samples when available, but do not describe them as peak memory measurements.

For this ESP8266 project, scrutinize additional heap, stack, and table memory. The user has previously rejected optimizations whose only benefit was a few hundred milliseconds; treat small gains as insufficient unless they improve a frequently repeated path or provide another concrete benefit. Do not disable cryptographic verification to improve timings.

### 7. Keep each code step reviewable

Keep one optimization change independent and small enough to review. Modify source in the library repository, sync it to `.pio`, and keep build logs/snapshots out of the source change. Report the exact changed files, measured outcome, memory tradeoff, and any incomplete hardware scenario. Do not commit a candidate until the user has had the requested review and asks to commit.
