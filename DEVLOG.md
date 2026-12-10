# Dev Log

## 2026-12-10

Picked up all three ideas from the last entry, in order:

- `ZCARD` - every other collection type already had a cardinality command
  (`HLEN`, `LLEN`, `SCARD`), and the gap had just bitten the `TYPE` zset fix
  two entries ago, which had to go through `OBJECT ENCODING` instead of a
  direct check for exactly this reason. `Storage::zcard` mirrors `scard`.
- `SDIFF` / `SINTER` / `SUNION`, plus their `STORE` variants
  (`SDIFFSTORE` / `SINTERSTORE` / `SUNIONSTORE`) as a follow-up commit - the
  "combine sets" gap `ZUNIONSTORE`/`ZINTERSTORE` already closed for sorted
  sets. `sdiff`/`sinter` share an `sdiff_or_sinter` helper anchored on the
  first key's members; `sunion` just dedupes through an `unordered_set`
  since it isn't anchored to one key the same way. The `STORE` variants
  reuse those same building blocks and a new `sstore_write_result` helper
  that fully replaces the destination (AOF: `SREM` of the old members, if
  any, then `SADD` of the new ones) - same shape as `ZUNIONSTORE`'s
  destination handling.
- `HSCAN` / `SSCAN` - hashes and sets only had the full-fetch
  `HGETALL`/`SMEMBERS`, no cursor-based iteration like `SCAN` already gives
  keys. Both sort their container's keys (fields or members) and reuse a
  new `scan_page` helper factored out of `Storage::scan` itself, instead of
  three near-identical copies of the same walk-and-match loop. The
  `MATCH`/`COUNT` argument parsing in `server.cpp` is shared the same way
  via `parse_scan_cursor_and_options`.

Full suite is now at 373 assertions / 145 test cases, still green. Verified
every new command by hand against a running instance over raw RESP
(including reading back the AOF lines the `STORE` variants produce), and
re-ran all three integration scripts after each change that touched the
write-command set or an existing command's dispatch code.

Ideas for next time:
- `BITCOUNT` / `SETBIT` / `GETBIT` / `BITOP` - the next "more data type
  coverage" gap in ROADMAP.md and the only bit-level operation support
  missing from the string command surface.
- `LINSERT` / `LREM` / `LSET` / `LTRIM` - lists are the only collection type
  that still can't be edited in place; everything today is push/pop at the
  ends plus a read-only `LRANGE`.
- `MOVE` (move a key between logical DBs) - a small, self-contained
  key/admin gap that's been sitting unchecked since `SELECT` landed.

## 2026-12-08

Picked up the open replication question and the first idea from the last
entry, plus one more bug found along the way:

- Fixed a real replication drift bug: `EXPIRE`/`PEXPIRE` were forwarding the
  raw relative command to replicas, so a replica's TTL countdown started
  whenever it actually processed the command (always a little later than
  the master, due to network/backlog delay) rather than from when the
  master ran it. Both now propagate the absolute deadline as `PEXPIREAT`,
  the same fix real Redis uses and the same shape of problem `SPOP` already
  had to dodge. Verified with a new integration test that acts as a
  bare-bones replica (does the `REPLCONF PSYNC` handshake, then reads the
  raw propagated RESP bytes) and confirmed it fails against the old
  behavior and passes against the fix.
- `HRANDFIELD` - the last "pick one without knowing the contents" gap,
  mirroring `SRANDMEMBER` for hashes.
- `ZUNIONSTORE` / `ZINTERSTORE`, with `WEIGHTS` and `AGGREGATE SUM|MIN|MAX`
  matching real Redis syntax. Destination fully replaces whatever was there
  before; AOF logs this as a `ZREM` of the old members (if any) followed by
  a `ZADD` of the new ones, reusing opcodes `load_from_path` already
  understands instead of teaching it a third one.
- While building `ZUNIONSTORE`, noticed `Storage::del`/`exists`/`touch` and
  the AOF `DEL` replay case all checked `data_`/`hashes_`/`lists_`/`sets_`
  but never `zsets_` - a key holding only a sorted set was invisible to
  `EXISTS`/`TOUCH`, reported as "none" by `TYPE`, and `DEL` would claim
  success without actually freeing it. Fixed all four spots; a key only
  reachable through `ZADD` had effectively no way to be deleted before this.

Full suite is now at 342 assertions / 124 test cases, still green, plus a
new `integration_expire_propagation.py` script. Re-ran both existing
integration scripts after every change today.

Ideas for next time:
- `SDIFF` / `SINTER` / `SUNION` (+ `STORE` variants) - the next "combine
  sets" gap, same shape of work as today's `ZUNIONSTORE`/`ZINTERSTORE`.
- `HSCAN` / `SSCAN` - hashes and sets still only have the full-fetch
  `HGETALL`/`SMEMBERS`, no cursor-based iteration like `SCAN` already gives
  keys.
- `ZCARD` is conspicuously missing - every other collection type has a
  cardinality command (`HLEN`, `LLEN`, `SCARD`) but sorted sets don't, and
  `TYPE`'s zset fix today had to go through `OBJECT ENCODING` instead of a
  direct check for exactly this reason.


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
