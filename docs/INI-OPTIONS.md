# MiniTX81z INI configuration reference

This document explains the configuration keys read from `src/minidexed.ini`.
The file keeps the MiniDexed configuration format because MiniTX81z retains
the MiniDexed/Circle hardware, audio, display, MIDI and navigation platform.

The `minidexed.ini` file configures the **device and application runtime**. It is not a
voice editor. Numerical emulator calibration values live separately in
[`tx81z-tuning.ini`](TUNING-CONFIGURATION.md), so tuning work does not mix with
hardware configuration. Voice parameters, operator settings, envelopes, PEG, portamento
time/mode, performance-part parameters and other synthesizer sound data belong
in Yamaha SysEx voice/performance files or in the on-screen editor. Do not add
those patch parameters to this file.

## How to edit the file

- The configuration file is named `minidexed.ini` and is read at startup.
- Each active setting is written as `Key=Value`. The file is a flat list;
  headings beginning with `#` are comments, not INI sections.
- A line beginning with `#` is ignored. Remove the leading `#` to activate
  an example setting.
- Numeric switches use `0` for off and `1` for on unless stated otherwise.
- If a key is omitted, MiniTX81z uses the default described below. Invalid
  enumerated values generally fall back to the documented default.
- GPIO numbers are Raspberry Pi GPIO/BCM numbers, not physical header pin
  positions.
- Change one hardware-related group at a time. Incorrect GPIO, SPI, I2C or
  audio settings can prevent the corresponding device from starting.

The defaults below are the defaults in the current configuration loader. The
sample file may explicitly set a different value.

## Audio and sound output

| Key | Values | Default | Description |
|---|---|---:|---|
| `SoundDevice` | `pwm`, `i2s`, `hdmi` | `pwm` | Selects the audio output backend. Choose the one matching the physical audio hardware and the build's supported drivers. |
| `SampleRate` | Sample rate in Hz; normally `48000` | `48000` | Audio sampling frequency. The selected DAC/output device must support it. |
| `ChunkSize` | Positive number of audio frames | `256` on multicore non-HDMI builds; `1024` on single-core builds; `2304` for HDMI | Number of frames processed per audio chunk. Larger chunks reduce scheduling frequency but increase buffering/latency. Set only when there is a reason to override the platform default. |
| `DACI2CAddress` | I2C address; `0` means automatic probing | `0` | I2C address used by supported DAC hardware. |
| `ChannelsSwapped` | `0` or `1` | `0` | Swaps left and right audio channels when the connected audio board is wired or configured in the opposite order. |
| `QuadDAC8Chan` | `0` or `1` | `0` | Enables the MiniDexed-compatible eight-channel Quad DAC mode where supported. It affects the audio configuration and default chunk size; it does not change the DX11 voice format. |
| `MasterVolume` | `0`–`127` | `64` | Startup master output level. This is an overall output setting, not a voice or performance-part volume parameter. |

## Tone-generator resources

| Key | Values | Default | Description |
|---|---|---:|---|
| `ToneGenerators` | Platform-supported minimum or maximum count | Platform default | Selects how many tone-generator instances the build starts. On Raspberry Pi 4/5 the default is the minimum supported count; the larger count is available when the build and CPU budget support it. Values other than the supported minimum or maximum are replaced with the default. |

MiniTX81z's four OPZ chips provide the engine's shared 32-note software voice
pool; do not confuse that internal note pool with the MiniDexed
`ToneGenerators` resource setting.

## MIDI input, routing and program changes

