# NickelModManager

NickelModManager adds **Manage Mods** to the **More** tab on Kobo and Tolino eReaders. Use its interface to turn mods on or off, edit their settings, and choose how your reader handles firmware updates.

<p>
    <a href="docs/manage-mods.png"><img src="docs/manage-mods.png" alt="Manage Mods with NickelHome enabled and NickelMenu disabled" width="320"></a>
    <a href="docs/firmware-settings.png"><img src="docs/firmware-settings.png" alt="NickelModManager settings with the Stock update policy selected and mod restoration on" width="320"></a>
</p>

## Install or upgrade

Download the package for your firmware from the [latest release](https://github.com/nicoverbruggen/NickelModManager/releases/latest).

| Firmware | Package |
| --- | --- |
| Kobo 4.x, starting with 4.23 | `KoboRoot.tgz` |
| Kobo 6.x (tested with 6.1) | `Kobo.tgz` |
| Tolino 5.18 or newer (Kobo-based hardware) | `Kobo.tgz` |

Older Android-based Tolino readers are unsupported. 

Connect the reader by USB and copy the downloaded file into its `.kobo/` folder. Keep the original filename. Safely eject the reader, disconnect USB, and let the installation finish.
    
## Manage your mods

- Flip the switches for the mods you want to enable or disable, then choose **Restart to apply**. Flip a switch back before restarting to cancel that change. The manager keeps a saved copy of disabled mods so you can turn them on again.
- Tap a mod to see its details and edit any settings its author provides. The restart button appears if a saved setting needs a restart.
- To permanently remove a disabled mod, tap its trash icon and confirm. If you just turned it off, apply the change and restart first. Removal deletes the saved mod and keeps its settings. You can also remove a mod that failed to load, or turn it on to retry.

## Firmware updates

Tap **NickelModManager** at the top of the mod list to open its **Settings** tab. On supported firmware, **Stock** keeps the reader’s usual update behavior. **Always ask** prompts before an automatic update. **No updates** blocks background offers and still lets you check manually.

On supported 5.x and 6.x firmware, **Restore mods after system updates** is on by default. It reinstalls the manager and enabled mods after a full firmware update. Disabled mods stay off. Each mod still needs to support the new firmware. If you turn restoration off, you can reinstall the manager yourself to recover previously enabled mods. Firmware 4.x already keeps installed mods during updates.

Restoration has been verified on a Clara Colour reinstalling 6.0.276679. See [how restoration works](DEVELOPER.md#restore-after-firmware-updates) for compatibility and recovery details.

## Uninstall NickelModManager

1. Enable any mods you want to keep using and choose **Restart to apply** if you changed a switch.
2. Connect by USB. Delete `.adds/nickel-mod-manager/uninstall` to keep your saved mod copies, or delete the entire `.adds/nickel-mod-manager/` folder to remove them too.
3. Safely eject, disconnect, and restart. The manager removes itself. Enabled mods stay installed and disabled mods stay off.

You can reinstall the manager with the same package. Reinstalling also retries startup if the manager’s failsafe disabled it.

## For developers

NickelHook mods work with the manager as they are. Add a [mod manifest](docs/mod-manifest.md) to expose a version or settings. See the [developer guide](DEVELOPER.md) for builds, tests, and implementation details.

## Licence

NickelModManager uses the [MIT licence](LICENSE). Its Lucide and Phosphor icons retain their [ISC and MIT notices](src/ui/icons/LICENSE).
