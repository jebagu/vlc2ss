# Codex Work Package: VLC `vlc2ss` Audio Output Plugin

Status: implementation-ready work package  
Date: 2026-06-07  
Based on: `vlc2ss_vlc_aout_prd.md`  
Target implementation style: in-tree VLC audio output module, with VLC2SS renderer and backend code isolated behind a narrow C interface.

Primary repos:

- VLC: https://github.com/videolan/vlc
- Orbisonic renderers: https://github.com/Sonic-Sphere/Orbisonic/tree/main/renderers

## Terminology

- `VLC2SS` names this repo's VLC audio-output software.
- `vlc2ss` is the VLC module, CLI option, schema, path, and artifact prefix.
- `Sonic Sphere` means the physical sphere, hardware, venue, or deployment target.
- `VLC2SS renderer pack` means the in-tree renderer JSON/Markdown/software assets.

Reference files Codex must read before coding:

- `include/vlc_aout.h`
- `modules/audio_output/amem.c`
- `modules/audio_output/adummy.c`
- `modules/audio_output/meson.build`
- `renderers/codegen_swift.py` from Orbisonic
- `renderers/DESIGN.md` from Orbisonic
- `renderers/sphere-fey-30.1.json` from Orbisonic
- At least one static renderer JSON, for example `renderers/5_1/5_1.renderer.json`
- The stereo renderer JSON, `renderers/stereo_2_0/stereo_2_0.renderer.json`, because stereo is marked parametric in the renderer metadata

## 1. Mission

Build a native VLC audio output plugin named `vlc2ss`.

The plugin must let stock VLC act as the player frontend for Sonic Sphere. VLC remains responsible for file opening, playlist handling, demuxing, decoding, seeking, video, subtitles, and playback controls. The `vlc2ss` plugin receives decoded PCM in VLC's audio output path, renders it through the bundled VLC2SS renderer pack definitions, and forwards 31-channel `30.1` rendered audio to a Sonic Sphere backend.

The implementation should use VLC's `amem` and `adummy` audio output modules as structural references:

- Use `amem.c` as the reference for receiving decoded sample blocks and forwarding them to an external consumer.
- Use `adummy.c` as the reference for minimal timing state and periodic timing reports.
- Use `vlc_aout.h` as the contract for `start`, `stop`, `play`, `pause`, `flush`, `drain`, volume, mute, timing, and drained reporting.

The output of this work package should be a buildable patch or branch against VLC master, plus copied Orbisonic renderer assets and tests.

## 2. Non-negotiable design decisions

1. Implement a VLC audio output module, not a VLC audio filter.
2. Do not try to make VLC's ordinary platform audio outputs understand 30.1.
3. Sonic Sphere owns the 31-channel final render target.
4. VLC-facing code should only know how to start, stop, render a PCM block, flush, drain, and query timing or latency.
5. Use interleaved `FL32` as the preferred internal PCM format.
6. Reject compressed pass-through for MVP. The plugin should receive decoded PCM.
7. Do not parse JSON, scan directories, open files, discover devices, or allocate unbounded memory inside the `Play` callback.
8. Copy the full Orbisonic `renderers` tree into this project. Do not copy only a subset.
9. The default Sonic Sphere target topology is `sphere-fey-30.1.json`.
10. Implement timing reports. Audio that renders but desynchronizes video is not an acceptable MVP.
11. Handle pause, resume, flush, drain, and stop explicitly.
12. Ambiguous channel layouts should require a manual renderer override or emit a clearly logged conservative fallback. Do not silently guess high channel-count layouts.

## 3. Expected VLC module identity

Register a VLC audio output module with:

```c
vlc_module_begin()
    set_shortname(N_("VLC2SS"))
    set_description(N_("VLC2SS audio output"))
    set_capability("audio output", 0)
    set_subcategory(SUBCAT_AUDIO_AOUT)
    set_callbacks(Open, Close)
    add_shortcut("vlc2ss")
    /* options listed below */
vlc_module_end()
```

The module must be selectable as:

```sh
vlc --aout=vlc2ss path/to/media.mkv
```

It must also support explicit renderer selection:

```sh
vlc --aout=vlc2ss --vlc2ss-renderer=7_1_4 path/to/movie.mkv
```

## 4. Proposed file layout

Implement as an in-tree VLC patch first.

Preferred layout:

```text
vlc/
  modules/audio_output/
    vlc2ss.c
    vlc2ss/
      vlc2ss_config.h
      vlc2ss_config.c
      vlc2ss_renderer.h
      vlc2ss_renderer.c
      vlc2ss_renderer_loader.h
      vlc2ss_renderer_loader.c
      vlc2ss_backend.h
      vlc2ss_backend.c
      vlc2ss_backend_file.c
      vlc2ss_backend_null.c
      vlc2ss_channelmap.h
      vlc2ss_channelmap.c
      vlc2ss_timing.h
      vlc2ss_timing.c
      vlc2ss_pcm.h
      vlc2ss_pcm.c
      vlc2ss_bass.h
      vlc2ss_bass.c
      vlc2ss_log.h
      vlc2ss_log.c
      renderers/
        README.md
        DESIGN.md
        generate.py
        codegen_swift.py
        layout_geometry.csv
        sphere-fey-30.1.json
        mono_1_0/
        stereo_2_0/
        binaural_2_0_narrow/
        quad_4_0/
        5_1/
        5_1_2/
        5_1_4/
        7_1/
        7_1_2/
        7_1_4/
        9_1_4/
        9_1_6/
        harmony_bloom_8ch/
        auro_8_0/
        auro_9_1/
        auro_10_1/
        auro_11_1_5_1_5h_t/
        auro_11_1_7_1_4h/
        auro_13_1/
```

If VLC's build rules resist nested source directories, place the C files directly in `modules/audio_output/` with `vlc2ss_` prefixes, but keep the logical separation.

Also update:

```text
modules/audio_output/meson.build
```

Add the module similarly to the existing `adummy` and `amem` entries.

## 5. VLC configuration options

Add these options to the module:

```sh
--vlc2ss-renderer=auto
--vlc2ss-renderer-root=<path>
--vlc2ss-target=<path>
--vlc2ss-output=default
--vlc2ss-latency-ms=auto
--vlc2ss-debug=false
--vlc2ss-dump-input-pcm=false
--vlc2ss-dump-rendered-pcm=false
--vlc2ss-max-block-frames=8192
--vlc2ss-stereo-angle-degrees=90
```

MVP requirements:

- `--vlc2ss-renderer` accepts `auto` or any bundled renderer ID.
- `--vlc2ss-renderer-root` defaults to the bundled renderer path when running from a build tree. It may need to be explicit in early development.
- `--vlc2ss-target` defaults to `sphere-fey-30.1.json` inside the renderer root.
- `--vlc2ss-output` supports at least `null`, `file`, and `default`.
- `--vlc2ss-latency-ms` accepts `auto` or a numeric millisecond value.
- Debug dump options must default to false.
- Dump files must only be opened at `Start`, not in `Play`.

Suggested developer commands:

```sh
vlc --aout=vlc2ss \
    --vlc2ss-renderer=auto \
    --vlc2ss-renderer-root=/absolute/path/to/renderers \
    --vlc2ss-output=file \
    --vlc2ss-dump-rendered-pcm=true \
    sample_stereo.wav
```

```sh
vlc --aout=vlc2ss \
    --vlc2ss-renderer=5_1 \
    --vlc2ss-renderer-root=/absolute/path/to/renderers \
    --vlc2ss-output=null \
    sample_5_1.wav
```

## 6. Renderer asset import task

Copy the entire current Orbisonic renderer tree from:

```text
https://github.com/Sonic-Sphere/Orbisonic/tree/main/renderers
```

Do not manually recreate files. Use `git clone` and `rsync` or equivalent.

Suggested import command:

```sh
rm -rf /tmp/Orbisonic
mkdir -p /tmp
cd /tmp
git clone https://github.com/Sonic-Sphere/Orbisonic.git
cd /path/to/vlc
mkdir -p modules/audio_output/vlc2ss/renderers
rsync -a --delete /tmp/Orbisonic/renderers/ modules/audio_output/vlc2ss/renderers/
```

After import, verify all required renderer directories exist:

```text
mono_1_0
stereo_2_0
binaural_2_0_narrow
quad_4_0
5_1
5_1_2
5_1_4
7_1
7_1_2
7_1_4
9_1_4
9_1_6
harmony_bloom_8ch
auro_8_0
auro_9_1
auro_10_1
auro_11_1_5_1_5h_t
auro_11_1_7_1_4h
auro_13_1
```

Also verify these support files exist:

```text
README.md
DESIGN.md
generate.py
codegen_swift.py
layout_geometry.csv
sphere-fey-30.1.json
```

Important current filename pattern:

Renderer specs are not named `renderer.json`. They are named:

```text
<renderer_id>/<renderer_id>.renderer.json
```

Examples:

```text
5_1/5_1.renderer.json
stereo_2_0/stereo_2_0.renderer.json
7_1_4/7_1_4.renderer.json
```

Codex must implement this exact filename pattern.

## 7. Renderer loader requirements

Create `vlc2ss_renderer_loader` with this public shape or a stricter equivalent:

```c
typedef struct vlc2ss_renderer_spec vlc2ss_renderer_spec_t;
typedef struct vlc2ss_target_topology vlc2ss_target_topology_t;

typedef struct {
    char *renderer_root;
    char *target_path;
    char *renderer_id;
    unsigned stereo_angle_degrees;
    bool debug;
} vlc2ss_renderer_load_config_t;

int vlc2ss_renderer_load_target(const char *path,
                                vlc2ss_target_topology_t **out);

int vlc2ss_renderer_load_spec(const vlc2ss_renderer_load_config_t *cfg,
                              vlc2ss_renderer_spec_t **out);

void vlc2ss_renderer_spec_destroy(vlc2ss_renderer_spec_t *spec);
void vlc2ss_target_topology_destroy(vlc2ss_target_topology_t *topology);
```

