#!/usr/bin/env python3
"""Create deterministic float32 WAV fixtures for VLC2SS smoke tests."""

from __future__ import annotations

import argparse
import math
import struct
from pathlib import Path


WAVE_FORMAT_IEEE_FLOAT = 0x0003
WAVE_FORMAT_EXTENSIBLE = 0xFFFE
KSDATAFORMAT_SUBTYPE_IEEE_FLOAT = bytes.fromhex(
    "03000000" "0000" "1000" "8000" "00aa00389b71"
)


def write_riff_float_wav(path: Path, channels: int, sample_rate: int,
                         channel_mask: int | None,
                         frame_writer) -> None:
    bits_per_sample = 32
    block_align = channels * bits_per_sample // 8
    frames = frame_writer.frames
    data_size = frames * block_align
    byte_rate = sample_rate * block_align
    path.parent.mkdir(parents=True, exist_ok=True)

    if channel_mask is None:
        fmt_chunk = struct.pack(
            "<HHIIHH",
            WAVE_FORMAT_IEEE_FLOAT,
            channels,
            sample_rate,
            byte_rate,
            block_align,
            bits_per_sample,
        )
    else:
        fmt_chunk = struct.pack(
            "<HHIIHHHHI16s",
            WAVE_FORMAT_EXTENSIBLE,
            channels,
            sample_rate,
            byte_rate,
            block_align,
            bits_per_sample,
            22,
            bits_per_sample,
            channel_mask,
            KSDATAFORMAT_SUBTYPE_IEEE_FLOAT,
        )

    with path.open("wb") as wav:
        wav.write(b"RIFF")
        wav.write(struct.pack("<I", 4 + 8 + len(fmt_chunk) + 8 + data_size))
        wav.write(b"WAVE")
        wav.write(b"fmt ")
        wav.write(struct.pack("<I", len(fmt_chunk)))
        wav.write(fmt_chunk)
        wav.write(b"data")
        wav.write(struct.pack("<I", data_size))
        frame_writer.write_frames(wav, sample_rate)


class MonoWriter:
    def __init__(self, frames: int):
        self.frames = frames

    def write_frames(self, wav, sample_rate: int) -> None:
        for frame in range(self.frames):
            t = frame / sample_rate
            sample = 0.25 * math.sin(2.0 * math.pi * 440.0 * t)
            wav.write(struct.pack("<f", sample))


class StereoWriter:
    def __init__(self, frames: int):
        self.frames = frames

    def write_frames(self, wav, sample_rate: int) -> None:
        for frame in range(self.frames):
            t = frame / sample_rate
            left = 0.25 * math.sin(2.0 * math.pi * 440.0 * t)
            right = 0.25 * math.sin(2.0 * math.pi * 660.0 * t)
            wav.write(struct.pack("<ff", left, right))


class StereoLeftOnlyWriter:
    def __init__(self, frames: int):
        self.frames = frames

    def write_frames(self, wav, sample_rate: int) -> None:
        for frame in range(self.frames):
            t = frame / sample_rate
            left = 0.25 * math.sin(2.0 * math.pi * 440.0 * t)
            wav.write(struct.pack("<ff", left, 0.0))


class StereoAntiphaseWriter:
    def __init__(self, frames: int):
        self.frames = frames

    def write_frames(self, wav, sample_rate: int) -> None:
        for frame in range(self.frames):
            t = frame / sample_rate
            sample = 0.25 * math.sin(2.0 * math.pi * 440.0 * t)
            wav.write(struct.pack("<ff", sample, -sample))


class SixWeightedWriter:
    def __init__(self, frames: int):
        self.frames = frames

    def write_frames(self, wav, sample_rate: int) -> None:
        freqs = (220.0, 330.0, 440.0, 55.0, 550.0, 660.0)
        gains = (0.18, 0.18, 0.16, 0.10, 0.14, 0.14)
        for frame in range(self.frames):
            t = frame / sample_rate
            samples = [
                gain * math.sin(2.0 * math.pi * freq * t)
                for freq, gain in zip(freqs, gains)
            ]
            wav.write(struct.pack("<ffffff", *samples))


