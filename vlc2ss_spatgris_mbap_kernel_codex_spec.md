# VLC2SS SpatGRIS MBAP Kernel

Codex implementation spec and work package

## Terminology

- `VLC2SS` names this repo's VLC audio-output software and kernel package format.
- `vlc2ss` is the CLI/module/schema/path prefix.
- `Sonic Sphere` means the physical sphere, hardware, venue, or deployment target.
- `VLC2SS renderer pack` names the in-tree renderer assets used by the plugin.

## 1. Objective

Build a portable render kernel for Sonic Sphere that reproduces SpatGRIS Cube mode rendering and can be run as the VLC2SS output plugin.

The intended workflow has three stages:

1. Generate the render state in SpatGRIS using Cube mode.
2. Package that render state as a deterministic VLC2SS kernel package.
3. Load and run the kernel inside VLC as an output plugin, using VLC's internal channel mask and channel order rather than the file/container channel order.

The output of this work should be a usable package format, a packer/validator tool, a runtime renderer, and a VLC plugin path that can route decoded VLC PCM into arbitrary Sonic Sphere speaker outputs.

## 2. Key facts that must drive the implementation

SpatGRIS Cube mode uses MBAP. It dispatches to `MbapSpatAlgorithm`, not VBAP or Hybrid.

Relevant source locations from the current SpatGRIS SS Edition checkout:

- `submodules/AlgoGRIS/sg_AbstractSpatAlgorithm.cpp`, around line 130: Cube mode dispatch.
- `submodules/AlgoGRIS/Implementations/sg_mbap.cpp`, around line 56: MBAP core math.
- `submodules/AlgoGRIS/sg_MbapSpatAlgorithm.cpp`, around line 44: `DIFFUSION` maps to MBAP field exponent.
- `submodules/AlgoGRIS/submodules/StructGRIS/Data/sg_LogicStrucs.hpp`, around line 200: source and speaker structures.
- `Source/sg_OscInput.cpp`, around line 90: OSC input parsing and runtime source-position updates.

The MBAP implementation precomputes a `64^3` amplitude field per non-direct speaker. For each source position it performs trilinear interpolation against those fields, applies azimuth/elevation span shaping, normalizes speaker gains, and applies center compensation.

A SpatGRIS project XML is not sufficient by itself. Source positions can live in runtime state updated by OSC, so the kernel package must capture project XML, speaker setup XML, and source-position OSC or an equivalent canonical resolved source-position document.

VLC channel order is a critical integration risk. Use VLC's internal audio output channel mask and channel order. Do not assume the order used in the source media container.

VLC's internal WG4 order is:

1. Left
2. Right
3. Middle-left
4. Middle-right
5. Rear-left
6. Rear-right
7. Rear-center
8. Center
9. LFE

For `3F2R/LFE`, the plugin-facing order is effectively:

1. `L`
2. `R`
3. `rear-left`
4. `rear-right`
5. `C`
6. `LFE`

It is not the usual file order `L, R, C, LFE, Ls, Rs`.

VLC's compact multichannel layout names include:

Without LFE:

- `3F`
- `2F1R`
- `3F1R`
- `2F2R`
- `2F2M`
- `3F2R`
- `3F2M`
- `2F2M2R`
- `3F2M2R`

With LFE:

- `Stereo/LFE`
- `3F/LFE`
- `2F1R/LFE`
- `3F1R/LFE`
- `2F2R/LFE`
- `2F2M/LFE`
- `3F2R/LFE`
- `3F3R/LFE`
- `3F2M/LFE`
- `3F2M2R/LFE`
- `3F2M1R/LFE`
- `3F2M3R/LFE`

Special and non-bed labels:

- `Mono`
- `Stereo`
- `Dolby`
- `Dual-mono`
- `Ambisonics`
- `Unknown-chan-mask`

Practical mappings:

- 5.1 rear-surround is `3F2R/LFE`.
- 5.1 side-surround is `3F2M/LFE`.
- 7.1 is `3F2M2R/LFE`.

VLC's named bitmap layouts top out at nine mapped speaker positions. Arbitrary Sonic Sphere output, for example a 30-speaker Cube output, must be represented in the kernel package's own speaker patch metadata. Do not force Sonic Sphere outputs into VLC's built-in layout names.

## 3. Scope

Implement the minimum complete system needed to move from a SpatGRIS Cube setup to a reproducible VLC2SS kernel package and then run that package from VLC.

