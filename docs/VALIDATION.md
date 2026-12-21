# Validation notes

This version removes the account system, adds local player names, and uses generated music and a coin chime. The original six PNGs and five map files remain unchanged.

## Checks performed

- 82 assertions passed against the actual game source, using test-only raylib substitutes.
- The same checks passed with AddressSanitizer/UndefinedBehaviorSanitizer and with unsigned `char`. Leak detection was disabled in the local sanitizer run because it is unsupported in this execution environment.
- The desktop source compiled with GCC 14 against the raylib 5.5 API, with `-Wall -Wextra -Wpedantic -Werror`.
- Real-window keyboard/mouse checks exercised the two-step Play flow, empty-name validation, replacing a selected name, starting a run, coin feedback, pause, rules, scores and settings.
- Name persistence, three themes, and independent music/effect toggles were checked. Existing legacy account data was preserved byte-for-byte.
- Both generated audio clips were checked for valid mono 22,050 Hz float samples, finite values and peaks below clipping. The chime is 0.12 seconds; the calm music loop is eight seconds. Playback initialization was exercised through a virtual ALSA sink. The audio has not been assessed by ear in this environment.
- Screenshots were captured from the actual desktop game, not generated mockups. A test-only capture hook was used for internal inspection and is absent from the delivered game.

The local desktop checks used Linux, Xorg, Mesa software rendering, and the real raylib 5.5 library supplied by the `raylib==5.5.0.4` binding wheel. The delivered project uses a normal installed raylib package and has no Python dependency.

## Gameplay coverage and limitations

The original maps are intentionally retained. Earlier automated input routes completed levels 1, 3 and 4; that simple agent did not finish levels 2 and 5. This does not establish that those maps are impossible, nor does a successful automated route establish enjoyable difficulty. A full human playthrough of this latest version and all-coin routes still need checking.

Earlier Mac screenshots showed the game reaching level five. The new name screen, audio mix and latest build should still be tried on the target Mac. Check that every level result saves and that the board persists after restarting.

The included GitHub Actions workflow has not yet run in the user's repository. Do not add a passing-build badge until its actual first run succeeds.

Local saves are designed for one running instance; concurrent instances sharing a save directory are not coordinated. Names label local scores and do not authenticate players. The existing score format remains compatible.

Very long stalls are capped at 0.1 seconds of simulation catch-up. Recorded time therefore measures simulated active play rather than a trusted competitive wall clock.
