# Tandem

Move a Logitech **MX Keys S** and **MX Master 3** between Windows and a Mac with one Easy-Switch key. Both devices use their existing Bluetooth pairings. Each computer runs a small local helper.

**[Windows installer](https://github.com/bmukhiil/tandem/releases/download/v0.2.1/Tandem-Windows-x64.msi)** · **[Mac download](https://github.com/bmukhiil/tandem/releases/download/v0.2.0/Tandem-Mac.zip)** · [Portable Windows ZIP](https://github.com/bmukhiil/tandem/releases/download/v0.2.1/Tandem-Windows-x64.zip) · [Release notes and checksums](https://github.com/bmukhiil/tandem/releases/tag/v0.2.1)

> **v0.2.1 preview** — The original Windows helper moved a physical mouse to the Mac successfully. The new Windows tray controls and battery readings have been tested on hardware. The Mac helper is experimental. Its launch and the complete return trip still need verification on a Mac.

## Set up the two helpers

Quit any older copy first. To upgrade from the 0.2.0 MSI, uninstall Tandem in Windows Settings before installing 0.2.1. Your saved channel map stays on this PC. For the Windows v0.1 console helper, use its Stop sync.cmd. Keep a trackpad or the mouse’s underside button available during setup.

### Windows 10 or 11, x64

1. Run the MSI for your user account. Open **Tandem** from Start. For the portable version, extract the ZIP into a permanent folder and open **Tandem.exe**.
2. Click the link icon beside the clock. If hidden, open the **^** menu or press the Windows key, type **Tandem** and press **Enter**.
3. Hover over the keyboard or mouse for its channel and battery percentage. Amber means 20% or less. The buttons below are **Automatic sync** (blue when on), **Switch both to MacBook**, and **Settings**.
4. Press **Esc**, click outside, or click the tray icon again to hide the panel. The helper keeps running. Right-click the tray icon for a text menu.

<img src="https://raw.githubusercontent.com/bmukhiil/tandem/main/docs/flyout.png" width="224" alt="Two battery gauges with sync, switch and settings controls">

### Mac, Apple Silicon or Intel

1. Extract the ZIP, move **Tandem.app** into Applications and open it. Look for the link icon in the menu bar.
2. If requested, allow Tandem in **System Settings → Privacy & Security → Input Monitoring** and reopen it. Try **Retry Device Checks** if a connected device is missing.
3. Check **Device Channels**. **Open at Login** is available on macOS 13 and newer. Earlier systems can add Tandem to Login Items manually.

The Windows packages are unsigned. The Mac app has a local ad hoc signature without Apple notarization. If your system blocks a download, a local build is an option below.

## Match the channels on both computers

These defaults are an example. Confirm which computer each device’s channel actually selects **before** trying a switch. Use short taps, since holding a key can start pairing.

| Destination | MX Keys S (B378) | MX Master 3 (B023) |
| --- | --- | --- |
| MacBook | 1 | 3 |
| Windows | 2 | 1 |

<img src="https://raw.githubusercontent.com/bmukhiil/tandem/main/docs/channels.png" width="224" alt="Windows device channel settings with separate Windows and MacBook columns">

On Windows, open the gear. The monitor column is Windows and the laptop column is Mac. Click a number to cycle through 1, 2 and 3. The bottom buttons are back, start at sign-in, quit and save. Each row must use two different numbers. On the Mac, choosing the other computer’s channel exchanges the numbers in that row. Settings are local, so enter the same map on both machines. Changing a mapping never re-pairs a device.

With the example above, start on Windows and tap **1** to move to the Mac. Wait for both devices to connect before tapping **2** to come back. To move manually use the opposing arrows or **Switch to Windows**. To keep the devices separate, turn off **Automatic sync** on the computer you’re leaving.

If the mouse stays behind, use its physical switch to choose the correct channel. On the Mac you can also choose **Send mouse to Windows** using the trackpad. When the mouse is away, the receiving computer cannot pull it over. Both helpers must be running before a round trip.

## How it works

The Windows helper uses Rust, hidapi and a native Win32 tray flyout. The Mac app uses Objective-C, AppKit and IOKit. A helper on the departing computer listens for a mapped Logitech HID++ ChangeHost announcement and requests the matching channel on the other device. A disconnect alone never triggers a switch. There is no network service, telemetry or typing log. The tested setup uses direct Bluetooth. USB receivers and mouse-initiated switching are unverified.

## Remove Tandem

Turn off sign-in startup and quit the helper first. On Windows, uninstall Tandem in Settings → Apps → Installed apps, or delete the portable folder. On the Mac, quit and remove the app from Applications. Local channel preferences may remain.

## Build from source

Clone the repository or extract the source ZIP. Run commands from the repository root.

**Windows** uses stable Rust, a C compiler, and the Windows resource compiler. With MSVC, open an x64 Visual Studio Developer PowerShell with the Windows SDK installed. For GNU builds use MinGW-w64 with windres.

```powershell
cargo test --locked
cargo build --release --locked
.\target\release\tandem.exe --show
```

Use `--settings` to open the channel editor or `--quit` to exit the running tray helper. A launch with no arguments starts quietly. To package the current release in a fresh directory, run `.\windows\installer.ps1 .\target\release\tandem.exe .\Tandem-Windows-x64.msi`. The installer script uses the release-specific product code and the Windows Installer COM interface.

**Mac** requires a modern macOS SDK with ServiceManagement support. The build creates a locally signed universal app.

```sh
bash Mac/build.sh
open Mac/Tandem.app
```

## Contributing

[File an issue](https://github.com/bmukhiil/tandem/issues) with the OS version, device models, channel mapping and which direction you tested. Please omit Bluetooth addresses and serial numbers.

Protocol references include [Solaar](https://github.com/pwr-Solaar/Solaar/blob/master/docs/features.md) and [CleverSwitch](https://github.com/MikalaiBarysevich/CleverSwitch). Tandem is an independent project unaffiliated with Logitech.

[MIT license](LICENSE) · [Third-party notices](THIRD-PARTY-NOTICES.txt)
