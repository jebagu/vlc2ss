#!/usr/bin/env python3
"""Verify VLC2SS equal_mono_31 headless regression artifacts."""

from __future__ import annotations

import argparse
import gzip
import json
import math
import shutil
import struct
import sys
from dataclasses import dataclass
from datetime import datetime, timezone
from pathlib import Path
from typing import Any


OUTPUT_CHANNELS = 31
FLOAT_SIZE = 4
SAMPLE_TOLERANCE = 1e-6
METER_EQUALITY_TOLERANCE = 1e-5
METER_SILENCE_TOLERANCE = 1e-6

PUBLIC_CLASSIFICATIONS = {
    "channel_map_mismatch",
    "wrong_renderer",
    "monitor_source_mismatch",
    "fake_vu_activity",
    "meter_publish_churn",
    "diagnostics_render_cost",
    "headless_playback_failure",
    "telemetry_stalled",
    "manual_visual_review_required",
}

PUBLIC_CLASSIFICATION_MAP = {
    "headless_playback_exit_failure": "headless_playback_failure",
    "provider_cleanup_failure": "headless_playback_failure",
    "rendered_output_missing": "headless_playback_failure",
    "rendered_output_size_mismatch": "headless_playback_failure",
    "wrong_backend": "headless_playback_failure",
    "rendered_output_sample_mismatch": "channel_map_mismatch",
    "wrong_channel_count": "channel_map_mismatch",
    "meter_channels_not_equal": "channel_map_mismatch",
    "wrong_renderer": "wrong_renderer",
    "input_meter_unexpected": "fake_vu_activity",
    "meter_channels_missing": "fake_vu_activity",
    "meter_channels_not_all_active": "fake_vu_activity",
    "unexpected_activity": "fake_vu_activity",
    "unexpected_silence": "fake_vu_activity",
    "no_active_provider_observed": "telemetry_stalled",
    "overrun_or_drop": "telemetry_stalled",
    "rendered_frames_stalled": "telemetry_stalled",
    "telemetry_sequence_stalled": "telemetry_stalled",
}


def public_classification(internal_classification: str) -> str:
    if internal_classification in PUBLIC_CLASSIFICATIONS:
        return internal_classification
    return PUBLIC_CLASSIFICATION_MAP.get(
        internal_classification,
        "headless_playback_failure",
    )


@dataclass(frozen=True)
class WavData:
    channels: int
    sample_rate: int
    samples: tuple[float, ...]

    @property
    def frames(self) -> int:
        return len(self.samples) // self.channels

    @property
    def seconds(self) -> float:
        return self.frames / self.sample_rate


class RegressionFailure(Exception):
    def __init__(self, classification: str, assertion: str,
                 details: dict[str, Any] | None = None) -> None:
        super().__init__(assertion)
        self.classification = classification
        self.assertion = assertion
        self.details = details or {}


def fail(classification: str, assertion: str,
         details: dict[str, Any] | None = None) -> None:
    raise RegressionFailure(classification, assertion, details)


def read_float_wav(path: Path) -> WavData:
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
    sample_count = len(pcm) // FLOAT_SIZE
    samples = struct.unpack("<" + "f" * sample_count, pcm)
    return WavData(channels=channels, sample_rate=sample_rate, samples=samples)


def as_f32(value: float) -> float:
    return struct.unpack("<f", struct.pack("<f", value))[0]


def expected_mono_samples(wav: WavData) -> list[float]:
    expected: list[float] = []
    for frame in range(wav.frames):
        start = frame * wav.channels
        expected.append(as_f32(sum(wav.samples[start:start + wav.channels]) /
                               wav.channels))
    return expected


