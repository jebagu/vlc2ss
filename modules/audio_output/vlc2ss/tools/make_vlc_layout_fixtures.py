#!/usr/bin/env python3
"""Create and verify deterministic WAVE_EXTENSIBLE fixtures for VLC layouts."""

from __future__ import annotations

import argparse
import json
import struct
from pathlib import Path


WAVE_FORMAT_EXTENSIBLE = 0xFFFE
KSDATAFORMAT_SUBTYPE_IEEE_FLOAT = bytes.fromhex(
    "03000000" "0000" "1000" "8000" "00aa00389b71"
)
SAMPLE_RATE = 48_000
FRAMES = 9_600
OUTPUT_CHANNELS = 31

W_FL = 0x001
W_FR = 0x002
W_FC = 0x004
W_LFE = 0x008
W_BL = 0x010
W_BR = 0x020
W_BC = 0x100
W_SL = 0x200
W_SR = 0x400

ROLE_META = {
    "L": {"wave": W_FL, "token": 0.01, "output": 0},
    "R": {"wave": W_FR, "token": 0.02, "output": 1},
    "ML": {"wave": W_SL, "token": 0.03, "output": 2},
    "MR": {"wave": W_SR, "token": 0.04, "output": 3},
    "RL": {"wave": W_BL, "token": 0.05, "output": 4},
    "RR": {"wave": W_BR, "token": 0.06, "output": 5},
    "RC": {"wave": W_BC, "token": 0.07, "output": 6},
    "C": {"wave": W_FC, "token": 0.08, "output": 7},
    "LFE": {"wave": W_LFE, "token": 0.09, "output": 30},
}

VLC_WG4_ORDER = ("L", "R", "ML", "MR", "RL", "RR", "RC", "C", "LFE")

LAYOUTS = [
    ("Mono", "vlc_mono", ("C",)),
    ("Mono", "vlc_mono_left", ("L",)),
    ("Mono", "vlc_mono_right", ("R",)),
    ("Stereo", "vlc_stereo", ("L", "R")),
    ("3F", "vlc_3f", ("L", "R", "C")),
    ("2F1R", "vlc_2f1r", ("L", "R", "RC")),
    ("3F1R", "vlc_3f1r", ("L", "R", "RC", "C")),
    ("2F2R", "vlc_2f2r", ("L", "R", "RL", "RR")),
    ("2F2M", "vlc_2f2m", ("L", "R", "ML", "MR")),
    ("3F2R", "vlc_3f2r", ("L", "R", "RL", "RR", "C")),
    ("3F2M", "vlc_3f2m", ("L", "R", "ML", "MR", "C")),
    ("Mono/LFE", "vlc_mono_lfe", ("C", "LFE")),
    ("Stereo/LFE", "vlc_stereo_lfe", ("L", "R", "LFE")),
    ("3F/LFE", "vlc_3f_lfe", ("L", "R", "C", "LFE")),
    ("2F1R/LFE", "vlc_2f1r_lfe", ("L", "R", "RC", "LFE")),
    ("3F1R/LFE", "vlc_3f1r_lfe", ("L", "R", "RC", "C", "LFE")),
    ("2F2R/LFE", "vlc_2f2r_lfe", ("L", "R", "RL", "RR", "LFE")),
    ("2F2M/LFE", "vlc_2f2m_lfe", ("L", "R", "ML", "MR", "LFE")),
    ("3F2R/LFE", "vlc_3f2r_lfe", ("L", "R", "RL", "RR", "C", "LFE")),
    ("3F3R/LFE", "vlc_3f3r_lfe", ("L", "R", "RL", "RR", "RC", "C", "LFE")),
    ("3F2M/LFE", "vlc_3f2m_lfe", ("L", "R", "ML", "MR", "C", "LFE")),
    ("2F2M2R", "vlc_2f2m2r", ("L", "R", "ML", "MR", "RL", "RR")),
    ("3F2M2R", "vlc_3f2m2r", ("L", "R", "ML", "MR", "RL", "RR", "C")),
    ("3F2M2R/LFE", "vlc_3f2m2r_lfe", ("L", "R", "ML", "MR", "RL", "RR", "C", "LFE")),
    ("3F2M1R/LFE", "vlc_3f2m1r_lfe", ("L", "R", "ML", "MR", "RC", "C", "LFE")),
    ("3F2M3R/LFE", "vlc_3f2m3r_lfe", ("L", "R", "ML", "MR", "RL", "RR", "RC", "C", "LFE")),
]


def wave_order(roles: tuple[str, ...]) -> list[str]:
    return sorted(roles, key=lambda role: ROLE_META[role]["wave"])


def vlc_order(roles: tuple[str, ...]) -> list[str]:
    present = set(roles)
    return [role for role in VLC_WG4_ORDER if role in present]


