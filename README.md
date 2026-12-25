# AutoBook client — source code

This repository contains the complete source code of the AutoBook desktop
client, as required by the GNU General Public License, version 3.

The AutoBook client is a modified and extended version of
[Kitsas](https://kitsas.fi), the open-source accounting software by
Arto Hyvättinen and Kitsas Oy. The copyright of the original code belongs to
its original authors; AutoBook Oy holds the copyright to its own
modifications and additions. This version is not released, endorsed or
supported by Kitsas Oy.

## Modifications

Modified by AutoBook Oy, 2026. Starting from the Kitsas source code, AutoBook
Oy has changed and extended the program (among others: connection to the
AutoBook cloud service, payroll, e-invoicing, AI assistant, multilingual
user interface and chart of accounts). The commit history of this repository
records the changes published in each release.

## License

GNU General Public License v3 — see [LICENSE](LICENSE) and
[NOTICE.txt](NOTICE.txt). Third-party components keep their own licenses
(e.g. SMTP client, QR code generator, WinSparkle), as noted in their source
files.

The AutoBook cloud service the client connects to is a separate program and
is not part of this repository.

## Building (Windows)

Requirements:

- Qt 6.8 for MSVC 2022 64-bit (with Qt WebEngine, Qt PDF, Qt SVG, Qt Network)
- Visual Studio 2022 Build Tools
- OpenJPEG via vcpkg: `vcpkg install openjpeg:x64-windows`
  (the project reads `KITSAS_VCPKG_ROOT`, default `C:/vcpkg`)

Build in a separate directory, not in the source root:

```
"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
mkdir build && cd build
C:\Qt\6.8.3\msvc2022_64\bin\qmake.exe ..\kitsas.pro
nmake release
```

The executable is written to `build\release\AutoBook.exe`.
`autobook-pack-zip.bat` and `AutoBookInstaller.iss` (Inno Setup) are the
scripts used to package the portable version and the installer.

### Google sign-in

The Google OAuth client credentials are not included. To enable Google
sign-in in your own build, register your own OAuth client and pass it to
qmake:

```
qmake ..\kitsas.pro "DEFINES+=AUTOBOOK_GOOGLE_CLIENT_ID=\\\"<id>\\\"" "DEFINES+=AUTOBOOK_GOOGLE_CLIENT_SECRET=\\\"<secret>\\\""
```

Without them the client builds and runs normally; only Google sign-in is
unavailable.
