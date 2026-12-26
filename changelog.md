# Changelog

## v1.1.0

- New Jade-style installer window: dark panel with a teal frame, title in
  the top bar, catalog rows with each mod's own logo, and round action
  buttons (green arrow = download, orange arrow = update, gear =
  installed, X = blocked).
- Fixed catalog rows being shifted outside the window.

## v1.0.0

- First release for Geometry Dash 2.2091 / Geode 6.1.0 (Android arm64).
- Paper-plane button in the main menu bottom row.
- Catalog of `.geode` mods from github.com/Omkusii/my-geode-mods via the
  GitHub API, with name/version/description read from each package's
  `mod.json`.
- Compatibility checks (Geode version, GD version, android64 binary),
  safe install with verification and `.bak` backup, UPDATE/INSTALLED
  states, and a RESTART button after installing.
