# SecretRecomp Development Requirements

- Preserve all existing working functionality.
- Maintain Windows and Linux compatibility.
- Prioritise root-cause fixes over symptom-specific workarounds.
- Avoid unnecessary architectural changes and unrelated refactoring.
- Do not alter original gameplay logic unless explicitly required.
- Do not introduce hardcoded offsets or timing values to conceal underlying faults.
- Avoid duplicating functionality that can be implemented through shared systems.
- Add regression tests where practical.
- Build and validate all affected components.
- Never claim successful runtime testing on a platform that is unavailable in the current testing environment.
- Clearly distinguish confirmed fixes from unverified potential fixes.
- Do not consider successful compilation alone to be proof that a runtime issue has been resolved.
- Do not introduce regressions into previously resolved issues.
- Preserve existing user saves, settings and generated game files.
- Preserve the project's requirement for users to supply their own legally obtained copy of the original game.
- Do not include copyrighted game assets or generated game code in public source packages.
- Document all modified files and remaining known issues.
- Explain the root cause of each confirmed issue and how the implemented changes resolve it.
- Do not increment the public release version or publish a release unless explicitly instructed.

## Legal, Copyright and Licensing Compliance

For every development task

- Respect applicable copyright, trade mark and software licensing obligations. Assess how new features, tools, downloads and dependencies affect them.
- Preserve local extraction and recompilation from the user's own appropriate, lawfully obtained game. Never introduce unauthorised game code, translation excerpts, assets, keys or generated outputs, including in examples, fixtures, history or updates.
- Verify provenance and redistribution rights for new code, dependencies, graphics, icons, fonts and other material. Record versions, sources, modifications, applicable terms and attribution in DEPENDENCIES.md, THIRD_PARTY_NOTICES.md and the licence files. Keep matching source and relinking materials available where required.
- Follow LEGAL.md. Review the proposed changes and run the repository and package checks. Inspect final contents independently of filenames. Apply the same requirements to stable releases, pre-releases and public launcher updates.
- Flag unresolved concerns and missing evidence in PROGRESS.md. Block publication while material copyright or licensing risks remain. Do not waive the checks, infer permission from possession, treat a disclaimer as clearance or guarantee legal safety.

## Launcher and release safeguards

- Keep normal setup graphical on Windows and Linux. Validate local input before acquiring tools. Preserve automatic private setup on Atomic Linux and never bypass installation consent or package verification.
- Keep legacy image handling outside both launcher payloads and the corresponding source bundle. Review the pinned engine file set and all indirect downloads. Do not add disc utilities or supply keys. Reopening a compatible build must allow Play without rebuilding. Keep warm-up optional.
- Never fetch disc utilities, directly or through upstream helpers, even in development and test scripts. Authenticate external executables before any probe and before use. Preserve tool-free folder imports. Keep image writes in private staging, verify the reviewed container before invoking external writers and validate the entire result before compiler setup.
- Keep the distinction between ISO header recognition with an existing extraction and direct import of an approved RVZ. Test invalid images, replaced tools, path handling and consent. Never weaken package signature checks to work around a compatibility-layer failure.
- Exercise cancellation, failed upgrades and recovery in disposable installations. Preserve original game files and user data. Check both compiled launchers, nested payloads, both source companions and SHA256SUMS against the exact commit before any upload. Record native and compatibility-layer results separately.
- Verify historical withdrawal independently of the tag list. Keep a withdrawal record without secrets. Do not delete refs or rewrite history as a side effect of retiring release assets.

## Progress Persistence and Session Recovery

To minimise lost progress and unnecessary repeated AI usage:

- Maintain PROGRESS.md throughout every development task.
- Update PROGRESS.md after each significant investigation, implementation milestone or completed test, rather than only at the end of a task.
- Record the current objective, completed work, outstanding tasks, modified files and relevant technical findings.
- Record confirmed root causes and unsuccessful approaches to avoid repeating investigations.
- Record build results, test results and outstanding verification requirements.
- Clearly identify the next implementation step.
- When resuming interrupted work, inspect PROGRESS.md, the current Git status and existing modifications before proceeding.
- Never restart an existing task unnecessarily.
- Never discard valid unfinished work solely because a previous AI session was interrupted.
- Preserve sufficient technical context for another AI session to continue development efficiently.
- Do not mark incomplete or unverified tasks as completed.