def verify_rendered_output(wav: WavData, raw_path: Path) -> dict[str, Any]:
    if not raw_path.exists():
        fail("rendered_output_missing", "raw rendered output file is missing",
             {"raw_path": str(raw_path)})

    raw = raw_path.read_bytes()
    expected_bytes = wav.frames * OUTPUT_CHANNELS * FLOAT_SIZE
    if len(raw) != expected_bytes:
        fail(
            "rendered_output_size_mismatch",
            f"raw output has {len(raw)} bytes, expected {expected_bytes}",
            {
                "actual_bytes": len(raw),
                "expected_bytes": expected_bytes,
                "frames": wav.frames,
            },
        )

    output_samples = struct.unpack(
        "<" + "f" * (wav.frames * OUTPUT_CHANNELS), raw
    )
    expected = expected_mono_samples(wav)
    max_abs_error = 0.0
    for frame, expected_sample in enumerate(expected):
        out_start = frame * OUTPUT_CHANNELS
        for channel in range(OUTPUT_CHANNELS):
            actual = output_samples[out_start + channel]
            abs_error = abs(actual - expected_sample)
            max_abs_error = max(max_abs_error, abs_error)
            if not math.isclose(actual, expected_sample, rel_tol=0.0,
                                abs_tol=SAMPLE_TOLERANCE):
                fail(
                    "rendered_output_sample_mismatch",
                    (
                        f"frame {frame} channel {channel}: "
                        f"{actual} != {expected_sample}"
                    ),
                    {
                        "frame": frame,
                        "channel": channel,
                        "actual": actual,
                        "expected": expected_sample,
                        "abs_error": abs_error,
                    },
                )
    return {"frames": wav.frames, "max_abs_error": max_abs_error}


def compress_raw_output(raw_path: Path) -> dict[str, Any]:
    if not raw_path.exists():
        return {"raw_compressed": False, "raw_compression_error": "raw missing"}

    gz_path = raw_path.with_suffix(raw_path.suffix + ".gz")
    raw_bytes = raw_path.stat().st_size
    try:
        with raw_path.open("rb") as src, gzip.open(gz_path, "wb", compresslevel=6) as dst:
            shutil.copyfileobj(src, dst, length=1024 * 1024)
        compressed_bytes = gz_path.stat().st_size
        raw_path.unlink()
    except OSError as exc:
        return {
            "raw_compressed": False,
            "raw_compression_error": str(exc),
            "raw_uncompressed_bytes": raw_bytes,
        }

    return {
        "raw_compressed": True,
        "raw_path": str(gz_path),
        "raw_uncompressed_bytes": raw_bytes,
        "raw_compressed_bytes": compressed_bytes,
    }


def load_ndjson(path: Path) -> list[dict[str, Any]]:
    if not path.exists():
        return []
    samples: list[dict[str, Any]] = []
    with path.open("r", encoding="utf-8") as handle:
        for line_number, line in enumerate(handle, start=1):
            line = line.strip()
            if not line:
                continue
            try:
                parsed = json.loads(line)
            except json.JSONDecodeError as exc:
                fail(
                    "no_active_provider_observed",
                    f"invalid telemetry JSON on line {line_number}: {exc}",
                    {"telemetry_path": str(path), "line": line_number},
                )
            if isinstance(parsed, dict):
                samples.append(parsed)
    return samples


def fixture_expectations(kind: str, channels: int) -> dict[str, Any]:
    if kind == "mono":
        return {"active_inputs": [True], "output_silent": False}
    if kind == "stereo":
        return {"active_inputs": [True, True], "output_silent": False}
    if kind == "stereo_left_only":
        return {"active_inputs": [True, False], "output_silent": False}
    if kind == "stereo_antiphase":
        return {"active_inputs": [True, True], "output_silent": True}
    if kind == "six_weighted":
        return {"active_inputs": [True] * 6, "output_silent": False}
    return {"active_inputs": [True] * channels, "output_silent": False}


def require_counter_advances(samples: list[dict[str, Any]], key: str,
                             classification: str) -> tuple[int, int]:
    values = [int(sample.get(key, 0)) for sample in samples]
    first = values[0] if values else 0
    last = values[-1] if values else 0
    if max(values, default=0) <= min(values, default=0):
        fail(
            classification,
            f"{key} did not advance across active telemetry samples",
            {"first": first, "last": last, "sample_count": len(samples)},
        )
    return first, last


