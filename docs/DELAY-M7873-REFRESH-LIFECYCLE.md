# DX11 Delay refresh scheduler model

The host-side scheduler in `tx81zdelayrefreshscheduler.h` models the
firmware's trigger ordering for the `M7873` dynamic operator-table refresh.
It is intentionally separate from audio generation and does not calculate
or store `M7873`.

## State and phase

- `NextCMIRefreshEligible` is an explicit initial phase input. The model
  does not assume a firmware power-on value for `M006D`.
- The phase toggles on every CMI.
- Only the eligible alternating CMI branch examines or decrements `M7767`.
- `M7767` is initialized by the caller; no undocumented reset behavior is
  inferred.

## Actions

Each call returns an ordered action list:

- `ActionECFE`: perform the firmware's effect/controller preparation.
- `ActionA68F`: perform one half-table refresh operation as implemented by
  the caller's refresh worker.

On a CMI, an eligible branch with Delay disabled, or with Delay enabled and
zero countdown, returns ECFE then one A68F. With Delay enabled and a positive
countdown it decrements the countdown and returns no actions. An ineligible
CMI returns no actions and does not decrement the countdown.

After Note On, a burst occurs only when Delay is enabled and the countdown
is zero. It sets the countdown to three, then returns two consecutive A68F
actions. ECFE is prepended only when the caller reports EF2D is zero. A
Note On while the countdown is nonzero does nothing.

## Coordinator state ownership

A coordinator transaction is now bound to the exact TState object passed to
BeginCMI or BeginNoteOn. Every ApplyNextA68F and CompleteNextA68F in that
plan must use the same object; passing another chip's state is rejected
before calculation or commit. The caller must keep the state object alive
until the plan completes. This prevents accidental cross-chip table commits
through a shared coordinator instance.

This guard does not make the coordinator or state internally thread-safe.
Each chip still requires one serialized owner for CMI, Note On, and register
write acknowledgements, and separate coordinator/state instances for the
four physical OPZ chips.

## Incomplete OPZ write batches

Once ApplyNextA68F succeeds, the coordinator retains the exact prepared
result and remains busy until CompleteNextA68F acknowledges that every write
in the batch succeeded. If a write fails part-way through, the caller must
retain the pending transaction and retry the complete prepared batch in its
original order; GetPendingA68FResult returns the same register/value pairs.
Do not calculate a replacement half from a new snapshot, start another CMI
or Note On transaction, or commit the M7873 table while the batch is only
partially applied. The coordinator deliberately has no abort operation:
there is no proven firmware recovery sequence for reconciling a partially
written hardware table with host-side persistent state. A reset/recovery
policy remains an integration responsibility and must be established before
live wiring.

## Integration boundary

The action list is deterministic and hardware-independent. A future
coordinator must execute actions in returned order and own the persistent
32-byte `M7873` table, coherent inputs to each half refresh, and any
synchronization needed between CMI and Note On paths. Do not connect this
scheduler directly to live audio until that table lifecycle is implemented
and tested. The special two-instrument editor override remains outside the
general snapshot builder.

Host test: `tests/run_tx81zdelayrefreshscheduler_tests.sh`.
No Pi build or physical audio validation is implied.
