# Operating Systems Chain-Reaction Simulator

University project developed for the **Operating Systems** course at the University of Turin (academic year 2023/2024).

The project simulates a nuclear chain reaction through independent C processes coordinated with System V IPC. Atoms split, release energy and create new processes while an activator, a feeder and an adaptive inhibitor operate concurrently. A terminal dashboard reports the simulation statistics, and an optional Qt desktop application presents the same execution through an animated local interface.

## Project overview

The simulation is organized around six executables:

- `master` creates the IPC resources, starts the worker processes, applies the energy demand and selects the final termination condition;
- `atomo` represents one atom and waits for an activation message before attempting fission;
- `attivatore` periodically selects active atoms and sends activation messages;
- `alimentazione` introduces new atoms at configurable intervals;
- `inibitore` dynamically reduces fissions and absorbs part of the produced energy when enabled;
- `console` starts the simulation and accepts interactive commands while it is running.

Every atom has an atomic number. When activated, an atom above the configured minimum splits into two values whose sum is equal to the original number. The original process keeps one value and creates a child process for the other. The fission energy is calculated from the two resulting atoms and added to the shared energy balance.

The master consumes a fixed amount of energy once per second and terminates the simulation when one of these conditions is reached:

- **timeout** — the configured duration has elapsed;
- **explode** — stored energy exceeds the maximum threshold;
- **blackout** — stored energy cannot satisfy the next demand;
- **meltdown** — a process or IPC operation fails;
- **manual** — the user stops the simulation from the console or with a signal.

## Inter-process communication

The implementation uses the operating-system mechanisms studied during the course:

- **shared memory** stores process identifiers, counters, energy values and inhibitor state;
- **semaphores** protect shared data and coordinate worker readiness, the common start gate and console connection;
- **message queues** deliver activation commands to individual atom processes;
- **pipes** transfer the assigned atomic number from a splitting atom to its child;
- **signals** request shutdown and notify the console when the simulation has ended;
- `fork`, `exec` and `waitpid` manage the complete process hierarchy and its cleanup.

The master also publishes an atomic JSON snapshot under `runtime/state.json`. This file is generated at runtime and allows the graphical monitor to observe the simulation without changing the IPC protocol used by the C processes.

## Desktop monitor

The optional **Chain Reaction Monitor** is a local desktop application built with Python, PySide6 and Qt. It does not use a browser or start a web server.

The interface visualizes:

- active atoms orbiting around the current energy value;
- elapsed time and simulation status;
- activations, fissions and waste atoms;
- energy produced, consumed and absorbed during the last second;
- adaptive inhibitor percentages and blocked fissions;
- final statistics after the simulation terminates.

The monitor can be opened before the master. It waits for the first snapshot and then updates automatically throughout the execution.

## Repository structure

```text
.
├── config/                  Deterministic configurations used by the tests
├── docs/
│   └── project-report.pdf   Original course report
├── monitor/                 Qt desktop monitor and its unit tests
│   ├── tests/
│   └── widgets/
├── tests/
│   └── run_scenarios.sh     End-to-end termination tests
├── alimentazione.c          Atom feeder process
├── atomo.c                  Atom and fission process
├── attivatore.c             Atom activation process
├── common.c                 Configuration and IPC utilities
├── console.c                Interactive command console
├── file.h                   Shared structures and declarations
├── inibitore.c              Adaptive inhibitor process
├── master.c                 Simulation coordinator
├── Makefile
└── xx.txt                   Default simulation configuration
```

Generated executables, object files, IPC snapshots, Python caches and the monitor virtual environment are excluded from version control.

## Requirements

### Core simulation

- Linux or macOS with System V IPC support
- a C11 compiler (`gcc` or `clang`)
- `make`

The C simulation relies on Unix process and IPC APIs and therefore does not run natively on Windows. It can be compiled in a compatible Unix environment such as WSL.

### Graphical monitor