def verify_sample_identity(samples: list[dict[str, Any]], backend: str,
                           input_channels: int) -> None:
    for index, sample in enumerate(samples):
        if sample.get("status") != "active":
            fail(
                "no_active_provider_observed",
                "telemetry sample was not active",
                {"sample_index": index, "status": sample.get("status")},
            )
        if sample.get("renderer_id") != "equal_mono_31":
            fail(
                "wrong_renderer",
                "active telemetry reported the wrong renderer",
                {"sample_index": index, "renderer_id": sample.get("renderer_id")},
            )
        if sample.get("backend_name") != backend:
            fail(
                "wrong_backend",
                "active telemetry reported the wrong backend",
                {
                    "sample_index": index,
                    "backend_name": sample.get("backend_name"),
                    "expected_backend": backend,
                },
            )
        if int(sample.get("input_channel_count", 0)) != input_channels:
            fail(
                "wrong_channel_count",
                "active telemetry reported the wrong input channel count",
                {
                    "sample_index": index,
                    "input_channel_count": sample.get("input_channel_count"),
                    "expected_input_channel_count": input_channels,
                },
            )
        if int(sample.get("output_channel_count", 0)) != OUTPUT_CHANNELS:
            fail(
                "wrong_channel_count",
                "active telemetry reported the wrong output channel count",
                {
                    "sample_index": index,
                    "output_channel_count": sample.get("output_channel_count"),
                    "expected_output_channel_count": OUTPUT_CHANNELS,
                },
            )
        if int(sample.get("sequence", 0)) <= 0:
            fail("telemetry_sequence_stalled", "sequence was not positive",
                 {"sample_index": index, "sequence": sample.get("sequence")})
        if int(sample.get("rendered_frames", 0)) <= 0:
            fail(
                "rendered_frames_stalled",
                "rendered_frames was not positive",
                {"sample_index": index, "rendered_frames": sample.get("rendered_frames")},
            )
        if int(sample.get("timing_report_count", 0)) <= 0:
            fail(
                "rendered_frames_stalled",
                "timing_report_count was not positive",
                {
                    "sample_index": index,
                    "timing_report_count": sample.get("timing_report_count"),
                },
            )
        if int(sample.get("file_ring_overrun_count", 0)) != 0:
            fail(
                "overrun_or_drop",
                "file ring overrun count was nonzero",
                {
                    "sample_index": index,
                    "file_ring_overrun_count": sample.get("file_ring_overrun_count"),
                },
            )
        if int(sample.get("level_stats_drop_count", 0)) != 0:
            fail(
                "overrun_or_drop",
                "level stats drop count was nonzero",
                {
                    "sample_index": index,
                    "level_stats_drop_count": sample.get("level_stats_drop_count"),
                },
            )


def verify_heartbeat(samples: list[dict[str, Any]]) -> None:
    heartbeats = [int(sample.get("heartbeat_unix_ms", 0)) for sample in samples]
    if not heartbeats:
        return
    previous = heartbeats[0]
    for index, heartbeat in enumerate(heartbeats[1:], start=1):
        if heartbeat < previous:
            fail(
                "telemetry_sequence_stalled",
                "heartbeat_unix_ms went backwards",
                {
                    "sample_index": index,
                    "previous_heartbeat_unix_ms": previous,
                    "heartbeat_unix_ms": heartbeat,
                },
            )
        previous = heartbeat