The loader must validate:

1. Renderer root exists.
2. Target topology JSON exists.
3. Target topology has `fullRangeOutputs == 30`.
4. Target topology has `lfeOutputIndex == 30`.
5. Renderer JSON exists at `<id>/<id>.renderer.json`.
6. Renderer `layout` matches the requested renderer ID.
7. Renderer `channelCount` is positive and matches the number of `channels` entries.
8. Renderer `kernel.outputCount == 31`.
9. Renderer `kernel.type == "inputMajorSparse"` for MVP.
10. Renderer `kernel.columns` has one entry per input channel.
11. Non-LFE kernel gains map only to dome outputs 0 through 29 after conversion.
12. LFE and bass management map to output index 30.
13. Any checksum fields present are logged in debug mode but are not required for MVP validation unless easy to verify.

Do not add a large new JSON dependency unless VLC already provides one in-tree. Prefer one of these approaches:

1. Use an existing VLC JSON helper if available in the checked-out tree.
2. Vendor a very small permissively licensed single-file JSON parser only if acceptable to the project.
3. Implement a tiny purpose-built parser for the fields above, with tests.

The third option is acceptable because the renderer schema is constrained and known.

## 8. Renderer indexing rule

This is important.

Orbisonic's `codegen_swift.py` states the intended generated convention:

- Dome output index `0..29` equals sphere speaker ID minus 1.
- Output index `30` is the sub.
- LFE channels carry no dome gain.
- The sub is fed by bass management.

Therefore the C renderer must implement this mapping:

```text
For non-LFE kernel gains:
    JSON gain target 1..30 means dome speaker ID.
    Convert to output index target - 1.

For LFE columns:
    Ignore dome gain entries for dome rendering.
    Route LFE to sub output index 30 through bass management / LFE path.

For bass management:
    Sum low-passed full-range channels into output index 30.
    Add discrete LFE channels to output index 30 at the declared gain.
```

Do not treat all JSON gain targets as zero-based. That will collide with the sub channel and corrupt output routing.

Add tests specifically for this off-by-one rule.

## 9. Renderer processing requirements

Create `vlc2ss_renderer` with this public shape or a stricter equivalent:

```c
typedef struct vlc2ss_renderer vlc2ss_renderer_t;

typedef struct {
    const char *renderer_id;
    const char *renderer_root;
    const char *target_topology_path;
    unsigned input_channels;
    unsigned output_channels;       /* must be 31 */
    unsigned sample_rate;
    unsigned max_block_frames;
    unsigned stereo_angle_degrees;
    double declared_latency_seconds;
    bool debug;
} vlc2ss_renderer_config_t;

int vlc2ss_renderer_create(const vlc2ss_renderer_config_t *config,
                           vlc2ss_renderer_t **out_renderer);

int vlc2ss_renderer_process_f32_interleaved(vlc2ss_renderer_t *renderer,
                                            const float *input,
                                            unsigned frames,
                                            float *output_30_1);

void vlc2ss_renderer_reset(vlc2ss_renderer_t *renderer);
void vlc2ss_renderer_destroy(vlc2ss_renderer_t *renderer);
```

Implementation details:

- Output buffer is interleaved 31-channel float.
- Clear output buffer for each processed block or chunk.
- Apply the sparse input-major dome kernel for full-range source channels.
- Route LFE to output index 30.
- Implement sub feed from `bassManagement.subFeed`.
- For layouts without discrete LFE, generate the derived mono bass downmix described by the renderer JSON.
- Implement the declared low-pass for bass feed. A simple stable 12 dB/oct low-pass using two cascaded one-pole filters is acceptable for MVP if documented and tested for stability.
- Preserve filter state across `Play` calls.
- Reset filter state on `Start` and `Flush`.
- Do not clip the rendered float output by default. Add debug peak metering at stream start or low rate if useful, but not per-block spam.

## 10. Backend API requirements

Create `vlc2ss_backend` with this public shape or a stricter equivalent:

```c
typedef struct vlc2ss_backend vlc2ss_backend_t;

typedef struct {
    const char *backend_name;        /* default, null, file */
    const char *file_path;           /* only for file backend */
    unsigned sample_rate;
    unsigned channels;              /* 31 */
    unsigned max_block_frames;
    double configured_latency_seconds;
    bool debug;
} vlc2ss_backend_config_t;

int vlc2ss_backend_create(const vlc2ss_backend_config_t *config,
                          vlc2ss_backend_t **out_backend);

int vlc2ss_backend_write_f32_interleaved(vlc2ss_backend_t *backend,
                                         const float *output_30_1,
                                         unsigned frames,
                                         vlc_tick_t target_vlc_tick);

int vlc2ss_backend_flush(vlc2ss_backend_t *backend);
int vlc2ss_backend_pause(vlc2ss_backend_t *backend, bool paused, vlc_tick_t date);
int vlc2ss_backend_drain(vlc2ss_backend_t *backend);
int vlc2ss_backend_get_latency(vlc2ss_backend_t *backend,
                               double *out_seconds);
void vlc2ss_backend_destroy(vlc2ss_backend_t *backend);
```

