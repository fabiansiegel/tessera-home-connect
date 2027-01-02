# Tessera Home Connect

> Early beta source candidate. Validate the build on your own test screen before relying on it. No device controls are enabled.

Three read-only Tessera tiles for washing machines, dishwashers and four-zone hobs. They use Home Assistant entities, including local Home Connect implementations. Tap a tile to open a live, full-width detail card. Use Back to close it.

**Breaking change in 0.1.3.** Record the assignments and layout of any old `appliance` tiles before upgrading. Remove them and recreate them as `washer` or `dishwasher`. There is no migration or compatibility alias.

- Large remaining time, progress, program and phase.
- Compact (1×1), wide (2×1) and detailed (2×2) layout; a narrow 1×2 tile also adapts to its space.
- State, pause and door-open indications; estimated end time while running.
- Optional consumable and appliance warnings; completed programs are highlighted.
- Four languages: English, German, French, Spanish.
- No network requests, credentials, analytics, Home Assistant service calls, private device names or predefined entity IDs.

## Set up

1. Ensure your appliances already appear as devices with sensors in Home Assistant.
2. Use Tessera's **Plugins → Add with a link** and enter its GitHub repository URL. A repository with no release uses the default branch. For local testing instead, extract the archive and copy the entire `home_connect` folder into `/config/tessera-plugins/`.
3. On the desired screen's Plugins tab, add the plugin, then build/update its firmware. Back up the current screen configuration and keep a normal firmware recovery path available.
4. Open Layout, add **Washing machine**, **Dishwasher** or **Hob** from Plugins, and give it a display name.
5. Use **Fill from a device**, select the appliance, then verify every selected entity. For a hob, continue with the hob instructions below.
6. Assign **Remaining time sensor** and **Operation state**. Add the optional progress, active program, phase, door, connection, error and consumable sensors.
7. Confirm the remaining-time unit (Auto reads the sensor's `unit_of_measurement`; override with hours/minutes/seconds if it is missing). Progress is assumed to be 0–100 percent.
8. Choose a tile size, save and send; verify a running, paused and finished program before using it unattended.

## Hob

Match each numbered group (100, 200, 300, 400) to its zone state and power level. Timer and current temperature are optional and need a reported unit. A positive temperature is displayed only in °C. For Home Connect Direct, levels 10 to 90 represent 1 to 9 in half steps. Verify this against the panel. P and P+ indicate boost, ~ is keep warm and + indicates activity without a known level.

The list uses zone numbers until all four positions are assigned uniquely. Check the physical positions against the appliance during normal cooking. Only then choose a position in each group. The plan appears where space permits. Compact tiles prioritize residual heat (H) even when power is off. A question mark means missing data. Linked zones are reported as a global flag because it does not identify a pair. Child lock, link and connection appear in the detail view as space permits. The lock and power switches are read only.

Always use the appliance indicators to check heat. Home Assistant readings may be delayed or incomplete. If a custom installation exceeds Tessera's 1280-byte options limit, omit optional temperature or timer inputs.

## Cycle details

The washer and dishwasher share one renderer, one status model and the same animation code. The card adds available supply and door information, and optional numeric washer temperature (°C) and spin speed (rpm) when there is room. Missing sensors are omitted. Card state updates come from the originating tile.

## Display styles

Under **Appearance → Display style**, choose **Illustration** for a machine next to the reading. Use 2×2 for the most detail. A 1×2 tile stacks the picture and reading. The drawing follows the reported phase, with a washer drum or dishwasher jets and steam. The highlighted phase is the current one. The strip is a guide, not a prediction of the program sequence.

The cycle tiles default to Illustration. Assign the phase sensor for animation. Missing or unsupported phases leave the picture still. Pausing, opening the door or switching off **Animate illustration** stops motion. The picture is symbolic and does not measure drum speed. The progress ring or bar uses the progress sensor. Warning text takes priority over optional details.

**Automatic** keeps the original size-dependent layout. **Time with bar** and **Time with ring** prefer the selected progress indicator where space permits. **Finish time** shows an estimated clock time when a running cycle has a valid estimate and the end-time setting is enabled. Otherwise it falls back to remaining time or status. Cards use neutral backgrounds.

The editor may show a generic placeholder instead of the firmware layout. It cannot execute the C++ drawing code.

## Sensor compatibility

The device picker matches generic registry translation keys or entity ID suffixes. It is not coupled to a manufacturer's device model or a household. Automatically selected entities must be verified: the selected program and the active program are not necessarily the same. For the door sensor, binary `on` is interpreted as open; enum `open` or `ajar` works too. Confirm semantics in Home Assistant before using an unusual integration. 

The tile recognizes common Home Connect operation-state enums. Unknown values produce an unavailable indication, and unsupported program codes use a localized generic program label. Unknown phase codes are omitted.

The remaining time shown is the device-reported duration rounded up to a minute; the end time is an estimate based on a new reading while running. A pause, open door or inactive device suppresses the estimated end time. A paused appliance may still report a remaining duration. A finished state stays visible as long as Home Assistant reports it. Offline devices are not considered active; stale or unavailable data is not treated as a zero-length running program.

Warnings show the highest-priority available warning and a count of additional warnings, where space permits. Some small or low-resolution tile sizes omit secondary information. Other error/message codes use a generic prompt to check the appliance or Home Assistant. This is a convenience display, not a substitute for appliance safety indicators.

## Current limitations

- The public Tessera plugin API does not expose a documented hook to remove an entire tile from the grid based on state. Inactive appliances show a neutral status; the grid slot remains allocated.
- Automatic program decoding covers the common Home Connect options and is not exhaustive.
- Actual firmware build, native preview bench and physical screen testing are required before public release; see `VALIDATION.md`.
- The manifest uses plugin API 0.27 for instrument colours. Compatibility must still be confirmed against the installed Tessera firmware/API and ESPHome version.
- Display labels follow the Tessera firmware language; editor text follows the editor language.

## Developing and releasing

Run `python3 tests/test_project.py` and `g++ -std=c++17 -Wall -Wextra -Werror tests/test_model.cpp -o /tmp/home-connect-test && /tmp/home-connect-test`.

The official Tessera plugin repository documents the real firmware bench and manifest checker: https://github.com/MaxGramser/tessera-plugins/blob/main/docs/MAKING_A_PLUGIN.md

The included GitHub Actions workflow runs the upstream manifest check, sets up the real ESPHome bench, compiles and renders the four standard screen sizes with strict checking, performs the syntax check and generates the official store thumbnail from the bench output. The resulting pictures and summary are uploaded as an artifact; inspect them and commit the generated `store.png` only after review. The workflow does not create releases or change the community index.

Before publishing: confirm that the repository owner matches the maintainer handle, inspect the bench pictures in both themes and verify all four translations on a screen, test on physical hardware and publish a tagged beta release. See `VALIDATION.md` for current status.

## Roadmap

### 0.2.0 — optional controls (planned)

- Opt-in program selection and supported program options (e.g. faster cycles or extra drying).
- Pause/resume and cancel where the appliance integration exposes them.
- Capability detection per appliance; unsupported or unavailable controls are not offered.
- Explicit confirmation for cancel/abort and any command that may start a cycle. Respect door locks, remote-start permissions, appliance interlocks and Home Assistant's state. Never bypass these protections or assume a command succeeded.
- Commands and their allowed actions will be declared explicitly; no control permission is requested in 0.1.x.

This is an independent community project, not affiliated with Tessera, Home Assistant, BSH or Home Connect. MIT licensed.
