# Working on Visor

For the next desktop pass, start with [the GUI issue handoff](docs/gui-issues.md). Check the linked GitHub issues for current status.

Read `README.md` for the product goals and benchmark plan. Check the current tree and `git status` before editing. When given an open-ended task, choose the first unfinished roadmap step and deliver a small, runnable change.

## Priorities

1. Make offline conversion reliable on Windows and Linux. Preserve movie cadence by default: 1280×720 → 1920×1080 at 24000/1001 or 24 fps. Frame generation is opt-in. 60 fps is desirable, not a release gate.
2. Measure sustained performance on the i5-12450H first and the i5-8365U when available. The i3-12100 is an occasional validation machine. Keep a working CPU-only path.
3. Optimize for natural detail and stability in motion. A faster kernel that causes halos, flicker or lost grain is a quality tradeoff; report it explicitly.

## First implementation task

If the repository still contains only documentation, start with a C++20 CMake library, a thin `visor` CLI and a CTest smoke test. Use FFmpeg for media I/O. Get one generated 720p clip through decode → reference scale → encode. FFmpeg bicubic is fine as an initial comparison baseline; label it accurately. Add timing before writing optimized kernels. Defer GUI, GPU, neural inference and interpolation work until the baseline is measurable.

## Engineering rules

- Keep CLI parsing, media I/O and pixel kernels separate. Use RAII for FFmpeg resources. Respect per-plane strides, chroma geometry, alignment and buffer lifetimes. Avoid per-frame heap allocation in hot paths.
- Preserve rational timestamps, color range and color metadata. Rescale timestamps between time bases rather than rounding frame rates. Drain decoders and encoders at EOF. Handle unsupported formats explicitly.
- Define the scalar reference before optimizing a custom filter. Document sample positions, border handling, rounding and clipping. Compare optimized output against the reference before lossy encoding.
- Isolate AVX2 code in target-specific functions or translation units. Dispatch at runtime and keep the scalar path testable. Avoid global `-march=native` or `/arch:AVX2`. Keep hardware acceleration optional.
- Prefer generated fixtures. Keep local movies, build outputs and benchmark media out of Git.

## Verification and handoff

- Once CMake exists, document and run the actual configure, build and test commands. Use Release builds for performance measurements. Report which platforms and hardware were actually tested.
- For the first conversion test, generate a short 24000/1001 clip and probe the output. Verify 1920×1080 dimensions, unchanged decoded frame count, presentation timing and duration within time-base rounding. Check A/V sync when audio is supported.
- For kernel changes, include boundary cases: tiny planes, padded rows, non-vector-width tails and extreme sample values. Require exact agreement for equivalent integer arithmetic; explain any numerical tolerance.
- For performance claims, compare the same input, settings, backend and hardware before and after the change. Report sustained throughput and tail latency separately from kernel timings. Include reproduction commands. README targets are not measurements.
- Update the README when commands or capabilities change. Close each task with what works, what was verified and any remaining gap to the milestone.