In scope:

- A deterministic kernel package format.
- A human-readable manifest.
- Source documents copied into the package.
- A canonical source-position document derived from project XML, speaker XML, and OSC/runtime state.
- Static matrix runtime for fixed source positions.
- Package validator.
- Kernel loader.
- Matrix renderer.
- VLC output plugin or output-filter integration that uses VLC's internal channel order.
- Tests for hashing, channel order, matrix rendering, package validation, and at least one SpatGRIS reference comparison.

Preferred MVP:

- Implement the static float matrix path first.
- Design the package so a dynamic MBAP evaluator can be added without breaking the manifest or package ID scheme.

Optional follow-up:

- Dynamic source positions in VLC through OSC or another control plane.
- Full MBAP evaluator inside the VLC plugin.
- Live interchange with SpatGRIS.

Out of scope for the first implementation:

- Changing SpatGRIS behavior.
- Replacing VLC's audio backend.
- Forcing arbitrary Sonic Sphere speaker arrays into VLC's built-in channel layouts.
- Implicit bass management or LFE processing beyond what is explicitly encoded in the kernel.
- Ambisonics decoding unless a separate manifest mode is later defined.

## 4. Repository assumptions

Codex should adapt paths to the actual repository, but the implementation should aim for this logical structure:

```text
vlc2ss-kernel/
  README.md
  specs/
    spatgris-mbap-kernel.md
  src/
    kernel/
      manifest.*
      package_loader.*
      hashing.*
      matrix_renderer.*
      mbap_renderer.*
      vlc_channel_order.*
    tools/
      pack_spatgris_mbap.*
      inspect_kernel.*
      validate_kernel.*
    vlc_plugin/
      vlc2ss_aout.*
  tests/
    fixtures/
    test_manifest.*
    test_hashing.*
    test_vlc_channel_order.*
    test_matrix_renderer.*
    test_package_roundtrip.*
    test_spatgris_reference.*
  examples/
    spatgris_cube_3F2R_LFE/
```

If the existing repository already has a different language, build system, or plugin layout, preserve it. Do not create a parallel architecture unless needed.

## 5. Kernel package concept

A VLC2SS kernel package is a deterministic directory or archive containing everything needed to reproduce a SpatGRIS Cube render state outside SpatGRIS.

The package is not just a matrix. It must include the provenance and routing state needed to verify that the matrix corresponds to a particular SpatGRIS project, speaker setup, source-position state, VLC input layout, and output patch map.

The package MAY be distributed as a directory during development and as a zipped archive later. If an extension is needed, use `.sskernel` or `.sskernel.zip`, but do not make the extension semantically important. The manifest is authoritative.

### 5.1 Required package contents

```text
<kernel-id>/
  manifest.yaml
  source_docs/
    spatgris_project.xml
    speaker_setup.xml
    source_positions.osc.txt
  canonical/
    source_positions.json
    speaker_setup.normalized.json
    project_slots.normalized.json
    vlc_input_layout.json
  runtime/
    matrix.f32
    matrix.json
  patches/
    output_patch_map.json
  validation/
    reference_notes.md
    optional_spatgris_gains.json
    optional_spatgris_reference.wav
```

`manifest.yaml` is required.

`source_docs/spatgris_project.xml` is required unless the package is intentionally created from a fully canonical input with no source XML available. In that case the manifest must set `source_docs.project_xml_present: false` and explain why.

`source_docs/speaker_setup.xml` is required.

`source_docs/source_positions.osc.txt` is required unless `canonical/source_positions.json` is known to be derived from live SpatGRIS runtime state through another documented method.

`canonical/source_positions.json` is required.

`runtime/matrix.f32` is required for the MVP static-matrix renderer.

`runtime/matrix.json` is required as a human-readable companion to `matrix.f32`.

`patches/output_patch_map.json` is required and is the source of truth for arbitrary Sonic Sphere speaker outputs.

### 5.2 Manifest example

