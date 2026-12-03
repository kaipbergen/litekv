# Dev Log

## 2026-12-03

Picked up the first idea from the last entry: `ZRANGEBYSCORE` / `ZCOUNT`, the
next sorted-set gap in `ROADMAP.md`.

- `Storage::zrangebyscore` / `Storage::zcount` in `src/storage.cpp`. Both take
  plain `(double, bool exclusive)` pairs for the min/max bounds — parsing
  Redis's score-bound syntax (`-inf`/`+inf`, a leading `(` for an exclusive
  bound) lives in `server.cpp`'s new `parse_score_bound` helper, same split
  as `ZADD`'s float parsing already uses.
- Factored the score-sorting code that `zrange` and the `zrank`/`zrevrank`
  helper each had their own copy of into one `sorted_zset_members` function,
  since `zrangebyscore` needed the same ordering and three copies felt like
  one too many. `zcount` doesn't need the sort at all — it just counts
  matches directly off the unordered map.
- `ZRANGEBYSCORE` supports `WITHSCORES` and `LIMIT offset count`, matching
  real Redis syntax closely enough that `redis-cli` works against it
  unmodified. Verified by hand against a running instance: inclusive and
  exclusive bounds, `-inf`/`+inf`, `LIMIT`, and the `ERR min or max is not a
  float` / `ERR syntax error` failure paths.
- Both are read-only, so neither needed an entry in the replica
  read-only-command set or AOF/replication propagation.
- New Catch2 cases in `tests/test_storage.cpp` cover inclusive and exclusive
  ranges, `-inf`/`+inf`, `LIMIT` (including offset past the match count), and
  missing keys. Full suite is at 114 cases / 318 assertions, still green.

Ideas for next time:
- `HRANDFIELD` — still the oldest open item from two entries ago; hashes are
  the last collection type without a "pick one without knowing the contents"
  command.
- `ZUNIONSTORE` / `ZINTERSTORE` — natural follow-up now that `ZRANGEBYSCORE`
  established the score-bound parsing helper; these need a different kind of
  per-key weighting instead, but share the "combine two zsets" shape.
- The `EXPIRE`/`PEXPIRE` relative-TTL replication question flagged two
  entries ago is still open — worth a dedicated look before any more
  TTL-adjacent commands land.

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
