# MOHAA Resolution Utility

A small Windows utility for changing display and graphics settings for **Medal of Honor: Allied Assault** and its expansions, **Spearhead** and **Breakthrough**.

## Features

- Apply a custom screen resolution, including resolutions not offered in the game's menus.
- Apply a one-click maximum-quality preset, including terrain detail, dynamic and entity lighting, volumetric smoke, decals, weather effects, and texture settings.
- Detect the game folder from common registry locations, or browse to it if automatic detection fails.
- Check `unnamedsoldier.cfg` in both the real game folder and its corresponding Windows VirtualStore location. The real config is preferred; VirtualStore is used as a fallback if the real location cannot be written.
- Apply settings to the expansions when their configs are found and the user confirms.

## Requirements

- Windows
- Medal of Honor: Allied Assault installed
- Run the game at least once so its base configuration file exists

The utility requests administrator privileges at launch so it can write to protected game folders. Windows displays a User Account Control prompt. If the base config is missing, run the game once and launch the utility again.

## Using the utility

1. Launch `MohaaResolutionUtil.exe` and approve the UAC prompt.
2. If the game folder is not found automatically, browse to the folder containing the game's `main` directory.
3. Enter a width and height, then choose **Apply Resolution**, or choose **Max Quality Settings**.
4. Confirm if you also want to update the detected expansion configs.

Settings are written to `main\configs\unnamedsoldier.cfg`, and to the corresponding `mainta` and `maintt` configs when available. If a write falls back to VirtualStore or fails, the utility reports the affected paths.

## Building on Windows

### Build script

From the repository folder, run:

```bat
vscodebuild.bat
```

The script uses MSVC when `cl.exe` and `rc.exe` are available on `PATH`; otherwise, it uses MinGW when `g++.exe` and `windres.exe` are available. It creates `MohaaResolutionUtil.exe` in the repository folder.

### VS Code build tasks

Open the repository folder in VS Code and run **Terminal → Run Build Task** (or press **Ctrl+Shift+B**). Choose **Build MohaaResolutionUtil (MSVC)** or **Build with g++ (MinGW)**.

- **MSVC:** Install the Visual C++ build tools and Windows SDK, and make `cl.exe` and `rc.exe` available in the VS Code environment. Opening VS Code from a Visual Studio Developer Command Prompt is one way to do this.
- **MinGW:** Install a Windows MinGW toolchain with `g++.exe` and `windres.exe` on `PATH`.

The executable embeds the administrator manifest. The project can be built from VS Code without opening the Visual Studio solution.

## License

See [LICENSE.txt](LICENSE.txt).