MVP backends:

1. `null`: validates flow, drops rendered audio, returns configured latency or zero. Required.
2. `file`: writes raw interleaved `FL32` 31-channel rendered PCM to disk. Required for debugging and tests.
3. `default`: resolves to the configured production CoreAudio route in a site profile. If unavailable, fail clearly with an error that says to use `--vlc2ss-output=null` or `--vlc2ss-output=file` for development.

Do not silently fall back from `default` to `null`.

The backend interface exists so the macOS production CoreAudio route can be added without changing VLC callback logic. Dante Virtual Soundcard, Loopback, BlackHole, aggregate devices, and physical multichannel interfaces are selectable CoreAudio devices, not separate backend families for v1.

## 11. Main VLC plugin state

In `vlc2ss.c`, create a private state struct similar to:

```c
typedef struct {
    vlc2ss_config_t config;
    vlc2ss_renderer_t *renderer;
    vlc2ss_backend_t *backend;

    audio_sample_format_t input_fmt;
    unsigned input_channels;
    unsigned sample_rate;
    unsigned bytes_per_sample;
    unsigned max_block_frames;

    float *input_f32;       /* scratch, if conversion is needed */
    float *mapped_f32;      /* scratch after channel reorder */
    float *output_f32_30_1; /* max_block_frames * 31 */

    vlc2ss_channelmap_t channelmap;
    vlc2ss_timing_t timing;

    vlc_mutex_t lock;
    bool started;
    bool paused;
    bool draining;
    bool debug;
} aout_sys_t;
```

Avoid holding the mutex during expensive rendering or backend writes if possible. Protect state transitions, not every sample operation. If a lock is required around backend calls, keep the critical section bounded.

## 12. VLC callback implementation

Implement at least these callbacks:

```c
static int Open(vlc_object_t *obj);
static void Close(vlc_object_t *obj);
static int Start(audio_output_t *aout, audio_sample_format_t *restrict fmt);
static void Stop(audio_output_t *aout);
static void Play(audio_output_t *aout, block_t *block, vlc_tick_t date);
static void Pause(audio_output_t *aout, bool paused, vlc_tick_t date);
static void Flush(audio_output_t *aout);
static void Drain(audio_output_t *aout);
static int VolumeSet(audio_output_t *aout, float vol);
static int MuteSet(audio_output_t *aout, bool mute);
```

### Open

- Allocate `aout_sys_t`.
- Read VLC module options.
- Initialize defaults.
- Set callback pointers.
- Initialize locks.
- Do not load renderers yet if paths depend on runtime or stream format. Renderer loading can happen in `Start`.

### Close

- Free module state.
- Destroy locks.
- Do not assume `Stop` has run, but write defensively.

### Start

- Reject `aout_FormatNbChannels(fmt) == 0`.
- Reject compressed pass-through for MVP.
- Prefer setting `fmt->i_format = VLC_CODEC_FL32`.
- Preserve `fmt->i_rate` unless unsupported.
- Set `fmt->channel_type = AUDIO_CHANNEL_TYPE_BITMAP` when applicable.
- Capture `fmt->i_physical_channels`, `fmt->i_chan_mode`, `fmt->channel_type`, input channel count, and rate.
- Select renderer using auto or explicit mode.
- Load and validate renderer spec.
- Verify renderer input channel count equals decoded input channels unless a documented compatibility mode is implemented.
- Create renderer runtime.
- Create backend.
- Allocate bounded scratch buffers sized for `--vlc2ss-max-block-frames`.
- Initialize channel map.
- Initialize timing state.
- Log a concise startup block.
- Return `VLC_SUCCESS` or fail clearly.

### Play

For each incoming `block_t *block`:

1. Determine frame count from `block->i_nb_samples` where available. Fall back to computing from byte count only if necessary.
2. Process the block in chunks no larger than `max_block_frames`.
3. Convert input samples to interleaved `float` if `fmt->i_format` is not already `VLC_CODEC_FL32`.
4. Reorder channels into the renderer's canonical order.
5. Render to interleaved 31-channel float.
6. Pass rendered chunks to `vlc2ss_backend_write_f32_interleaved` with the intended VLC system render time for that chunk.
7. Update timing state and call timing report when due.
8. Release the VLC block exactly once.

The `Play` callback must not leak blocks. On render or backend failure, log once and release the block.

Pseudo-code:

