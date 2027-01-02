# Contributing to end4pC

Small fixes, translations and docs are welcome. If you're planning a broad change to the shell, installer or supported desktops, open an issue first so we can agree on the approach.

## Keep the PR focused

- Send one fix or feature per PR. Keep personal keybinds, themes and config defaults out of unrelated changes.
- Explain what changed, why it matters and how you tested it. For UI changes, a screenshot or short recording helps. Link the issue if there is one.
- Mention any change to existing settings, defaults or optional app selections. Use a setting when a feature is a matter of preference.

## Build and test

Install the [build dependencies](https://github.com/pctrade/end4pC/blob/main/docs/install.md) for your distro, then run these commands from your development checkout.

```sh
meson setup build
ninja -C build
meson test -C build --print-errorlogs
```

See the [command reference](https://github.com/pctrade/end4pC/blob/main/docs/commands.md) for running the shell and its apps. Test the changed behavior on your compositor or desktop session and name it in the PR. For shared UI changes, check both bar orientations when relevant. For installer and updater changes, check an existing install with custom settings or app selections as well as a fresh build.

## Code and translations

Follow the style of the surrounding C++ or shell code and reuse the project's existing controls where possible. Widgets, panels and optional effects should do as little work as possible while hidden or disabled. For performance changes, include how you measured the difference.

Translations live in `assets/i18n/`. See the [language guide](https://github.com/pctrade/end4pC/blob/main/docs/languages.md) for editing translations and extracting new strings.
