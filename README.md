# Visor

Visor is a CPU-first offline video upscaler and downscaler targeting Windows and Linux. The long-term goal is real-time playback at the original frame rate on everyday laptops without a dedicated GPU.

**First milestone: upscale 1280×720 movies to 1920×1080 at their original 23.976 or 24 fps.** Preserve film grain, avoid halos and keep fine detail stable in motion. Frame generation is off by default. A 60 fps output is desirable, not required.

## Desktop converter

Launch `visor-gui` or choose Visor from the applications menu. Drop one or more local videos into the queue or use **Add videos** (Ctrl+O). Select a video to see its summary; **Extended** shows stream-level codec, audio, color, bitrate and timing metadata where available.

1. Choose **Visor** for adaptive upscaling or **FFmpeg** for standard scaling, including downscaling.
2. Set the batch resolution, H.264 quality (lower CRF means higher quality), encoding speed and optional duration limit. Enable audio copying for one compatible track.
3. Pick a destination or leave it blank to save beside each original. **Convert** runs eligible files in order. Existing names receive a numeric suffix. The footer tracks the active filename, per-file bar, processed/target time, ETA and separate batch counts even when analytics are collapsed; unsupported inputs are shown as skipped. Cancel discards the in-progress file and keeps completed outputs. Select a completed or failed item for its result.
4. While converting, the analytics panel stays alongside the selected source metadata and identifies the active file. Summary shows average processing FPS, real-time speed, elapsed time and ETA. **Extended** adds rolling FPS/speed, processed frames and media time, active filter/backend, scaling time and the final report values after saving.

![Visor desktop converter](docs/converter.png)

## Build and run