```c
static void Play(audio_output_t *aout, block_t *block, vlc_tick_t date)
{
    aout_sys_t *sys = aout->sys;
    if (unlikely(block == NULL))
        return;

    vlc2ss_timing_on_first_play(&sys->timing, block->i_pts, date);

    unsigned frames_total = block->i_nb_samples;
    unsigned offset = 0;

    while (offset < frames_total) {
        unsigned frames = __MIN(sys->max_block_frames, frames_total - offset);
        vlc_tick_t chunk_date = date + vlc_tick_from_samples(offset, sys->sample_rate);

        const void *src = block->p_buffer + offset * input_frame_bytes;

        convert_or_alias_to_f32(sys, src, frames);
        apply_channel_map(sys, frames);
        vlc2ss_renderer_process_f32_interleaved(sys->renderer,
                                                mapped_input,
                                                frames,
                                                sys->output_f32_30_1);
        vlc2ss_backend_write_f32_interleaved(sys->backend,
                                             sys->output_f32_30_1,
                                             frames,
                                             chunk_date);
        vlc2ss_timing_after_write(aout, &sys->timing, chunk_date,
                                  block->i_pts,
                                  offset,
                                  frames,
                                  sys->sample_rate,
                                  sys->backend);
        offset += frames;
    }

    block_Release(block);
}
```

Use actual VLC helper names for sample-to-tick conversion. If no helper exists, use integer arithmetic that avoids overflow:

```c
vlc_tick_t delta = VLC_TICK_FROM_SEC(1) * (vlc_tick_t)sample_offset / sample_rate;
```

### Pause

- Forward pause or resume to backend.
- On pause, stop timing reports.
- On resume, adjust `first_play_date` by the pause duration, following the pattern in `adummy.c`.

### Flush

- Flush backend immediately.
- Reset renderer state, especially bass low-pass filter state.
- Reset timing state.
- Clear `draining`.
- No stale pre-seek audio may remain queued.

### Drain

- Let already queued audio finish.
- Call `aout_DrainedReport(aout)` when drained.
- If backend drain may block for a long time, perform drain on a worker thread and report completion from that thread.
- If backend drain is known to be short and bounded for `null` or `file`, synchronous drain is acceptable.

### Stop

- Flush or stop backend.
- Destroy renderer and backend.
- Free scratch buffers.
- Reset state.
- Return audio output to stopped state.

### Volume and mute

For MVP, prefer VLC software gain:

```c
static int VolumeSet(audio_output_t *aout, float vol)
{
    return aout_GainRequest(aout, vol);
}

static int MuteSet(audio_output_t *aout, bool mute)
{
    return aout_GainRequest(aout, mute ? 0.f : 1.f);
}
```

If storing volume state is needed, follow the `amem.c` soft volume pattern. Do not apply volume twice.

## 13. Renderer selection

Implement explicit and automatic selection.

### Explicit selection

If `--vlc2ss-renderer` is not `auto`:

1. Load the specified renderer.
2. Compare renderer `channelCount` to decoded input channel count.
3. If mismatch, fail `Start` with a clear error.

Example error:

```text
VLC2SS: renderer 7_1_4 expects 12 input channels, but VLC decoded 8 channels. Use a matching renderer or --vlc2ss-renderer=auto.
```

### Automatic selection

Minimum automatic rules:

```text
1 channel  -> mono_1_0
2 channels -> stereo_2_0 unless binaural mode is explicitly requested
4 channels -> quad_4_0
6 channels with 5.1 mask -> 5_1
8 channels with 7.1 mask -> 7_1
```

Ambiguous examples:

- 8 channels could be `7_1`, `5_1_2`, `auro_8_0`, or `harmony_bloom_8ch`.
- 10 channels could be `5_1_4`, `7_1_2`, or `auro_9_1`.
- 12 channels could be `7_1_4`, `auro_11_1_5_1_5h_t`, or `auro_11_1_7_1_4h`.
- 14 channels could be `9_1_4` or `auro_13_1`.

When channel count alone is ambiguous and VLC does not expose a usable physical channel mask, fail with a clear instruction to use `--vlc2ss-renderer=<id>`.

## 14. Channel mapping

Create `vlc2ss_channelmap` that maps VLC input order to renderer canonical order.

Requirements:

- Do not assume VLC's channel order equals renderer JSON order.
- Use VLC helpers such as `aout_CheckChannelReorder` and channel reorder helpers where appropriate.
- Parse renderer channel roles from JSON, for example `frontLeft`, `frontRight`, `center`, `lfe`, `sideLeft`, `sideRight`, `rearLeft`, `rearRight`, height roles, and custom discrete roles.
- For standard layouts, build role-based maps.
- For custom layouts like `harmony_bloom_8ch`, use renderer order as declared unless a richer metadata mapping is available.
- Log the mapping once at stream start in debug mode.

Minimum canonical renderer orders come from each renderer JSON's `channels` array. Do not hard-code orders where JSON can provide them.

For 5.1, the current JSON order is:

```text
L, R, C, LFE, Ls, Rs
```

Use this as a test fixture, not as a global assumption.

## 15. Timing implementation

Create `vlc2ss_timing` to isolate all A/V sync state.

Suggested struct:

```c
typedef struct {
    vlc_tick_t first_pts;
    vlc_tick_t first_play_date;
    vlc_tick_t last_timing_report_date;
    vlc_tick_t paused_date;
    vlc_tick_t backend_latency_ticks;
    uint64_t frames_accepted_since_flush;
    bool has_first_play;
    bool paused;
    bool drained;
} vlc2ss_timing_t;
```

Required behavior:

- On first `Play` after `Start` or `Flush`, set first PTS and first intended play date.
- Use VLC's `date` argument as the intended system render time for the first sample in the block.
- Incorporate backend latency into timing reports.
- Report the first timing point as soon as possible after playback begins.
- Report periodically after stabilization, about once per second.
- Do not call `aout_TimingReport` after `Flush`, `Stop`, `Drain`, or while paused.
- After `Flush`, timing starts over on the next `Play`.
- On `Drain`, call `aout_DrainedReport` when backend drain completes.

Fallback timing model:

- If backend exposes an accurate playback clock, use it.
- If backend only exposes fixed latency, report an `adummy`-style estimate adjusted by that latency.
- If backend is `null` or `file`, use `adummy`-style timing so VLC video sync can still be exercised.

Suggested fallback report formula:

```c
vlc_tick_t now = vlc_tick_now();
vlc_tick_t audio_pts = now - timing->first_play_date + timing->first_pts;
aout_TimingReport(aout, now + timing->backend_latency_ticks, audio_pts);
```

Codex may improve this formula if the backend provides a better clock, but must keep the timing code isolated and tested.

Acceptance target:

- Continuous playback for 30 minutes should stay within plus or minus 20 ms A/V drift on the reference backend.
- Pause/resume should not produce permanent visible sync error.
- Seeking should not leave stale audio.

## 16. PCM conversion

Create `vlc2ss_pcm` for format conversion.

MVP accepted input formats:

- `VLC_CODEC_FL32`
- `VLC_CODEC_S16N`
- `VLC_CODEC_S32N`

Preferred negotiation asks VLC for `VLC_CODEC_FL32`, but conversion should exist for robustness.

Reject or fail clearly for unsupported formats.

Do not use lossy conversions. Use normalized float:

```text
S16N -> sample / 32768.0f
S32N -> sample / 2147483648.0f
FL32 -> direct alias or copy as needed
```

## 17. Bass management

Renderer JSON includes `bassManagement`. Implement the MVP path:

- Output index 30 is the sub output.
- For every source channel listed in `fullRangeBassDownmix`, low-pass that channel and sum into output index 30.
- For every source channel listed in `lfe`, add it to output index 30 at declared `gainLinear` if present, or derive from `gainDb`.
- Respect `derivedLFE` as metadata only. The actual behavior comes from `fullRangeBassDownmix` and `lfe` arrays.
- Use `subFeedLowPass.freqHz` and `slopeDbPerOct` where practical. For MVP, implement two cascaded one-pole filters for 12 dB/oct. If the JSON ever asks for another slope, log that MVP only implements 12 dB/oct and fail unless a fallback is explicit.
- Dome speakers are not high-passed by the plugin.

Reset low-pass states on `Start` and `Flush`.

## 18. Diagnostics

At stream start, log one concise block:

```text
VLC2SS audio output started
input_format=FL32 input_rate=48000 input_channels=6 vlc_layout=5.1
renderer=5_1 target=sphere-fey-30.1 output_channels=31
backend=default declared_latency_ms=23.2
```

On errors, logs must identify:

- Missing renderer root.
- Missing target topology.
- Missing renderer JSON.
- Renderer/input channel mismatch.
- Unsupported sample format.
- Unsupported or ambiguous channel layout.
- physical Sonic Sphere backend unavailable.
- Latency query failure.
- Render failure.
- Backend write failure.

Do not log per audio block unless `--vlc2ss-debug=true`.

## 19. Build integration

Update `modules/audio_output/meson.build`.

Add a module entry similar to:

```meson
vlc_modules += {
  'name' : 'vlc2ss',
  'sources' : files(
    'vlc2ss.c',
    'vlc2ss/vlc2ss_config.c',
    'vlc2ss/vlc2ss_renderer.c',
    'vlc2ss/vlc2ss_renderer_loader.c',
    'vlc2ss/vlc2ss_backend.c',
    'vlc2ss/vlc2ss_backend_file.c',
    'vlc2ss/vlc2ss_backend_null.c',
    'vlc2ss/vlc2ss_channelmap.c',
    'vlc2ss/vlc2ss_timing.c',
    'vlc2ss/vlc2ss_pcm.c',
    'vlc2ss/vlc2ss_bass.c',
    'vlc2ss/vlc2ss_log.c',
  ),
  'dependencies' : [m_lib],
}
```

