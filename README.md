# lsdj-kiosk

An unattended kiosk application for collaborative chiptune music creation at festivals and events. Runs the Game Boy emulator [SameBoy](https://github.com/LIJI32/SameBoy) via its [libretro](https://www.libretro.com/) core, loaded with the [LSDj](https://littlesounddj.com) music tracker. Users walk up, enter a name, and compose music using a gamepad. Sessions are automatically backed up and the system resets for the next person.

Designed for Linux-based handhelds (640x480, gamepad controls).

## Build

Dependencies: [SDL2](https://libsdl.org) (`libsdl2-dev`, `libsdl2-ttf-dev`, `libsdl2-image-dev`).

```bash
cmake -B build && cmake --build build -j$(nproc)
```

Outputs in `build/`: `lsdj-kiosk` (main app), `sameboy_libretro.so` ([libretro](https://www.libretro.com/) core), `tools/kioskwatch` (watchdog daemon).

### Cross-compilation

See [CROSS-COMPILE.md](CROSS-COMPILE.md) for AArch64/ARM64 builds.

### Platform-specific features (`-DANBERNIC=ON`)

Pass `-DANBERNIC=ON` to CMake to enable Anbernic handheld features:

| Feature | What it does |
|---|---|
| LED control | Calls `/opt/muos/script/device/rgb.sh` to set RGB LEDs based on kiosk state |
| CPU governor | Writes `powersave`/`performance` to `/sys/devices/system/cpu/cpu*/cpufreq/scaling_governor` |

Without this flag, the app builds clean for any Linux desktop or non-Anbernic device.


## Usage (user)

1. Plug in headphones and a gamepad. Press any button to wake from attract mode.
2. Pick your name from the list of previous users, or type a new one using the on-screen keyboard (D-pad to navigate, A to confirm).
3. Compose music using the gamepad. The controls map directly to the emulated Game Boy.
4. Hold **L1 + R1** to end your session. Your work is saved automatically and the system resets.

Session automatically ends after 5 minutes of inactivity (visual warning at 4:30).

## Usage (organizer)

### Deploy

Copy from the build directory to the target device:

- `build/lsdj-kiosk`
- `build/sameboy_libretro.so`
- `build/tools/kioskwatch` (optional — see below)
- `assets/` (lsdj.gb, font.ttf, attract.png)

The target device needs SDL2 runtime libraries installed. Run from a directory containing all assets and the libretro core.

### kioskwatch

An external watchdog that launches `lsdj-kiosk` as a child process and restarts it on crash or heartbeat timeout. Monitors controller combos for manual restart (`L2+R2+X+L3`) or shutdown (`L2+R2+X+R3`).

```sh
./kioskwatch                              # launch ./lsdj-kiosk
./kioskwatch ./lsdj-kiosk --emulator      # pass flags to child
```

### Data storage

| Path | Contents |
|---|---|
| `users.json` | Registered users, last login timestamps, session log |
| `saves/` | Per-session tar.gz backups (SRAM + savestate), one per session |

## Debug command-line flags

| Flag | Effect |
|---|---|
| `--emulator` / `-e` | Skip UI and launch straight into the emulator. Useful for testing. |
| `--profile` / `-p` | Enable runtime profiling. Send SIGTERM to print timing breakdown to stderr. |


Session backups are created automatically when a session ends. The session log tracks username, timestamps, backup path, and contribution bytes (number of SRAM bytes that changed).

## License

- The code in this project is licensed as MIT. See [LICENSE](LICENSE).
- `assets/font.ttf` is LiberationMono-Regular, licensed as SIL OPEN FONT LICENSE Version 1.1. See [font.LICENSE](assets/font.LICENSE).
- This project makes use of external code, included as submodules under their respective licenses:
    - [SameBoy](https://github.com/LIJI32/SameBoy) / Expat license
    - [rgbds](https://github.com/gbdev/rgbds) / MIT license
    - [miniz](https://github.com/richgel999/miniz) / MIT license
    - [nlohmann/json](https://github.com/nlohmann/json) / MIT license
    - [libretro.h](https://github.com/libretro) / MIT license