```yaml
schema: vlc2ss-kernel-manifest-v1
algorithm:
  name: spatgris-mbap
  version: "1.0"
  source_mode: Cube
  grid_resolution: 64
  diffusion_field_exponent_source: DIFFUSION
  constants_hash: sha256:<hex>

kernel:
  id: spatgris-mbap-v1.0:3F2R-LFE:sha256-<hex>
  package_version: 1
  created_by: vlc2ss-kernel-pack
  created_at_utc: "<iso8601>"
  deterministic_inputs_hash: sha256:<hex>

vlc:
  input_layout_name: 3F2R/LFE
  input_roles:
    - L
    - R
    - rear-left
    - rear-right
    - C
    - LFE
  input_order_source: VLC internal WG4 order
  reject_container_order: true

spatgris:
  project_hash: sha256:<hex>
  speaker_setup_hash: sha256:<hex>
  source_position_hash: sha256:<hex>
  project_source_slots_hash: sha256:<hex>
  source_docs:
    project_xml_present: true
    speaker_setup_xml_present: true
    source_positions_osc_present: true

runtime:
  mode: static-matrix
  sample_format: float32
  matrix_file: runtime/matrix.f32
  matrix_layout: row-major-input-source-by-speaker-output
  input_count: 6
  output_count: 30
  no_implicit_bass_management: true

coordinates:
  coordinate_system: resolved-cartesian
  units: normalized-spatgris-cube
  axes:
    x: right-positive
    y: front-positive
    z: up-positive
  origin: cube-center
  notes: Verify against SpatGRIS source structs before finalizing.

patching:
  output_patch_map: patches/output_patch_map.json
  arbitrary_output_count_allowed: true
  do_not_force_vlc_named_layout: true

validation:
  required: true
  reference_source: SpatGRIS Cube MBAP
  gain_tolerance_absolute: 0.00001
  audio_rms_error_db_max: -80
```

The axes in the example above are placeholders until confirmed against SpatGRIS structs and coordinate conversions. The implementation must not silently assume them. It must either confirm the convention from SpatGRIS source or require the convention to be explicitly provided and stored in the manifest.

### 5.3 Kernel identifier

Use this identifier shape:

```text
spatgris-mbap-v1.0:<vlc-layout-normalized>:sha256-<deterministic-inputs-hash>
```

Example:

```text
spatgris-mbap-v1.0:3F2R-LFE:sha256-4f1c...
```

`<vlc-layout-normalized>` should replace `/` with `-`, so `3F2R/LFE` becomes `3F2R-LFE`.

The deterministic inputs hash must include normalized representations of:

- Algorithm name and version.
- Algorithm constants that affect gain calculation.
- MBAP grid resolution.
- Diffusion mapping and effective exponent.
- Speaker setup.
- Project source slots.
- Canonical source positions.
- Source span settings.
- Mute and direct-out state.
- VLC input layout name.
- VLC input role order.
- Output patch map.

The deterministic inputs hash must exclude:

- Package creation timestamp.
- Absolute local filesystem paths.
- User-specific home directory paths.
- Archive ordering metadata.
- Comments that do not affect rendering.

Use SHA-256 over canonical JSON with sorted keys, UTF-8 encoding, LF line endings, and stable float serialization. Float serialization should be precise enough to round-trip without changing the rendered gains. Prefer decimal strings from a round-trip formatter rather than locale-sensitive formatting.

## 6. Canonical source-position document

`canonical/source_positions.json` must be the bridge between SpatGRIS runtime state and VLC channel roles.

Each source entry must include:

- Stable source ID.
- VLC input role.
- VLC input index after VLC channel handling.
- Original OSC command or equivalent provenance.
- Resolved Cartesian position.
- Source spans.
- Mute state.
- Direct-out state.
- Any source-specific gain or enable state used by SpatGRIS.

Example:

```json
{
  "schema": "vlc2ss-source-positions-v1",
  "vlc_input_layout_name": "3F2R/LFE",
  "vlc_input_roles": ["L", "R", "rear-left", "rear-right", "C", "LFE"],
  "sources": [
    {
      "source_id": 1,
      "vlc_role": "L",
      "vlc_input_index": 0,
      "original_osc": "/source/1/xyz -0.45 0.80 0.00",
      "resolved_cartesian": { "x": -0.45, "y": 0.80, "z": 0.00 },
      "spans": {
        "azimuth": 0.0,
        "elevation": 0.0
      },
      "muted": false,
      "direct_out": false
    }
  ]
}
```

Do not infer source positions only from project XML if OSC or live state is available. The packer must warn or fail when source positions are missing or ambiguous.

## 7. Speaker setup normalization

`canonical/speaker_setup.normalized.json` must contain a deterministic, renderer-ready version of the speaker setup.

Each speaker entry must include:

