# Licenses and external sources

The original S40 SDK, launcher, game implementation and build tools use the
MIT license in [LICENSE](LICENSE). Included third-party material retains its
original terms.

- Game textures, fonts and sounds in `homebrew/apps/mcpe/res/` come from the
  [MinecraftJ2ME resources](https://github.com/XaViewDnK/MinecraftJ2ME).
  The project's MIT grant applies to its code and does not relicense these assets.
- `tools/sdk/classes.zip` contains Nokia S40v6 API classes from
  [S40-SDK-Classes](https://github.com/0x726564/S40-SDK-Classes/tree/decec09b9479214ce790ed3ad2e9e07ef084bdc6/S40v6).
  These are Nokia SDK material and retain their original terms.
- Native builds link newlib/libm and GCC runtime helpers from the installed
  Arm GNU toolchain. Their notices are in `homebrew/licenses/` and are included
  in the application JAR.
- The setup script downloads ProGuard 7.10.0 with its distribution license.
  See [upstream](https://github.com/Guardsquare/proguard/tree/v7.10.0).
- The JDK 1.4.2 compiler is obtained separately under its original JDK license.
  See the [build instructions](docs/building.md#legacy-java-compiler).
- The optional desktop build uses the installed SDL2 library. See
  [SDL licensing](https://www.libsdl.org/license.php).
