# SecretRecomp 0.2.10-alpha distribution review

1 January 2027 · Scope limited to this version and the inputs listed in [launcher/review.json](launcher/review.json).

## Ring interpolation update

Compared the changes through `f5f973f` with `v0.2.9-alpha`. The shared model matcher and synthetic tests are new project code under GPL-3.0-or-later. The only new header, `float.h`, comes from the existing C toolchain. The remaining changes cover documentation, version metadata and the manifest. The package inputs, engine pins, integration hooks, fonts, launcher runtime and third-party terms are unchanged. The [rendering comparison](RENDERING.md#dinosaur-jungle-rings) reports measurements. Captures, generated game code and private testing tools remain excluded.

## Linux runtime

The former prebuilt prefix statically linked a modified copy of libfuse. Historical distributions lacked the relinking materials and complete notices described in [the audit](LEGAL.md#historical-evidence-and-remediation). Redistribution of that runtime remains on hold. The new launcher has a different build and dependency set.

- [linux.c](launcher/linux.c) and [digest.zig](launcher/digest.zig) implement the project's extract-and-run entry point. [runtime.py](launcher/runtime.py) compiles a fixed list of BSD-licensed SquashFS reader and zlib decompression units with Zig's musl target. The program verifies its embedded filesystem before parsing it and runs AppRun from a fresh private directory.
- No libfuse, previous runtime binary, mount patch or library archive enters the new build or either source companion. Historical licence texts, source references and a separately invoked recipient helper are retained. No Berkeley DB extension or Microsoft VC runtime DLL is included.
- [CORRECTIONS.md](CORRECTIONS.md) supplies the withdrawal mapping, missing notices, source access and a route to rebuild the historical prefix. This review covers the new combination only. It makes no claim of retroactive compliance, contact with every recipient, or restoration of earlier rights.

## Origins of the title integration and prompt lettering

The maintainer reports AI-assisted development. With permission, the reviewer compared project-specific local Codex edit records with the committed files. No private messages, log excerpts, paths, session IDs or game data are published. The following evidence identifies where the code entered the project. It does not establish exclusivity or confer rights to the game.

| Component | Evidence reviewed |
|---|---|
| Button lettering in `src/prompts.c` | The 21 December creation command supplied 26 five-row letters. Two edits on 30 December supplied 10 digits and 11 punctuation patterns. All 47 values matched in order, grouped by edit, with no font file or third-party bitmap input in those edits. The table entered Git in `8e7883d` and was extended in `27efc7f`. |
| Button shapes and placement | The creation and later edits implement geometric tests for lines, circles and other button shapes. The runtime selects the configured binding and draws locally on the user's atlas. Sheet hashes, dimensions and coordinates identify the interface. No game sheet or official icon set is distributed. |
| Input and display hooks | The 21–23 December edits introduced the project integration, local movement helpers and menu callbacks. Later edits include the Party check in `4eb8ab9`, aspect handling in `2f56646` and the menu and Status changes in `27efc7f`. |
| Archive, progression and diagnostics | The 28–29 December edits and Git changes in `adc1b7f` and `b1ce296` record the project overrides, archive callback fix and diagnostic calls. The 30 December audit in `08834b5` replaced translated sequences with lookups against the user's local translation. |

All 63 distinct eight-digit title addresses in the reviewed hook section of `integrate.py` (lines 22–276) occur in the project edit records. The hook helper identifiers were also traced there. These counts are corroborating evidence. We reviewed the code's purpose and distinguished local interface facts and project-authored insertions from upstream runtime patch context, credited under [Wii Recomp](licenses/wii-recomp.md). The record does not establish independent creation of the original game or resolve the statutory questions in [LEGAL.md](LEGAL.md). Neither reviewed source file was changed for this review.

The [review manifest](launcher/review.json) records and checks the SHA-256 of both files, this review, the correction notice, packaging code and component notices. Reassess affected evidence when any reviewed input changes.

## Testing decision

The owner explicitly assigned Windows 10/11 end-to-end gameplay to public alpha testing. This is pending. [Native Windows Server CI and Linux packaging](https://github.com/LimitlessPotential91/SecretRecomp/actions/runs/52866904608) passed on the preceding launcher revision. Windows RVZ import, compilation and play were exercised under Wine with a prepared compiler. Continue native CI for the actual release revision, keep results separate and follow the [desktop checklist](README.md#windows-pre-release-testing).

Publication still requires clean source, package, checksum, commit and workflow checks. Preserve the original release history and keep the withdrawn binaries unavailable through Releases. The findings here are an engineering and source review, without a legal certification.
