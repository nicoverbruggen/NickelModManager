# NickelModManager

NickelModManager adds the **Manage Mods** item to Nickel's **More** tab. It lists installed mods and lets you turn them off and on. Toggles are kept in memory until you choose **Restart to apply**. Switching a mod back cancels its pending change. It keeps a copy of each mod on user storage, so a mod you turn off can be turned on again later.

Tap a mod or its circular settings button to edit the settings it declares in a [mod manifest](docs/mod-manifest.md). The restart button shows when saved settings or mod changes need a restart. Hold a disabled mod’s row to permanently remove its saved copy while keeping its settings.

On firmware 5.18 and 6.0, it can also automatically reinstall itself and enabled mods after supported firmware updates.

The mod supports Kobo firmware 4.23 and higher, including up to Kobo OS 6 (beta). Tolino devices that have identical hardware to Kobo devices are also supported.

> [!NOTE]
> Older Android-based Tolino devices are not supported.

<p>
    <kbd><img src="docs/more-menu.png" alt="Nickel's More menu with the Manage Mods entry" width="320"></kbd>
    <kbd><img src="docs/manage-mods.png" alt="Manage Mods showing enabled and disabled mods" width="320"></kbd>
</p>

## Install

Download the package for your firmware from the [latest release](https://github.com/nicoverbruggen/NickelModManager/releases/latest):

| Firmware | Package |
| --- | --- |
| 4.23 or newer within 4.x | `KoboRoot.tgz` |
| 5.18 or newer within 5.x | `Kobo.tgz` |
| 6.0 | `Kobo.tgz` |

Copy the package to `.kobo/` on the eReader, safely eject it and disconnect USB. Let the device finish installing. Use the package name as downloaded.

Tap **More** > **Manage Mods** to change which mods load at the next start. Mods are listed as enabled or disabled. A mod that failed to load has its own section, and turning it on again asks for confirmation first. NickelModManager itself cannot be turned off from this screen; its card at the top shows its update policy and restoration status, and opens its Settings and About tabs.

To permanently remove a disabled mod from Manage Mods, tap its trash icon, hold its row or select **Permanently remove mod** from its About tab. Then confirm **Permanently remove**. This deletes the manager's saved copy and any parked startup copies. A failed mod can be removed without retrying it. The mod's own settings stay. If you just turned the mod off, restart first. To use the mod again, reinstall it.

Mods can optionally supply a `mod.manifest` file to show their version. Mods without one keep working as before.

Mod authors can read the [manifest format](docs/mod-manifest.md), including settings declarations, restart requirements and OS conditions.

Ordinary NickelHook-based mods need no changes to work with the manager. Each mod remains responsible for its own compatibility checks and hooks.

## Firmware updates

On supported firmware, the manager’s Settings page offers Stock, Always ask and No updates. A manual update check allows one prompt under No updates. The policy applies during normal use; manual packages, system restores and recovery stay unchanged. See [supported versions and validation](DEVELOPER.md#update-policies).

On firmware 5.18 and 6.0, **Restore mods after system updates** is on by default. NickelModManager keeps a reinstall package on user storage and queues it as the device reboots into recovery for a full update. Kobo's updater installs that package before Nickel starts on the new firmware. The manager and enabled mod libraries are reinstalled; disabled mods stay off. Reinstalling a mod does not guarantee it will work with the new firmware.

Open the manager's Settings page to change this setting. Turning it off skips the automatic reinstall. If you reinstall the manager yourself after a firmware change, it can still put previously enabled mods back. Safety checks skip restoration if the update mechanism is not supported or the reinstall package fails its integrity checks. Restoration has a 30-second deadline so a stalled command does not keep the shutdown hook waiting. Restoration has been verified on a Clara Colour reinstalling 6.0.276679. Future update procedures may need support in a newer manager version. Firmware 4.x updates already keep installed mods.

## Remove

Turn on any mods you want to keep using and choose **Restart to apply** first. Connect by USB, then delete `.adds/nickel-mod-manager/uninstall` or the whole `.adds/nickel-mod-manager` folder, eject and restart.

NickelModManager removes its library at that start. Other installed mods stay installed, and mods you turned off stay off. Deleting only the `uninstall` file keeps the saved copies of your mods; deleting the folder removes them too.

To reinstall, copy the package again. The uninstall marker is created again on the first start. If the first start after installing, updating or a firmware update fails before Home has been up for three seconds, the manager stays disabled by its failsafe. Reinstalling retries startup.

## Development

See [DEVELOPER.md](DEVELOPER.md) for builds, source layout, tests, recovery behavior and device verification.

## Licence

NickelModManager uses the [MIT licence](LICENSE). Its Lucide and Phosphor icons retain their [ISC and MIT notice](src/ui/icons/LICENSE).