| Key | Values | Default | Description |
|---|---|---:|---|
| `MIDIBaudRate` | Baud rate; standard DIN MIDI is `31250` | `31250` | Serial MIDI speed. Change only when the connected serial MIDI interface requires a different rate. |
| `MIDIThru` | `input,output` device names | Not set | Routes MIDI from one named input device to one named output device. Both names must be present and separated by a comma. |
| `MIDIThru2` | `input,output` device names | Not set | Configures a second independent MIDI-thru route using the same format as `MIDIThru`. |
| `MIDIThruIgnoreClock` | `0` or `1` | `0` | When enabled, MIDI clock messages are not forwarded through either MIDI-thru route. |
| `MIDIThruIgnoreActiveSensing` | `0` or `1` | `0` | When enabled, MIDI Active Sensing messages are not forwarded through either MIDI-thru route. |
| `IgnoreAllNotesOff` | `0` or `1` | `0` | Enables the platform's compatibility option to ignore All Notes Off messages. Leave disabled for normal MIDI panic/release behaviour. |
| `MIDIAutoVoiceDumpOnPC` | `0` or `1` | Not explicitly read by the current configuration loader | Retained as a sample/configuration compatibility entry; do not rely on it unless the corresponding MIDI feature is enabled in the build. |
| `HeaderlessSysExVoices` | `0` or `1` | Not explicitly read by the current configuration loader | Retained as a sample/configuration compatibility entry; it is not currently a setting consumed by `CConfig`. |
| `MIDIRXProgramChange` | `0` or `1` | `1` | Allows (`1`) or ignores (`0`) incoming MIDI Program Change messages. |
| `ExpandPCAcrossBanks` | `0` or `1` | `1` | When enabled, Program Change numbers 0–127 select voices across four consecutive 32-voice banks. When disabled, only Program Change 0–31 is recognised. The setting is relevant when `PerformanceSelectChannel=0`. |
| `PerformanceSelectChannel` | `0`–`16`; values greater than `16` | `0` | Selects how incoming Program Change messages choose performances. `0`: normal voice selection on the channel assigned to each tone generator. `1`–`16`: only that MIDI channel selects performances. Greater than `16`: Program Change on any channel selects performances. In performance-selection mode, Program Change on other channels is ignored. |
| `MIDISystemCCVol` | MIDI CC number; `0` disables | `0` | Optional MIDI controller assignment for the platform's system volume function. This is a global/system mapping, not a voice parameter. |
| `MIDISystemCCPan` | MIDI CC number; `0` disables | `0` | Optional MIDI controller assignment for the platform's system pan function. |
| `MIDISystemCCDetune` | MIDI CC number; `0` disables | `0` | Optional MIDI controller assignment for the platform's system detune function. |
| `MIDIGlobalExpression` | MIDI CC number; `0` disables | `0` | Optional controller used as global expression across the running tone generators. |

The sample file also contains commented examples for MIDI-thru filtering and
UDP MIDI. UDP MIDI settings are described under Network below.

## HD44780 character LCD

| Key | Values | Default | Description |
|---|---|---:|---|
| `LCDEnabled` | `0` or `1` | `0` | Enables the HD44780-compatible character LCD interface. |
| `LCDPinEnable` | GPIO number | `4` | GPIO connected to the LCD Enable pin. |
| `LCDPinRegisterSelect` | GPIO number | `27` | GPIO connected to the LCD Register Select pin. |
| `LCDPinReadWrite` | GPIO number; `0` when not connected | `0` | GPIO connected to LCD Read/Write. Most write-only backpacks tie this signal low and do not need a GPIO. |
| `LCDPinData4` | GPIO number | `22` | GPIO connected to LCD data bit D4. |
| `LCDPinData5` | GPIO number | `23` | GPIO connected to LCD data bit D5. |
| `LCDPinData6` | GPIO number | `24` | GPIO connected to LCD data bit D6. |
| `LCDPinData7` | GPIO number | `25` | GPIO connected to LCD data bit D7. |
| `LCDI2CAddress` | I2C address | `0` | Address used by an I2C-connected LCD interface where supported. Use the address expected by the selected display/backpack implementation. |

For a conventional 16-column, 2-row HD44780 module, use
`LCDColumns=16` and `LCDRows=2`.

## SSD1306 OLED

| Key | Values | Default | Description |
|---|---|---:|---|
| `SSD1306LCDI2CAddress` | I2C address | `0` | I2C address of the SSD1306 display. |
| `SSD1306LCDWidth` | Pixel width | `128` | Display width in pixels. |
| `SSD1306LCDHeight` | Pixel height | `32` | Display height in pixels. Use `32` for 128×32 or `64` for 128×64 modules. |
| `SSD1306LCDRotate` | `0` or `1` | `0` | Rotates the display orientation when enabled. |
| `SSD1306LCDMirror` | `0` or `1` | `0` | Mirrors the display when enabled. |

The sample configuration uses a 128×32 panel. A 128×64 panel normally uses
`SSD1306LCDHeight=64`, `LCDColumns=20` and `LCDRows=4`.

## SPI and ST7789 colour display

