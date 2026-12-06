# rmHub

Native Omarchy desktop client for self-hosted [`rmfakecloud`](https://github.com/ddvk/rmfakecloud) servers and [`goMarkableStream`](https://github.com/owulveryck/goMarkableStream). Built with C++ and Qt Quick to browse folders, upload PDFs/EPUBs, export PDFs, generate device pairing codes, and view live tablet screen mirrors without opening a browser tab.

![rmHub](screenshot.png)

## Features

- **Direct `rmfakecloud` REST client:** Connects to any `rmfakecloud` server (local, LAN, or Tailscale) using its `/ui/api` endpoints — works even when your tablet is asleep.
- **Library management:** Browse nested folders, filter across your entire library (`/`), upload PDF/EPUB files (`U`), create folders (`N`), download rendered PDFs (`D`), delete items, and generate one-time pairing codes (`C`).
- **Live tablet mirror (`goMarkableStream`):** Toggle to the Live Mirror pane (`M`) to pull live frames from your tablet, auto-refresh while the window is active, copy frames to the clipboard, or send any frame or synced PDF straight to [`sketch`](https://github.com/jadonwb/sketch) (`A`) for annotation.
- **No secrets on disk:** Stores only non-secret connection settings (`serverUrl`, `streamUrl`, `username`) in `~/.config/rmhub/config.json` (or reads `RMFAKECLOUD_URL` / `RM_STREAM_URL`). Passwords are never saved.
- **Native Omarchy integration:** Follows the active Omarchy theme (light or dark), Hyprland window rounding, and system language live.

## Shortcuts

| Keys | Action |
| --- | --- |
| `G` | Connect / sign in |
| `/` | Filter documents |
| `Up` / `Down` | Select item |
| `Return` | Open folder or download PDF |
| `Backspace` | Go to parent folder |
| `U` | Upload PDF or EPUB |
| `N` | Create folder |
| `D` | Download selected PDF |
| `A` | Annotate selected PDF or live frame in Sketch |
| `C` | Generate device pairing code |
| `M` | Toggle Library / Live Mirror |
| `R` | Refresh library or live frame |
| `?` | Show or hide shortcuts |
| `Q` | Quit |

## Build & Install

```bash
./bin/build
./bin/test
cmake --install build --prefix ~/.local
```

Requires Qt 6 (`qt6-base`, `qt6-declarative`, `qt6-svg`, `qt6-wayland`).
