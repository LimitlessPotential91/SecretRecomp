"""Explicit, recipient-run retrieval of sources for withdrawn builds. Never used in setup."""
import argparse
from pathlib import Path
import shutil
import tempfile

if __package__:
    from . import compliance, fetch
else:
    import compliance
    import fetch

HISTORICAL = {
    "squashfuse-0.5.2.tar.gz": fetch.SOURCES["squashfuse-0.5.2.tar.gz"],
    "type2-runtime-fedfad5.tar.gz": ("https://codeload.github.com/AppImage/type2-runtime/tar.gz/fedfad5",
                                    "21b78d2be9c81347880f0c8cb85cda890dc3d05c148e606f174acebb68aa364c"),
    "fuse-3.15.0.tar.xz": ("https://github.com/libfuse/libfuse/releases/download/fuse-3.15.0/fuse-3.15.0.tar.xz",
                           "70589cfd5e1cff7ccd6ac91c86c01be340b227285c5e200baa284e401eea2ca0"),
    "db-6.0.19.tar.gz": ("https://ftp.osuosl.org/pub/blfs/conglomeration/db/db-6.0.19.tar.gz",
                         "2917c28f60903908c2ca4587ded1363b812c4e830a5326aaa77c9879d13ae18e"),
    "Python-3.12.16.tar.xz": ("https://www.python.org/ftp/python/3.12.16/Python-3.12.16.tar.xz",
                             "b5796915dc45ff745cfb4e990a7e7c93d6f546328a102ce31448d69ebc37575c"),
}


def collect(destination):
    if destination.exists() or destination.is_symlink():
        raise ValueError("Choose a new directory")
    files = compliance.source_files()
    sources = fetch.obtain(HISTORICAL)
    with tempfile.TemporaryDirectory(dir=destination.parent) as tmp:
        kit = Path(tmp) / "kit"
        kit.mkdir()
        for name, source in sources.items():
            fetch.verified(shutil.copyfile(source, kit / name), HISTORICAL[name][1])
        for name, data in files.items():
            if name.startswith("licenses/") or name in {"LICENSE", "CORRECTIONS.md", "THIRD_PARTY_NOTICES.md",
                                                        "DEPENDENCIES.md", "LEGAL.md", "launcher/relink.sh"}:
                path = kit / ("relink.sh" if name == "launcher/relink.sh" else name)
                path.parent.mkdir(exist_ok=True, parents=True)
                path.write_bytes(data)
        kit.rename(destination)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    collect(parser.parse_args().destination)
