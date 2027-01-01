# ADR-0020. The macOS application

- **Status:** proposed
- **Amends:** ADR-0017 and ADR-0019 for the macOS bundle

## Context

Finder starts an application without a game directory. Changing even a
writable bundle would invalidate its signature. A player must be able to
replace the application without losing settings or saves.

## Decision

- Pack the tested executable in `mm6r.app/Contents/MacOS`. Only the engine's
  tracked `rules/`, `ui/` and `lang/` go in `Contents/Resources`, SDL's base
  path. A command-line build keeps its existing layout.
- Logs, crash reports, the UI cache, `mm6r.ini`, optional `art/` and the
  selected folder (`game-path`) live in `~/Library/Application Support/mm6r`.
  Never probe the bundle for write access.
- Use the argument, then `MM6R_DATA_PATH`, then the last successful selection.
  Never scan the app's parent. Finder may launch it in Documents or Downloads
  where listing the folder can block on a privacy prompt before the first window.
  Otherwise ask for the installed game's
  folder. Cancel exits normally. Only remember a selection after the
  engine opens the game data. Explicit paths never replace the selection.
- Share the game's `Saves` when writable. For a read-only installation use
  the existing per-path overlay under Application Support (ADR-0019).

## Consequences

The zip contains no game data. An ad hoc signature protects bundle integrity
for local testing. Public distribution with Developer ID and notarization
remains a separate release step.