def verify_output_meters(samples: list[dict[str, Any]],
                         output_silent: bool) -> dict[str, Any]:
    aggregate = [
        {"sample_count": 0, "peak": 0.0, "rms": 0.0}
        for _ in range(OUTPUT_CHANNELS)
    ]

    for sample_index, sample in enumerate(samples):
        levels = sample.get("output_levels")
        if not isinstance(levels, list) or len(levels) != OUTPUT_CHANNELS:
            fail(
                "meter_channels_missing",
                "output_levels did not contain 31 channels",
                {
                    "sample_index": sample_index,
                    "output_levels_length": len(levels) if isinstance(levels, list) else None,
                },
            )
        sample_counts = [int(level.get("sample_count", 0)) for level in levels]
        peaks = [float(level.get("sample_peak_linear", 0.0)) for level in levels]
        rmss = [float(level.get("rms_linear", 0.0)) for level in levels]

        if any(count > 0 for count in sample_counts):
            if not all(count > 0 for count in sample_counts):
                fail(
                    "meter_channels_not_all_active",
                    "not all output meter channels had sample_count > 0",
                    {
                        "sample_index": sample_index,
                        "sample_counts": sample_counts,
                    },
                )
            if max(peaks) - min(peaks) > METER_EQUALITY_TOLERANCE:
                fail(
                    "meter_channels_not_equal",
                    "output meter peaks were not equal across all 31 channels",
                    {
                        "sample_index": sample_index,
                        "min_peak": min(peaks),
                        "max_peak": max(peaks),
                    },
                )
            if max(rmss) - min(rmss) > METER_EQUALITY_TOLERANCE:
                fail(
                    "meter_channels_not_equal",
                    "output meter RMS values were not equal across all 31 channels",
                    {
                        "sample_index": sample_index,
                        "min_rms": min(rmss),
                        "max_rms": max(rmss),
                    },
                )

        for channel, level in enumerate(levels):
            aggregate[channel]["sample_count"] += int(level.get("sample_count", 0))
            aggregate[channel]["peak"] = max(
                aggregate[channel]["peak"],
                float(level.get("sample_peak_linear", 0.0)),
            )
            aggregate[channel]["rms"] = max(
                aggregate[channel]["rms"],
                float(level.get("rms_linear", 0.0)),
            )

    active_channels = [
        index for index, level in enumerate(aggregate)
        if level["sample_count"] > 0
    ]
    if len(active_channels) != OUTPUT_CHANNELS:
        fail(
            "meter_channels_not_all_active",
            "not all output meter channels were populated across the run",
            {"active_channels": active_channels},
        )

    max_peak = max(level["peak"] for level in aggregate)
    max_rms = max(level["rms"] for level in aggregate)
    if output_silent:
        if max_peak > METER_SILENCE_TOLERANCE or max_rms > METER_SILENCE_TOLERANCE:
            fail(
                "unexpected_activity",
                "antiphase output meters were not near silence",
                {"max_peak": max_peak, "max_rms": max_rms},
            )
    else:
        inactive = [
            index for index, level in enumerate(aggregate)
            if level["peak"] <= METER_SILENCE_TOLERANCE and
            level["rms"] <= METER_SILENCE_TOLERANCE
        ]
        if inactive:
            fail(
                "unexpected_silence",
                "non-silent output meters had silent channels",
                {"silent_channels": inactive},
            )

    return {"max_output_peak": max_peak, "max_output_rms": max_rms}


def verify_input_meters(samples: list[dict[str, Any]],
                        active_inputs: list[bool]) -> dict[str, Any]:
    channels = len(active_inputs)
    aggregate = [
        {"sample_count": 0, "peak": 0.0, "rms": 0.0}
        for _ in range(channels)
    ]
    for sample_index, sample in enumerate(samples):
        levels = sample.get("input_levels")
        if not isinstance(levels, list) or len(levels) != channels:
            fail(
                "input_meter_unexpected",
                "input_levels length did not match fixture channel count",
                {
                    "sample_index": sample_index,
                    "input_levels_length": len(levels) if isinstance(levels, list) else None,
                    "expected_channels": channels,
                },
            )
        for channel, level in enumerate(levels):
            aggregate[channel]["sample_count"] += int(level.get("sample_count", 0))
            aggregate[channel]["peak"] = max(
                aggregate[channel]["peak"],
                float(level.get("sample_peak_linear", 0.0)),
            )
            aggregate[channel]["rms"] = max(
                aggregate[channel]["rms"],
                float(level.get("rms_linear", 0.0)),
            )

    for channel, should_be_active in enumerate(active_inputs):
        level = aggregate[channel]
        if should_be_active:
            if level["sample_count"] <= 0 or (
                level["peak"] <= METER_SILENCE_TOLERANCE and
                level["rms"] <= METER_SILENCE_TOLERANCE
            ):
                fail(
                    "input_meter_unexpected",
                    "expected active input channel was silent",
                    {"channel": channel, "level": level},
                )
        else:
            if level["peak"] > METER_SILENCE_TOLERANCE or (
                level["rms"] > METER_SILENCE_TOLERANCE
            ):
                fail(
                    "input_meter_unexpected",
                    "expected silent input channel showed activity",
                    {"channel": channel, "level": level},
                )
    return {
        "max_input_peak": max((level["peak"] for level in aggregate), default=0.0),
        "max_input_rms": max((level["rms"] for level in aggregate), default=0.0),
    }


