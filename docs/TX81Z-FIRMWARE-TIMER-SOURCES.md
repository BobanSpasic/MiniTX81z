# TX81Z firmware timer and interrupt sources

This note separates the three interrupt paths relevant to native DX11
performance Delay. They are distinct hardware sources and must not be
collapsed into one generic “timer IRQ”.

## Clock basis

The TX81Z service manual identifies CPU crystal CR1 as 7.15909 MHz. The
HD63B03X data book specifies that the external E clock is one fourth of the
crystal frequency:

- Crystal: 7,159,090 Hz
- E clock: 1,789,772.5 Hz

The YM2414 OPZ has its own independent 3.579545 MHz clock. Its internal
timer IRQ is not the CPU's CMI timer.

## CPU Timer 2: CMI / refresh cadence

The firmware RESET routine in `hi.asm`:

- clears `TCSR1` and `TCSR2`;
- selects Timer 2 input `E/128` with `CKS10`;
- writes `72` to `TCONR`;
- enables `ECMI|T2E` in `TCSR3`.

Therefore the counter-match interval is:

`72 × 128 = 9,216 E-clock cycles`

At the TX81Z E-clock this is approximately 5.1493 ms (194.203 Hz).

The `CMI` handler toggles `M006D` first, then chooses one of two
alternating branches. The eligible branch may decrement `M7767`, or call
`F_ECFE` and `F_A68F`. This is the periodic controller/dynamic-table
refresh path.

The RESET routine clears CPU RAM from `$0040` through `$00FF`, which
includes `M006D=$006D`. Therefore the reset seed for the raw M006D byte is
zero; after the first CMI's `COM M006D`, the handler takes the negative
(non-refresh-eligible) branch. The host seed field
`NextCMIRefreshEligible` must therefore be false immediately after this
reset sequence.

`M7767=$7767` is outside that CPU-RAM clear range. In the inspected HI-bank
source, its only writes are the CMI countdown decrement and the Note-On
initialization to three. Neither RESET nor `SYS_INIT` explicitly clears it.
Its initial value must not be guessed as zero: the remaining initialization
question is the state of the external/system RAM region containing M7767
before firmware use.

## CPU Timer 1: OCI / native Delay record service

The `OCI` handler reads the free-running counter high word `FRCH`, adds
14139, and writes the result to `OCR1H`. Timer 1 FRC is clocked by E, so
the nominal output-compare interval is 14,139 E-clock cycles:

- approximately 7.8999 ms;
- approximately 126.584 Hz.

The handler calls `F_EAE6` only when `M776B & 1` is set. `F_EAE6`
services all four Delay records, processing their echo and stop countdowns.
The firmware re-enables `EOCI1` at the end of OCI only while `M776B & 1`
remains set; otherwise the compare interrupt is left disabled. Note On and
Note Off paths re-enable `EOCI1`, so an idle path can produce a one-shot
wake that does not call the record service. This is the timer source for
native echo/stop recurrence, not the CMI refresh timer.

The first compare phase is established by the HD63B03 hardware reset
semantics: the free-running counter is cleared and OCR1 resets to
`$FFFF`. The compare flag is set when FRC reaches OCR1 even if the
interrupt-enable bit is clear. Thus the first compare match is at the first
FRC=$FFFF event after reset (approximately 36.6164 ms from reset); if the
firmware enables `EOCI1` after the flag is already set, the pending
counter-match interrupt is eligible to be serviced then. After the first
OCI, the handler schedules the next compare at `FRCH + 14139`, giving the
approximately 7.8999 ms recurring interval.

## OPZ IRQ1: YM2414 status interrupt

The firmware has a separate `IRQ1` handler for the OPZ interrupt pin. It
reads `OPZ_DATA` status and dispatches based on the chip's status bits.
The YM2414-LLE `o_irq_pull` output corresponds to this chip interrupt line.

It is not the CPU Timer 2 CMI source and it is not the CPU Timer 1 OCI
source. Counting its edges cannot correctly drive either firmware timer
service.

## Host implementation requirements

- Maintain independent rational phase accumulators for Timer 2 CMI and
  Timer 1 OCI, driven by elapsed audio frames/sample rate (or an equivalent
  monotonic host clock).
- Use exact integer ratios from the CPU clock; avoid rounded millisecond
  intervals accumulating drift.
- Preserve firmware ordering when CMI and OCI become due in the same audio
  block. The firmware masks competing interrupt sources during handlers.
- On each CMI, toggle the firmware phase before deciding whether to run
  `F_ECFE/F_A68F`.
- Model `EOCI1` enable/re-enable state. Note On/Off paths can arm a one-shot
  OCI wake; the OCI handler rearms itself only while `M776B & 1` remains set.
- Seed FRC=0 and OCR1=$FFFF at CPU reset; track the OCF1 match flag even
  while EOCI1 is disabled. After the first OCI, use the handler's
  `FRCH + 14139` re-arm rule.
