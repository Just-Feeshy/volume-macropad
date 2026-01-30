# Volume Macropad (GPIO -> Volume Control)

Small Raspberry Pi GPIO macropad that drives system volume by calling a user
script. This project listens to three momentary buttons and maps them to
volume down, mute, and volume up.

## What it does
- Listens to GPIO 17, 27, and 22 (falling edge with pull-ups enabled).
- Debounces in-kernel and in user space.
- Runs a `Volume.sh` script as the target desktop user:
  - `--dec` on GPIO 17
  - `--toggle` on GPIO 27
  - `--inc` on GPIO 22

## Hardware
- Raspberry Pi (tested on Pi 5)
- 3x momentary push buttons
- Jumper wires

### Wiring
Buttons are wired as: **GPIO -> switch -> GND**.  
Internal pull-ups are enabled, so a press creates a falling edge.

GPIO mapping used by the code:
- GPIO 17: volume down
- GPIO 27: mute toggle
- GPIO 22: volume up

## Software
### Requirements
- `libgpiod` 2.x (with headers)
- `pkg-config`
- A `Volume.sh` script that accepts `--inc`, `--dec`, `--toggle`
- Hyprland-Dots (provides the expected `Volume.sh` layout and behavior)

### Hyprland-Dots dependency
This project expects the Hyprland-Dots setup because it uses the
`~/.config/hypr/scripts/Volume.sh` script from that repo. If you are not using
Hyprland-Dots, you must provide a compatible `Volume.sh` script or point to
your own script with `SCRIPTS_DIR`.

Hyprland-Dots: `https://github.com/JaKooLit/Hyprland-Dots/tree/main`

### Build
```sh
make
```

### Install
```sh
sudo make install
```

### Run (manual)
```sh
sudo ./macropad_volume --chip /dev/gpiochip4 --debounce-ms 60
```

### Systemd service (optional)
```sh
sudo make install-service
sudo systemctl enable --now macropad-volume.service
```

## Script location and user context
The binary looks for `Volume.sh` in:
1. `$SCRIPTS_DIR/Volume.sh` (if `SCRIPTS_DIR` is set), otherwise
2. `~/.config/hypr/scripts/Volume.sh`

When running as root, it tries to run the script as:
- `$TARGET_USER` if set, otherwise
- `$SUDO_USER` if set

If the script is not found or not executable, you will see an error on stderr.

## Photos
![Macropad front view](pics/Diego%20Fonseca.jpeg)
![Macropad alternate view](pics/Diego%20Fonseca%20(1).jpeg)