def verify_provider_cleanup(after_exit_path: Path | None,
                            after_exit_status: int | None) -> dict[str, Any]:
    if after_exit_path is None:
        fail("provider_cleanup_failure", "missing after-exit telemetry path")
    if after_exit_status is None:
        fail("provider_cleanup_failure", "missing after-exit telemetry status")
    if not after_exit_path.exists():
        fail(
            "provider_cleanup_failure",
            "after-exit telemetry file is missing",
            {"after_exit_path": str(after_exit_path)},
        )
    try:
        after_exit = json.loads(after_exit_path.read_text(encoding="utf-8"))
    except json.JSONDecodeError as exc:
        fail(
            "provider_cleanup_failure",
            f"invalid after-exit telemetry JSON: {exc}",
            {"after_exit_path": str(after_exit_path)},
        )
    status = after_exit.get("status")
    if after_exit_status == 0 or status not in ("no_provider", "stale"):
        fail(
            "provider_cleanup_failure",
            "provider did not become stale or unavailable after playback exit",
            {"after_exit_status": after_exit_status, "status": status},
        )
    return {"after_exit_status": after_exit_status, "after_exit_provider_status": status}


def active_provider(samples: list[dict[str, Any]]) -> str | None:
    for sample in samples:
        provider = sample.get("provider_id")
        if sample.get("status") == "active" and provider:
            return str(provider)
    return None


def verify_iteration(args: argparse.Namespace) -> dict[str, Any]:
    wav = read_float_wav(args.fixture)
    min_active_samples = args.min_active_samples
    if min_active_samples is None:
        min_active_samples = 60 if wav.seconds >= 59.0 else 10

    samples = load_ndjson(args.telemetry)
    active_samples = [sample for sample in samples if sample.get("status") == "active"]
    provider_id = active_provider(active_samples)

    summary: dict[str, Any] = {
        "status": "pass",
        "classification": None,
        "internal_classification": None,
        "fixture": args.fixture.name,
        "fixture_kind": args.fixture_kind,
        "backend": args.backend,
        "iteration": args.iteration,
        "provider_id": provider_id,
        "log_path": str(args.log) if args.log else None,
        "telemetry_path": str(args.telemetry),
        "raw_path": str(args.raw) if args.raw else None,
        "after_exit_path": str(args.after_exit) if args.after_exit else None,
        "first_failing_assertion": None,
        "details": {},
    }

    try:
        if args.playback_status != 0:
            fail(
                "headless_playback_exit_failure",
                f"headless playback exited with status {args.playback_status}",
                {"playback_status": args.playback_status},
            )

        if len(active_samples) < min_active_samples:
            fail(
                "no_active_provider_observed",
                (
                    f"observed {len(active_samples)} active telemetry samples, "
                    f"expected at least {min_active_samples}"
                ),
                {
                    "active_sample_count": len(active_samples),
                    "min_active_samples": min_active_samples,
                },
            )

        verify_sample_identity(active_samples, args.backend, wav.channels)
        verify_heartbeat(active_samples)
        first_sequence, last_sequence = require_counter_advances(
            active_samples, "sequence", "telemetry_sequence_stalled"
        )
        first_frames, last_frames = require_counter_advances(
            active_samples, "rendered_frames", "rendered_frames_stalled"
        )

        output_result: dict[str, Any] = {}
        if args.backend == "file":
            if args.raw is None:
                fail("rendered_output_missing", "missing --raw for file backend")
            output_result = verify_rendered_output(wav, args.raw)

        expectations = fixture_expectations(args.fixture_kind, wav.channels)
        input_result = verify_input_meters(active_samples,
                                           expectations["active_inputs"])
        meter_result = verify_output_meters(active_samples,
                                            expectations["output_silent"])
        cleanup_result = verify_provider_cleanup(args.after_exit,
                                                 args.after_exit_status)
        artifact_result: dict[str, Any] = {}
        if args.backend == "file" and args.compress_raw_on_pass and args.raw:
            artifact_result = compress_raw_output(args.raw)
            if artifact_result.get("raw_path"):
                summary["raw_path"] = artifact_result["raw_path"]

        summary["details"] = {
            "active_sample_count": len(active_samples),
            "first_sequence": first_sequence,
            "last_sequence": last_sequence,
            "first_rendered_frames": first_frames,
            "last_rendered_frames": last_frames,
            "fixture_frames": wav.frames,
            "fixture_seconds": wav.seconds,
            **output_result,
            **input_result,
            **meter_result,
            **cleanup_result,
            **artifact_result,
        }
    except RegressionFailure as exc:
        summary["status"] = "fail"
        summary["classification"] = public_classification(exc.classification)
        summary["internal_classification"] = exc.classification
        summary["first_failing_assertion"] = exc.assertion
        summary["details"] = exc.details

    if args.summary:
        args.summary.parent.mkdir(parents=True, exist_ok=True)
        args.summary.write_text(json.dumps(summary, indent=2) + "\n",
                                encoding="utf-8")

    print(json.dumps(summary, indent=2))
    return summary