Adjust to match actual VLC Meson conventions in the checked-out tree.

If a JSON parser dependency is introduced, make it explicit in Meson and document why.

## 20. Tests

Add tests that can run without real Sonic Sphere hardware.

### Renderer loader tests

Test cases:

- Full renderer tree is discoverable.
- Every expected renderer ID has `<id>/<id>.renderer.json`.
- `sphere-fey-30.1.json` parses and exposes 30 full-range outputs plus sub index 30.
- Every renderer JSON parses.
- Every renderer `channelCount` matches `channels` length.
- Every renderer `kernel.outputCount == 31`.
- Every renderer `kernel.columns` length equals `channelCount`.
- Non-LFE gains convert from speaker ID to output index without touching index 30.
- LFE routes to output index 30.
- Invalid renderer ID fails clearly.
- Renderer/input mismatch fails clearly.

### Renderer DSP tests

Create small synthetic buffers in memory:

- Mono impulse through `mono_1_0` produces 31-channel output with dome activity and sub bass path.
- Stereo left impulse through `stereo_2_0` produces left-side/front dome activity and sub bass path.
- 5.1 LFE impulse through `5_1` produces sub output activity at index 30 and no dome activity from the LFE column.
- 5.1 full-range impulse produces dome activity and derived/managed sub feed.
- Output buffer length is `frames * 31`.
- No NaN or Inf values.

### VLC lifecycle tests

At minimum, add a developer test plan in `modules/audio_output/vlc2ss/README.md` if automated VLC integration tests are hard.

Manual commands must cover:

```sh
vlc --aout=vlc2ss --vlc2ss-output=null sample_stereo.wav
vlc --aout=vlc2ss --vlc2ss-output=file --vlc2ss-renderer=stereo_2_0 sample_stereo.wav
vlc --aout=vlc2ss --vlc2ss-output=null --vlc2ss-renderer=5_1 sample_5_1.wav
vlc --aout=vlc2ss --vlc2ss-output=null --vlc2ss-renderer=7_1 sample_5_1.wav
```

The last command must fail clearly because renderer input channel count does not match the stream.

### Timing tests

Manual test plan:

1. Start video playback using `--vlc2ss-output=null`.
2. Confirm VLC does not stall due to missing timing reports.
3. Start video playback using `--vlc2ss-output=file`.
4. Pause and resume several times.
5. Seek forward and backward.
6. Confirm no stale pre-seek audio appears in the output file after a flush boundary if dump markers are implemented.
7. On the production CoreAudio route, run a 30-minute A/V sync test.

## 21. Developer README

Create:

```text
modules/audio_output/vlc2ss/README.md
```

Include:

- What the plugin does.
- Why this is an audio output plugin, not an audio filter.
- How to import or refresh Orbisonic renderers.
- Build commands for VLC.
- Run commands for `null`, `file`, and `default` backends.
- Renderer selection examples.
- Notes on 30.1 output ordering: outputs 0..29 are dome speakers 1..30, output 30 is sub.
- Debugging tips for timing and layout mismatch.
- Known limitations: no object-audio metadata, limited auto-detection for ambiguous height layouts, no production CoreAudio route until the site backend is implemented and validated.

## 22. Implementation phases for Codex

### Phase 1: skeleton module

- Add `vlc2ss.c`.
- Register the VLC module.
- Add module options.
- Implement `Open`, `Close`, `Start`, `Stop`, `Play`, `Pause`, `Flush`, `Drain` with no-op backend.
- Build VLC successfully.
- Confirm `vlc --aout=vlc2ss` selects the module.

### Phase 2: renderer asset import

- Copy the full Orbisonic `renderers` tree.
- Add a script or README command to refresh it.
- Add renderer tree validation logic.
- Add tests or a standalone validation binary if feasible.

### Phase 3: renderer loader

- Parse target topology.
- Parse renderer specs.
- Validate dimensions.
- Implement off-by-one output mapping correctly.
- Load all 19 renderers.

### Phase 4: rendering runtime

- Implement sparse matrix rendering into 31-channel interleaved float.
- Implement bass management.
- Implement stereo angle option. For MVP, if the current stereo JSON is static at 90 degrees and runtime parametric generation is not implemented, accept only 90 degrees and fail other angles clearly. Prefer implementing parametric regeneration if practical by porting the Orbisonic geometry algorithm.

### Phase 5: channel mapping and selection

- Implement explicit renderer mode.
- Implement conservative auto mode.
- Add role-based channel mapping for standard layouts.
- Fail ambiguous layouts clearly.

### Phase 6: backend interface

- Implement `null` backend.
- Implement `file` backend.
- Implement `default` backend stub that fails clearly if no real Sonic Sphere SDK is linked.
- Keep backend code isolated.

### Phase 7: timing