Use a C++20 compiler, CMake 3.20+, Qt 6.2+ Widgets and Concurrent, and FFmpeg 6.1+ development libraries with libx264 enabled. Tests require Python 3, ffmpeg and ffprobe. On Ubuntu 24.04 install `build-essential cmake qt6-base-dev python3 ffmpeg libavformat-dev libavcodec-dev libavutil-dev libswscale-dev`. For CLI-only builds configure with `-DVISOR_GUI=OFF`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j
ctest --test-dir build -C Release --output-on-failure
./build/visor-gui
./build/visor benchmark input.mp4 --seconds 60
./build/visor convert input.mp4 preview.mp4 --seconds 60 --filter visor
./build/visor convert input.mp4 smaller.mp4 --size 854x480
```

Both commands accept `--size WIDTHxHEIGHT` (default 1920x1080, even dimensions from 2 to 8192). The default `--filter auto` selects FFmpeg area averaging for downscaling and bicubic otherwise. You can also specify `area`, `bicubic`, `lanczos`, `visor` or `visor-scalar`. Omit `--seconds` for the whole file. `benchmark` decodes and scales without writing output. `convert` also encodes H.264 (libx264 veryfast, CRF 18) and copies one selected audio stream into a new MP4. Choose a fresh output name. Preview cuts keep whole frames and audio packets.

`visor` is for upscaling only. It automatically uses AVX2 when available; `visor-scalar` forces the reference implementation. The CLI reports the selected backend. To omit AVX2 at build time configure with `-DVISOR_AVX2=OFF`. Visor boosts moderate luma detail within the neighboring brightness range, then uses a separable four-tap cubic kernel constrained to the inner samples to reduce ringing. It can emphasize compression artifacts or flatten fine peaks. Compare it in motion against Lanczos. For now FFmpeg supplies bicubic chroma; timings include the full bicubic pass whose luma is replaced.

Use progressive 8-bit yuv420p files with timestamps, fixed geometry and MP4-compatible audio. Visor adjusts sample aspect ratio to preserve the source display shape. Extra tracks, subtitles, rotation and chapters are not carried over.

`fps` measures total throughput, including file I/O. `realtime` is video duration divided by wall time (above 1 means faster than playback). `scale_*` times only the CPU scaling call. These metrics measure processing speed, not playback smoothness or image quality.

## Installers and releases

[GitHub Actions](https://github.com/blindicide/visor/actions/workflows/release.yml) builds and tests both applications on pushes to `main`, pull requests and manual runs. Download the artifacts there for pre-release testing. The `.deb` targets Ubuntu 24.04 amd64 with matching FFmpeg and Qt runtime libraries. Install with `sudo apt install ./visor_0.1_amd64.deb`. The Windows x64 installer includes Qt and FFmpeg, a Start menu entry and an uninstaller.

For local Linux packaging install `dpkg-dev`, then run `cpack --config build/CPackConfig.cmake -G DEB -B dist` on a system with distro-provided dependencies. On Windows follow the UCRT64 build in `.github/workflows/release.yml`, run `cmake --install build --prefix stage`, `python packaging/windows.py` in UCRT64, then compile `packaging/setup.iss` with Inno Setup 6.

To publish **v0.1**, push the `v0.1` tag on a verified commit. When both builds pass, the release job attaches the `.deb`, `.exe` and `SHA256SUMS` to GitHub Releases. Ordinary branch pushes only produce workflow artifacts.

## Test machines

| Role | CPU | Integrated graphics | Memory |
| --- | --- | --- | --- |
| Minimum target, regular testing | i5-8365U, 4 cores / 8 threads | UHD 620, 24 EUs | 16 GB DDR4 |
| Occasional validation | i3-12100, 4 cores / 8 threads | UHD 730, 24 EUs | 16 GB DDR5 |
| Primary target, regular testing | i5-12450H, 4 performance + 4 efficiency cores / 12 threads | Intel UHD Graphics, 48 EUs | 24 GB DDR4 |

All three support AVX2. The two 12th-generation CPUs also support AVX-VNNI for potential INT8 inference. Record actual memory channel configuration, OS, drivers and power mode with each benchmark. Development should not depend on access to the i3.

## Real-time goals

“Target” means a development goal, “stretch” means worth testing after the baseline works, and “offline” means no real-time requirement. The i5-12450H is the primary acceptance machine. Aim for the same movie baseline on the i5-8365U where possible.

| Input → output | i5-8365U | i5-12450H |
| --- | --- | --- |
| 480p24 or 720p24 → 1080p24 | Target | Target |
| 720p30 → 1080p30 | Target | Target |
| 1080p24 → 1440p24 or 4K24 | Stretch | Target |
| 720p24 → 1080p48 | Stretch | Target |
| 720p30 → 1080p60 | Offline | Target |
| 1080p24 → 1080p48 | Offline | Target |
| 1080p30 → 1080p60 | Offline | Stretch |
| 1080p30 → 4K60 | Offline | Offline |

At 24 fps, a new frame arrives every 41.67 ms. Aim for **under 30 ms average processing time per input frame** for the baseline, leaving room for playback and thermal variation. For 30 → 60 fps, the pipeline must produce two output frames every 33.33 ms on average. Measure sustained throughput separately from latency, especially when interpolation needs a future frame.

## Proposed architecture

Build a reusable C++20 library with CMake, FFmpeg for media I/O and a CLI as the first client. Later clients could include a Qt player, an mpv integration or a VapourSynth plugin.

```text
Decode → buffered YUV frames → scene and content analysis
       → optional cleanup → optional motion estimation and interpolation
       → spatial upscale → detail enhancement → encode or display
