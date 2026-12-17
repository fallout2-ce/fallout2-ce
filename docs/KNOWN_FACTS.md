# Known facts

Things about the engine that surprise people. Why the fork behaves as it does: [`BEHAVIOUR_DECISIONS.md`](BEHAVIOUR_DECISIONS.md).

## Script variables

- **A script with no `local_vars` has no variable at all.** `local_var` reads -1 and writes are dropped. This is the original game, not a CE or fork quirk. An `== 0` first-time check is never true.
- **Returning 0 would not fix it.** With nothing stored, every read is the first one, so one-time rewards repeat. The fix is a `local_vars` count in `scripts.lst`.
- **A too small `local_vars` count is a different bug.** The script reads and overwrites another script's variable, on every engine.
- **Past the end of the map's whole variable array** `local_var` reads 0, as in the original game. Upstream CE reads -1.
