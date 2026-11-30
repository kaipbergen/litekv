# Dev Log

## 2026-11-30

Worked through all three ideas from the last entry, plus one more sorted-set
gap found along the way:

- `ZRANK` / `ZREVRANK` — a member's standing in a sorted set, ascending or
  descending. Shares the score-then-member sort `ZRANGE` already uses so the
  ordering is consistent; `ZREVRANK` reverses that order instead of
  re-deriving it.
- `SPOP` / `SRANDMEMBER` — pick a random set member, with and without
  removal. `SPOP` is the first non-deterministic write command in the
  codebase, so it propagates to replicas as the specific `SREM` for the
  member actually popped rather than the raw `SPOP` — otherwise the replica
  would roll its own random member and silently diverge from the master.
  Verified this by hand with a running master+replica pair.
- Replaced the replica read-only command check — a long chain of
  `cmd.name == "..."` comparisons every write command had to be manually
  appended to — with a single `static unordered_set`. Same behavior, but a
  new write command is now a one-line addition instead of an easy-to-forget
  edit buried in an `if` (this is exactly how `SPOP` nearly got missed above).
- `ZPOPMIN` / `ZPOPMAX` — remove and return the lowest/highest-scoring
  member. Deterministic given the zset's state, so unlike `SPOP` it's safe
  to propagate the raw command to replicas, same as `ZADD`/`ZREM`.

All four are covered by new Catch2 cases in `tests/test_storage.cpp`; full
suite is at 106 cases / 304 assertions, still green. Also re-ran both
integration scripts (`integration_replication.py`,
`integration_admin_commands.py`) after the read-only-list refactor to make
sure the replica rejection behavior didn't shift.

Ideas for next time:
- `ZRANGEBYSCORE` / `ZCOUNT` — next sorted-set gap; `ZRANGE`'s existing
  sort-then-slice helper pattern should extend cleanly to a score bound
  instead of an index range.
- `HRANDFIELD` — hashes have the same "pick one without knowing the
  contents" gap that `SRANDMEMBER` just filled for sets.
- Worth checking whether `EXPIRE`/`PEXPIRE` (relative TTLs) have the same
  non-determinism problem `SPOP` had: propagating the raw relative-time
  command to a replica that applies it slightly later could leave the
  replica's expiry a few milliseconds off from the master's. Not touched
  today — out of scope — but worth a dedicated look given how deliberately
  `SPOP` had to dodge this same class of bug.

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
