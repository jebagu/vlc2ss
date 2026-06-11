# VLC2SS SpatGRIS MBAP Kernel MVP

This note maps the SpatGRIS MBAP kernel work package onto the current VLC
module implementation.

## Implemented

- Static kernel package loader and validator:
  - `vlc2ss_kernel_package.c`
  - `vlc2ss_kernel_hash.c`
  - `vlc2ss_kernel_vlc_layout.c`
- VLC plugin option:
  - `--vlc2ss-kernel=/path/to/package.sskernel`
- Static float matrix renderer:
  - `runtime/matrix.f32`
  - row-major `[input_source][speaker_output]`
  - no runtime clipping, limiting, bass management, downmixing, or normalization
- Strict package validation:
  - required `manifest.yaml`
  - required source docs and canonical docs
  - SHA-256 checks for source docs, canonical docs, matrix, and patch map
  - matrix byte-length and finite-float checks
  - output patch-map count and duplicate-index checks
  - VLC manifest role order checked against VLC internal WG4 layout order
- Operator helper:
  - `modules/audio_output/vlc2ss/tools/vlc2ss_kernel.py pack-spatgris-mbap`
  - `modules/audio_output/vlc2ss/tools/vlc2ss_kernel.py inspect`
  - `modules/audio_output/vlc2ss/tools/vlc2ss_kernel.py validate`

## Package Shape

The VLC loader expects a directory package:

```text
kernel.sskernel/
  manifest.yaml
  source_docs/
    spatgris_project.xml
    speaker_setup.xml
    source_positions.osc.txt
  canonical/
    source_positions.json
    speaker_setup.normalized.json
    project_slots.normalized.json
  runtime/
    matrix.f32
    matrix.json
  patches/
    output_patch_map.json
```

`manifest.yaml` is authoritative. The MVP manifest includes raw SHA-256 hashes
for XML, canonical JSON, matrix, and patch-map files, and LF-normalized SHA-256
for the OSC text capture.

## Build And Test

```sh
meson setup --reconfigure build-tests
meson compile -C build-tests test_modules_audio_output_vlc2ss
meson test -C build-tests test_modules_audio_output_vlc2ss --print-errorlogs

meson setup --reconfigure build
meson compile -C build vlc2ss_plugin
```

## Pack, Inspect, Validate

The packer intentionally requires a trusted static matrix and canonical JSON
documents. It does not compute MBAP gains yet.

```sh
python3 modules/audio_output/vlc2ss/tools/vlc2ss_kernel.py \
  pack-spatgris-mbap \
  --project source_docs/spatgris_project.xml \
  --speakers source_docs/speaker_setup.xml \
  --source-osc source_docs/source_positions.osc.txt \
  --canonical-source-positions canonical/source_positions.json \
  --canonical-speaker-setup canonical/speaker_setup.normalized.json \
  --canonical-project-slots canonical/project_slots.normalized.json \
  --vlc-layout '3F2R/LFE' \
  --output-patch patches/output_patch_map.json \
  --matrix-f32 runtime/matrix.f32 \
  --matrix-json runtime/matrix.json \
  --matrix-provenance spatgris-exported \
  --out build/kernels/spatgris-mbap-v1.0-3F2R-LFE.sskernel

python3 modules/audio_output/vlc2ss/tools/vlc2ss_kernel.py \
  validate build/kernels/spatgris-mbap-v1.0-3F2R-LFE.sskernel

python3 modules/audio_output/vlc2ss/tools/vlc2ss_kernel.py \
  inspect build/kernels/spatgris-mbap-v1.0-3F2R-LFE.sskernel
```

Run the package in VLC:

```sh
vlc media_file.wav \
  --aout=vlc2ss \
  --vlc2ss-output=file \
  --vlc2ss-kernel=/absolute/path/to/kernel.sskernel
```

## VLC Channel Order

Kernel packages use VLC's internal bitmap/WG4 sample order, not media container
order. Required examples are covered by `test_modules_audio_output_vlc2ss`:

```text
Stereo -> L, R
3F2R/LFE -> L, R, rear-left, rear-right, C, LFE
3F2M/LFE -> L, R, middle-left, middle-right, C, LFE
3F2M2R/LFE -> L, R, middle-left, middle-right, rear-left, rear-right, C, LFE
```

`Unknown-chan-mask` is rejected by the kernel role mapper unless a later explicit
role-map override is added.

## SpatGRIS Source Findings

The local SpatGRIS SS Edition source confirms:

- Cube/MBAP dispatch is in `submodules/AlgoGRIS/sg_AbstractSpatAlgorithm.cpp`.
- `DIFFUSION` maps to the MBAP field exponent in
  `submodules/AlgoGRIS/sg_MbapSpatAlgorithm.cpp`.
- The MBAP core precomputes the field, interpolates gains, applies span shaping,
  normalizes, and applies center compensation in
  `submodules/AlgoGRIS/Implementations/sg_mbap.cpp`.
- Runtime OSC source-position updates are handled in `Source/sg_OscInput.cpp`;
  project XML alone is not sufficient package provenance.

Those files are GPL-3.0-or-later in the local SpatGRIS checkout. This VLC module
is LGPL, so this slice did not copy or link the SpatGRIS implementation. The MVP
therefore requires a static matrix with `matrix_provenance: spatgris-exported`
or another documented trusted extraction path.

## Remaining Work

- Full SpatGRIS project XML parser and Cube-mode detector.
- Speaker setup normalizer that resolves direct-only speakers, gains, enabled
  state, positions, and output patches from real SpatGRIS XML.
- OSC canonicalizer that mirrors `Source/sg_OscInput.cpp`, including source ID
  base, `car`, `deg`, `pol`, spans, mutes, and direct-outs.
- MBAP gain generation or a separate compatible extraction tool with reference
  gain/audio fixtures.
- End-to-end fixture against SpatGRIS reference gains or rendered audio.
- Real physical Sonic Sphere backend/device implementation. The current development
  backends are still `null` and raw `file`.
