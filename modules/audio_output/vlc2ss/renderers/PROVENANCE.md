# VLC2SS Renderer Pack Provenance

Last verified: 2026-06-11

## Source

- Upstream repository: `https://github.com/Sonic-Sphere/Orbisonic`
- Upstream path: `renderers/`
- Upstream branch checked: `main`
- Upstream commit pinned for this renderer pack:
  `84ce5c9e1f75dddb42110ffd0261826212d3e797`

The renderer pack is temporarily sourced from Orbisonic until VLC2SS-native
renderer assets exist. Do not refresh from `main` without first resolving and
recording the exact upstream commit.

## Local Contents

Renderer directories currently vendored in VLC2SS:

```text
5_1
5_1_2
5_1_4
7_1
7_1_2
7_1_4
9_1_4
9_1_6
auro_10_1
auro_11_1_5_1_5h_t
auro_11_1_7_1_4h
auro_13_1
auro_8_0
auro_9_1
binaural_2_0_narrow
harmony_bloom_8ch
mono_1_0
quad_4_0
stereo_2_0
```

Shared files:

```text
DESIGN.md
README.md
codegen_swift.py
generate.py
layout_geometry.csv
sphere-fey-30.1.json
```

## Comparison Against Upstream

Compared local path:

```text
modules/audio_output/vlc2ss/renderers
```

against upstream checkout:

```text
/private/tmp/Orbisonic/renderers
```

at commit:

```text
84ce5c9e1f75dddb42110ffd0261826212d3e797
```

Results:

- Renderer directory IDs match upstream exactly.
- `sphere-fey-30.1.json` matches upstream exactly.
- `codegen_swift.py` matches upstream exactly.
- All `*.renderer.json` files match upstream by aggregate SHA-256:
  `8329506c258c36c7e84b33756001425174031ca4b61212887d483a1fe057c2d4`.
- All JSON/XML renderer assets match upstream by aggregate SHA-256:
  `8160b5a46e021294d0ed54d14afdbf8a42d3338415d3fbef4a03024e1e6471cd`.

Intentional local differences:

- `generate.py` changes generated headings from `Sonic Sphere Renderer Specs`
  / `Sonic Sphere renderer spec` to `VLC2SS Renderer Pack Specs` /
  `VLC2SS renderer pack spec`.
- Generated Markdown files carry those VLC2SS heading changes.

No local machine-readable renderer kernel, topology, speaker-setup XML, or
target-topology difference was found in this verification pass.

## Refresh Rules

1. Resolve upstream `main` to a commit hash before copying files.
2. Compare renderer directory IDs before and after refresh.
3. Preserve or consciously reapply the VLC2SS heading change if Markdown is
   regenerated.
4. Re-run the renderer-loader validation test before relying on the refreshed
   renderer pack.
5. Do not treat renderer-pack validation as Sonic Sphere hardware, Dante, or
   CoreAudio physical-output proof.