def aggregate(result_dir: Path) -> int:
    summaries = sorted(result_dir.glob("iteration-*/summary.json"))
    items = [json.loads(path.read_text(encoding="utf-8")) for path in summaries]
    passed = [item for item in items if item.get("status") == "pass"]
    failed = [item for item in items if item.get("status") != "pass"]
    aggregate_summary = {
        "generated_at": datetime.now(timezone.utc).isoformat(),
        "result_dir": str(result_dir),
        "total": len(items),
        "passed": len(passed),
        "failed": len(failed),
        "failures": failed,
    }
    (result_dir / "summary.json").write_text(
        json.dumps(aggregate_summary, indent=2) + "\n",
        encoding="utf-8",
    )

    lines = [
        "# VLC2SS All-Mono Meter Regression Summary",
        "",
        f"- Result directory: `{result_dir}`",
        f"- Total iterations: {len(items)}",
        f"- Passed: {len(passed)}",
        f"- Failed: {len(failed)}",
        "",
    ]
    if failed:
        lines.append("## Failures")
        lines.append("")
        for item in failed:
            classification = item.get("classification")
            internal = item.get("internal_classification")
            if internal and internal != classification:
                classification = f"{classification} ({internal})"
            lines.append(
                "- {iteration} `{fixture}` backend `{backend}`: {classification} - {assertion}".format(
                    iteration=item.get("iteration"),
                    fixture=item.get("fixture"),
                    backend=item.get("backend"),
                    classification=classification,
                    assertion=item.get("first_failing_assertion"),
                )
            )
            lines.append(f"  - Log: `{item.get('log_path')}`")
            lines.append(f"  - Telemetry: `{item.get('telemetry_path')}`")
            if item.get("raw_path"):
                lines.append(f"  - Raw: `{item.get('raw_path')}`")
        lines.append("")
    else:
        lines.append("All iterations passed.")
        lines.append("")

    (result_dir / "summary.md").write_text("\n".join(lines), encoding="utf-8")
    if not items:
        print(f"FAIL: no iteration summaries found in {result_dir}", file=sys.stderr)
        return 1
    return 1 if failed else 0


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser()
    parser.add_argument("--aggregate", type=Path)
    parser.add_argument("--fixture", type=Path)
    parser.add_argument("--fixture-kind", default="stereo")
    parser.add_argument("--raw", type=Path)
    parser.add_argument("--telemetry", type=Path)
    parser.add_argument("--backend", choices=("file", "null"))
    parser.add_argument("--iteration", default="")
    parser.add_argument("--log", type=Path)
    parser.add_argument("--after-exit", type=Path)
    parser.add_argument("--after-exit-status", type=int)
    parser.add_argument("--playback-status", type=int, default=0)
    parser.add_argument("--min-active-samples", type=int)
    parser.add_argument("--summary", type=Path)
    parser.add_argument("--compress-raw-on-pass", action="store_true")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    if args.aggregate:
        return aggregate(args.aggregate)

    required = {
        "--fixture": args.fixture,
        "--telemetry": args.telemetry,
        "--backend": args.backend,
    }
    missing = [name for name, value in required.items() if value is None]
    if missing:
        print(f"missing required arguments: {', '.join(missing)}", file=sys.stderr)
        return 2

    summary = verify_iteration(args)
    return 0 if summary.get("status") == "pass" else 1


if __name__ == "__main__":
    raise SystemExit(main())