- Implement timing state module.
- Use `adummy.c` as fallback timing reference.
- Query backend latency.
- Report timing as required.
- Call drained report on drain completion.

### Phase 8: tests and docs

- Add renderer validation tests.
- Add DSP tests.
- Add manual VLC test plan.
- Add README.
- Clean up diagnostics and failure messages.

## 23. Acceptance criteria

This work package is complete when:

1. VLC builds with a `vlc2ss` audio output module.
2. VLC launches with `--aout=vlc2ss`.
3. The plugin receives decoded PCM in `Play`.
4. The plugin processes PCM through a VLC2SS renderer runtime.
5. Rendered output is 31-channel interleaved float.
6. The full Orbisonic `renderers` tree is present in the project.
7. All 19 renderer directories listed above are present.
8. `sphere-fey-30.1.json` is present and used as the default target topology.
9. Static renderer JSON files are loaded using the `<id>/<id>.renderer.json` path convention.
10. Stereo content selects `stereo_2_0` by default.
11. 5.1 content selects `5_1` when VLC exposes a 5.1 layout.
12. Manual renderer override works for a matching channel count.
13. Renderer/channel mismatch fails clearly at stream start.
14. Pause, resume, flush, drain, and stop are implemented.
15. Seeking flushes queued VLC2SS audio and renderer state.
16. Timing reports are implemented and do not occur while paused, flushed, stopped, or drained.
17. `null` and `file` backends work without Sonic Sphere hardware.
18. `default` backend fails clearly if real Sonic Sphere output hooks are unavailable.
19. `Play` performs no JSON parsing, directory scanning, file opening, network discovery, or unbounded allocation.
20. Logs identify selected renderer, input layout, sample rate, target topology, output channel count, and backend latency.
21. Tests cover renderer loading, output indexing, LFE/sub routing, basic DSP, and mismatch failures.

## 24. Suggested commit breakdown

1. `aout: add vlc2ss module skeleton`
2. `aout: add vlc2ss configuration and diagnostics`
3. `aout: import Orbisonic renderer assets`
4. `aout: add vlc2ss renderer loader and validation`
5. `aout: implement vlc2ss sparse renderer runtime`
6. `aout: implement vlc2ss bass management`
7. `aout: add vlc2ss null and file backends`
8. `aout: add vlc2ss channel mapping and renderer selection`
9. `aout: add vlc2ss timing reports and drain handling`
10. `aout: add vlc2ss tests and developer README`

## 25. Guardrails for Codex

- Do not invent renderer IDs. Use the imported renderer tree.
- Do not invent a different 30.1 ordering. Use outputs 0..29 for dome speakers 1..30 and output 30 for sub.
- Do not assume `renderer.json`; use `<id>.renderer.json`.
- Do not bypass VLC's block release rules.
- Do not log inside `Play` unless debug is enabled and rate-limited.
- Do not silently downmix to stereo.
- Do not silently drop audio if renderer loading fails.
- Do not silently use `null` backend when `default` was requested.
- Do not modify VLC core channel layout definitions for 30.1.
- Do not create an audio filter instead of an audio output module.
- Do not make the real-time path depend on filesystem or JSON state.

## 26. Source facts used

These upstream facts should be treated as grounding for this work package:

- VLC's audio output object renders decoded or pass-through audio samples and exposes `start`, `stop`, `play`, `pause`, `flush`, `drain`, volume, mute, device, and timing event hooks: https://raw.githubusercontent.com/videolan/vlc/master/include/vlc_aout.h
- `amem.c` is a virtual LibVLC audio output plugin that receives decoded samples in `Play`, forwards them through callbacks, and releases the VLC block: https://raw.githubusercontent.com/videolan/vlc/master/modules/audio_output/amem.c
- `adummy.c` is a minimal audio output module that negotiates linear audio, tracks first PTS/play date, handles pause/flush, and reports timing periodically: https://raw.githubusercontent.com/videolan/vlc/master/modules/audio_output/adummy.c
- VLC's audio output Meson file registers `adummy`, `afile`, `amem`, and platform outputs from `modules/audio_output/meson.build`: https://raw.githubusercontent.com/videolan/vlc/master/modules/audio_output/meson.build
- Orbisonic's renderer directory currently includes 19 renderer directories plus `README.md`, `DESIGN.md`, `generate.py`, `codegen_swift.py`, `layout_geometry.csv`, and `sphere-fey-30.1.json`: https://github.com/Sonic-Sphere/Orbisonic/tree/main/renderers
- Orbisonic's `sphere-fey-30.1.json` declares 30 full-range outputs and sub/LFE output index 30: https://raw.githubusercontent.com/Sonic-Sphere/Orbisonic/main/renderers/sphere-fey-30.1.json
- Orbisonic's `codegen_swift.py` documents the generated output convention: dome output index 0..29 equals speaker ID minus 1, and output 30 is the sub: https://raw.githubusercontent.com/Sonic-Sphere/Orbisonic/main/renderers/codegen_swift.py
