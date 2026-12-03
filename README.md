# StockSafe: Inventory and Expiry Management System

Data Structures assignment, project 27. Written in C with a colorful GUI (raylib).

![Dashboard](docs/screenshots/dashboard.png)

## Features
- Dashboard with counts, stock value and a bar chart by category
- Add, edit, delete and search stock batches
- Sort by expiry, name, quantity or ID (merge sort on a linked list)
- Dispatch stock First-Expired-First-Out using a queue
- Alert queue for expired, expiring (30 days) and low-stock batches
- Records saved automatically to `inventory.csv`

## Run on GitHub (Codespaces, in the browser)
1. On the repository page click **Code > Codespaces > Create codespace on main**.
2. Wait until setup finishes (several minutes the first time).
3. Open the **Ports** tab and open port **6080** in the browser.
4. Click **Connect**. The password is `vscode`.
5. Back in the codespace terminal run `make run`. The app appears in the desktop tab.

## Download the Windows app built by GitHub
1. Open the **Actions** tab and click the latest successful **Build and test** run.
2. Under **Artifacts** download **StockSafe-windows**.
3. Extract the zip and double-click `inventory.exe` (keep `assets` beside it).

## Build on your own computer
**Windows:** install [MSYS2](https://www.msys2.org), open the **MSYS2 MINGW64** terminal:

    pacman -S --needed git make mingw-w64-x86_64-gcc
    cd /c/path/to/inventory-expiry-system
    make run

**Ubuntu/Debian:**

    sudo apt install build-essential git libx11-dev libxrandr-dev libxi-dev libxcursor-dev libxinerama-dev libgl1-mesa-dev
    make run

**macOS:** `xcode-select --install`, then `make run`.

The first build downloads and compiles raylib 5.5 into `deps/`, so it needs internet.

## Tests
    make test

## Layout
| Path | Contents |
|---|---|
| `src/inventory.c`, `src/inventory.h` | Linked list, queue, merge sort, dates, CSV files |
| `src/gui.c` | Graphical interface |
| `tests/test_inventory.c` | Tests for the logic |
| `docs/REPORT.md` | Project report |

The first start creates sample data. Delete `inventory.csv` to reset it.
Font: DejaVu Sans, see `assets/FONT_LICENSE.txt`.
