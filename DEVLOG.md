# Dev Log

## 2026-11-23

Added `HINCRBY` and `HINCRBYFLOAT`, the next unchecked item in
ROADMAP.md's "More data type coverage" section — hash fields had no
way to be used as counters (e.g. view counts, running balances)
without a read-modify-write round trip from the client.

- `Storage::hincrby` / `Storage::hincrbyfloat` in `src/storage.cpp`,
  mirroring the existing `incrby`/`incrbyfloat` parsing and error
  semantics (reject a non-numeric field without touching it) and the
  `zincrby` pattern for reusing `format_double`.
- Command dispatch in `src/server.cpp`, including AOF/replication
  propagation (logged as `HSET`) and the replica read-only guard.
- Unit tests in `tests/test_storage.cpp` for fresh-field creation,
  increment/decrement, and failure on a non-numeric field.
- Verified manually against a running instance over raw RESP
  (see commit for details) and the full Catch2 suite (91 cases) passes.

Ideas for next time:
- `ZRANK` / `ZREVRANK` — next natural sorted-set gap, same shape of work.
- `SPOP` / `SRANDMEMBER` — sets currently have no way to pick a random member.
- The replica read-only command list in `server.cpp` is a manually
  maintained string set that's easy to forget to update (as seen here);
  worth a shared table of command metadata (name → write/read, arity)
  instead of duplicating names across three places.