- Keep OPZ IRQ1 handling separate. Do not map YM2414 Timer A/B status edges
  to CPU CMI or OCI events.
- The four-chip host extension needs an explicit policy for how one
  firmware CPU timer stream services the four physical OPZ chips. Do not
  assume four independent CPU timer streams merely because each chip has
  independent refresh state.

## Source references

- `raybellis/TX81Z/hi.asm`: RESET lines 281–345; CMI lines 2154–2205;
  OCI and OPZ IRQ1 lines 2209–2298.
- Yamaha TX81Z service manual: CR1 7.15909 MHz CPU crystal and OPZ clock
  block.
- Hitachi HD63B03X data book: E clock divide-by-four, Timer 2 E/128
  selection, and Timer 1 FRC clocking.

This is a source-level timing audit. It does not claim that native Delay is
yet connected to the engine's live Note On/Off and OPZ write path.


## Four-chip host state ownership

The original TX81Z has one HD63B03 CPU and therefore one CPU Timer 2
interrupt stream. Its `M006D` phase byte is the single CPU-RAM location
`$006D`; `M7767` is one system-RAM countdown byte. They are global
firmware state, not one independent scheduler per OPZ chip.

For the MiniTX81z four-OPZ extension, the correct ownership split is:

- Global, advanced once per CPU CMI: `M006D` phase and `M7767`
  countdown.
- Global, updated once per firmware event: Delay/phase overlay
  (`M776B`, `M775B`, `M775C`, `M7753`) and the four-record
  source-note bank.
- Per OPZ chip: `M0091` half selector, `M7873` dynamic table, and
  the chip-local controller/operator history needed to calculate that
  chip's F_A68F writes.

One CMI scheduler decision must be made once. If it requests F_ECFE, the
global effect overlay is updated once. If it requests F_A68F, that refresh
transaction is then executed once for each installed OPZ chip, with each
chip committing its own M0091/M7873 state only after its own OPZ write batch
is acknowledged. A Note On refresh burst similarly primes the one global
M7767 countdown once and fans its one/two F_A68F passes out to each chip.

`CTX81ZDelayRefreshBank` now owns one shared M006D/M7767 scheduler.
Each CMI event advances it once. A Note On primes its countdown once. Each
global F_A68F action fans out to all four chips, while each chip retains its
own M0091/M7873 state and independently acknowledges its OPZ write batch.
The global plan advances only after all four chip batches have committed.
Host tests assert that scheduler snapshots from different chips expose the
same phase/countdown and that per-chip half selectors remain distinct.


## Reset-seed distinction

The host runtime's global seed deliberately carries both CMI phase and
M7767 countdown, but their reset provenance differs. M006D is deterministic
because RESET clears its CPU-RAM address; the post-toggle branch for the
first CMI is non-eligible. M7767 is not covered by that CPU-RAM clear loop,
and no explicit reset write was found in RESET or SYS_INIT. A live runtime
may derive the phase from reset, but must remain gated until the M7767
countdown is established by a proven firmware transition or external-RAM
initialization rule.


## Runtime gating for unknown external RAM

The native Delay runtime's `TGlobalSeed` now includes
`M7767Known`. Both initial activation and effect-mode reinitialization
reject a seed when this flag is false. This is intentional: the firmware
source establishes the M006D reset phase, but does not establish the
power-on value of M7767 in external system RAM. A caller must not mark the
value known merely by supplying a byte. The flag is a contract for a value
recovered from a proven initialization path or an explicit emulated firmware
state transition. Host regression coverage verifies that an unknown seed
cannot initialize the runtime.


## Host CPU timer clock primitive

`src/tx81zfirmwaretimerclock.h` now provides a sample-rate-independent
clock-domain primitive for the two firmware CPU timers. It converts rendered
audio frames to HD63B03 E-clock cycles using the exact rational rate
`7,159,090 / (4 * sampleRate)`, carrying the fractional remainder between
audio blocks. Splitting one audio interval into different block sizes
therefore produces the same E-clock position.

The clock reports due events in chronological E-clock order:

- CMI repeats every 9,216 E clocks after an explicit first-event deadline.
- OCI is disarmed by default and can be armed with an explicit first-compare
  distance. Subsequent compare deadlines repeat every 14,139 E clocks.
- Disarming OCI stops future compare events without affecting CMI.
- If CMI and OCI deadlines coincide, the event reports both source bits.
  The caller must apply the MCU's interrupt-priority/serialization semantics;
  the helper deliberately does not invent a tie-break.

The explicit first-event arguments are intentional. The current firmware
transcription establishes the recurring intervals, but not every startup
counter phase or the first Timer 1 compare edge. This primitive is not yet
wired into `CTX81ZEngine`; it only supplies a deterministic, host-tested
clock and ordered event stream. It does not seed M7767, execute CMI/OCI
handlers, or make native Delay live.
