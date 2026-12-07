# Code Intelligence & Editing Invariants

1. **Dedicated Tool Mandate**: Perform all edits with `edit_file`, `write_file`, or `ast-grep`; never use terminal scripts (`sed`, `awk`, `python -c`, PowerShell `-replace`).
2. **Direct Symbol Targeting**: Locate symbols directly and read the full relevant function or block in a single `read_file` call; avoid micro-slicing or cold-start directory sweeps when `AGENTS.md` indexes the files.
3. **Zero Re-Reading Loops**: Never re-read unchanged lines within the same task; escalate to callers or build/header dependencies instead.