- Stable speaker ID.
- Original SpatGRIS speaker identifier.
- Whether the speaker participates in MBAP field calculation.
- Whether it is direct-only.
- Resolved Cartesian position.
- Output index in the kernel matrix.
- Physical patch target in Sonic Sphere.
- Any SpatGRIS speaker gain or enabled/muted state.

Do not assume that speaker order in the XML is already the physical patch order. The output patch map must be explicit.

## 8. Output patch map

`patches/output_patch_map.json` is the source of truth for arbitrary Sonic Sphere output routing.

It must allow more outputs than VLC's named channel layouts.

Example:

```json
{
  "schema": "vlc2ss-output-patch-map-v1",
  "output_count": 30,
  "outputs": [
    {
      "kernel_output_index": 0,
      "speaker_id": "S01",
      "vlc2ss_patch": "interface:out01",
      "label": "front_upper_left",
      "position": { "x": -0.62, "y": 0.78, "z": 0.44 }
    }
  ]
}
```

If the selected VLC/audio backend cannot address the requested number of discrete outputs, the VLC plugin must fail early with a clear error. It must not silently fold down, reorder, or drop outputs.

## 9. Runtime formats

### 9.1 Static matrix path

The MVP runtime is a static float matrix with shape:

```text
[input_source][speaker_output]
```

Binary format:

- File: `runtime/matrix.f32`
- Type: little-endian IEEE 754 float32.
- Layout: row-major.
- First dimension: VLC input sources in plugin-facing order.
- Second dimension: kernel speaker outputs in output patch map order.

Companion file `runtime/matrix.json`:

```json
{
  "schema": "vlc2ss-static-matrix-v1",
  "file": "matrix.f32",
  "endianness": "little",
  "scalar_type": "float32",
  "layout": "row-major-input-source-by-speaker-output",
  "input_count": 6,
  "output_count": 30,
  "input_roles": ["L", "R", "rear-left", "rear-right", "C", "LFE"],
  "row_hashes": ["sha256:<hex>"],
  "matrix_hash": "sha256:<hex>"
}
```

Renderer pseudocode:

```c
for each audio frame:
    for output_index in outputs:
        out[output_index] = 0.0f

    for input_index in inputs:
        sample = in[input_index]
        for output_index in outputs:
            out[output_index] += sample * matrix[input_index][output_index]
```

No clipping, limiting, bass management, downmixing, or normalization may be added at VLC runtime unless explicitly encoded in the kernel manifest.

### 9.2 Dynamic MBAP evaluator path

The package should reserve a future runtime mode:

```yaml
runtime:
  mode: dynamic-mbap
```

For a dynamic kernel, the package must include:

- MBAP constants.
- Speaker setup.
- Precomputed amplitude fields or enough data to rebuild them deterministically.
- Source role mapping.
- Runtime source-position update format.
- Span controls.
- Muting/direct-out semantics.

The dynamic path is not required for MVP unless source positions must change while VLC is running.

## 10. SpatGRIS generation step

The packer workflow must support this operational sequence:

1. Open the intended SpatGRIS project.
2. Confirm the project is using Cube mode.
3. Confirm Cube mode dispatches to MBAP behavior.
4. Load the intended speaker setup.
5. Send or record the source-position OSC commands that define the final source positions.
6. Capture any relevant source spans, mutes, direct-outs, and runtime state.
7. Export or copy the project XML.
8. Export or copy the speaker setup XML.
9. Save the OSC source-position commands in order.
10. Run the packer to create the kernel package.

The packer must detect and reject an incomplete state where the project XML exists but source positions cannot be resolved.

Required packer command shape:

```bash
vlc2ss-kernel pack-spatgris-mbap \
  --project source_docs/spatgris_project.xml \
  --speakers source_docs/speaker_setup.xml \
  --source-osc source_docs/source_positions.osc.txt \
  --vlc-layout 3F2R/LFE \
  --output-patch patches/output_patch_map.json \
  --out build/kernels/spatgris-mbap-v1.0-3F2R-LFE.sskernel
```

The exact executable name can match the repository conventions, but the command must provide equivalent functionality.

## 11. MBAP implementation requirements

Codex must inspect the SpatGRIS implementation before finalizing any math.

Primary implementation targets:

- Match Cube mode's `MbapSpatAlgorithm` path.
- Match the MBAP field-grid resolution of `64^3`.
- Match field precomputation per non-direct speaker.
- Match trilinear interpolation boundary behavior.
- Match azimuth span shaping.
- Match elevation span shaping.
- Match gain normalization order.
- Match center compensation.
- Match `DIFFUSION` to field exponent behavior.
- Match handling of direct speakers.
- Match mutes and direct-outs.

Avoid rewriting the algorithm from memory. The implementation should either:

1. Link or share a small renderer library derived from the SpatGRIS code where licensing and repository structure permit, or
2. Reimplement the math after documenting each matched behavior and adding reference tests.

If exact parity is not immediately possible, the MVP can generate the static matrix from a trusted SpatGRIS-side extraction path, then use the independent renderer only for matrix multiplication in VLC. In that case the package must mark the matrix provenance as `spatgris-exported` rather than `recomputed`.

## 12. VLC integration requirements

The VLC plugin must load a VLC2SS kernel package and render decoded VLC PCM into the kernel's output channels.

### 12.1 Input channel order

The plugin must use VLC's internal audio output format and channel mask/order, not media container order.

Implement a dedicated mapping module, for example:

```text
vlc_channel_order.*
```

It must convert VLC channel masks/layout names into ordered role lists matching VLC's plugin-facing sample order.

Required examples:

- `Mono` maps to `C` or `mono` according to VLC's actual internal representation. Do not guess. Confirm in VLC source.
- `Stereo` maps to `L, R`.
- `3F/LFE` maps to `L, R, C, LFE` in VLC internal WG4 order after filtering to present channels.
- `3F2R/LFE` maps to `L, R, rear-left, rear-right, C, LFE`.
- `3F2M/LFE` maps to `L, R, middle-left, middle-right, C, LFE`.
- `3F2M2R/LFE` maps to `L, R, middle-left, middle-right, rear-left, rear-right, C, LFE`.

If VLC reports `Unknown-chan-mask`, the plugin must reject it unless the user provides an explicit input role map.

### 12.2 Layout compatibility check

At load time, the plugin must compare:

- VLC's detected internal input layout name.
- VLC's detected ordered input roles.
- Manifest `vlc.input_layout_name`.
- Manifest `vlc.input_roles`.
- Matrix `input_count`.

If any of these disagree, fail early and print a diagnostic that includes the detected and expected role order.

### 12.3 Output routing

The plugin must use the kernel output patch map, not VLC's compact layout names, to decide speaker output order.

The plugin must not fold the 30-speaker Sonic Sphere output into `3F2M2R/LFE` or any other VLC named layout.

The plugin must either:

- Open a discrete-output backend/device with enough output channels, or
- Fail with a clear error if the selected output path cannot support the kernel output count.

### 12.4 VLC runtime command shape

Provide a documented invocation similar to:

```bash
vlc media_file.wav \
  --aout vlc2ss \
  --vlc2ss-kernel /path/to/kernel.sskernel \
  --vlc2ss-device "<device name or id>"
```

The exact option names can follow VLC module conventions.

### 12.5 Audio processing

Internally process in float32 where possible.

If VLC supplies non-float samples, convert to float32 before matrix rendering and convert back only if required by the output backend.

For each audio block:

1. Validate channel count.
2. Interpret input samples according to VLC internal role order.
3. Apply the kernel matrix.
4. Write output channels in kernel patch-map order.
5. Do not apply extra gain or normalization unless explicitly configured.

## 13. Work packages

### WP0: Repository survey and build integration

Goal: integrate the work into the existing codebase without inventing a conflicting structure.

Tasks:

- Identify the existing language, build system, test framework, and VLC plugin conventions.
- Locate any physical Sonic Sphere routing and speaker metadata, or existing VLC2SS kernel abstractions.
- Add a short implementation note under `docs/` or `specs/` explaining where each component will live.
- Confirm whether SpatGRIS code can be linked, vendored, or must be reimplemented.

Deliverables:

- Build-system entry for kernel library and tools.
- Build-system entry for tests.
- Build-system entry or documented path for VLC plugin.

Acceptance criteria:

- Clean build with no new warnings in touched code.
- Tests can be run by a single documented command.
- Codex leaves a short note identifying the actual files created or modified.

### WP1: SpatGRIS state extraction and canonicalization

Goal: convert SpatGRIS project, speaker setup, and source-position OSC into canonical renderer input.

Tasks:

- Parse project XML enough to identify project source slots and Cube mode state.
- Parse speaker setup XML enough to extract speaker IDs, positions, direct/non-direct status, and gains/enabled state.
- Parse source-position OSC commands according to SpatGRIS OSC parsing behavior.
- Resolve final source positions after applying OSC commands in order.
- Capture source spans, mutes, direct-out state, and source role mapping.
- Produce canonical JSON files with deterministic ordering and stable float serialization.
- Fail on missing or ambiguous source positions.

Deliverables:

- `canonical/source_positions.json` generator.
- `canonical/speaker_setup.normalized.json` generator.
- `canonical/project_slots.normalized.json` generator.
- Unit tests with representative XML and OSC fixtures.

Acceptance criteria:

- Same inputs produce byte-identical canonical JSON.
- Whitespace-only XML changes do not change hashes.
- Changing a source position changes `source_position_hash`.
- Changing a speaker position changes `speaker_setup_hash`.
- Missing source-position state causes a hard failure with a useful diagnostic.

### WP2: MBAP gain generation

Goal: generate gains that match SpatGRIS Cube mode MBAP.

Tasks:

- Inspect the SpatGRIS MBAP source files listed in this spec.
- Implement or connect an MBAP gain generator.
- Match `64^3` field generation per non-direct speaker.
- Match trilinear interpolation.
- Match azimuth/elevation span shaping.
- Match gain normalization.
- Match center compensation.
- Match `DIFFUSION` field exponent semantics.
- Generate a static matrix `[input_source][speaker_output]` for the fixed source positions.
- Write `runtime/matrix.f32` and `runtime/matrix.json`.

Deliverables:

- MBAP gain generator interface.
- Static matrix writer.
- Tests for deterministic matrix generation.
- Reference comparison fixture against SpatGRIS output or SpatGRIS-exported gains.

Acceptance criteria:

- Static matrix dimensions match manifest input/output counts.
- Matrix hash is stable across repeated builds.
- Gain rows match SpatGRIS reference within absolute tolerance `1e-5`, or the package explicitly marks the matrix as `spatgris-exported` with a documented extraction method.
- Audio render comparison against a SpatGRIS reference is below `-80 dB RMS` error for the provided fixture, where a reference WAV fixture is available.

### WP3: Kernel package builder, loader, and validator

Goal: produce and consume complete kernel packages safely.

Tasks:

- Implement `pack-spatgris-mbap` command.
- Copy source documents into the package.
- Generate canonical documents.
- Generate or import static matrix.
- Generate manifest.
- Generate deterministic package ID.
- Implement loader that validates manifest schema, file existence, hashes, matrix dimensions, and patch-map consistency.
- Implement `inspect-kernel` command.
- Implement `validate-kernel` command.

Deliverables:

- Packer CLI.
- Loader library.
- Validator CLI.
- Inspector CLI.
- Example package under `examples/` or test fixtures.

Acceptance criteria:

- Package validates from a clean checkout.
- Corrupting `matrix.f32` fails validation.
- Editing `source_positions.json` without updating manifest hashes fails validation.
- A valid package can be loaded and queried for input roles, output count, and patch map.
- The package ID changes when rendering-relevant inputs change and remains stable when irrelevant metadata changes.

### WP4: VLC channel-order module and plugin integration

Goal: run the static matrix kernel inside VLC with correct input channel interpretation.

Tasks:

- Implement VLC layout detection and ordered role mapping.
- Add tests covering VLC compact layout names listed in this spec.
- Implement the VLC2SS output plugin or output-filter integration.
- Add plugin options for kernel path and output device.
- Load and validate kernel at plugin initialization.
- Compare VLC detected roles with manifest roles.
- Render PCM through static matrix.
- Route outputs according to kernel patch map.
- Fail early on unsupported output channel count.

Deliverables:

- VLC plugin source.
- VLC plugin build integration.
- Channel-order mapping tests.
- Minimal usage docs.

Acceptance criteria:

- `3F2R/LFE` input is interpreted as `L, R, rear-left, rear-right, C, LFE`.
- `3F2M/LFE` input is interpreted as `L, R, middle-left, middle-right, C, LFE`.
- `3F2M2R/LFE` input is interpreted as `L, R, middle-left, middle-right, rear-left, rear-right, C, LFE`.
- Container-order assumptions are not used anywhere in the render path.
- Kernel manifest input role mismatch causes plugin initialization failure.
- A simple stereo or 5.1 test file renders through the matrix to expected output buffers.