| Key | Values | Default | Description |
|---|---|---:|---|
| `SPIBus` | SPI bus number; omitted/disabled value is `255` | Disabled | Selects the Raspberry Pi SPI bus. The sample leaves this blank because SPI is not required by every display. |
| `SPIMode` | `0`–`3` | `0` | SPI clock polarity/phase mode. Use the mode required by the attached SPI device. |
| `SPIClockKHz` | Clock in kHz | `15000` | SPI clock frequency. Reduce it if the display or wiring is unreliable. |
| `ST7789Enabled` | `0` or `1` | `0` | Enables the ST7789 colour-display driver. |
| `ST7789Data` | GPIO number | `0` | GPIO connected to the display Data/Command (D/C) signal. |
| `ST7789Select` | `0` or `1` | `0` | SPI chip-select line: `0` is CE0 and `1` is CE1. |
| `ST7789Reset` | GPIO number; `0` if unused | `0` | Optional display reset GPIO. |
| `ST7789Backlight` | GPIO number; `0` if unused | `0` | Optional backlight-control GPIO. |
| `ST7789Width` | Pixel width | `240` | Display width in pixels. |
| `ST7789Height` | Pixel height | `240` | Display height in pixels. |
| `ST7789Rotation` | `0`, `90`, `180`, `270` | `0` | Display rotation in degrees. |
| `ST7789SmallFont` | `0` or `1` | `0` | Selects the smaller font when enabled. |

SPI GPIO routing is fixed by the Raspberry Pi hardware/platform. The sample
comments identify the usual SPI pins; verify the wiring for the exact Pi and
display board before enabling this driver.

## Display geometry

| Key | Values | Default | Description |
|---|---|---:|---|
| `LCDColumns` | Number of text columns | `16` | Logical display width used by the user interface. Match it to the connected display and selected display driver. |
| `LCDRows` | Number of text rows | `2` | Logical display height. Match it to the connected display. |

These geometry values describe the UI layout; they do not change the physical
resolution of an OLED or colour display.

## GPIO buttons and navigation

| Key | Values | Default | Description |
|---|---|---:|---|
| `ButtonPinPrev`, `ButtonPinNext` | GPIO number; `0` disables | `0` | Optional previous/next navigation buttons. |
| `ButtonPinBack` | GPIO number; `0` disables | `11` | GPIO used for Back navigation. |
| `ButtonPinSelect` | GPIO number; `0` disables | `11` | GPIO used to select/confirm the current item. |
| `ButtonPinHome` | GPIO number; `0` disables | `11` | GPIO used for the Home action. |
| `ButtonPinShortcut` | GPIO number; `0` disables | `11` | Optional shortcut button. It has no separate action key. |
| `ButtonActionPrev`, `ButtonActionNext`, `ButtonActionBack`, `ButtonActionSelect`, `ButtonActionHome` | `click`, `doubleclick`, `longpress`, or empty | Empty except Back/Select/Home defaults | Chooses which gesture triggers the corresponding action. Empty means no gesture is assigned. |
| `ButtonPinPgmUp`, `ButtonPinPgmDown` | GPIO number; `0` disables | `0` | Optional buttons for changing the selected program. |
| `ButtonPinBankUp`, `ButtonPinBankDown` | GPIO number; `0` disables | `0` | Optional buttons for changing the selected bank. |
| `ButtonPinTGUp`, `ButtonPinTGDown` | GPIO number; `0` disables | `0` | Optional buttons for changing the selected tone generator/part. |
| `ButtonActionPgmUp`, `ButtonActionPgmDown`, `ButtonActionBankUp`, `ButtonActionBankDown`, `ButtonActionTGUp`, `ButtonActionTGDown` | `click`, `doubleclick`, `longpress`, or empty | Empty | Gesture assigned to each optional program/bank/tone-generator button. |
| `DoubleClickTimeout` | Milliseconds | `400` | Maximum interval used to recognise a double click. |
| `LongPressTimeout` | Milliseconds | `600` | Time a button must remain pressed to trigger a long press. |

A GPIO value of `0` means that optional button is not connected. Do not assign
the same physical button to multiple actions unless the intended gestures are
deliberately different.

## MIDI-controlled navigation buttons

MIDI buttons let a MIDI controller operate the on-screen navigation and
program/bank/tone-generator actions.

