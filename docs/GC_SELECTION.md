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
