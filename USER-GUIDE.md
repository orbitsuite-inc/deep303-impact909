# Instruments: quick start and operation

Open each executable individually. They use the operating system's existing default audio output. The transport starts stopped. If the footer reports AUDIO OFF, check your device availability; WASAPI indicates normal shared audio, WinMM the fallback. The source stream is 44.1 kHz; the device mix rate may differ.

## DEEP 303
- Drag the oscillator/filter/envelope and effects knobs. Choose the oscillator shape and a starter pattern.
- Click a step row to edit; use the mouse wheel for octave, Shift+click for pitch, right-click accent, Ctrl+click slide.
- Space toggles play/stop; Z–M / Q–U audition notes; Ctrl+Z undo.
- RANDOM changes the pattern, UNDO reverses the last edit, CLEAR empties it; WAV EXPORT is an offline render.
- MIDI toggles local input as available. LINK 909 is off by default. Choose the earlier/later timing adjustment only when linked, click its value to return to zero.

## IMPACT 909
- Select a percussion voice; click the sequencer or pad to toggle, right-click accent. Drag voice bars/master and use mute/solo.
- RANDOM modifies the selected lane; UNDO swaps the last pattern edit; CLEAR clears the bank; FILL adds programmed snare steps; RPT repeats the selected voice.
- MIDI IN cycles local available devices; keys 1–0 and minus audition. Four editable banks remain in memory for the current session.
- WAV is offline export. Independent use does not require DEEP 303.

## Link
Start the matching 1.1 909 and then the 303. Confirm MASTER on the 909 and LINK 909 / clock ready on the 303. The same local desktop/session and default shared audio output are required. There is no external MIDI clock or Ableton Link support. On clock loss, the follower stops instead of free-running. Rendering and audio outputs are independent and system devices may have different residual latency. The link does not create a DAW project or persistent session.

These instructions describe tested software functions, not a guarantee for every physical audio device, driver, latency mode or controller.
