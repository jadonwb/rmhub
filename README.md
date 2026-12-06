# rmHub

Native Omarchy desktop client for self-hosted [`rmfakecloud`](https://github.com/ddvk/rmfakecloud) servers and [`goMarkableStream`](https://github.com/owulveryck/goMarkableStream). Built with C++ and Qt Quick to browse folders, preview PDFs/EPUBs/notebooks right in the app, drag-and-drop uploads, generate device pairing codes, and view live tablet screen mirrors without opening a browser tab.

![rmHub](screenshot.png)

## Features

- **Persistent session caching:** Sign in once — your session token is cached locally (`0600` in `~/.config/rmhub/session`, passwords are never stored) so rmHub reconnects automatically on launch.
- **In-app document viewer:** Selecting any notebook, PDF, or EPUB renders pages directly inside the window (`poppler`/`pdftoppm`) with page navigation (`PgUp`/`PgDn` or `[` `]`) and zoom (`Ctrl+=`/`-`/`0`).
- **Drag-and-drop & portal uploads:** Drop PDF or EPUB files anywhere on the Library window (or press `U`) to upload straight into the active folder.
- **Full-window Live Mirror (`goMarkableStream`):** Switch to Live Mirror (`2` or `M`) for a dedicated full-window tablet mirror with auto-refresh (`L`, automatically pauses when the window is inactive) and PNG clipboard copy (`Ctrl+C`).
- **Native Omarchy integration:** Follows the active Omarchy theme (light or dark), Hyprland window rounding, and system language live.

## Shortcuts

| Keys | Action |
| --- | --- |
| `1` / `2` (`M`) | Switch between Library and Live Mirror |
| `G` | Connect / connection settings |
| `/` | Filter library |
| `Up` / `Down` | Select item |
| `Return` | Open folder |
| `Backspace` | Go to parent folder |
| `U` | Upload PDF or EPUB (or drag-and-drop) |
| `N` | Create folder |
| `PgUp` / `PgDn` (`[` / `]`) | Previous / next preview page |
| `Ctrl+=` / `Ctrl+-` / `Ctrl+0` | Zoom in / out / fit |
| `D` | Download selected PDF |
| `Del` | Delete selected item |
| `C` | Generate device pairing code |
| `R` / `L` | Refresh / toggle Live Mirror auto-refresh |
| `?` | Show or hide keyboard shortcuts |
| `Q` / `Ctrl+Q` | Quit |

## Build & Install

```bash
./bin/build
./bin/test
cmake --install build --prefix ~/.local
```

Requires Qt 6 (`qt6-base`, `qt6-declarative`, `qt6-svg`, `qt6-wayland`) and `poppler` (`pdftoppm`, `pdfinfo`) for in-app document previews.
