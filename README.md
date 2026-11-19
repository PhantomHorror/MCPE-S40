# Minecraft S40 0.6.10

This source package includes the game, desktop port, S40 native SDK and Java launcher, Nokia API classes, textures, sounds, tests and build scripts.

Install the toolchain described in [docs/building.md](docs/building.md), then run this command from the extracted directory.

```sh
bash homebrew/build.sh mcpe
```

The installable JAR is written to `homebrew/dist/mcpe/MCPES40.jar`.

The game sources are in `homebrew/apps/mcpe/native/`. See the [game guide](homebrew/apps/mcpe/README.md) for controls, save locations, desktop builds and benchmarks. Shared SDK sources are in `homebrew/src/` and headers are in `homebrew/include/`.

All project sources, API classes and game resources needed by the build are included. External dependencies are the compiler and linker toolchains, Java, ProGuard and Python packages. SDL2 and pkg-config are needed for the optional desktop version. QEMU is needed for the optional ARM benchmark.

See [LICENSE](LICENSE) and [THIRD_PARTY.md](THIRD_PARTY.md) for attribution.
