# Development Environment and Build Guide

You can build directly on Linux or use Docker. The program uses Linux-specific features such as `signalfd`, `accept4`, and `prctl`, so native macOS and Windows environments are not supported (use WSL2 or Docker).

## Building on Linux

Requires GCC (with C++17 support), CMake 3.25+, Ninja, and GoogleTest. Ubuntu 24.04:

```bash
sudo apt-get install build-essential cmake ninja-build libgtest-dev
```

Build and test:

```bash
cmake --preset debug && cmake --build --preset debug && ctest --preset debug
```

Executables are located in `build/<preset>/bin/`.

| Preset | Purpose |
| --- | --- |
| `debug` | Daily development |
| `release` | Optimized, used for stress testing and deployment |
| `asan` | AddressSanitizer + UndefinedBehaviorSanitizer |
| `tsan` | ThreadSanitizer |

See [TESTING.md](TESTING.md) for test categories and how to write tests.

## Using Docker

See [`docker/Dockerfile`](../docker/Dockerfile) for the stages of the image. All tests are run when building the image; if they fail, the image will not be produced. The following commands are all run from the project root.

Build (default Release):

```bash
docker compose -f docker/compose.yaml build
```

Start the server and client:

```bash
docker compose -f docker/compose.yaml up -d
```

Run a single command:

```bash
docker compose -f docker/compose.yaml run --rm client deposit 500 payroll
```

Enter interactive mode:

```bash
docker compose -f docker/compose.yaml run --rm client shell
```

Run a stress test:

```bash
docker compose -f docker/compose.yaml --profile bench run --rm bench
```

Stop. WAL and snapshot are stored in the `bank-data` volume and will not be deleted:

```bash
docker compose -f docker/compose.yaml down
```

Stop and **permanently delete all ledger data**:

```bash
docker compose -f docker/compose.yaml down --volumes
```

Switch to the Debug build: prefix the command with `PRESET=debug` (`$env:PRESET="debug"` in PowerShell). See [CONFIGURATION.md](CONFIGURATION.md#docker-compose) for other available environment variables.

### Developing in a Container

VS Code can run **`Dev Containers: Reopen in Container`**. Or manually use the dev image:

```bash
docker build -f docker/Dockerfile --target dev -t bank-dev .
```

```bash
docker run --rm -v "$(pwd):/workspace" bank-dev bash -c "cmake --preset debug && cmake --build --preset debug && ctest --preset debug"
```

## Troubleshooting

| Symptom | Resolution |
| --- | --- |
| Build interrupted, exit code 137 | Out of memory; set `BUILD_JOBS=2` |
| After switching between local and container builds, CMake reports a path mismatch | Delete `build/` and rebuild |
| Container-generated `build/` cannot be deleted | Add `--user $(id -u):$(id -g)` to `docker run` |
| `data directory ... is used by another server` | A server is already running with the same data directory |
| `listen on ...: Address already in use` | Use a different `--port`, or stop the program occupying that port |
| `allocate shared memory` fails | `/dev/shm` has insufficient space (about 16 MB needed); Docker can increase it with `--shm-size` |
| `AUTH_FAILED` | The account must be between 1 ~ `--accounts`, and `--pin` must match on both sides |
| `INVALID_FRAME`, or immediate disconnection after login | `--xor-key` must match on both sides |
| Write transactions are slow | Limited by disk `fdatasync`, see [BENCHMARK.md](BENCHMARK.md) |
