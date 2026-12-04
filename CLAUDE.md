# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

@AGENTS.md

## Claude Code notes

- The user writes in French. Reply in French, but keep code, UI text and project docs in English.
- Shell: PowerShell 5.1 (primary) or Git Bash. There is no real Python: the `python.exe` on `PATH` is a Microsoft Store stub. Use PowerShell with inline C# (`Add-Type`) for image or binary work.
- After editing C++ sources, rebuild with the CMake command from AGENTS.md and report any warnings. The build must stay warning-free.
- Put temporary files, screenshots and test builds in the session scratchpad, never in the project folder.
- Git commits: never add a `Co-Authored-By` trailer or any other Claude attribution. The message is only the description of the change.
