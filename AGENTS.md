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