### WP5: End-to-end validation harness

Goal: prove that SpatGRIS generation, package creation, and VLC playback are connected and reproducible.

Tasks:

- Create a small deterministic fixture project.
- Include or document a speaker setup fixture.
- Include or document OSC commands for final source positions.
- Generate a kernel package from the fixture.
- Render an impulse or swept-sine input through the standalone renderer.
- Render the same input through VLC plugin path if test automation permits.
- Compare output files or buffers.
- Print a validation report.

Deliverables:

- End-to-end test fixture.
- Validation script.
- Validation report output.

Acceptance criteria:

- The same fixture produces the same kernel ID across machines, ignoring known environmental metadata.
- Standalone render and VLC render match exactly or within a documented float tolerance.
- Reference comparison against SpatGRIS is documented.
- The validation report lists detected VLC layout, input role order, output count, and matrix hash.

### WP6: Developer documentation

Goal: make the workflow repeatable by someone other than the original implementer.

Tasks:

- Document how to prepare the SpatGRIS project.
- Document how to capture OSC source positions.
- Document how to build a kernel package.
- Document how to inspect and validate a package.
- Document how to run VLC with the plugin.
- Document the channel-order trap prominently.
- Document limitations of the MVP.

Deliverables:

- `README.md` or `docs/spatgris-mbap-kernel.md`.
- Example commands.
- Troubleshooting notes.

Acceptance criteria:

- A developer can generate and validate the example package by following the docs.
- VLC command examples include the kernel path option.
- Docs explicitly state that 30-speaker Sonic Sphere outputs are defined by patch metadata, not by VLC named channel layouts.

## 14. Tests required

Implement at least these tests.

### Hashing tests

- Same semantic XML with different whitespace produces same hash.
- Same OSC commands with different line endings produce same hash.
- Changed source position changes kernel ID.
- Changed VLC layout changes kernel ID.
- Changed output patch map changes kernel ID.

### Package validation tests

- Missing manifest fails.
- Missing matrix fails for static runtime.
- Matrix byte length inconsistent with input/output counts fails.
- Invalid patch output count fails.
- Unknown schema version fails.
- Manifest role list mismatching matrix role list fails.

### VLC channel-order tests

- `Stereo` role list is correct.
- `3F2R/LFE` role list is correct.
- `3F2M/LFE` role list is correct.
- `3F2M2R/LFE` role list is correct.
- `Unknown-chan-mask` rejects unless explicit override is supplied.
- A test fixture using file-order `L,R,C,LFE,Ls,Rs` must prove that the plugin does not read in that order after VLC has already converted to its internal order.

### Matrix renderer tests

- Identity matrix preserves inputs when output count equals input count.
- Single-input multi-output matrix distributes gain correctly.
- Multi-input accumulation sums correctly.
- LFE is treated as an ordinary role unless the manifest encodes special behavior.
- NaN or infinite matrix values fail validation.

### SpatGRIS parity tests

- MBAP gain rows match a SpatGRIS-generated reference fixture.
- Center compensation behavior is covered by at least one fixture.
- Span shaping is covered by at least one fixture.
- Direct/non-direct speaker handling is covered by at least one fixture.

## 15. Error handling requirements

Errors must be explicit and actionable.

Required failures:

- Project is not Cube mode.
- Source positions cannot be resolved.
- Speaker setup is missing coordinates.
- VLC detected input layout differs from manifest layout.
- VLC detected input role order differs from manifest role order.
- Output backend cannot address the patch-map output count.
- Matrix dimensions do not match manifest.
- Package hash validation fails.
- Unsupported manifest schema.

Error messages should include:

- What was expected.
- What was detected.
- Which file or setting caused the failure.
- How to fix the package or VLC invocation.

## 16. Logging requirements

At VLC plugin initialization, log:

- Kernel ID.
- Algorithm name and version.
- Runtime mode.
- Matrix dimensions.
- VLC detected layout name.
- VLC detected role order.
- Manifest expected role order.
- Output count.
- Output patch map path or hash.

At render time, avoid per-block logging unless debug mode is enabled.

Add a debug option that can print the first N frames of role-indexed input and output samples for channel-order verification.

## 17. Performance requirements

The MVP static matrix renderer is simple matrix multiplication per audio frame.

For input count `I` and output count `O`, cost is `I * O` multiply-adds per frame.

