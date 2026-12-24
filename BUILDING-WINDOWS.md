# Building KsirK on Windows (MSYS2 UCRT64)

This branch adds native Windows build support for **KsirK** and **KsirK Skin Editor** using **MSYS2 (UCRT64)**, **Qt 6**, **KDE Frameworks 6**, and **libkdegames**.

## 1. Install MSYS2 and Dependencies

Install [MSYS2](https://www.msys2.org/) (e.g., `winget install -e --id MSYS2.MSYS2`), then open an **MSYS2 UCRT64** shell and install the required packages:

```bash
pacman -Sy --noconfirm
pacman -S --noconfirm --needed \
  mingw-w64-ucrt-x86_64-gcc \
  mingw-w64-ucrt-x86_64-cmake \
  mingw-w64-ucrt-x86_64-ninja \
  mingw-w64-ucrt-x86_64-pkgconf \
  mingw-w64-ucrt-x86_64-7zip \
  mingw-w64-ucrt-x86_64-extra-cmake-modules \
  mingw-w64-ucrt-x86_64-openal \
  mingw-w64-ucrt-x86_64-libsndfile \
  mingw-w64-ucrt-x86_64-qt6-base \
  mingw-w64-ucrt-x86_64-qt6-svg \
  mingw-w64-ucrt-x86_64-qt6-multimedia \
  mingw-w64-ucrt-x86_64-qt6-5compat \
  mingw-w64-ucrt-x86_64-qt6-declarative \
  mingw-w64-ucrt-x86_64-qt6-tools \
  mingw-w64-ucrt-x86_64-karchive \
  mingw-w64-ucrt-x86_64-kcolorscheme \
  mingw-w64-ucrt-x86_64-kcompletion \
  mingw-w64-ucrt-x86_64-kconfig \
  mingw-w64-ucrt-x86_64-kconfigwidgets \
  mingw-w64-ucrt-x86_64-kcoreaddons \
  mingw-w64-ucrt-x86_64-kcrash \
  mingw-w64-ucrt-x86_64-kdnssd \
  mingw-w64-ucrt-x86_64-kdoctools \
  mingw-w64-ucrt-x86_64-kguiaddons \
  mingw-w64-ucrt-x86_64-ki18n \
  mingw-w64-ucrt-x86_64-knewstuff \
  mingw-w64-ucrt-x86_64-kwidgetsaddons \
  mingw-w64-ucrt-x86_64-kxmlgui \
  mingw-w64-ucrt-x86_64-breeze-icons \
  mingw-w64-ucrt-x86_64-gettext-tools
```

## 2. Build and Install `libkdegames`

From the parent workspace directory (containing this repo as `ksirk/`):

```bash
git clone https://invent.kde.org/games/libkdegames.git
cmake -S libkdegames -B build-libkdegames -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$(pwd)/install" \
  -DBUILD_TESTING=OFF
cmake --build build-libkdegames -j
cmake --install build-libkdegames
```

## 3. Build and Install KsirK

```bash
cmake -S ksirk -B build-ksirk -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$(pwd)/install" \
  -DCMAKE_PREFIX_PATH="$(pwd)/install" \
  -DBUILD_TESTING=OFF
cmake --build build-ksirk -j
cmake --install build-ksirk
```

## 4. Run

From MSYS2 UCRT64:

```bash
./install/bin/ksirk.exe
```

Or from Windows Command Prompt / PowerShell (with `C:\msys64\ucrt64\bin` on `PATH`):

```cmd
set PATH=%CD%\install\bin;C:\msys64\ucrt64\bin;%PATH%
install\bin\ksirk.exe
```

## 5. Standalone C++20 Core Library (`core/`) & Unit Tests

The `core/` directory contains a zero-Qt, zero-KDE **C++20** game engine (`ksirk_core`) with a C ABI (`ksirk_core/c_api.h`) intended for future native Windows frontends (modern C++ / WinUI 3 or C# P/Invoke):

```bash
cmake -S ksirk/core -B build-core -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-core -j
ctest --test-dir build-core --output-on-failure
```

This builds `libksirk_core.a`, `libksirk_core.dll` (shared C ABI library), and runs `ksirk_core_tests` against `ksirk/skins/default/Data/world.desktop`.

## 6. Native Windows Win32 + Direct2D Edition (`win32/`) — Zero External DLLs

To build the lightweight, standalone native Windows frontend (`ksirk-win32.exe`) with **no Qt, no KDE, and no external DLLs** (only built-in Windows 10/11 OS libraries):

```bash
cmake -S ksirk/win32 -B build-win32 -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-win32 -j
```

Place the `skins/default` directory next to `ksirk-win32.exe` and double-click `ksirk-win32.exe` directly on any Windows 10 or Windows 11 PC.

### Building the Windows Installer & Portable ZIP

Install NSIS in MSYS2 UCRT64 (`pacman -S mingw-w64-ucrt-x86_64-nsis`), then run:

```powershell
powershell -ExecutionPolicy Bypass -File ksirk\win32\installer\build-package.ps1 -Version 1.0.0
```

This produces a ~1.3 MB per-user Windows Setup installer (`KsirK-Win32-1.0.0-Setup.exe`, no admin UAC required) and a ~1.4 MB portable archive (`KsirK-Win32-1.0.0-Portable.zip`) inside `release/`.

## License

KsirK is licensed under the GNU General Public License (GPL v2 or later). See `COPYING` for details.
