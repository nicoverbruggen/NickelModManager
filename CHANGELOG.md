# Changelog

## v0.5

- Added staged mod toggling: switching mods on or off is kept in memory until you choose **Restart to apply**, and toggling a mod back cancels the pending change.
- Added optional `mod.manifest` support to show mod versions and edit declared boolean settings (with Kobo/Tolino conditions, conflict detection and restart tracking) directly from Manage Mods.
- Added firmware update policies (**Stock**, **Always ask** and **No updates**) in the manager's Settings tab, with startup verification of Nickel's update interfaces.
- Added permanent removal of inactive and failed-to-load mods (via the trash icon, press-and-hold on a row, or the mod's About tab), deleting saved and parked copies while keeping the mod's settings.
- Refreshed the manager UI with **Settings** and **About** tabs, Phosphor icons, compact mod metadata, Kobo/Tolino software detection, About page pagination, 167 ppi scaling for Kobo Touch, and the right package name (`KoboRoot.tgz` vs `Kobo.tgz`) in the empty-list prompt.
- Deferred mod discovery until Home is up and recognized already-loaded libraries whose startup bootstrap temporarily moves their file outside `imageformats/`.
- Recognized `NickelADB` (`libnickeladb.so`) in the built-in mod name table.
- Hardened backup verification, damaged-state recovery, duplicate failsafe handling, and manager uninstall when unrelated files remain in the restore directory.
- Hardened Qt6 firmware restoration: streaming gzip archives with long-name support and packages over 32 MiB, `manifest.sha256` binding, and live/saved mod checks in the shutdown hook.

## v0.3

- Added the Qt6 release package, `Kobo.tgz`, for Kobo 5.18 and 6.0, and Tolino 5.18. Firmware 4.x uses `KoboRoot.tgz`.
- Added automatic restoration of the manager and enabled mods after supported full firmware updates on Qt6 firmware, with a 30-second deadline.
- Use Tolino's Bariol font for manager pages. Kobo keeps its Rakuten or legacy fonts.

## v0.2

- Fixed a display issue on Kobo Elipsa and Kobo Elipsa 2E devices.
- Fixed issues with fonts not displaying correctly on older devices.

## v0.1

- Initial release, for firmware 4.23 and newer.
