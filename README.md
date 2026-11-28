# Zephyr™ Mechanical Keyboard (ZMK) Firmware

[![Discord](https://img.shields.io/discord/719497620560543766)](https://zmk.dev/community/discord/invite)
[![Build](https://github.com/zmkfirmware/zmk/workflows/Build/badge.svg)](https://github.com/zmkfirmware/zmk/actions)
[![Contributor Covenant](https://img.shields.io/badge/Contributor%20Covenant-v2.0%20adopted-ff69b4.svg)](CODE_OF_CONDUCT.md)

[ZMK Firmware](https://zmk.dev/) is an open source ([MIT](LICENSE)) keyboard firmware built on the [Zephyr™ Project](https://www.zephyrproject.org/) Real Time Operating System (RTOS). ZMK's goal is to provide a modern, wireless, and powerful firmware free of licensing issues.

Check out the website to learn more: https://zmk.dev/.

You can also come join our [ZMK Discord Server](https://zmk.dev/community/discord/invite).

To review features, check out the [feature overview](https://zmk.dev/docs/). ZMK is under active development, and new features are listed with the [enhancement label](https://github.com/zmkfirmware/zmk/issues?q=is%3Aissue+is%3Aopen+label%3Aenhancement) in GitHub. Please feel free to add 👍 to the issue description of any requests to upvote the feature.

## Local Nix Build Environment (`v0.3`, Apple Silicon macOS)

This branch includes a self-contained Nix flake (`flake.nix` / `flake.lock`) providing Zephyr SDK 0.16.9 (`arm-zephyr-eabi`, ESP32 / ESP32-S2 / ESP32-S3, `riscv64-zephyr-elf`), Zephyr 3.5 / ZMK Studio Python dependencies, `cmake`, `ninja`, `dtc`, `gperf`, `protobuf`, `dfu-util`, `esptool`, and `just` without modifying `~/.cmake/packages/` or Homebrew.

### First-time setup after cloning

Run once in the repository root to initialize the `west` workspace and keep Zephyr's CMake cache inside `.cache/zephyr` (do not run `west zephyr-export`):

```sh
nix develop --no-write-lock-file . --command sh -c '
  west init -l app/ &&
  west config --local build.cmake-args -- "-DUSER_CACHE_DIR=$PWD/.cache/zephyr" &&
  west update --fetch-opt=--filter=tree:0
'
```

### Entering the shell

- Manual:
  ```sh
  nix develop --no-write-lock-file .
  ```
- Optional `direnv` (keep `.envrc` and `.direnv/` local-only in `.git/info/exclude`):
  ```sh
  prepare-project-environment .
  /bin/cat .envrc
  direnv allow
  ```

### Build examples

```sh
# Standard build
west build -p -s app -d build/corne_left -b nice_nano_v2 -- -DSHIELD=corne_left

# With ZMK Studio enabled
west build -p -s app -d build/corne_left -b nice_nano_v2 -S studio-rpc-usb-uart -- -DSHIELD=corne_left -DCONFIG_ZMK_STUDIO=y
```

### Optional `just` workflow

`justfile.example` provides a generic template (using upstream `corne` / `nice_nano_v2`) for local multi-target builds. Keep your local `justfile` and `firmware/` output directory out of Git via `.git/info/exclude`:

```sh
printf '/justfile\n/firmware\n' >> .git/info/exclude
cp justfile.example justfile
```

If you manage your keyboard targets in a separate repository, your local `justfile` only needs a single `import` line (e.g., `import '../my-zmk-local-build/justfile'`).