| Key | Values | Default | Description |
|---|---|---:|---|
| `MIDIButtonCh` | `0` = disabled; `1`–`16` = MIDI channel; greater than `16` = Omni | `0` | MIDI channel on which navigation messages are accepted. The sample chooses `17` (Omni). |
| `MIDIButtonNotes` | `0` or `1` | `0` | `0`: configured button numbers are MIDI CC numbers. `1`: they are MIDI note numbers, activated by Note On/Note Off. |
| `MIDIButtonPrev`, `MIDIButtonNext`, `MIDIButtonBack`, `MIDIButtonSelect`, `MIDIButtonHome` | MIDI CC or note number; `0` disables | `0` | Assigns the MIDI message number for each navigation action. |
| `MIDIButtonPgmUp`, `MIDIButtonPgmDown` | MIDI CC or note number; `0` disables | `0` | Assigns messages for program up/down. |
| `MIDIButtonBankUp`, `MIDIButtonBankDown` | MIDI CC or note number; `0` disables | `0` | Assigns messages for bank up/down. |
| `MIDIButtonTGUp`, `MIDIButtonTGDown` | MIDI CC or note number; `0` disables | `0` | Assigns messages for tone-generator/part up/down. |

For CC-based buttons, values below 64 are treated as off and values above 64
as on. Avoid assigning CC 0 because zero means unused in this mapping.

## Rotary encoder

| Key | Values | Default | Description |
|---|---|---:|---|
| `EncoderEnabled` | `0` or `1` | `0` | Enables a KY-040-compatible rotary encoder for navigation. |
| `EncoderPinClock` | GPIO number | `10` | GPIO connected to the encoder clock (A) output. |
| `EncoderPinData` | GPIO number | `9` | GPIO connected to the encoder data (B) output. |
| `EncoderResolution` | `full`, `half`, `quarter` | `full` | Number of electrical transitions interpreted as one detent. Use `half` or `quarter` if the encoder moves too quickly or skips menu steps. Invalid values fall back to `full`. |

## Debug and performance selection

| Key | Values | Default | Description |
|---|---|---:|---|
| `MIDIDumpEnabled` | `0` or `1` | `0` | Enables MIDI diagnostic output. Useful when checking incoming/outgoing MIDI traffic; leave off during normal use if diagnostics are not needed. |
| `ProfileEnabled` | `0` or `1` | `0` | Enables performance profiling diagnostics. |
| `PerformanceSelectToLoad` | `0` or `1` | `0` | Controls when a highlighted performance is loaded: `0` loads as selection is changed; `1` waits for Select/confirmation. |
| `PerformanceSelectChannel` | See MIDI section | `0` | Also controls Program Change-based performance selection; see the MIDI section for the channel rules. |

## Network and network MIDI

| Key | Values | Default | Description |
|---|---|---:|---|
| `NetworkEnabled` | `0` or `1` | `0` | Enables the network subsystem. Leave off if no network features are required. |
| `NetworkDHCP` | `0` or `1` | `0` in the loader | When enabled, the device requests its IP configuration from a DHCP server. When disabled, configure a static IP and subnet mask. If static address information is incomplete, the current code falls back to DHCP. |
| `NetworkType` | `wlan` or `ethernet` | `wlan` | Selects wireless LAN or wired Ethernet. The corresponding hardware/driver must be available. |
| `NetworkHostname` | Hostname text | `MiniDexed` | Hostname announced on the network and used by network services. |
| `NetworkIPAddress` | IPv4 address | Not set | Static IP address used when DHCP is disabled. |
| `NetworkSubnetMask` | IPv4 subnet mask | Not set | Subnet mask for the static IP configuration. Required with a static IP. |
| `NetworkDefaultGateway` | IPv4 address | Not set | Optional router/default gateway for the static network configuration. |
| `NetworkDNSServer` | IPv4 address | Not set | Optional DNS server address. |
| `NetworkFTPEnabled` | `0` or `1` | `0` | Starts the FTP service when the network is ready. Enable only on a trusted network. |
| `NetworkSyslogEnabled` | `0` or `1` | `0` | Sends system log messages to a remote syslog server when configured. |
| `NetworkSyslogServerIPAddress` | IPv4 address | Not set | Destination address for remote syslog messages. |
| `UDPMIDIEnabled` | `0` or `1` | `0` | Enables UDP MIDI support when the network subsystem is active. |
| `UDPMIDIIPAddress` | IPv4 destination address | Broadcast by default in the documented sample; not set in loader | Destination for UDP MIDI transmission. The sample's guidance uses `255.255.255.255` for broadcast; `0.0.0.0` disables UDP MIDI transmission. UDP MIDI uses port 1999 by default. |