class EightWeightedWriter:
    def __init__(self, frames: int):
        self.frames = frames

    def write_frames(self, wav, sample_rate: int) -> None:
        freqs = (220.0, 330.0, 440.0, 55.0, 550.0, 660.0, 770.0, 880.0)
        gains = (0.15, 0.15, 0.13, 0.08, 0.12, 0.12, 0.11, 0.11)
        for frame in range(self.frames):
            t = frame / sample_rate
            samples = [
                gain * math.sin(2.0 * math.pi * freq * t)
                for freq, gain in zip(freqs, gains)
            ]
            wav.write(struct.pack("<ffffffff", *samples))


def write_mono_wav(path: Path, seconds: float, sample_rate: int) -> None:
    frames = int(round(seconds * sample_rate))
    write_riff_float_wav(path, 1, sample_rate, None, MonoWriter(frames))


def write_stereo_wav(path: Path, seconds: float, sample_rate: int) -> None:
    frames = int(round(seconds * sample_rate))
    write_riff_float_wav(path, 2, sample_rate, None, StereoWriter(frames))


def write_stereo_left_only_wav(path: Path, seconds: float, sample_rate: int) -> None:
    frames = int(round(seconds * sample_rate))
    write_riff_float_wav(path, 2, sample_rate, None, StereoLeftOnlyWriter(frames))


def write_stereo_antiphase_wav(path: Path, seconds: float, sample_rate: int) -> None:
    frames = int(round(seconds * sample_rate))
    write_riff_float_wav(path, 2, sample_rate, None, StereoAntiphaseWriter(frames))


def write_six_weighted_wav(path: Path, seconds: float, sample_rate: int) -> None:
    frames = int(round(seconds * sample_rate))
    # Microsoft speaker mask bits: FL | FR | FC | LFE | BL | BR.
    # File sample order follows ascending mask bit order.
    write_riff_float_wav(path, 6, sample_rate, 0x3F, SixWeightedWriter(frames))


def write_five_one_middle_wav(path: Path, seconds: float, sample_rate: int) -> None:
    frames = int(round(seconds * sample_rate))
    # Microsoft speaker mask bits: FL | FR | FC | LFE | SL | SR.
    # This is the middle-surround 5.1 shape VLC reports as mask 0x1307.
    write_riff_float_wav(path, 6, sample_rate, 0x60F, SixWeightedWriter(frames))


def write_seven_one_wav(path: Path, seconds: float, sample_rate: int) -> None:
    frames = int(round(seconds * sample_rate))
    # Microsoft speaker mask bits: FL | FR | FC | LFE | BL | BR | SL | SR.
    # VLC reports this as 3F2M2R/LFE, matching the multichannel crash repro.
    write_riff_float_wav(path, 8, sample_rate, 0x63F, EightWeightedWriter(frames))


def main() -> int:
    parser = argparse.ArgumentParser(description="Create deterministic WAV fixtures.")
    parser.add_argument("output", type=Path)
    parser.add_argument(
        "--layout",
        choices=(
            "mono",
            "stereo",
            "stereo_left_only",
            "stereo_antiphase",
            "six_weighted",
            "5_1",
            "5_1_middle",
            "7_1",
        ),
        default="stereo",
    )
    parser.add_argument("--seconds", type=float, default=1.0)
    parser.add_argument("--sample-rate", type=int, default=48_000)
    args = parser.parse_args()

    if args.layout == "mono":
        write_mono_wav(args.output, args.seconds, args.sample_rate)
    elif args.layout == "stereo":
        write_stereo_wav(args.output, args.seconds, args.sample_rate)
    elif args.layout == "stereo_left_only":
        write_stereo_left_only_wav(args.output, args.seconds, args.sample_rate)
    elif args.layout == "stereo_antiphase":
        write_stereo_antiphase_wav(args.output, args.seconds, args.sample_rate)
    elif args.layout == "5_1_middle":
        write_five_one_middle_wav(args.output, args.seconds, args.sample_rate)
    elif args.layout == "7_1":
        write_seven_one_wav(args.output, args.seconds, args.sample_rate)
    else:
        write_six_weighted_wav(args.output, args.seconds, args.sample_rate)
    print(args.output)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
