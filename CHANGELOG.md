# Changelog

## v0.5

### Control system updates

- On supported firmware, including 4.38, open NickelModManager's *Settings* tab to choose how your eReader handles system updates:
  - *Stock* installs automatic updates as usual.
  - *Always ask* prompts you before installing an automatic update.
  - *No updates* blocks automatic updates, while still letting you check for updates manually from your eReader's settings.

### Mod settings and version info

- Mods can now include a `mod.manifest` file to show their version and add toggle settings right inside *Manage Mods*.
- Tap a mod to view its details or change its settings. The manager shows only the Kobo or Tolino settings that apply to your eReader.
- The manager marks changes that need a restart, and warns you if a mod's config file changed elsewhere before you save.

### Manage Mods improvements

- Toggle multiple mods on or off before restarting. Tap *Restart to apply* when you are ready, or flip a switch back to cancel a pending change.
- Permanently remove a disabled mod or one that failed to load by tapping its trash icon, holding its row, or choosing *Permanently remove mod* on its *About* tab. This deletes the manager's backup files for the mod while keeping the mod's own settings.
- Updated *Manage Mods* with more compact mod rows, *Settings* and *About* tabs, and multi-page support on the *About* screen.
- Added NickelADB to the list of recognized mod names.
- Scaled controls to fit the Kobo Touch screen.
- When no mods are installed, the empty screen now shows whether your firmware uses `KoboRoot.tgz` or `Kobo.tgz`.

### Reliability and fixes

- The manager waits for the Home screen before scanning for mods, so mods that temporarily move their files during startup are still recognized.
- If you remove a mod with its own uninstaller while the eReader is running, reopening *Manage Mods* marks it off for the next restart and keeps your other mods in the firmware restore package.
- The manager verifies saved mod copies before restoring them, recovers backed-up mods if its state file is damaged, and handles duplicate crash-recovery files.
- Uninstalling NickelModManager leaves unrelated files in its restore folder untouched.
- On supported 5.x and 6.x firmware, automatic mod restoration after system updates supports longer filenames and total package sizes over 32 MiB.
- Before restoring mods after a firmware update, the manager checks that the restore package matches your currently enabled mods and saved backups.

## v0.3

- Added the Qt6 release package, `Kobo.tgz`, for Kobo 5.18 and 6.0, and Tolino 5.18. Firmware 4.x uses `KoboRoot.tgz`.
- Added automatic restoration of the manager and enabled mods after supported full firmware updates on Qt6 firmware, with a 30-second deadline.
- Use Tolino's Bariol font for manager pages. Kobo keeps its Rakuten or legacy fonts.

## v0.2

- Fixed a display issue on Kobo Elipsa and Kobo Elipsa 2E devices.
- Fixed issues with fonts not displaying correctly on older devices.

## v0.1

- Initial release, for firmware 4.23 and newer.
