# Changelog

## v0.4

- Added removal of inactive mods, including mods held by a startup failsafe.
- Fixed backup verification, recovery of disabled mods after saved state is lost, and handling of duplicate failsafe copies.
- Check the selected libraries before queuing a firmware restore. Restore archives support long library names and compressed packages over 32 MiB.
- Fixed manager uninstall when unrelated files remain in the restore directory.
- Fixed clipped details on the Kobo Touch and the package filename shown on firmware 4.x.

## v0.3

- Added the Qt6 release package, `Kobo.tgz`, for Kobo 5.18 and 6.0, and Tolino 5.18. Firmware 4.x uses `KoboRoot.tgz`.
- Added automatic restoration of the manager and enabled mods after supported full firmware updates on Qt6 firmware, with a 30-second deadline.
- Use Tolino's Bariol font for manager pages. Kobo keeps its Rakuten or legacy fonts.

## v0.2

- Fixed a display issue on Kobo Elipsa and Kobo Elipsa 2E devices.
- Fixed issues with fonts not displaying correctly on older devices.

## v0.1

- Initial release, for firmware 4.23 and newer.
