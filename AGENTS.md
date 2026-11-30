# Rules (Xournal++ fork)
- NEVER compile locally (weak CPU). No cmake/make/ninja. Builds run only in GitHub Actions.
- Read NOTES.md first (if it exists). Don't re-read files it already maps.
- Never read whole directories. Use rg/grep for symbols, then read only the needed line ranges.
- Minimal, literal edits. No refactors, renames, reformatting, or unrelated files.
- Match existing code style and the GTK version used in the repo.
- No new dependencies. Keep the binary small and fast.
- After each task, update NOTES.md (max 40 lines): files touched, key functions with file paths, done, next.
- Reply format: changed files, one line each. No long explanations.
- Commit small with clear messages.
