# Persistent DX11 Delay refresh state

`CTX81ZDelayRefreshState` owns the persistent 32-byte M7873 image and the
explicit M0091 half selector. It composes with the existing pure
`CTX81ZDelayFirmwareRefresh::UpdateHalf` calculation; it does not change the
scheduler or execute OPZ writes.

## Contract

- Initialization requires both the initial 32-byte table and the next half
  (0 or 1). Neither startup table contents nor M0091 phase are guessed.
- Each successful `ApplyHalf` calculates one half using one caller-provided
  coherent input snapshot, returns the ordered firmware writes, commits the
  new dynamic table, and toggles the half selector.
- Invalid input or calculation failure leaves the persistent table, half
  selector, and caller's result unchanged.
- A Note On burst's two F_A68F actions must call `ApplyHalf` twice in order.
  The caller must execute the preceding F_ECFE action before constructing
  the input snapshot for the first half, and must take a fresh coherent
  snapshot if that action changes any inputs used by the next half.
- CMI and Note On callers must serialize access to this state. This class
  intentionally provides no lock; choose a bounded owner/queue before
  integration with the audio callback.
- Returned writes are data only. No OPZ I/O or live audio path is connected.

Host test: `tests/run_tx81zdelayrefreshstate_tests.sh`.
