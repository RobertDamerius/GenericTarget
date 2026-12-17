# Generic Target

<div align="center">
  <img src="documentation/img/icon.svg" alt="Generic Target Logo" width="30%">
  <br><br>
  <a href="https://github.com/RobertDamerius/GenericTarget/releases/latest"><img src="https://img.shields.io/github/v/release/RobertDamerius/GenericTarget?include_prereleases&label=release" alt="Latest release" /></a>
  <a href="https://github.com/RobertDamerius/GenericTarget/blob/main/LICENSE"><img src="https://img.shields.io/github/license/RobertDamerius/GenericTarget" alt="MIT License" /></a>
  <a href="documentation/index.html"><img src="https://img.shields.io/badge/docs-offline%20HTML-blue" alt="Offline documentation" /></a>
  <a href="https://mathworks.com/products/simulink.html"><img src="https://img.shields.io/badge/MATLAB-R2025b%2B-orange" alt="MATLAB R2025b+" /></a>
  <br><br>
</div>

Generic Target deploys MATLAB/Simulink models as real-time applications on Linux. The target can be any
**little-endian, 64-bit** machine (for example x86_64 or ARM64) running a **PREEMPT_RT** kernel; no
vendor-specific target hardware is required. The toolbox is designed for applications that communicate with
external devices over network interfaces, with support for UDP and TCP.

## 📋 Requirements

### Host Computer

- MATLAB R2025b or newer, with Simulink and Embedded Coder.
- SSH/SCP client for deploying to a remote target.
- C/C++ compiler configured in MATLAB with `mex -setup` to build or rebuild the driver blocks. On Windows, **MSYS2/MinGW64** is recommended for building the driver blocks.

### Target Computer

- A **little-endian, 64-bit** architecture (e.g., x86_64 or ARM64).
- **Linux**. A Linux desktop or Windows with WSL can be used for testing.
- A **PREEMPT_RT** kernel for real-time operation.
- **g++ 13 or newer**, with support for the **C++20** standard.

## ✨ Features

- **Hardware agnostic**: runs in Linux userspace and supports any Linux-compatible, 64-bit hardware.
- **Multi-rate scheduling**: executes tasks with multiple sample rates in prioritized parallel real-time threads with `SCHED_FIFO` policy.
- **UDP communication**: direct socket access, sender addresses, dynamic multicast joining, and socket error handling.
- **TCP communication**: connection lifecycle management, disconnection handling, and automatic reconnection.
- **Timing**: system time in local, UTC, and UNIX timestamp formats, model execution time, and high-precision UTC timestamps.
- **Data recording**: continuously writes and syncs samples to storage on a background thread, so completed records survive an abrupt failure without waiting for normal shutdown.
- **System monitoring**: exposes thermal zones, application arguments, CPU and task overloads, and task execution time.

## 📦 Install

Clone this repository or download the [latest release](https://github.com/RobertDamerius/GenericTarget/releases/latest). In MATLAB, run `install.m` to
add the toolbox to the MATLAB path. During installation, `install.m` asks whether to rebuild the Simulink driver blocks. Rebuilding them on the host system
is recommended for best compatibility; if you skip the rebuild during installation, you can run it later:

```matlab
GT.BuildDrivers()
```

The documentation also covers adding the toolbox as a reference project to an existing MATLAB project.

## 🚀 Get Started

Open [readme.html](readme.html) in a browser for the complete documentation: target setup, creating and deploying a model, and running the application. The shortest path is:

1. [Install the toolbox](documentation/install_toolbox.html) — `install.m` lets you rebuild the driver blocks during installation; you can also run `GT.BuildDrivers()` later.
2. [Prepare the target computer](documentation/prepare_target.html) — Linux with PREEMPT_RT and passwordless SSH.
3. [Create and deploy a model](documentation/create_and_deploy.html) — `GT.GetTemplate()`, develop, then `GT.GenericTarget(...).Deploy(model)`.

## 📖 Documentation

The offline HTML documentation is the entry point [documentation/index.html](documentation/index.html) (the
repository root `readme.html` redirects to it). Open it directly in a browser, or launch it from MATLAB:

```matlab
GT.OpenDocumentation()
```

The documentation covers installation, target preparation, core concepts (application lifecycle, timing and
scheduling, data recording, console output, deployment), worked examples, and a complete API reference for the
MATLAB package and the Simulink library.

## 📁 Repository Overview

| File / Directory    | Description                                 |
| :------------------ | :------------------------------------------ |
| `core/`             | Generic Target Core source and templates    |
| `documentation/`    | offline HTML documentation                  |
| `library/`          | MATLAB/Simulink library                     |
| `packages/`         | MATLAB `GT` package                         |
| `resources/`        | MATLAB project definition files             |
| `test/`             | test model and deployment scripts           |
| `GenericTarget.prj` | MATLAB project                              |
| `install.m`         | adds the toolbox to the MATLAB path         |
| `LICENSE`           | license information                         |
| `readme.html`       | redirect to the HTML documentation          |
| `README.md`         | this file                                   |

## 📄 License

This project is licensed under the MIT License. See [LICENSE](LICENSE) for details.
