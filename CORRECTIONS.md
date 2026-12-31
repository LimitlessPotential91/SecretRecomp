# Source and licence corrections for withdrawn SecretRecomp builds

31 December 2026

If you downloaded Experimental/Testing or v0.2.0-alpha through v0.2.7-alpha, use this page to find the missing notices, source information and Linux relinking instructions. The project withdrew these downloads as a precaution on 30 December. **You do not need to run a withdrawn launcher to use this information.** Keep existing files private. Never send us game files, keys, generated code or saves.

## Find your version

The [withdrawal record](LEGAL.md#withdrawal-status) lists every retired asset. The [comparison with archived builds](LEGAL.md#historical-evidence-and-remediation) records SHA-256 prefixes and the revisions that match the project files inside each download. Some later tags reused earlier builds.

| Download | Matching project revision | Relevant materials |
|---|---|---|
| Experimental/Testing Linux builder | `64500ed` | The [GPLv3 text](LICENSE) omitted from the separate tar |
| v0.2.0-alpha | `572b8c0` | Interpreter notices and Linux runtime materials below |
| v0.2.1-alpha | `1d02ed8` | Same |
| v0.2.2-alpha | `7bdfb50` | Same |
| v0.2.3-alpha, v0.2.4-alpha, v0.2.5alpha | `b1ce296` | Same |
| v0.2.6-alpha, v0.2.7-alpha | `f10e183` | Same |

These revisions identify project files for comparison. Some historical trees also contain outdated binaries and material subsequently removed. The current source package describes the replacement launcher.

## Get the notices and source

- **All users** can read the [project licence](LICENSE), [component notices](THIRD_PARTY_NOTICES.md), [dependency inventory](DEPENDENCIES.md) and [full licence directory](licenses).
- **Windows and Linux** used the Astral CPython distribution. See the [Python and Tk notices](licenses/python), [CPython 3.12.16 source](https://www.python.org/ftp/python/3.12.16/Python-3.12.16.tar.xz), [pinned build recipes](https://github.com/astral-sh/python-build-standalone/tree/20261215) and [component source manifest](https://github.com/astral-sh/python-build-standalone/blob/20261215/pythonbuild/downloads.json).
- **Earlier Linux builds** included the optional Python database extension. See the [Berkeley DB 6.0.19 source](https://ftp.osuosl.org/pub/blfs/conglomeration/db/db-6.0.19.tar.gz), [Sleepycat terms](licenses/python/LICENSE.bdb.txt) and the Python sources above.
- **Earlier AppImages** statically linked modified libfuse 3.15.0. See [LGPL 2.1](licenses/runtime/LGPL2.txt), [scope](licenses/runtime/libfuse.txt), [libfuse source](https://github.com/libfuse/libfuse/releases/download/fuse-3.15.0/fuse-3.15.0.tar.xz), [AppImage source including the mount patch](https://codeload.github.com/AppImage/type2-runtime/tar.gz/fedfad5), [squashfuse 0.5.2](https://github.com/vasi/squashfuse/archive/0.5.2.tar.gz) and [Alpine recipes and patches](DEPENDENCIES.md#static-runtime-evidence). You may modify the covered library for your own use and reverse engineer the combination for debugging those modifications.

To collect the five source archives, notices and helper in one place, open a terminal in an extracted **SecretRecomp-source.zip** from 0.2.9-alpha or the matching source checkout. Use Python 3.12 or later and an empty destination name. This step requires internet access. It downloads from the upstream sites and verifies each SHA-256 before assembling the directory. It does not install or execute the retrieved sources. The graphical launcher never runs this helper.

```sh
python3 launcher/historical.py kit
```

The [source list and digests](launcher/historical.py) identify the archives. Report broken links or missing materials through [GitHub Issues](https://github.com/LimitlessPotential91/SecretRecomp/issues/new) with the version and filename only.

## Rebuild the historical runtime on Linux

Use a disposable x86-64 Linux environment with Podman. Review the [build helper](launcher/relink.sh) first. The Alpine container installs build dependencies over the network. The script applies the upstream mount patch and builds the library without installing a privileged helper. To change libfuse, optionally place a unified patch named `kit/local.diff` with `a/` and `b/` prefixes in the kit. It applies after the upstream change. Mark and date your changes.

Run from the directory containing `kit`. Use a dedicated folder because the container's Z mount option can relabel its contents. Keep the result private.

```sh
set -eu
set -C
podman run --rm -v "$PWD/kit:/kit:ro,Z" docker.io/library/alpine:3.21 sh /kit/relink.sh > runtime-x86_64
```

To recombine the runtime with a private copy of a matching **old** AppImage, first check the original prefix. The five distinct historical images used the same 944,632-byte prefix. The commands below read it as data and create a separate output. The new 0.2.9-alpha AppImage has a different runtime and its own [rebuild instructions](THIRD_PARTY_NOTICES.md#linux-runtime-and-user-relinking).

```sh
set -eu
old=SecretRecompLauncher.Appimage
set -C
digest=$(head -c 944632 "$old" | sha256sum)
test "$digest" = "617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46  -"
{ cat runtime-x86_64 && tail -c +944633 "$old"; } > modified.AppImage
chmod +x modified.AppImage
```

Rolling Alpine packages may differ from the original build. The relinking procedure supports changes to the library. It does not promise identical output. The project cannot establish who received earlier materials or whether further corrective action is required. This notice does not claim that past omissions have been cured or that the former runtime may be distributed again.