For 5.1 input and 30 outputs, that is `6 * 30 = 180` multiply-adds per frame. This is acceptable for real-time playback on ordinary hardware.

Avoid dynamic allocation in the audio callback/render loop.

Preload and validate the matrix before playback.

Use contiguous memory for the matrix and output buffers.

## 18. Determinism requirements

The packer must be deterministic.

Repeated package builds from the same normalized inputs must produce:

- Same canonical JSON.
- Same matrix file.
- Same manifest hashes.
- Same kernel ID.

Archive byte identity is preferred but not required for MVP. Package semantic identity is required.

## 19. Licensing and provenance note

Before copying SpatGRIS implementation code into VLC2SS, check the license terms for the SpatGRIS and AlgoGRIS source files. If licensing is unclear or incompatible, reimplement the MBAP math from observed behavior and keep the package format independent.

The manifest and validation docs must preserve provenance by recording:

- SpatGRIS project hash.
- Speaker setup hash.
- Source-position hash.
- Algorithm source reference.
- Whether the static matrix was recomputed, exported from SpatGRIS, or generated by a linked library.

## 20. Suggested implementation sequence for Codex

Proceed in this order:

1. Add manifest, package, hashing, and matrix-renderer abstractions.
2. Add VLC channel-order mapping module and tests.
3. Add package validator and inspector.
4. Add static matrix package fixture.
5. Add standalone render test.
6. Add SpatGRIS XML/OSC canonicalization.
7. Add MBAP gain generation or SpatGRIS-exported matrix import.
8. Add VLC plugin load path.
9. Add VLC render path.
10. Add end-to-end fixture and docs.

Do not start by writing the VLC plugin before the package loader, validator, and channel-order tests exist. The main risk is not matrix multiplication. The main risks are wrong source state, wrong channel order, and silent output rerouting.

## 21. Reviewer concerns to address directly

Concern 1: The VLC plugin might accidentally use file/container channel order.

Required answer: channel mapping is centralized, tested, and compared to manifest role order during plugin initialization. `3F2R/LFE` must prove the expected `L, R, rear-left, rear-right, C, LFE` order.

Concern 2: The package might not actually represent the live SpatGRIS state.

Required answer: project XML alone is rejected. The package must include source-position OSC or an equivalent canonical source-position capture. The manifest hashes source positions separately.

Concern 3: The renderer might not match SpatGRIS Cube mode.

Required answer: Cube mode MBAP path is implemented or imported from the SpatGRIS algorithm source. Static matrix rows are validated against SpatGRIS references with defined tolerances.

## 22. Definition of done

The work is done when all of the following are true:

- A kernel package can be generated from SpatGRIS project XML, speaker setup XML, source-position OSC, VLC input layout, and Sonic Sphere output patch map.
- The package includes a manifest, source docs, canonical source-position doc, canonical speaker setup doc, static matrix, matrix metadata, and output patch map.
- The kernel ID is deterministic and changes when rendering-relevant inputs change.
- The package validator catches missing files, hash mismatches, matrix dimension mismatches, invalid floats, and layout mismatches.
- The standalone renderer can render test audio through the static matrix.
- The VLC plugin can load the package, validate input layout against VLC's internal role order, and render to the requested number of output channels.
- The VLC plugin rejects `Unknown-chan-mask` unless an explicit input mapping override is supplied.
- The VLC plugin does not force arbitrary Sonic Sphere outputs into VLC built-in channel names.
- At least one fixture validates against SpatGRIS Cube MBAP reference gains or reference audio.
- Developer documentation explains the full three-stage workflow.

## 23. External references to preserve in implementation docs

SpatGRIS local source references:

- `submodules/AlgoGRIS/sg_AbstractSpatAlgorithm.cpp`
- `submodules/AlgoGRIS/Implementations/sg_mbap.cpp`
- `submodules/AlgoGRIS/sg_MbapSpatAlgorithm.cpp`
- `submodules/AlgoGRIS/submodules/StructGRIS/Data/sg_LogicStrucs.hpp`
- `Source/sg_OscInput.cpp`

VLC references:

- VLC audio format docs: `https://videolan.videolan.me/vlc/group__audio__format.html`
- VLC `vlc_es.h`: `https://raw.githubusercontent.com/videolan/vlc/master/include/vlc_es.h`
- VLC audio output `common.c`: `https://raw.githubusercontent.com/videolan/vlc/master/src/audio_output/common.c`
