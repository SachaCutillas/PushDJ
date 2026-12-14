# Contributing to PushDJ

Thanks for wanting to help! PushDJ is a hobby project that grew big, and every contribution counts: a bug report with clear steps, a better Push mapping, a translation, a DSP fix or a whole new feature.

## Ways to help

- **Report a bug**: open an issue with what you did, what you expected, what happened, your macOS version and your hardware (Push 2, sound card, OP-1…). For Push problems, attach `~/Library/Logs/PushDJ/push.log`.
- **Suggest a feature**: open an issue describing the use case (what you want to play, and how) before writing code, so we can agree on the design.
- **Send a pull request**: small, focused PRs are easiest to review. Explain the "why" in the description and how you tested it.

## Getting set up

```sh
git clone https://github.com/SachaCutillas/PushDJ.git && cd PushDJ
git clone --depth 1 --branch 8.0.10 https://github.com/juce-framework/JUCE.git external/JUCE
brew install libusb cmake
cmake -S . -B build
make -C build -j10 PushDJ
open build/PushDJ_artefacts/Release/PushDJ.app
```

Quit Ableton Live before launching PushDJ: Live locks the Push 2. Without a Push you can still use everything with the mouse and keyboard, and the **Push 2** tab shows a live copy of the Push.

## Testing your change

PushDJ has offline self-tests (DJ engine, click-free DSP, sync, session, LIVE mode, Push mapping…). They run the real app headless, driven by environment variables, and print one line per check: `ok`, or a failure such as `ECHEC` (French for "failed") or `CLIC` (an audible click). They never touch a connected Push. See [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

Before opening a PR:

1. Build without errors or new warnings.
2. Run the self-tests related to what you changed, on a copy of your collection (`PUSHDJ_LIBRARY_DIR`).
3. Try it for real, ideally on a Push 2.

## Code guidelines

- **C++20 and JUCE 8**, in the style of the surrounding code: 4-space indent, braces on their own line, a space before call parentheses (`foo (x)`).
- **Audio thread**: no allocation, no locks, no file or UI access. Parameter changes must be smoothed so nothing clicks; the DJ code is built around that rule.
- **User-visible text** is bilingual. Write every string shown to the user (UI, Push display, status messages) as `L ("texte en français", "English text")` from `src/Core/Lang.h`. If you don't speak French, put the English text in both and say so in your PR; it will be translated. Never translate settings keys, saved values, IDs or log output.
- **Keep the Push labels short**: the Push 2 display shows about 10 characters per encoder.
- Code comments are mostly in French for historical reasons. New comments can be in English.

## License

PushDJ is licensed under the [AGPL-3.0](LICENSE). By contributing, you agree that your contribution is licensed under the same terms.
