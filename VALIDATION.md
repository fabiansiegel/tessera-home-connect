# Validation status

This is a development candidate, not an already tested firmware binary.

## Executed

- Official Tessera plugins `tools/check.py` using the upstream manifest validator and boards catalog retrieved from the public upstream repositories (plugin API 0.40): **passed**, including requirements. The checker noted the absence of the store image.
- Five Python project checks: **passed** (localization completeness and placeholders, manifest structure, read-only permissions, screen translation keys, synthetic preview data).
- Native host C++17 model tests compiled with GCC, `-Wall -Wextra -Werror`: **passed**. Tested states, door conditions, program and phase parsing, consumables, duration unit conversions, invalid data, progress, and estimated-end anchoring.
- Manual package audit: no personal identifiers, household device names, network addresses, credentials or fixed real entity IDs. All preview entities are synthetic.

- Ran the official `tools/new_plugin.py home_connect <folder>` in an isolated template directory; retained its generated repository instructions (`AGENTS.md` and `CLAUDE.md`) in this existing implementation. The generator was applied retrospectively, not before the original drawing code.
- Attempted the official bench setup: firmware clone failed at TLS certificate validation in this environment. No certificate bypass was used. SDL2 and ESPHome are also absent.
- Prepared an automated firmware bench workflow using the official tools at commit `a146e1b7237757d85fed41c82c774b3782eb73f2`. It has not yet been executed by GitHub Actions.

## Still required

- Build the C++ drawing component against the exact released Tessera/ESPHome firmware used by the target screen. The full official bench toolchain (ESPHome, LVGL, upstream checkout and build dependencies) was not available locally. A model test is not a firmware compilation.
- Run the upstream strict bench and inspect every layout and locale in both themes. Then generate `store.png` using the official tool.
- Test on a physical screen: device autofill, correct unit conversion on live values, all tile sizes, warning rendering, door semantics, unavailable devices, reboot/update recovery.
- The maintainer is set to the intended public repository owner. Confirm that the eventual repository is under that account. The package itself is independent of any household.
- Verify that Home Connect integration variants expose compatible sensor states; add fixtures for additional documented state values through tests.

The full tile visibility feature is intentionally deferred rather than implemented through an undocumented hack.
