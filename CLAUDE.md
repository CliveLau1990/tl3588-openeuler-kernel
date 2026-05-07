# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Repository overview

This repository is a Linux 5.10 kernel tree for arm64, with board support for Rockchip TL3588 under `arch/arm64/boot/dts/rockchip/` and a repo-local minimal initramfs payload under `initramfs/`.

The current workflow in this checkout is centered on building a TL3588 kernel image with an embedded BusyBox-based initramfs for early bring-up and interactive shell access.

Key files for that flow:
- `setenv` exports the cross toolchain path and sets `ARCH=arm64` plus `CROSS_COMPILE=aarch64-openeuler-linux-gnu-`.
- `arch/arm64/configs/TL3588-linux_defconfig` is the main starting config for arm64 builds in this tree.
- `initramfs/init` is the `/init` script executed by the embedded initramfs. It mounts `proc`, `sys`, and `devtmpfs`, ensures console nodes exist, prints basic board info, then `exec`s `/bin/sh`.
- `initramfs.list` is the cpio file list intended for `CONFIG_INITRAMFS_SOURCE`.
- `docs/test-cases.yml` contains manually executed hardware test cases; it is not an automated test harness.

## Build and development commands

### Kernel cross-build setup

Most kernel builds in this repo should begin by loading the provided environment:

```bash
source ./setenv
```

That sets the openEuler aarch64 toolchain and target architecture expected by this checkout.

### Configure the kernel

Start from the repo's arm64 defconfig:

```bash
source ./setenv
make TL3588-linux_defconfig
```

Refresh an existing `.config` non-interactively:

```bash
source ./setenv
make olddefconfig
```

Adjust configuration interactively:

```bash
source ./setenv
make menuconfig
```

### Build common kernel artifacts

Build the kernel image, modules, and device trees:

```bash
source ./setenv
make -j"$(nproc)" tl3588-evm.img
```

Build only the TL3588 base DTB:

```bash
source ./setenv
make arch/arm64/boot/dts/rockchip/tl3588-evm.dtb
```

### Build with the embedded initramfs

The checked-in `.config` currently has `CONFIG_INITRAMFS_SOURCE=""`, so embedding the repo's initramfs requires setting it before rebuilding.

Common approach:

```bash
source ./setenv
make TL3588-linux_defconfig
scripts/config --set-str CONFIG_INITRAMFS_SOURCE "initramfs.list"
make olddefconfig
make -j"$(nproc)" tl3588-evm.img
```

### BusyBox payload

The initramfs shell depends on `initramfs/bin/busybox`, which is currently a statically linked aarch64 ELF binary.

There is also a vendored `busybox-1.37.0/` source tree with its own `.config`. If that binary needs to be rebuilt:

```bash
source ./setenv
make -C busybox-1.37.0 -j"$(nproc)"
```

The BusyBox config enables `CONFIG_STATIC=y`. After rebuilding, copy the resulting binary into `initramfs/bin/busybox` before regenerating the embedded initramfs.

## Testing and verification

### Manual board-level testing

Repo-specific validation currently lives in `docs/test-cases.yml` and is manual hardware testing, not automated CI. The file contains per-feature suites such as UART, GPIO, CAN, Ethernet, SPI, PCIe, RTC, and timer cases, with preconditions, wiring steps, and expected results.

When asked to "run a single test" in the context of this repo, first determine whether the user means:
- a kernel build target such as one DTB or one selftest suite, or
- one manual board test case from `docs/test-cases.yml`.

## Architecture notes

### Big-picture layout

This repo is primarily an upstream-style kernel source tree, so most code follows normal Linux subsystem boundaries (`drivers/`, `fs/`, `net/`, `mm/`, `kernel/`, and so on). The repo-specific value is in how the board bring-up pieces connect:

1. The arm64 kernel configuration starts from `arch/arm64/configs/TL3588-linux_defconfig`.
2. The TL3588 board description lives in Rockchip DTS files under `arch/arm64/boot/dts/rockchip/`, with `tl3588-evm.dts` as the base board and variant DTS files including it.
3. Early userspace is provided by an embedded initramfs rather than an external root filesystem.
4. That initramfs is composed from `initramfs.list` plus the repo-local `initramfs/` contents, most importantly the `initramfs/init` entrypoint and the static BusyBox binary.
5. At boot, `/init` mounts the minimal pseudo-filesystems, creates missing console nodes, prints diagnostic information, and drops into an interactive shell for bring-up and inspection.

### Generated vs source artifacts

Be careful not to edit generated kernel build outputs such as `.cmd`, `.dtb`, or other files under `arch/arm64/boot/dts/rockchip/` that are emitted by kbuild. Treat DTS, defconfig, `initramfs/`, and `initramfs.list` as source; treat build outputs as disposable.

### Repo-specific caveats

- `busybox-1.37.0/` is ignored in `.gitignore`, even though it exists in the working tree. Be careful not to assume BusyBox source changes will automatically be tracked.
- The checked-in `.config` has initramfs support enabled via `CONFIG_BLK_DEV_INITRD=y`, but does not yet point at the repo's initramfs source.
- `docs/test-cases.yml` describes external RTOS and board validation procedures; it should be treated as test specification input rather than executable test code.
