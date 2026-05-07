# Repository Guidelines

## Project Structure & Module Organization

This repository is a Linux 5.10 kernel tree for the Rockchip TL3588 arm64 platform. Core kernel code follows standard upstream layout: `arch/`, `drivers/`, `fs/`, `include/`, `kernel/`, `mm/`, `net/`, and related subsystem directories. TL3588 board support is primarily under `arch/arm64/boot/dts/rockchip/`, with `arch/arm64/configs/TL3588-linux_defconfig` as the main configuration entry point. Early userspace is in `initramfs/`, described by `initramfs.list`; the static BusyBox source tree is in `busybox-1.37.0/`. Manual hardware test specifications live in `docs/test-cases.yml`.

## Build, Test, and Development Commands

Always load the cross-build environment first:

```bash
source ./setenv
```

Common commands:

```bash
make TL3588-linux_defconfig
make tl3588-evm.img -j"$(nproc)"
make arch/arm64/boot/dts/rockchip/tl3588-evm.dtb
make olddefconfig
make menuconfig
make -C busybox-1.37.0 -j"$(nproc)"
```

`tl3588-evm.img` builds the TL3588 boot images, including `resource.img`, `boot.img`, and `zboot.img`. Use `olddefconfig` after changing config fragments. Rebuild BusyBox only when the initramfs payload changes.

## Coding Style & Naming Conventions

Follow Linux kernel coding style: tabs for indentation, short functions, clear error paths, and subsystem-local naming conventions. Use existing file patterns before adding new abstractions. DTS node and property changes should match nearby Rockchip examples. Shell scripts such as `initramfs/init` should stay POSIX-friendly unless a dependency is already present in the initramfs.

## Testing Guidelines

There is no single automated project test harness. Validate kernel changes with the narrowest relevant build target first, then run `make tl3588-evm.img -j"$(nproc)"`. Hardware validation is described in `docs/test-cases.yml`; record board, wiring, boot image, and observed results when running those cases. For config changes, verify `.config` diffs and avoid committing incidental generated outputs.

## Commit & Pull Request Guidelines

Match the existing kernel-style history: use subsystem prefixes such as `ALSA:`, `RDMA/hns:`, or `[Patch] feature...` when appropriate, and keep the subject imperative and specific. Each PR should describe the affected subsystem or board feature, list build commands run, mention hardware tests performed or skipped, and link related issues or merge requests. Include boot logs or screenshots only when they clarify board-level behavior.

## Agent-Specific Instructions

Treat source files, DTS files, defconfigs, `initramfs/`, and `initramfs.list` as editable. Treat generated artifacts such as `.dtb`, `.cmd`, `vmlinux`, `System.map`, `boot.img`, `resource.img`, and `zboot.img` as build outputs unless explicitly asked to inspect or archive them. Do not revert user changes in this working tree.
