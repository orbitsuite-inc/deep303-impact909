# DEEP 303 & IMPACT 909
## Direct Link 1.1 · Windows x64

Two independent native instruments, one shared source repository.

**Engineered by OrbitSuite — Intent in. Software out.**

[Learn about OrbitSuite](https://orbitsuite.cloud/)

### DEEP 303
Algorithmic acid bassline synthesis with saw and square oscillation, resonant diode-ladder filtering, accent and slide, envelope controls, overdrive, stereo delay and a sixteen-step sequencer. Four editable starter patterns, local transport, MIDI input, undo and offline WAV export.

![Authentic DEEP 303 native interface](assets/deep-303.webp)

### IMPACT 909
Algorithmic drum synthesis with eleven selectable percussion voices, sequenced lanes, accent, swing, mute/solo, independent voice controls, four in-memory banks, MIDI input and offline WAV export.

![Authentic IMPACT 909 native interface](assets/impact-909.webp)

### Start
The separately downloadable Windows x64 release archives contain ready-to-run portable executables; extract before opening. These unsigned native executables use the Windows system audio and MIDI APIs. No installer, account, subscription or network connection is required. Download the Windows x64 archives from the [Direct Link 1.1 release](https://github.com/orbitsuite-inc/deep303-impact909/releases/tag/v1.1.0).

Run each independently. To link them, use matching Direct Link 1.1 builds on the same Windows desktop session and default output. Start IMPACT 909 first, then select LINK 909 on DEEP 303. The 909 acts as transport and timing master; either app can send paired transport and tempo control while linked. Both windows can be minimized; patterns and WAV exports remain independent. The timing offset controls compensate for the relative follower response in one-millisecond steps. Turning the link off restores independent control; stale or missing clock stops the follower. This is local shared-memory timing, not external MIDI clock or Ableton Link.

See [USER-GUIDE.md](USER-GUIDE.md) for control details, [BUILD.md](BUILD.md) for the pinned build, [TEST-RESULTS.md](TEST-RESULTS.md) for bounded verification and adverse results, and [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md) for dependency terms.

### Scope
Both are standalone, Windows x64 synthesizer/drum-machine implementations; they are not DAW plug-ins or exact emulations of any particular hardware circuit. The paired instruments use 44.1 kHz WASAPI shared output with WinMM fallback. The accepted build's standalone sessions are not persisted automatically. The earlier, broader Qt workstation, project system, sample editor and ASIO features are not included here. Physical hardware/controller latency, all audio devices and every workload are not universally qualified.

### License
MIT licensing applies to the OrbitSuite-authored source; third-party components retain their own terms. No vendor endorsement or hardware affiliation is asserted.
