# Validation status

This is a development candidate, not an already tested firmware binary.

## 0.1.3 development checks

This change replaces the old tile ID. Check both device pickers, tap all three tiles and verify that the details follow the right device across live changes, back and reopen. Check zone ordering, loss of connection, linked status, residual heat after power off and missing data against the actual panel. Verify all screen sizes and themes on the official strict bench. Host tests do not establish firmware compatibility.

## 0.1.1 development checks

Run the project tests, including phase mapping and motion guards, and the official checker. The illustration needs a new strict firmware bench and visual inspection before deployment. Check animation on hardware during a real cycle, including pause, door open and missing phase. Earlier screenshots cover only the earlier layout.

## 0.1.0 history

- Official Tessera plugins `tools/check.py` using the upstream manifest validator and boards catalog retrieved from the public upstream repositories (plugin API 0.40): **passed**, including requirements. The checker noted the absence of the store image.
- Five Python project checks: **passed** (localization completeness and placeholders, manifest structure, read-only permissions, screen translation keys, synthetic preview data).
- Native host C++17 model tests compiled with GCC, `-Wall -Wextra -Werror`: **passed**. Tested states, door conditions, program and phase parsing, consumables, duration unit conversions, invalid data, progress, and estimated-end anchoring.
- Manual package audit: no personal identifiers, household device names, network addresses, credentials or fixed real entity IDs. All preview entities are synthetic.

- Ran the official `tools/new_plugin.py home_connect <folder>` in an isolated template directory; retained its generated repository instructions (`AGENTS.md` and `CLAUDE.md`) in this existing implementation. The generator was applied retrospectively, not before the original drawing code.
- Attempted the official bench setup: firmware clone failed at TLS certificate validation in this environment. No certificate bypass was used. SDL2 and ESPHome are also absent.
- GitHub Actions ran the host-side tests and official manifest and component checker on the initial commit: **passed**.
- First native firmware bench: [run 52867602525](https://github.com/fabiansiegel/tessera-home-connect/actions/runs/52867602525), official tools at commit `a146e1b7237757d85fed41c82c774b3782eb73f2`. All four native firmware builds and render runs succeeded (CYD, Guition, Waveshare 4.3-inch portrait and JC8012P4A1 10.1-inch). Strict visual checking exited 2 with 34 warnings about low-contrast warning icons/labels and finished text on tinted cards in light mode. Reviewed the overview and representative small/large light/dark images. The first bench also showed that the running-time hero could be larger on the 10-inch board, and the smallest CYD tile can omit a warning message when space is insufficient.
- First visual revision: let the background carry the warning/finished/error colour and use the theme's foreground colour for readable text, icons and progress on tinted cards. This revision needs a repeat strict bench; its visual success is not yet verified.

## Still required

- Confirm the revised C++ with the official native firmware bench and build for the exact physical target screen. The first native build is not a hardware test.
- Repeat the upstream strict bench until there are no warnings, inspect every supported layout in both themes, and verify all four translations on a screen. Generate and review `store.png` using the official tool after a clean bench.
- Test on a physical screen: device autofill, correct unit conversion on live values, all tile sizes, warning rendering, door semantics, unavailable devices, reboot/update recovery.
- Repository owner and manifest maintainer match. The package itself is independent of any household.
- Verify that Home Connect integration variants expose compatible sensor states; add fixtures for additional documented state values through tests.

The full tile visibility feature is intentionally deferred rather than implemented through an undocumented hack.
