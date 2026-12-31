# Third-party notices and corresponding source

## Rights and scope

The SecretRecomp integration is provided under [GNU GPL version 3 or later](LICENSE), without warranty. The GPL applies to the covered work. It does not grant rights to the commercial game, third-party marks, separately licensed components or the user's inputs. Keep existing copyright, licence, modification and warranty notices. These instructions do not add restrictions to third-party grants.

SecretRecomp contributors modified the integration and launcher packaging on 30 December 2026. Changes through 0.2.9-alpha include verified external-tool selection, ISO pairing, restricted RVZ staging, a Windows entry point without CRT startup, local hook selection, verified folder import, recoverable installation, selective engine downloads, distribution checks, Python payload selection and source provisions. The source and local runtime adaptations in `integrate.py` target [Wii Recomp b4ffa87](https://github.com/Zontex/wii-recomp/tree/b4ffa87a4efb188340b9a4d87008ef670b576adc) under GPL-3.0-or-later. See the [upstream credit ledger](licenses/wii-recomp.md) for the detailed origins, including Dolphin, WiiCompiled, Hermes, Hector Martin, Treeki and Open Shop Channel contributors. The local host uses Dolphin's replacement DSP data and Droid Sans replacements, copyright 2006–2014 Google. See the [font notices and Apache licence](licenses/font-licenses.txt). Keep these credits when modifying the integration. Upstream credits describe its wider tree, including features this builder does not use.

## Reading and rebuilding the launcher

For any cleared binary distribution, make **SecretRecomp-source.zip** and **SecretRecomp-runtime-source.zip** available alongside both launchers at the same download location at no extra charge. Put these exact filenames and directions in the release description. Maintain availability for as long as binaries are offered. Do not substitute an unrelated tag, a later branch or an upstream homepage. These are requirements for future distribution. Older releases lack these companions.

The first archive contains the complete launcher sources, including `launcher/windows.c`, the PowerShell setup source, `AppRun`, build scripts, licence texts and tests. The historical downloader was removed. [nodtool v2.0.0-alpha.12](https://github.com/encounter/nod/tree/v2.0.0-alpha.12) is separate software from encounter and contributors, licensed under MIT or Apache-2.0. Users obtain it independently. The optional browser button uses the system shell on Windows or the system xdg-open utility from xdg-utils on Linux. Neither is supplied here. No nodtool or DolphinTool binary or source is redistributed by these packages. The same launcher sources are present in the Windows executable's ZIP and the Linux SquashFS payload. Use a ZIP reader on Windows or extract a trusted AppImage with `--appimage-extract` on Linux. See [README](README.md#rebuilding-the-launchers) for the build commands. Building the launcher needs no game. General-purpose build tools are listed in [DEPENDENCIES.md](DEPENDENCIES.md).

## Linux runtime and user relinking

The AppImage contains **libfuse 3.15.0 under the [GNU Lesser General Public License 2.1](licenses/runtime/LGPL2.txt)**. The [upstream scope notice](licenses/runtime/libfuse.txt) distinguishes the library from GPLv2 tools in its source archive. The AppImage project modifies the library's mount helper handling and statically links it. The emitted image retains that runtime unchanged. Modification for your own use and reverse engineering for debugging such modifications are permitted for this combination. A changed library can be relinked. The project checksum checks govern official packaging only.

The runtime companion contains the [AppImage runtime at fedfad5](https://github.com/AppImage/type2-runtime/tree/fedfad51acc2860b2916a1eef32ba4a500ff31ef), its build scripts and mount patch, the libfuse and squashfuse sources, and supporting source archives. The source selection and verification limits are in [DEPENDENCIES.md](DEPENDENCIES.md). For local relinking on x86-64 Linux use the following procedure.

1. Extract the runtime companion into an empty `kit` directory. Review `relink.sh` and the included runtime source and patch. The script builds the library without installing a privileged mount helper or creating devices. To modify libfuse, add `kit/local.diff` as a unified patch relative to the library root with a/ and b/ prefixes. It is applied after AppImage's mount.c patch. Mark and date modifications. The script reads the two source archives instead of downloading them again. It installs build tools and support libraries in a disposable container, so network access is needed. Use only trusted inputs.
2. From the parent directory on x86-64 Linux, run the following with Podman. Use a dedicated kit directory because the Z option may relabel it for SELinux. The output runtime can be combined with the original filesystem without any game data.

```sh
set -eu
podman run --rm -v "$PWD/kit:/kit:ro,Z" docker.io/library/alpine:3.21 sh /kit/relink.sh > runtime-x86_64
offset=$(./SecretRecompLauncher.AppImage --appimage-offset)
test "$offset" -gt 0 || exit 1
tail -c "+$((offset + 1))" SecretRecompLauncher.AppImage > payload.sqfs
cat runtime-x86_64 payload.sqfs > modified.AppImage
chmod +x modified.AppImage
./modified.AppImage --appimage-extract-and-run --help
```

Runtime notices cover [probonopd](licenses/runtime/appimage.txt), [Simon Peter, Alexander Larsson and others](licenses/runtime/runtime-c.txt), [musl](licenses/runtime/musl.txt), [squashfuse](licenses/runtime/squashfuse.txt), [Zstandard](licenses/runtime/zstd.txt), [zlib](licenses/runtime/zlib.txt) and [mimalloc](licenses/runtime/mimalloc.txt). The companion omits mimalloc’s prebuilt bin directory, PNG examples and documentation images in mimalloc and zstd, and zstd’s compressed gzip test fixture. A modified-library relink and launcher help run succeeded on Linux. The [build record and exact Alpine patch sources](DEPENDENCIES.md#static-runtime-evidence) identify the historical static inputs. No written source offer or completed historical cure is asserted.

## Interpreter and Windows notices

The launchers use Astral's [python-build-standalone 20261215](https://github.com/astral-sh/python-build-standalone/releases/tag/20261215) for CPython 3.12.16. Retain [all supplied interpreter and component notices](licenses/python), including the [PSF and historical licences](licenses/python/LICENSE.cpython.txt), [Tcl](licenses/python/LICENSE.tcl.txt) and [Tk](licenses/python/Tk.txt). Files are selected from the stripped install distributions. The new packaging omits optional modules and tools including pip, ensurepip, IDLE, Berkeley DB's extension, Tcl extras, Tk example graphics, development headers and import libraries, terminfo, the optional cookie jar and the VC redistributable DLLs. It does not patch CPython. The full upstream notice set covers some unused components too.

The Linux Tk build is based in part on the work of the [FreeType Team](https://freetype.org/). Portions of this software are copyright © The FreeType Project. All rights reserved. See its [licence](licenses/python/LICENSE.freetype.txt) and the X11, fontconfig, OpenSSL, SQLite, [Windows Tk zlib 1.3.1](licenses/python/LICENSE.zlib-1.3.1.txt) and other texts in the same directory. The Windows launcher stub is built with [Zig](licenses/zig.txt) and [MinGW-w64 headers and import libraries](licenses/mingw.txt) without the CRT startup objects. Microsoft runtime files must be installed from an authorised source under Microsoft's terms. They are excluded from the new packages.

## Information for recipients of withdrawn builds

The [withdrawal record](LEGAL.md#withdrawal-status) maps the older files to their observed payload revisions. Do not treat the latest source archive as a substitute for an earlier one. Historical licence texts are available here under [licenses](licenses), including [LGPL 2.1](licenses/runtime/LGPL2.txt), [Berkeley DB terms](licenses/python/LICENSE.bdb.txt) and [CPython terms](licenses/python/LICENSE.cpython.txt). The project [GPLv3 text](LICENSE) also applies to the covered project sources in the early Linux builder.

For the five historical AppImage variants with the same runtime prefix, the upstream [runtime sources and mount patch](https://github.com/AppImage/type2-runtime/tree/fedfad51acc2860b2916a1eef32ba4a500ff31ef), [libfuse 3.15.0](https://github.com/libfuse/libfuse/releases/tag/fuse-3.15.0), [squashfuse 0.5.2](https://github.com/vasi/squashfuse/tree/0.5.2) and [static library inputs](DEPENDENCIES.md#static-runtime-evidence) are identified. The [fetch script](launcher/fetch.py) pins their source downloads. The [relink procedure](#linux-runtime-and-user-relinking) applies to that prefix. Preserve the user's original files and use a private copy for relinking.

The earlier interpreter package included an optional Linux database extension. The [Berkeley DB 6.0.19 source](https://ftp.osuosl.org/pub/blfs/conglomeration/db/db-6.0.19.tar.gz) and [CPython 3.12.16 source](https://www.python.org/ftp/python/3.12.16/Python-3.12.16.tar.xz) were checked against the [Astral download manifest](https://github.com/astral-sh/python-build-standalone/blob/20261215/pythonbuild/downloads.json). The corresponding [interpreter build recipes](https://github.com/astral-sh/python-build-standalone/tree/20261215) include the build configuration and patches. The licence text in the DB archive matches the retained notice apart from the initial file identifier comment.

These links document available materials. There is no record establishing delivery of a complete correction to past recipients or confirming resolution with every affected rights holder. Do not redistribute the withdrawn downloads or any private game materials through this project.
