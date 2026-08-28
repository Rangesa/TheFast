# TheFinals-DMA

A DMA-based external project for THE FINALS, created as part of my interest in reverse engineering and game research.

## Visual Features
- Player boxes
- Player names
- Distance display
- Health information
- Team ID

## Aim Assistance
- Adjustable smoothing
- Bone selection
- Distance-based target selection
- Closest-target selection

This project is still experimental and may change over time.

If you have questions or would like to discuss the project, feel free to join the Discord:
[Discord](https://discord.gg/mgZEZM3vz6)

Special thanks to Liv for the health bar design and RequestFX for the ImGui menu design.
## Input subsystem

Input devices are selected at runtime through the device-independent input
manager.  The default backend is `none`, which does not transmit input.

```powershell

# Run the normal application with a selected backend.
.\x64\Release\tmzthegod.exe --input-backend makcu --serial-port COM7 --serial-baud 115200
```

The COM number can change after reconnecting the device. Select the port
whose Device Manager name is `USB-Enhanced-SERIAL CH343`; do not use a
Bluetooth virtual COM port.

The active MAKCU protocol is limited to the repository-verified
`km.version()\r\n`, `km.move(dx,dy)\r`, and optional `km.echo(0|1)\r` commands.
