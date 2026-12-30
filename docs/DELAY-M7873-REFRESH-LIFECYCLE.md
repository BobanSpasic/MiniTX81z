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