```

Preserve source timestamps and rational frame rates such as 24000/1001 and 30000/1001. Keep audio synchronized and preserve subtitle tracks where the output container permits. Plan for 10-bit video, color metadata, chroma siting and range. Detect letterboxing to skip work on black bars without changing the displayed geometry.

### Spatial upscaling

1. Establish scalar reference implementations and compare against bicubic and Lanczos.
2. Specialize the **3:2 ratio** used by 720p → 1080p. Precompute the repeating filter phases and coefficients for predictable memory access and AVX2 vectorization. Retain a general scaler for arbitrary sizes; consider 2× and 3× kernels later.
3. Use inexpensive filtering in flat regions and directional interpolation near edges. Process luma and chroma separately. Limit sharpening by local contrast and suppress ringing.
4. Evaluate optional deblocking, debanding and grain-aware denoising on compressed footage. Check temporal stability before enabling any enhancement by default.

### Motion and frame generation

Start with hierarchical block matching on reduced-resolution luma, then refine vectors at source resolution. Skip static regions, vary block size with detail and use previous vectors as search predictions. Decoder motion vectors may help seed searches, but they describe compression decisions and need validation.

Estimate motion in both directions. Use consistency checks to identify occlusions and low-confidence matches, then warp and combine adjacent frames. Fall back to the nearer source frame where motion is unreliable. Never interpolate across a scene cut.

Initially interpolate before scaling to keep motion work at the lower resolution. Later, compare a combined warp-and-scale pass to reduce memory traffic. Motion estimates may also help stabilize fine detail without changing the frame rate.

### CPU and integrated graphics

- **CPU first:** Keep scalar references for correctness. Dispatch to AVX2 kernels at runtime, including sum-of-absolute-differences instructions for block matching. Test fixed-point arithmetic, cache-sized tiles, reusable buffers and persistent worker threads.
- **Optional acceleration:** Evaluate Quick Sync for decode and encode, and Vulkan compute for scaling, sharpening and warping. Investigate VA-API on Linux and D3D11 on Windows for sharing video surfaces. Consider OpenCL if older drivers need it.
- **Measure the whole pipeline:** CPU and iGPU share memory bandwidth and laptop power limits. Compare CPU-only, GPU-assisted and hybrid paths including transfers. On the i5-12450H, compare OS scheduling with explicit P/E-core assignments before choosing defaults.
- **Optional neural enhancement:** Consider small INT8 models through OpenVINO or ONNX Runtime only if controlled comparisons show a worthwhile quality gain. Keep the baseline independent of neural inference.

## Quality controls

Proposed presets: **Performance** for limited hardware, **Balanced** for mixed content, **Cinema** for grain and natural detail, **Animation** for line art and flat colors, **Restoration** for compressed sources and **Ultra** for offline processing. Select frame interpolation separately. An eventual Auto mode could choose a backend and quality level from measured frame times.

## Benchmark plan

For the movie baseline, run:

```sh
visor benchmark sample-720p24.mkv --seconds 60
```

- **Speed:** Report hardware, backend, thread count, frame dimensions, throughput, real-time factor, mean and p95/p99 frame times, peak memory and dropped frames. Time each stage and the whole pipeline separately. Distinguish processing-only, file conversion and playback results.
- **Sustained performance:** Warm up the hardware, then run long enough to expose throttling. Compare early and late throughput under the same power settings.
- **Image quality:** Downsample known 1080p references to 720p, reconstruct them and compare with bicubic and Lanczos using PSNR, SSIM and side-by-side playback. For interpolation, withhold alternate frames from high-frame-rate footage and compare generated frames with the originals.
- **Viewing tests:** Include live action, grainy film, animation, gaming footage and low-bitrate web video. Inspect pans, cuts, occlusions, dark gradients, fine text and hair for flicker, ghosting, warped edges, banding and lost texture.

## Roadmap

1. Build the Windows/Linux offline CLI, FFmpeg pipeline and benchmark harness.
2. Implement the reference scaler and optimized AVX2 3:2 path. Measure the movie baseline on both regularly available laptops.
3. Add adaptive enhancement, compression cleanup and temporal stability tests.
4. Evaluate iGPU acceleration and hardware video I/O against the CPU baseline.
5. Add motion estimation, scene-cut handling and optional frame generation. Test 24 → 48 before targeting 30 → 60.
6. Integrate real-time playback, automatic tuning and a GUI. Evaluate neural enhancements against the same benchmarks.
