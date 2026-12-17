# AMD OpenGL stall investigation

The stall remains unresolved. The 2026-12-17 follow-up did not reproduce it on
the unchanged Radeon RX 7600 driver `32.0.32031.5009`. No renderer or driver
change is qualified by this investigation.

## Captured failure

During the earlier GUI Save As acceptance, one process stopped responding after
saving the shared-material fixture. Its saved archive remained valid and opened
in a fresh process. The stopped main thread was waiting through this call path:

```text
GLCanvas3D::on_idle
GLCanvas3D::_refresh_if_shown_on_screen
GLCanvas3D::render
wxGLCanvas::SwapBuffers
SwapBuffers
wglSwapBuffers
AMD driver waits
SleepConditionVariableSRW
```

The module inventory identified `atio6axx.dll`. This locates the blocked call;
it does not establish whether application GL state, presentation timing or the
driver caused it. The [receipt](amd-opengl-investigation-2026-12-17.json) retains
the original main-thread frames and the full private stack-capture fingerprint.

## Actual-file follow-up

The runtime matches native commit `eee1b2e37bcf4fdabc832e07569e483032cd4dc7`.
Both executable and application DLL hashes match the earlier GUI acceptance.
Windows Computer Use drove native dialogs and presentation controls.

- The shared-material 3MF opened, saved to a separate file and reopened.
- Three subsequent Ctrl+S inputs were delivered around window maximization and
  Prepare/Preview transitions. These are input attempts, not four additional
  qualified writes. The completed preview displayed the sliced mixed toolpaths.
- The 81,686-triangle painted parrot opened, saved to a separate file and reopened.
  A zoom change and minimize/restore transition also remained responsive.
- Independent archive checks passed for both saved files. All six plate PNGs
  decoded and contained more than one RGBA color. Geometry, placement, material
  bindings, paint, curves, part flags and selected settings passed the existing
  GUI persistence oracle with its explicit 0.00001 mm coordinate allowance.

The receipt records input/output fingerprints and response samples. It is a
single-process reproduction attempt with two Save As operations and two GUI
reopens. It does not establish a failure rate or a fix. These new files were
not independently CLI-sliced in this follow-up. The earlier six-project,
18-slice acceptance remains a separate result.

## Response probe

After a GUI action has settled, run the read-only Windows process probe:

```powershell
./tools/check-native-gui-health.ps1 -ProcessId <owned-gui-pid> `
  -ExpectedExecutable <absolute-fork-exe> -OutputFile <fresh-json-path> `
  -Stage 'after shared-material Save As'
```

The probe requires the expected executable and a process with a main window.
It samples Windows' `Responding` property and CPU time three times. At least
two unresponsive samples produce `sustained_unresponsive: true` and exit 1.
Normal observations produce exit 0. Invocation and identity errors also fail;
require a complete JSON receipt before interpreting exit 1 as a detected stall.
An unresponsive sample can take about five seconds. The output records sample
times rather than claiming an immediate or continuous check.

A native debugger temporarily paused the owned test process as a control.
All three response samples became false, CPU time stayed constant and the
probe returned 1. After debugger detach, all three samples became true and
the probe returned 0. This validates detection of a blocked GUI message pump.
It does not reproduce an AMD fault. Temporary calibration code was removed.

The GPU failure has no failing automated regression yet. The native desktop
presentation path requires the hardware and real GUI sequence; unit tests or
randomized geometry would not establish this driver wait. Bombadil targets
browser workflows. The mandatory observe/action desktop workflow also prevents
combining this journey into a blind shell-driven UI loop. The separate response
probe provides a repeatable symptom check while the UI driver observes each step.

## Next diagnostic requirement

Capture another spontaneous failure with its last completed GUI action,
runtime/input hashes, repeated response samples and all native thread stacks
before terminating the owned process. Then minimize that sequence and compare
one rendering change at a time. Until a failing sequence can distinguish the
baseline from a candidate, successful saves cannot validate a graphics fix.
