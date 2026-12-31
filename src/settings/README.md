# Settings module

This directory owns the Qt settings dialog and its Designer form.

## Files

- `settingsdialog.ui` — visual layout edited with Qt Designer.
- `settingsdialog.h` — dialog interface, signals, and slots.
- `settingsdialog.cpp` — widget setup, preview updates, persistence, and dialog lifecycle.
- `settingskeys.h` — centralized hierarchical `QSettings` keys used by the application.

## UI structure

The dialog is a two-pane layout: a category list on the left and a page stack on the right. List row `n` always maps to page `n`, so adding a category means adding both a list item and a page at the same position.

| Category | Page widget | Contents |
| --- | --- | --- |
| Appearance | `page_appearance` | Theme · Typography (family, size, weight, stretch) · live Preview |
| Editor | `page_editor` | Line wrap, Markdown rendering, table hover |
| Files & Workspace | `page_files` | Vault root path + browse button |
| Advanced | `page_advanced` | Restore defaults (clears `QSettings`, reloads the dialog) |

Every page uses real layouts (`QVBoxLayout` + `QFormLayout` + `QGroupBox`); avoid absolute positioning so the form stays usable when the platform font changes size. The page stack is wrapped in a transparent `QScrollArea`, the sidebar width follows the category font metrics, and controls no longer carry fixed pixel widths. The dialog starts with a modest resizable geometry and is clamped to the current screen's available area when shown, which keeps it usable across Windows/Linux/macOS styles, display scaling, and larger UI fonts.

## Settings flow

1. `SettingsDialog::show()` reads saved values from `QSettings("Remini", "Remini")` and populates the controls.
2. Font controls update the preview document so users can inspect family, size, weight, and stretch before applying them.
3. `saveSettingsHandler()` persists values and accepts the dialog.
4. `updateUiSettings` asks `ViewsHandler` to apply font changes; `themeChanged` is emitted only when the selected theme differs from the stored theme.
5. `ViewsHandler` relays theme changes to `MainWindow`, which owns application-wide style application.

## Development notes

- Keep the UI form focused on layout; put behavior in the dialog implementation.
- Keep persistent setting keys stable unless adding an explicit migration. The application uses hierarchical keys declared in `settingskeys.h`, grouped under `editor/`, `workspace/`, and `appearance/`. This refactor intentionally removes the old flat keys and the `config.ini` override; existing settings are not migrated.
- Use `QSignalBlocker` when restoring control values so initialization does not trigger preview or application handlers unexpectedly.
- Theme application is intentionally deferred after acceptance because rebuilding the application style while the dialog is visible can cause unnecessary re-polishing.
- Use `SettingsKeys` constants rather than introducing string literals for persistent keys. Keep settings access close to the feature that owns the value.