For static networking, set `NetworkDHCP=0` and provide both
`NetworkIPAddress` and `NetworkSubnetMask`. The gateway and DNS entries
are optional depending on the network. Wireless networking also requires the
appropriate WLAN firmware and network credentials supplied through the
platform's separate network setup.

## USB MIDI gadget settings

The configuration loader also recognises these keys, although they are not
shown in the current sample `src/minidexed.ini`.

| Key | Values | Default | Description |
|---|---|---:|---|
| `USBGadget` | `0` or `1` | `0` | Enables USB MIDI gadget mode where supported by the Raspberry Pi model and build. |
| `USBGadgetPin` | GPIO number; `0` disables pin-based selection | `0` | Optional GPIO used to select/override USB gadget mode at startup. |

## Keys present in the sample but not currently loaded

The following entries appear in the sample INI, but the current
`CConfig::Load()` implementation does not read them. They are retained for
compatibility with the inherited MiniDexed sample or future work. Editing
them currently has no guaranteed effect:

- `MIDIAutoVoiceDumpOnPC`
- `HeaderlessSysExVoices`

Do not mistake the presence of a key in the sample file for proof that the
current firmware implements it.

## Synthesizer data: what does not belong here

The following are **not** hardware/application INI settings:

- Voice/operator parameters and algorithm selection.
- Amplitude envelope and pitch-envelope generator parameters.
- Portamento enable, mode, glissando and time.
- Performance part voice assignment, MIDI channel, note limits, transpose,
  volume, pan, pitch-bend settings and controller destinations.
- Effects and other Yamaha voice/performance data.

These values are part of the Yamaha voice/performance model. They are loaded
from SysEx/voice/performance data and edited through the user interface. The
INI file must not become a second, competing patch format.

## Runtime sustain and portamento compatibility

These settings change how the software engine interprets overlapping notes;
they do not alter Yamaha voice/performance data. They are optional flat
`Key=Value` entries in `minidexed.ini`.

| Key | Values | Default | Description |
|---|---|---|---|
| `SustainNotePriority` | `IncludeSustainedNotes`, `PhysicalKeysOnly` | `IncludeSustainedNotes` | Controls which notes can become the sounding mono note when the current note is released. `IncludeSustainedNotes` preserves the existing behaviour: a note held by the sustain pedal remains eligible for mono priority. `PhysicalKeysOnly` ignores pedal-latched notes when choosing the next mono note, so the engine restores the newest key that is still physically held. This setting affects mono note-priority selection only; sustain still holds the amplitude release as usual. |
| `FingeredPortamentoUses` | `PhysicalKeysOnly`, `SoundingNotes` | `PhysicalKeysOnly` | Controls what counts as an overlapping note for mono Fingered portamento. `PhysicalKeysOnly` preserves the existing behaviour: a different key must still be physically held when the new note starts. `SoundingNotes` also counts a different note that remains sounding because the sustain pedal latched it. It does not change which note wins mono priority; that is controlled separately by `SustainNotePriority`. Poly mode and mono Full-time portamento are unaffected. |

The following additional sustain/portamento and voice-allocation policies are
still under design and are not configuration keys yet:
`SustainPitchBehaviour`, `SustainReleasePriority`, `StealPolicy` and
`EGForcedDamp`.

## Troubleshooting checklist

1. If there is no sound, confirm `SoundDevice`, the DAC/audio board,
   `SampleRate` and the relevant hardware wiring.
2. If a display is blank, check that the correct display driver is enabled,
   the I2C address or SPI pins are correct, and the display geometry matches
   the panel.
3. If physical buttons do not work, check BCM GPIO numbering and ensure no
   two functions unintentionally share a pin.
4. If MIDI is not received, check the MIDI interface, DIN baud rate where
   applicable, MIDI channel routing and Program Change settings.
5. If network MIDI is unavailable, enable networking first, confirm the
   network link/IP configuration, then enable UDP MIDI.
6. After changing hardware settings, reboot so the configuration is loaded
   again.

This reference describes the current repository configuration loader, not
every option that may exist in upstream MiniDexed or in future MiniTX81z
releases. If the implementation changes, update this document alongside the
configuration code and sample INI.
