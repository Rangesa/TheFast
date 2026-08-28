# TheFast architecture

The application owns all live services and all worker lifetimes.  Memory and
input backends are selected at startup and are not visible to the parser or
state consumers through global objects.

```text
                         Application
                      /       |        \
             MemoryReader  InputManager  WorkerGroup
                  |             |             |
        VMM / Snapshot / Mock   backends   sampler workers
                  |                           |
                  +------ RuntimeContext -----+
                                         |
                                  RuntimeState
                    +------------+----------+------------+
                    |            |          |            |
              GameSnapshot  CameraSnapshot RenderSnapshot InputState
                    |            |          |            |
                    +------------+----------+------------+
                                         |
                                      Renderer
```

## Ownership and dependency injection

`Application` owns `IMemoryReader`, `InputManager`, `RuntimeContext`,
`RuntimeState`, and `WorkerGroup`.  `RuntimeContext` contains the injected
memory reader and validator.  `ProductionParser`, `RuntimeValidator`, and the
sampling functions receive this context; they do not obtain a backend from a
singleton.

The input manager is also application-owned.  Its writer thread is stopped
and joined explicitly during application shutdown.  The input diagnostic mode
constructs a backend locally and does not initialize memory or DMA.

## State publication and thread model

Readers never inspect a partially written game or camera record.  A worker
builds a value, then `RuntimeState` publishes it through a mutex-protected
`shared_ptr<const T>` channel.  Consumers hold a const shared pointer for the
duration of a frame.  Multiple writers are serialized by the channel's writer
mutex.  This is intentionally correctness-first; it is not a lock-free
optimization.

The production workers are:

* world/entity refresh;
* camera refresh;
* keyboard state refresh;
* aim consumer.

All are owned by `WorkerGroup`; detached production threads are not used.

## Shutdown order

```text
UI/main requests stop
        -> workers observe stop
        -> workers exit and are joined
        -> RuntimeContext and RuntimeState are released
        -> InputManager shuts down its backend/writer
        -> memory reader is released
        -> VMM/serial RAII cleanup
```

Partial initialization follows the same rollback path.  A worker creation
failure requests stop, joins workers that were created, then releases input
and memory services.

## Backend boundaries

`IMemoryReader` is the only memory read contract above the memory backend.
`VmmMemoryReader` is the only production implementation that calls VMMDLL;
snapshot and mock readers are offline/deterministic implementations.

`IInputBackend` is the only input contract above `InputManager`.
`SerialTransport` and its Windows serial calls remain in the input subsystem.
Movement commands are coalesced into a bounded one-slot queue and have one
writer.

## Offline replay and tests

`thefast-tests.exe` supports `input-tests`, `memory-tests`, `runtime-tests`,
`all-tests`, and the existing replay diagnostic.  Snapshot replay uses the
same parser/validator path as the live application; the backend is injected
at construction.  Offline tests do not require VMM.dll, an FPGA, a game
process, or physical MAKCU/KMBox hardware.

Run the complete local gate with:

```powershell
.\scripts\verify.ps1
```

The workflow in `.github/workflows/verify.yml` performs the same Release x64
offline verification on Windows.  Hardware status is intentionally not
represented as a software test result.

## Game-layout boundary

This refactor does not infer or add any game layout.  GWorld, GameState,
current health, camera cache roots, bones, and ComponentToWorld remain in the
same unresolved/validated state as before this architecture pass.
