#!/usr/bin/env python3
"""Verify VLC2SS equal_mono_31 smoke output and telemetry."""

from __future__ import annotations

import argparse
import json
import math
import struct
from pathlib import Path


def read_float_wav(path: Path) -> tuple[int, int, list[float]]:
    data = path.read_bytes()
    if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise ValueError(f"{path} is not a RIFF/WAVE file")

    offset = 12
    fmt = None
    pcm = None
    while offset + 8 <= len(data):
        chunk_id = data[offset:offset + 4]
        size = struct.unpack_from("<I", data, offset + 4)[0]
        payload = data[offset + 8:offset + 8 + size]
        if chunk_id == b"fmt ":
            fmt = payload
        elif chunk_id == b"data":
            pcm = payload
        offset += 8 + size + (size & 1)

    if fmt is None or pcm is None:
        raise ValueError("missing fmt or data chunk")

    audio_format, channels, sample_rate = struct.unpack_from("<HHI", fmt, 0)
    bits_per_sample = struct.unpack_from("<H", fmt, 14)[0]
    if audio_format not in (0x0003, 0xFFFE) or bits_per_sample != 32:
        raise ValueError("fixture is not float32 WAV")
    sample_count = len(pcm) // 4
    samples = list(struct.unpack("<" + "f" * sample_count, pcm))
    return channels, sample_rate, samples


def as_f32(value: float) -> float:
    return struct.unpack("<f", struct.pack("<f", value))[0]


def verify_output(wav_path: Path, raw_path: Path) -> int:
    channels, _sample_rate, input_samples = read_float_wav(wav_path)
    frames = len(input_samples) // channels
    output_bytes = raw_path.read_bytes()
    expected_bytes = frames * 31 * 4
    if len(output_bytes) != expected_bytes:
        raise AssertionError(
            f"raw output is {len(output_bytes)} bytes, expected {expected_bytes}"
        )
    output_samples = struct.unpack("<" + "f" * (frames * 31), output_bytes)

    for frame in range(frames):
        start = frame * channels
        mono = as_f32(sum(input_samples[start:start + channels]) / channels)
        out_start = frame * 31
        for ch in range(31):
            actual = output_samples[out_start + ch]
            if not math.isclose(actual, mono, rel_tol=0.0, abs_tol=1e-6):
                raise AssertionError(
                    f"frame {frame} channel {ch}: {actual} != {mono}"
                )
    return frames


def verify_telemetry(path: Path) -> dict:
    telemetry = json.loads(path.read_text())
    assert telemetry["status"] == "active", telemetry
    assert telemetry["renderer_id"] == "equal_mono_31", telemetry
    assert telemetry["backend_name"] == "file", telemetry
    assert telemetry["input_channel_count"] == 2, telemetry
    assert telemetry["output_channel_count"] == 31, telemetry
    assert telemetry["sequence"] > 0, telemetry
    assert telemetry["rendered_frames"] > 0, telemetry
    assert telemetry["timing_report_count"] > 0, telemetry
    assert telemetry["file_ring_overrun_count"] == 0, telemetry
    assert telemetry["level_stats_drop_count"] == 0, telemetry
    assert len(telemetry["output_levels"]) == 31, telemetry
    assert any(
        level.get("sample_peak_linear", 0) > 0 or
        level.get("rms_linear", 0) > 0
        for level in telemetry["output_levels"]
    )
    return telemetry


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--fixture", required=True, type=Path)
    parser.add_argument("--raw", required=True, type=Path)
    parser.add_argument("--telemetry", required=True, type=Path)
    args = parser.parse_args()

    frames = verify_output(args.fixture, args.raw)
    telemetry = verify_telemetry(args.telemetry)
    print(f"PASS: verified {frames} frames")
    print(f"telemetry rendered_frames={telemetry['rendered_frames']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
