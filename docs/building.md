# Building Minecraft S40

Run these commands from the extracted archive root on macOS or Linux.
The game sources, native SDK, Java launcher, Nokia S40 API classes and game
resources are included in this package.

Install Bash, Python 3.10 or later, a Java 8 JDK, LLVM with Clang and LLD,
and Arm GNU Toolchain 15.3.rel2 for `arm-none-eabi` with newlib/libm/libgcc.
For image conversion, install Pillow in your Python environment.

```sh
python3 -m pip install Pillow
python3 tools/setup.py
```

The setup script downloads ProGuard 7.10.0. It uses the API classes already
included at `tools/sdk/classes.zip`. Prepare the legacy Java compiler below.

Build scripts discover installed tools through `tools/env.sh`. Override
`JAVA8_HOME`, `LEGACY_JAVAC`, `PROGUARD_JAR`, `LLVM`, `CC`, `LD` or `ARM_GCC`
when needed. `LLVM` names the directory containing Clang, `llvm-mc`,
`llvm-objcopy`, `llvm-readobj` and `llvm-objdump`. `LD` selects LLD.
`SDK_CLASSES` can override the bundled Nokia API archive.

Java 8 runs ProGuard and the legacy compiler. The latter emits the Java 1.3 /
class version 45.3 bytecode required by the launcher. Java 8's own `javac`
cannot compile the phone classes.

### Legacy Java compiler

Use JDK 1.4.2's compiler. If you already have its `lib/tools.jar`, run:

```sh
python3 tools/prepare_javac.py /path/to/jdk1.4.2/lib/tools.jar
```

Otherwise, obtain `j2sdk-1_4_2_30-solaris-i586.tar.Z` from
[Oracle's Java 1.4 archive](https://www.oracle.com/java/technologies/java-archive-javase-v14-downloads.html).
After reading and accepting the [Oracle license](https://www.oracle.com/downloads/licenses/binary-code-license.html),
the direct-download method supplies the acceptance cookie explicitly:

```sh
mkdir -p tools/.deps/jdk1.4.2
curl --fail --location --cookie 'oraclelicense=accept-securebackup-cookie' --output tools/.deps/j2sdk-1_4_2_30-solaris-i586.tar.Z 'https://download.oracle.com/otn-pub/java/j2sdk/1.4.2_30-b04/j2sdk-1_4_2_30-solaris-i586.tar.Z'
gzip -dc tools/.deps/j2sdk-1_4_2_30-solaris-i586.tar.Z | tar -xf - -C tools/.deps/jdk1.4.2
python3 tools/prepare_javac.py tools/.deps/jdk1.4.2/SUNWj3dev/reloc/j2se/lib/tools.jar
```

The Solaris archive contains the compiler as Java bytecode; no Solaris
installation or native installer is needed. The preparation script relocates
the compiler package to avoid collisions with Java 8 and writes
`tools/.deps/legacy-javac.jar`. Keep the archive's license files alongside it.
These downloaded tools stay outside Git and the phone application's JAR.

Oracle's URL and cookie requirements can change. If the download returns an
HTML page instead of an archive, use the archive page to sign in and download
the same file, then continue with extraction and preparation.

## Phone build

```sh
bash homebrew/build.sh mcpe
```

The result is `homebrew/dist/mcpe/MCPES40.jar`, with a matching JAD in the same
directory. The JAR includes the native game and assets. Intermediate files
are generated under `homebrew/build/`.

## Desktop build

Install a C compiler, pkg-config and SDL2, then build and run the desktop game.

```sh
bash homebrew/apps/mcpe/host/build.sh
homebrew/build/mcpe-host/mcpe
```

Both builds use the bundled resources in `homebrew/apps/mcpe/res/`.
Set `MCPE_RES` to select a different resource directory.

## Checks

Run the host regression tests with Clang and its address/undefined-behavior
sanitizers. The package check follows a successful phone build.

```sh
bash homebrew/apps/mcpe/tests/run.sh
bash homebrew/apps/mcpe/tests/check-package.sh
```

The [game guide](../homebrew/apps/mcpe/README.md) describes controls, saves,
replays and optional performance benchmarks.
