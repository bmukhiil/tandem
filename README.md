# Tandem

Use the **Easy-Switch keys on an MX Keys S** to bring an MX Master 3 along when moving between Windows and macOS. Tap **1** for the Mac or **2** for Windows. Both devices stay paired over Bluetooth.

**Early preview.** Windows → Mac has been tested with physical devices. Mac → Windows still needs a hardware test. Keep the mouse’s underside switch handy for the return trip.

## Downloads

| Computer | Download | What to open |
| --- | --- | --- |
| Windows x64 | [Tandem for Windows](https://github.com/bmukhiil/tandem/releases/download/v0.1.0/Tandem-Windows-x64.zip) | Extract the entire ZIP and double-click **Start sync.cmd** |
| Mac, Apple Silicon or Intel | [Tandem for Mac](https://github.com/bmukhiil/tandem/releases/download/v0.1.0/Tandem-Mac.zip) | Extract the ZIP, drag **Tandem.app** into Applications and open it |

[Release notes and checksums](https://github.com/bmukhiil/tandem/releases/tag/v0.1.0) · [Source code](https://github.com/bmukhiil/tandem)

The downloads are portable. No Rust installation, shared network or Logitech software is required. The Windows executable is unsigned. The Mac app is ad hoc signed and has no Apple notarization. If your system blocks the app, you can build from source below.

## Check your channels first

This preview uses **fixed Bluetooth channels**. Confirm the following layout before starting sync. Other layouts require source changes. A different channel may send your mouse to another paired device.

| Destination | MX Keys S (B378) | MX Master 3 (B023) |
| --- | --- | --- |
| Mac | 1 | 3 |
| Windows PC | 2 | 1 |

Other models, USB receivers and switching from the mouse button are outside the tested setup. Short presses select a channel. Holding an Easy-Switch key enters pairing mode.

## Try a round trip

1. Open Tandem on the Mac first. Look for **Tandem** in the menu bar. If macOS requests Input Monitoring, grant it to Tandem in System Settings → Privacy & Security → Input Monitoring, then quit and reopen the app.
2. Put the keyboard on 2 and the mouse on 1. On Windows, run **Start sync.cmd** and leave its console open. Wait for two Ready messages. Opening tandem.exe directly starts observation mode and leaves the mouse alone.
3. Tap Easy-Switch **1**. Verify the cursor moves on the Mac. Wait for **Tandem ✓** in the menu bar, then tap **2** to return.
4. If the mouse stays on the Mac, use the trackpad to select **Tandem → Send mouse to Windows**, or tap the button under the mouse until 1 is lit.

Run a helper on **both** computers for a round trip. The computer you’re leaving sends the command while it can still reach the mouse. When the mouse is on the other computer, the original helper cannot pull it back.

To quit, use **Stop sync.cmd** on Windows or **Quit Tandem** on the Mac. Start the helpers again after signing in. There’s no automatic startup or system service. To remove them, quit and delete the extracted files and the Mac app.

## How it works

The Windows helper uses Rust and hidapi. The Mac menu-bar app uses Objective-C and IOKit. Each looks for a Logitech HID++ ChangeHost announcement with an expected source and destination. A disconnect alone never triggers a switch. The helpers run locally and do not store typed text or send telemetry.

### Windows commands

Run these in PowerShell from the extracted folder. Use one mode at a time.

| Command | Effect |
| --- | --- |
| `.\tandem.exe check` | Check device access and Windows channel assignments |
| `.\tandem.exe observe` | Print channel events without switching anything |
| `.\tandem.exe sync` | Start following mapped switch events |
| `.\tandem.exe both` | Immediately request Mac channels on both devices |

## Build from source

Clone this repository or extract the source ZIP. Run the appropriate commands at the repository root.

**Windows** requires a stable Rust toolchain and a Windows linker.

```powershell
cargo test --locked
cargo build --release --locked
.\target\release\tandem.exe check
.\target\release\tandem.exe sync
```

**Mac** requires Xcode Command Line Tools. This produces a locally signed universal app.

```sh
bash Mac/build.sh
open Mac/Tandem.app
```

The Windows mappings live in [src/main.rs](src/main.rs). The Mac channel checks and outgoing target live in [Mac/Tandem.m](Mac/Tandem.m). If adapting the mappings, update both helpers and test with a fallback input device available.

## Contributing

[File an issue](https://github.com/bmukhiil/tandem/issues) with the OS version, device models, channel mapping and which direction you tested. Please omit Bluetooth addresses and serial numbers.

Protocol references include [Solaar](https://github.com/pwr-Solaar/Solaar/blob/master/docs/features.md) and [CleverSwitch](https://github.com/MikalaiBarysevich/CleverSwitch). Tandem is an independent project unaffiliated with Logitech.

[MIT license](LICENSE) · [Third-party notices](THIRD-PARTY-NOTICES.txt)
