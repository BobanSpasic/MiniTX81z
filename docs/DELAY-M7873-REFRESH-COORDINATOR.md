# DX11 Delay refresh coordinator

`CTX81ZDelayRefreshCoordinator` composes the M006D/M7767 event scheduler
with the persistent 32-entry M7873 table owner. It creates a serialized action
plan for each CMI or Note On event and prevents a second event from starting
until every action in the current plan has been acknowledged/applied.

## Execution contract

- Initialize both firmware states explicitly: the next eligible CMI phase,
  initial M7767 countdown, initial M0091 half selector, and initial M7873
  table. No power-on values are guessed.
- Execute plan steps in order. `CompleteECFE()` acknowledges that the caller
  has run the external F_ECFE operation. `ApplyNextA68F()` calculates one
  half using a fresh coherent snapshot and returns OPZ writes as data.
- The caller performs returned OPZ writes. This coordinator does not execute
  F_ECFE, OPZ I/O, or audio-thread work.
- A failed A68F calculation does not consume its plan step or mutate the
  persistent table. The caller may correct the snapshot and retry.
- A prepared A68F step remains pending until the caller confirms all OPZ
  writes succeeded. Do not start another event or prepare another half while
  this pending write batch exists.
- The coordinator blocks overlapping CMI/Note On plans, but it is not a
  mutex. All methods must be called by one serialized owner/queue. Do not
  call it concurrently from interrupt and audio contexts.
- Scheduler event state advances when BeginCMI/BeginNoteOn is accepted.
  A caller must not abandon a non-empty plan; complete its remaining steps.
- The two Note On A68F passes remain consecutive. Supply a new coherent
  snapshot for each pass if the preceding firmware operation changes inputs.

Host test: `tests/run_tx81zdelayrefreshcoordinator_tests.sh`.
