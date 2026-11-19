#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Download ProGuard for the standalone MCPE source package."""

import urllib.request
from pathlib import Path
from zipfile import ZipFile

DEPS = Path(__file__).resolve().parent / ".deps"
PROGUARD_VERSION = "7.10.0"


def main():
    sdk = Path(__file__).resolve().parent / "sdk/classes.zip"
    if not sdk.is_file():
        raise SystemExit("Missing bundled tools/sdk/classes.zip; extract the complete source ZIP")
    DEPS.mkdir(parents=True, exist_ok=True)
    directory = "proguard-" + PROGUARD_VERSION
    if not (DEPS / directory / "lib/proguard.jar").is_file():
        archive = DEPS / (directory + ".zip")
        url = f"https://github.com/Guardsquare/proguard/releases/download/v{PROGUARD_VERSION}/{directory}.zip"
        print("Downloading", url, flush=True)
        urllib.request.urlretrieve(url, archive)
        with ZipFile(archive) as source:
            for entry in source.infolist():
                path = Path(entry.filename)
                if path.is_absolute() or ".." in path.parts:
                    raise ValueError("Unsafe archive path")
            source.extractall(DEPS)
    print("ProGuard ready. See docs/building.md for JDK 8 and the legacy compiler.")


if __name__ == "__main__":
    main()
