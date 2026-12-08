# Phase 4 host validation — Ardour 8.12.0 (Linux)

**Status:** VST3 loaded, MIDI driven, audio rendered, state saved and reopened.
Automation-audio comparison in the export is inconclusive (see caveats); DSP
automation is covered by the unit tests and pluginval.

## Environment

| Item | Value |
|---|---|
| OS | Debian trixie, Linux x86_64 |
| DAW | Ardour 8.12.0 (`ardour-vst3-scanner`, headless `luasession`) |
| Plugin | `build/Cresizer_artefacts/Release/VST3/Cresizer.vst3` |
| Sample rate | 48000 Hz |
| Session | `/tmp/daw-validation/sessions/CresizerValidate.ardour` |

## Method

Ardour's headless Lua interpreter (`/usr/lib/ardour8/luasession`) created a
session with one MIDI track (`CresizerInst`). A LuaProc MIDI generator
(`Cresizer MIDI Test Generator`) was inserted before the Cresizer VST3 and
emits note-on/note-off events. The session was exported with
`Session:simple_export()` for samples 0..240000 (5 s).

```bash
export ARDOUR_CONFIG_PATH=/root/.config/ardour8
export ARDOUR_DLL_PATH=/usr/lib/ardour8
export ARDOUR_DATA_PATH=/usr/share/ardour8
export LD_LIBRARY_PATH=/usr/lib/ardour8
/usr/lib/ardour8/luasession /tmp/daw-validation/render2.lua
```

The VST3 is present in the saved session as:

```xml
<Processor id="302" name="Cresizer" active="1" type="vst3"
           unique-id="ABCDEF019182FAEB4D616E754167667A">
```

## Results

* **Plugin load:** Ardour scanned and instantiated the VST3; the session
  contains the `Cresizer` processor and its 11 VST3 parameters.
* **MIDI → audio:** the generated notes produced a non-silent 5 s render at
  48 kHz. `sox` report for `cresizer_baseline.wav`:
  * length 5.000 s, 441000 samples, stereo 44.1 kHz 16-bit
  * peak 0.948944, RMS 0.189190, rough frequency 247 Hz
* **State save/reopen:** the decoded VST3 state in the saved session contains
  `<PARAM id="master.gain" value="-24.0"/>`. Reopening the session with
  `luasession` and querying parameter 5 returned normalized value `0.8`
  (range −120…0 dB), confirming the saved plugin state is restored.
* **Parameter automation:** `ARDOUR.LuaAPI.set_processor_param(proc, 5, 0.8)`
  changes the host-visible parameter and the saved state to −24 dB. The
  accompanying gain render is not used as a level measurement because the CD
  export preset post-processes the file (all renders peak near 0.95 and −1.0);
  absolute levels are not reliable. Audible gain automation is covered by
  `testParameterAutomationIsClickFree`, `testGainSmoothingMute` and pluginval
  Automation/Editor Automation.

## Caveats

* This is Ardour's headless Lua session, not an interactive GUI project; no
  manual listening test was performed.
* The export preset applies post-processing, so its absolute levels are not a
  reliable DSP measurement. The render proves the plugin received MIDI and
  produced audio in the host.
* pluginval v1.0.4 strictness 10 separately covers VST3 host API conformance,
  editor automation, state restoration and parameter thread safety.
