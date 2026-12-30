# Desktop converter: open issues and proposed fixes

Reported against `2e51657`. These are implementation notes for the next agent. Handle menu contrast independently, then share one progress snapshot between live analytics and the footer.

## [#3 — Dropdown contrast](https://github.com/blindicide/visor/issues/3)

**Reproduce:** Open the preset, filter, resolution and encoder speed dropdowns. The user sees pale menu text on a white background.

**Proposed fix:** Inspect the effective palette on the popup view and its viewport. In `gui/theme.qss`, check whether `QFrame#panel QWidget` overrides popup backgrounds. Set foreground and background together, including selection colors. If needed, set Qt palette roles (`Base`, `Text`, `Highlight`, `HighlightedText`) on the views in `gui/window.cpp`.

**Verify:** Check open menus with the mouse and keyboard on both light and dark Linux and Windows desktops. Capture open-popup screenshots; the closed field alone cannot demonstrate the fix.

## [#1 — Live conversion analytics](https://github.com/blindicide/visor/issues/1)

**Reproduce:** Convert a long clip and open Extended. Source metadata is available, but conversion throughput only appears after completion.

**Proposed fix:** Extend `Options::progress` in `src/pipeline.hpp` and `src/pipeline.cpp` to report frame count, processed media seconds and monotonic wall time. Pass a consistent snapshot from the worker to `gui/window.cpp`. Throttle UI updates to a few per second while preserving prompt cancellation. Keep source metadata accessible and identify the active file even when another queue row is selected.

- Summary: average FPS = processed frames / elapsed seconds; average speed = processed media seconds / elapsed seconds, shown as `× real time`. Include elapsed time and ETA.
- Extended: rolling FPS and speed over a short window, processed frames, active filter/backend and scaling time. Distinguish processing FPS from source cadence. Use the final `Report` after encoder drain and output close.
- Reset counters for each file. Show unavailable values as `—` until measurable. Use the shorter of the preview limit and known source duration. Hide ETA if the target or throughput is unknown.

**Verify:** Test both engines, a preview and a full conversion. Check live updates, per-file reset, cancellation and final values against the same run's report. Add deterministic tests for metric calculations rather than asserting machine-specific speed.

## [#2 — Progress outside analytics](https://github.com/blindicide/visor/issues/2)

**Reproduce:** Queue two videos and watch the footer with analytics closed. The thin bar resets between videos and the active filename and batch outcome are unclear.

**Proposed fix:** Make the persistent footer in `gui/window.cpp` and `gui/theme.qss` show a larger labeled per-file bar, filename, percentage, processed / target time and ETA. Show batch counts separately. Use indeterminate progress for unknown duration. Show “Finalizing” while draining and saving; reserve successful completion for a saved file. Distinguish failed, skipped and cancelled items from completed ones.

**Verify:** Extend `tests/gui.cpp` with a multi-file queue, a skipped input and cancellation. Check that the footer remains useful with analytics hidden, long filenames and a narrow window. Confirm that completed outputs survive cancellation and partial files are removed.
