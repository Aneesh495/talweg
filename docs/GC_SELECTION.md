# Offline GC selection contract

The in-memory simulator's existing C-callable selector is implemented in ATS2.
C stores block counters and supplies scalar getters only. The ATS decision
scans the candidate list once; it does not perform or authorize media erases.

For each block, valid and invalid counts must fit within the block capacity.
Greedy selects the first greatest positive invalid count. Cost-benefit and
the existing CAT alias select the first greatest positive eligible score:

```
score = age * (pages_per_block - valid) / (pages_per_block + valid)
```

The score numerator is checked before multiplication in the unsigned 64-bit
domain. A zero or overflowing age, an inconsistent occupancy count, or an
unrepresentable numerator returns the invalid-block sentinel rather than an
approximate candidate. Denominators are positive and widened before adding.
Fraction ordering uses Euclidean quotient and remainder steps, avoiding the
cross-product overflow that would result from multiplying two full-width
64-bit values. A tie retains the earliest eligible block. The comparison
entrypoint returns -2 for a zero denominator.

For compatibility with the previous simulator selector, when no eligible
positive candidate exists the fallback is the last block with the largest
invalid count. In particular, all-zero invalid counts select the last block.
This is legacy ranking behavior, NOT evidence that a block is safe to erase.
The selector does not prove that a destination has space or that all live
pages have been successfully migrated. No physical hardware or real block
device operation is part of this scope.

`tests/test_gc_policy.c` checks 4,096 deterministic small synthetic states
against an independently computed literal greedy/cost-benefit/CAT oracle,
and compares 2,048 full-width rational pairs and 2,048 ties against a C
128-bit arithmetic oracle. It also checks denominator rejection, exact
legacy fallback, and rejects an intentionally over-capacity block. These are
bounded correctness controls, not a proof of whole-controller safety.

## Virtual wear policy

The ATS wear tracker owns count transitions, cached extrema maintenance,
inclusive rebalance thresholds and the first minimum-count block selection.
The C boundary allocates the virtual counter array and performs scalar loads
and stores; the existing public tracker API remains unchanged. A zero
configured threshold retains the existing default of 32. Out-of-range erase
events leave the virtual counter state unchanged. A count at the representable
32-bit maximum is retained rather than wrapping; this is a finite counter
guard, not a model of physical flash lifetime.

The native wear test compares 16,384 seeded transitions against an independent
literal histogram scan, including tied minima, one-block geometries and
invalid block indices. These tests cover bounded simulated events, not a
machine-checked proof over arbitrary state or a physical device guarantee.

## Combined finite scenario witness

The standard test target discovers `tests/test_gc_wear_replay.c`. It drives
both compiled ATS engines through 128 seeded, 256-step sequences. The
independent oracle tracks literal page states, modification times and an
erase-count histogram and compares all three rankings, counters, extrema,
cold ties and rebalance decisions at every step. A virtual reset is applied
only where the oracle says there are no live pages and at least one invalid
page; all other reset attempts retain the virtual state.

The fixed witness produced 7,326 programs, 3,324 invalidations, 520 virtual
resets and 7,431 retained candidates across 32,768 steps. These are synthetic
component-level scenario counts, not measured device reliability or proof
of whole-controller recovery. No device or service is opened by this test.

## Offline policy preview

`talweg policy-preview BLOCKS PAGES THRESHOLD [program:B|invalidate:B|erase:B ...]`
starts from empty virtual blocks. The input domain is 1 to 64 blocks, 1 to
4096 pages per block, a rebalance threshold from 1 to 4096, and at most
4096 events. Block identifiers are zero-based unsigned decimal integers.
There is no media path or socket option.

The ATS2 event validator uses the same native GC occupancy storage and wear
tracker as the simulator. It rejects a program on a full block, invalidation
with no live page, and an erase unless no live pages remain and at least
one invalid page exists. A rejected event never returns a partial JSON
receipt. Accepted events affect only in-memory synthetic counters. The
preview does not migrate actual pages, authorize hardware erasure, or
predict physical lifetime.

The schema `talweg-policy-preview-v1` reports per-block valid, invalid and
free counts, logical ages and erase counts; the three rankings, an
explicit `has_invalid_pages` flag, and wear minimum, maximum, delta,
cold candidate and threshold result. A legacy last-block fallback may
still appear when the flag is false. CAT intentionally shares the current
cost-benefit selection. All results are deterministic for identical inputs.

The default make test target discovers the native state rejection test
and Python CLI oracle. The latter independently tracks literal page slots,
logical timestamps and exact rational scores over 128 seeded streams,
explicitly checks a greedy/benefit divergence, maximum supported event and
geometry bounds, tie/fallback behavior, byte-identical replays and malformed
or invalid-state rejection. A sentinel file in an isolated working
directory confirms that these preview runs do not create or change media.
These bounded tests are not a universal proof of the controller.