def write_float_wav(path: Path, roles: tuple[str, ...]) -> None:
    channels = len(roles)
    bits_per_sample = 32
    block_align = channels * bits_per_sample // 8
    data_size = FRAMES * block_align
    byte_rate = SAMPLE_RATE * block_align
    channel_mask = 0
    for role in roles:
        channel_mask |= int(ROLE_META[role]["wave"])
    fmt_chunk = struct.pack(
        "<HHIIHHHHI16s",
        WAVE_FORMAT_EXTENSIBLE,
        channels,
        SAMPLE_RATE,
        byte_rate,
        block_align,
        bits_per_sample,
        22,
        bits_per_sample,
        channel_mask,
        KSDATAFORMAT_SUBTYPE_IEEE_FLOAT,
    )
    ordered = wave_order(roles)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("wb") as wav:
        wav.write(b"RIFF")
        wav.write(struct.pack("<I", 4 + 8 + len(fmt_chunk) + 8 + data_size))
        wav.write(b"WAVE")
        wav.write(b"fmt ")
        wav.write(struct.pack("<I", len(fmt_chunk)))
        wav.write(fmt_chunk)
        wav.write(b"data")
        wav.write(struct.pack("<I", data_size))
        packed = struct.pack(
            "<" + "f" * channels,
            *[float(ROLE_META[role]["token"]) for role in ordered],
        )
        for _ in range(FRAMES):
            wav.write(packed)


def manifest_entry(layout_name: str, renderer_id: str, roles: tuple[str, ...],
                   fixture_dir: Path) -> dict:
    expected = {
        str(ROLE_META[role]["output"]): ROLE_META[role]["token"]
        for role in vlc_order(roles)
    }
    return {
        "layout_name": layout_name,
        "renderer_id": renderer_id,
        "channel_count": len(roles),
        "fixture": str((fixture_dir / f"{renderer_id}.wav").name),
        "raw_output": f"{renderer_id}.f32",
        "expected_outputs": expected,
    }


def write_all(out_dir: Path) -> int:
    fixture_dir = out_dir / "fixtures"
    entries = []
    for layout_name, renderer_id, roles in LAYOUTS:
        write_float_wav(fixture_dir / f"{renderer_id}.wav", roles)
        entries.append(manifest_entry(layout_name, renderer_id, roles, fixture_dir))
    manifest = {
        "sample_rate": SAMPLE_RATE,
        "frames": FRAMES,
        "output_channels": OUTPUT_CHANNELS,
        "layouts": entries,
    }
    out_dir.mkdir(parents=True, exist_ok=True)
    (out_dir / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(out_dir / "manifest.json")
    return 0


def list_layouts(manifest_path: Path) -> int:
    data = json.loads(manifest_path.read_text())
    for entry in data["layouts"]:
        print("|".join([
            entry["renderer_id"],
            entry["layout_name"],
            entry["fixture"],
            entry["raw_output"],
        ]))
    return 0


def verify_one(raw_path: Path, entry: dict, frames: int) -> None:
    expected_size = frames * OUTPUT_CHANNELS * 4
    payload = raw_path.read_bytes()
    if len(payload) != expected_size:
        raise AssertionError(
            f"{entry['renderer_id']}: output size {len(payload)} != {expected_size}"
        )
    values = struct.unpack("<" + "f" * (frames * OUTPUT_CHANNELS), payload)
    expected = {int(k): float(v) for k, v in entry["expected_outputs"].items()}
    for frame in range(frames):
        base = frame * OUTPUT_CHANNELS
        for ch in range(OUTPUT_CHANNELS):
            want = expected.get(ch, 0.0)
            got = values[base + ch]
            if abs(got - want) > 0.000001:
                raise AssertionError(
                    f"{entry['renderer_id']}: frame={frame} output={ch} got={got:.9g} want={want:.9g}"
                )


def verify(manifest_path: Path, output_dir: Path) -> int:
    data = json.loads(manifest_path.read_text())
    frames = int(data["frames"])
    for entry in data["layouts"]:
        verify_one(output_dir / entry["raw_output"], entry, frames)
    print(f"PASS: verified {len(data['layouts'])} VLC layout raw outputs")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser()
    sub = parser.add_subparsers(dest="command", required=True)
    write_parser = sub.add_parser("write")
    write_parser.add_argument("out_dir", type=Path)
    list_parser = sub.add_parser("list")
    list_parser.add_argument("manifest", type=Path)
    verify_parser = sub.add_parser("verify")
    verify_parser.add_argument("manifest", type=Path)
    verify_parser.add_argument("output_dir", type=Path)
    args = parser.parse_args()

    if args.command == "write":
        return write_all(args.out_dir)
    if args.command == "list":
        return list_layouts(args.manifest)
    if args.command == "verify":
        return verify(args.manifest, args.output_dir)
    raise AssertionError(args.command)


if __name__ == "__main__":
    raise SystemExit(main())
