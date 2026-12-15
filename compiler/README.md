# d3c compiler and SDK

`compiler/` contains the official `d3c` compiler, its embedded application
SDK, the app starter template, and the VideoCore IV assembler. The app system
uses native C++ programs and produces `.d3m0n` executables with an embedded
manifest and icon.

## Install

From the repository root, build and install for the current user:

```sh
make -C compiler
```

The default installation directory is `~/com.ares`; add it to `PATH` if
needed. For a system-wide install, use:

```sh
make -C compiler install INSTALL_FOR_EVERYONE=1
```

See the [app development guide](../docs/d3c-app-development.md) for
requirements, install details, and firmware integration.

Each compiler build increments the build ID in `compiler/VERSION`. The ID is
also copied into the installed SDK headers. Applications fail at compile time
when the compiler and SDK build IDs differ, preventing an outdated compiler
from silently producing incompatible applications.

In QEMU DEBUG mode, `make run` starts the `virt` machine with virtio-GPU
scanout and virtio block storage. GPU acceleration can be switched with
`GPU_ACCELERATION=1` or `GPU_ACCELERATION=0`; it defaults on for DEBUG QEMU
builds and off otherwise. The SDK still rasterizes shapes and images in
software because the configured virtio-GPU 2D device does not expose drawing
commands. With acceleration enabled, drawing through `Display` tracks a
damage rectangle so `Display::present()` can submit only that region to the
kernel and virtio-GPU instead of scanning and presenting the whole surface.
Code that writes directly to the public `Display::fb` buffer should call
`mark_dirty(x, y, width, height)` before presenting. Calling `present()` with
no tracked damage retains the full-surface compatibility path until drawing
APIs have tracked a change; after that, unchanged presents are skipped.

The kernel and SDK are built separately. Use the same flag for both so the
kernel selects the virtio-GPU path and the embedded SDK enables damage-based
updates:

```sh
make DEBUG=1 GPU_ACCELERATION=1
make -C compiler GPU_ACCELERATION=1
```

Set the flag to `0` in both builds to use the non-accelerated presentation
path. Native H616 builds continue to use the LCD display path.

## Create and build an app

```sh
d3c init my-app
cd my-app
make
```

The template builds `my-app.d3m0n`. It includes a Makefile, `icon.ico`, a C++
entry point in `src/main.cpp`, and a sample window in `src/windows/`. The
application model, controls, and event callbacks are explained in the
[SDK programming guide](../docs/sdk-programming-model.md); public declarations
are documented in the generated [SDK reference](../docs/README.md).

## Compiler modes

`d3c` compiles C/C++ source and links the SDK runtime into an app. Its GPU mode
passes assembler arguments following `--gpu` to the bundled VideoCore IV
assembler:

```sh
d3c --gpu shader.qasm -o shader.bin
```

Use `d3c --version` to inspect the compiler build and SDK availability.
