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
# Build the DMA application and the dependency-free test/diagnostic target.
msbuild tmzthegod.sln /t:Build /p:Configuration=Release /p:Platform=x64

# Run input, memory, Mock, Snapshot, and production replay tests without VMM.
.\x64\Release\thefast-tests.exe all-tests

# Run only the memory backend tests.
.\x64\Release\thefast-tests.exe memory-tests

# Replay a saved snapshot through the production parser/validator path.
.\x64\Release\thefast-tests.exe replay --memory-backend snapshot --snapshot-file capture.tmzmem

# Probe a real MAKCU without initializing memory/DMA code.
# On the currently connected machine, Device Manager shows the CH343 as COM7.
.\x64\Release\thefast-tests.exe --input-backend makcu --serial-port COM7 --serial-baud 115200

# Run the normal application with a selected backend.
.\x64\Release\tmzthegod.exe --input-backend makcu --serial-port COM7 --serial-baud 115200
```

The COM number can change after reconnecting the device. Select the port
whose Device Manager name is `USB-Enhanced-SERIAL CH343`; do not use a
Bluetooth virtual COM port.

The active MAKCU protocol is limited to the repository-verified
`km.version()\r\n`, `km.move(dx,dy)\r`, and optional `km.echo(0|1)\r` commands.
The serial port has no default and must be supplied at runtime.  The
dependency-free `thefast-tests.exe` target does not link the DMA or renderer
subsystems.

## Memory reader subsystem

Memory access is exposed through `memory::IMemoryReader`.  The VMM backend is
the only component that includes the VMMDLL implementation; parser and
validator code consume `ReadResult<T>` and never treat a default value as a
successful read.  Every request must be complete: zero-byte and partial reads
are errors.

The same contract is available through `MockMemoryReader` and
`SnapshotMemoryReader`.  Snapshot files use the deterministic `TMZMEM01`
format described in `cheatfile/memory/snapshot_memory_reader.hpp`.  v1 files
remain readable without metadata; v2 files can carry optional process/module
metadata used by the explicit `moduleBase()` contract.  Snapshot/mock tests
and production replay run from the dependency-free target:

```powershell
.\x64\Release\thefast-tests.exe all-tests
```

`RuntimeContext` owns the injected `IMemoryReader` reference used by the
production parser and validator.  The VMM backend is created only by the
application factory; offline replay does not initialize VMM, FPGA, or a live
process.  A snapshot without a validated game-global root reports
`UNRESOLVED` and never substitutes a guessed layout value.

VMM startup resolves the process PID before attaching the reader.  The reader
does not own a hardcoded process name; the application passes `Discovery.exe`
as its process-selection input.  VMM/scatter handles are RAII-owned, and all
VMMDLL operations sharing one acquisition session are serialized.

## Final architecture

The application now owns the memory reader, input manager, runtime state, and
worker group.  `Source.cpp` only parses `ApplicationConfig`, constructs
`Application`, and calls `run()`.

```text
Application
  +-- IMemoryReader (VMM / Snapshot / Mock)
  +-- InputManager (Null / Mock / MAKCU / KMBox)
  +-- RuntimeContext
  +-- RuntimeState snapshots
  +-- WorkerGroup
```

Game, camera, render, input, and screen data are published as immutable
snapshots.  Consumers receive the same state model for live VMM and offline
snapshot replay; no global memory or input service is used by production
parsers.  `thefast-tests.exe all-tests` covers input, memory, runtime state,
and production replay paths without VMM.dll, FPGA, a game process, or input
hardware.

Architecture documentation is in [`docs/architecture.md`](docs/architecture.md).
The local regression gate is [`scripts/verify.ps1`](scripts/verify.ps1), and
the Windows CI workflow is [`.github/workflows/verify.yml`](.github/workflows/verify.yml).

Game-layout items that were previously unresolved (GWorld, GameState, current
health, camera cache, bones, and ComponentToWorld) remain unresolved; this
pass changes ownership and testability only.