- Python 3.10 or newer
- an internet connection during the first launch to install PySide6

The launcher creates an isolated `.venv-monitor` environment when PySide6 is not already available. No Python package is installed globally.

## Build the project

Clone the repository, enter its directory and compile all C executables:

```bash
git clone https://github.com/Frero0/operating-systems-chain-reaction.git
cd operating-systems-chain-reaction
make
```

Compiler warnings are treated as errors. To select a different compiler:

```bash
make CC=clang
```

Remove generated executables and object files with:

```bash
make clean
```

## Run the interactive simulation

The complete interactive demonstration uses the desktop monitor and two terminals. Run each command from the repository root.

First, open the graphical monitor:

```bash
make monitor
```

In a second terminal, start the master process:

```bash
./master
```

When the master reports that all worker processes are initialized, open a third terminal and connect the console:

```bash
./console
```

Answer `y` to start the simulation, then choose whether the inhibitor should initially be enabled. While the simulation is running, the console accepts these commands:

```text
on       enable the inhibitor
off      disable the inhibitor
status   print a snapshot in the console
quit     stop the simulation cleanly
```

Entering a command is optional. After startup, the simulation continues until it reaches one of its termination conditions.

If an interrupted execution leaves System V IPC resources behind, remove them with:

```bash
make ipc-clean
```

## Run without the interactive console

Start the simulation immediately with the inhibitor disabled:

```bash
make run-auto
```

Start it with the inhibitor enabled:

```bash
make run-inhibited
```

The graphical monitor can remain open during either mode.

## Configuration

The default parameters are stored in `xx.txt` as `KEY VALUE` pairs:

| Parameter | Meaning |
| --- | --- |
| `N_ATOMI_INIT` | Number of atoms created before startup. |
| `N_NUOVI_ATOMI` | Number of atoms periodically added by the feeder. |
| `MIN_N_ATOMICO` | Atomic numbers at or below this value become waste when activated. |
| `N_ATOM_MAX` | Maximum atomic number assigned to a new atom. |
| `ENERGY_DEMAND` | Energy consumed by the master every second. |
| `ENERGY_EXPLODE_THRESHOLD` | Maximum safe stored-energy value. |
| `STEP_ATTIVATORE` | Activator interval in nanoseconds. |
| `ACTIVATIONS_PER_STEP` | Activation messages sent during each activator interval. |
| `STEP_ALIMENTAZIONE` | Feeder interval in nanoseconds. |
| `DURATA_SIM` | Maximum duration in seconds. |

A different configuration can be selected without modifying the default file:

```bash
SIM_CONFIG=config/timeout.conf ./master --auto
```

All values are validated before IPC resources or child processes are created.

## Tests

Run the complete test suite with:

```bash
make test
```

The end-to-end tests compile the project and exercise all four assignment termination conditions: timeout, blackout, explosion and an injected process-creation failure that verifies meltdown handling. The Python unit tests validate decoding and type checking for the state consumed by the graphical monitor.

The same suite runs automatically on GitHub Actions after every push to `main` and for every pull request.

To run only the monitor tests:

```bash
make monitor-test
```

## Documentation

The [`docs/project-report.pdf`](docs/project-report.pdf) file contains the original report prepared for the course submission. It describes the assignment requirements, the initial design choices and the role of each process in the simulation.

## Design scope

This is an educational concurrency project rather than a physical nuclear model. Atomic numbers, fission energy and inhibitor behavior are deliberately simplified to make process creation, synchronization, communication, failure handling and resource cleanup observable.

The graphical monitor is an additional presentation layer. The C simulation remains fully usable from the terminal and does not depend on Python or Qt.

## Academic context

This repository documents the chain-reaction simulator developed by Federico Santorsola for the University of Turin course *Operating Systems*. The implementation follows the original assignment while organizing the code, tests and execution workflow in a reproducible form suitable for independent review.

## Author

Federico Santorsola
