# ⚽ PES 2018 · PES18-NX

> **⚠️ Disclaimer:** PES18-NX is an unofficial fan-made Nintendo Switch port and is not affiliated with, authorized by, or endorsed by Konami, Nintendo or Microsoft. Users must provide their own lawfully obtained original game files.
>
> **PES18-NX IS FREE AND NOT FOR SALE.**

**Unofficial Nintendo Switch homebrew port of Pro Evolution Soccer 2018**, based on static recompilation of the Xbox 360 version, featuring local multiplayer for up to eight players, mod support, and native Nintendo Switch controls!

**📦 [Releases](https://github.com/JohnJames29/PES18-NX/releases)**

**🌐 [Web Installer](https://johnjames29.github.io/PES18-NX/)**

## 🎮 Features

- Native PES 2018 gameplay on Nintendo Switch.
- Local multiplayer for up to eight players: Pro Controllers, Joy-Con pairs and single Joy-Cons.
- The console's own controller screen at Select Sides, and from the settings menu.
- Nintendo Switch button prompts, in two looks, asked at the first start.
- Buttons by their place in a match, `A` to confirm and `B` to go back in menus.
- Mods: folders of `.cpk` files, without changing the original game files.
- In-game settings menu.
- 1080p docked and 720p handheld, at stock clocks.
- Optimized ARM64 recompilation and deko3d rendering.
- Browser-based installer: new installation, update, optional mods.

## 🚀 Performance

PES18-NX targets **60 FPS at stock clocks** in play: **720p handheld** and **1080p docked**. Replays and cut scenes run at 720p and 30 FPS.

In a docked test match on a Nintendo Switch OLED, play averaged 59.9 FPS. It is not perfect yet: a few frames a minute are lost, and a pause of about a quarter of a second can happen now and then. That is why this is not called v1.0.0. It was made with v0.98.0 before the mods folder was added.

## 📥 Installation

**You must provide your own compatible Xbox 360 game files. Original game assets are not included.**

### Required Game Version

| | |
|---|---|
| Game | Pro Evolution Soccer 2018 |
| Platform | Xbox 360 |
| Region | Europe |
| Title ID | `4A3007D3` |
| Media ID | `0304E06C` |
| Title Update | None |
| `default.xex` SHA-256 | `18d1e93ee219bd590b2558b6004b05785a36e3bcb01219ef0bccb4bab3552c5d` |

The installer checks your game files and accepts only this version. To check yours in PowerShell, run `Get-FileHash default.xex` in the extracted game folder.

### Web Installer

1. Open the **[PES18-NX Web Installer](https://johnjames29.github.io/PES18-NX/)** in Chrome or Edge on your PC.
2. Choose **New installation** and select your extracted game folder or ISO.
3. Add mods if you want any.
4. Write straight to the SD card, or save a ZIP and extract it to the root of the card.
5. Create a forwarder with **4 CPU cores** and a **39-bit address space** (see below), and start the game from it.

Everything happens in your browser. Your game files are not uploaded.

### Forwarder: 4 Cores and 39-bit

The game needs a forwarder with **4 CPU cores** and a **39-bit address space**. In [Sphaira](https://github.com/ITotalJustice/sphaira), select PES18-NX, choose **Install Forwarder**, and change these two options before installing:

| Option | Set to | Sphaira's default |
|---|---|---|
| CPU Cores | **4 (Advanced)** | 3 |
| Address Space | **39-bit** | 36-bit |

### First Start

The game asks which button pictures you want. No shader cache is included, so the first matches stutter while the game builds its own.

**If you made your own Command Configuration in an older version, choose Type 1 in it once.** Buttons now go by their place in a match, so an older custom layout would be turned twice.

## 🔄 Updating

Choose **Update** in the installer and select your SD card. It replaces the program only: your game files, saves, settings, mods and shader cache stay.

## 🧩 Mods

Each mod is a folder of `.cpk` files in `switch/pes18-nx/mods/`. The game reads those files in place of its own. Delete the folder to remove the mod. If two mods change the same file, the last folder by name counts. The installer does all this for you.

| Mod | Support |
|---|---|
| Mods made of `.cpk` files for the Xbox 360 version | Yes |
| Language mods (text and commentary) | Yes, then choose the language in Extras, System Settings, Language Settings |
| Mods that need a changed `default.xex` | Their files only |

No mod is included here.

## 🔧 Troubleshooting

To get a log, set `log_file_writer = true` in `/switch/pes18-nx/pes18.toml`. It is written to `/switch/pes18-nx/logs/`. Attach that folder when you report a problem, and say what was on screen.

Known problem: the PC build froze once while the Master League intro video was being skipped. If that happens to you, let the video play.

## 🖥️ Running the installer yourself

The web installer above is all you need. To run your own copy instead, download the [`gh-pages`](https://github.com/JohnJames29/PES18-NX/tree/gh-pages) branch, then run this in its folder and open `http://127.0.0.1:8018` in Chrome or Edge:

```powershell
python serve.py .
```

## 💻 Source Code

This branch holds the source code of PES18-NX v0.98.0. No original game files, and no code generated from them, are included, so building it needs your own copy of the game.

| Folder | Contents |
|---|---|
| [`app/`](app) | Game-specific code, the renderer, and the CMake project |
| [`sdk/`](sdk) | ReXGlue SDK with the Nintendo Switch layer |
| [`natives/`](natives) | Reference collection of hand-written native functions |
| [`tools/`](tools) | Code generation, build, shader, and test tools |
| [`web-installer/`](web-installer) | The web installer's source |
| [`dist/`](dist) | The package's README and settings |
| [`docs/`](docs) | Documentation, including the [v0.98.0 notes](docs/release-v0.98.0.md) and the [controller report](docs/controller-integration-report.md) |

The project is built on the reNut Ultimate Base, whose original README is in [README-BASE.md](README-BASE.md). The ready-to-run installer is in the [`gh-pages`](https://github.com/JohnJames29/PES18-NX/tree/gh-pages) branch.

## 🛠️ Development Status

**Current Version: v0.98.0 (beta)**

Not confirmed yet: eight real controllers with this version, and the installer writing straight to a real SD card.

## ❤️ Credits

This project uses [ChanseyIsTheBest's reNut Ultimate Base](https://github.com/ChanseyIsTheBest/renut_nx_ultimate_base), whose [web installer](https://github.com/ChanseyIsTheBest/renut_nx_ultimate_installer) also supplied the ISO reader and ZIP writer, and [Renut's renderer](https://github.com/masterspike52/reNut) by masterspike52. [pes2018-recomp](https://github.com/sharifhidayatulloh/pes2018-recomp) by sharifhidayatulloh gave the idea behind the kit fix. Button pictures are by [Kenney](https://www.kenney.nl) (CC0).

Full credit goes to the original authors and contributors of the recompilation tools, rendering libraries, and development frameworks used by this project. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## 📄 License

The GPL-covered port and installer source code are licensed under the GNU General Public License v3.0 (GPL-3.0). Third-party components retain their respective licenses, as documented in the included license files and notices.

This license does not extend to the original game's proprietary code, assets, trademarks, or other intellectual property, which remain the property of their respective rights holders.
