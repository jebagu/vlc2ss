#!/usr/bin/env python3
"""VLC2SS static kernel package helper.

This is intentionally dependency-free and limited to the MVP static-matrix
package shape used by the VLC module. It does not compute MBAP gains.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
import shutil
import struct
import sys
from pathlib import Path


VLC_LAYOUT_ROLES = {
    "Mono": ["C"],
    "Stereo": ["L", "R"],
    "3F/LFE": ["L", "R", "C", "LFE"],
    "3F2R/LFE": ["L", "R", "rear-left", "rear-right", "C", "LFE"],
    "3F2M/LFE": ["L", "R", "middle-left", "middle-right", "C", "LFE"],
    "3F2M2R/LFE": [
        "L",
        "R",
        "middle-left",
        "middle-right",
        "rear-left",
        "rear-right",
        "C",
        "LFE",
    ],
}


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha256_file(path: Path, *, text_lf: bool = False) -> str:
    data = path.read_bytes()
    if text_lf:
        data = data.replace(b"\r\n", b"\n").replace(b"\r", b"\n")
    return sha256_bytes(data)


def prefixed(hash_hex: str) -> str:
    return f"sha256:{hash_hex}"


def read_manifest(path: Path) -> dict:
    manifest = {}
    section = None
    pending_list = None
    for raw_line in path.read_text(encoding="utf-8").splitlines():
        if not raw_line.strip() or raw_line.lstrip().startswith("#"):
            continue
        indent = len(raw_line) - len(raw_line.lstrip(" "))
        line = raw_line.strip()
        if pending_list and indent >= 4 and line.startswith("- "):
            manifest[section][pending_list].append(line[2:].strip().strip("\"'"))
            continue
        pending_list = None
        if ":" not in line:
            continue
        key, value = line.split(":", 1)
        key = key.strip()
        value = value.strip().strip("\"'")
        if indent == 0 and not value:
            section = key
            manifest.setdefault(section, {})
            continue
        if indent == 0:
            manifest[key] = value
            continue
        if section is None:
            continue
        if not value:
            manifest[section][key] = []
            pending_list = key
        else:
            manifest[section][key] = value
    return manifest


def require_file(package: Path, rel: str) -> Path:
    path = package / rel
    if not path.is_file():
        raise ValueError(f"missing package file: {rel}")
    return path


def check_hash(package: Path, rel: str, expected: str, *, text_lf: bool = False) -> None:
    path = require_file(package, rel)
    actual = sha256_file(path, text_lf=text_lf)
    expected_hex = expected[7:] if expected.startswith("sha256:") else expected
    if actual != expected_hex:
        raise ValueError(
            f"hash mismatch for {rel}: expected sha256:{expected_hex} detected sha256:{actual}"
        )


def validate_patch_map(path: Path, output_count: int) -> None:
    patch = json.loads(path.read_text(encoding="utf-8"))
    if patch.get("output_count") != output_count:
        raise ValueError(
            f"patch output_count mismatch: expected {output_count} detected {patch.get('output_count')}"
        )
    seen = set()
    for item in patch.get("outputs", []):
        idx = item.get("kernel_output_index")
        if not isinstance(idx, int) or idx < 0 or idx >= output_count:
            raise ValueError(f"invalid patch kernel_output_index: {idx}")
        if idx in seen:
            raise ValueError(f"duplicate patch kernel_output_index: {idx}")
        seen.add(idx)
    if len(seen) != output_count:
        raise ValueError(f"patch map has {len(seen)} outputs, expected {output_count}")


def validate_matrix(path: Path, input_count: int, output_count: int) -> None:
    data = path.read_bytes()
    expected = input_count * output_count * 4
    if len(data) != expected:
        raise ValueError(f"matrix byte length mismatch: expected {expected} detected {len(data)}")
    for index, (value,) in enumerate(struct.iter_unpack("<f", data)):
        if not math.isfinite(value):
            raise ValueError(f"matrix contains NaN or infinite value at element {index}")


def validate_package(package: Path) -> dict:
    manifest_path = require_file(package, "manifest.yaml")
    m = read_manifest(manifest_path)
    if m.get("schema") != "vlc2ss-kernel-manifest-v1":
        raise ValueError(f"unsupported manifest schema: {m.get('schema')}")
    if m.get("runtime", {}).get("mode") != "static-matrix":
        raise ValueError(f"unsupported runtime.mode: {m.get('runtime', {}).get('mode')}")

    runtime = m["runtime"]
    source_docs = m["source_docs"]
    canonical = m["canonical"]
    patching = m["patching"]
    input_count = int(runtime["input_count"])
    output_count = int(runtime["output_count"])
    roles = m["vlc"]["input_roles"]
    if len(roles) != input_count:
        raise ValueError(f"input_count={input_count} but input_roles has {len(roles)} entries")

    check_hash(package, source_docs["project_xml"], source_docs["project_xml_hash"])
    check_hash(package, source_docs["speaker_setup_xml"], source_docs["speaker_setup_xml_hash"])
    check_hash(
        package,
        source_docs["source_positions_osc"],
        source_docs["source_positions_osc_hash"],
        text_lf=True,
    )
    check_hash(package, canonical["source_positions"], canonical["source_position_hash"])
    check_hash(package, canonical["speaker_setup"], canonical["speaker_setup_hash"])
    check_hash(package, canonical["project_slots"], canonical["project_slots_hash"])
    check_hash(package, runtime["matrix_file"], runtime["matrix_hash"])
    check_hash(package, patching["output_patch_map"], patching["output_patch_map_hash"])
    require_file(package, "runtime/matrix.json")
    validate_patch_map(package / patching["output_patch_map"], output_count)
    validate_matrix(package / runtime["matrix_file"], input_count, output_count)
    return m


def copy_into(src: Path, dst: Path) -> None:
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(src, dst)


def normalized_layout_name(name: str) -> str:
    return name.replace("/", "-")


def command_pack(args: argparse.Namespace) -> int:
    roles = args.input_roles or VLC_LAYOUT_ROLES.get(args.vlc_layout)
    if not roles:
        raise ValueError(
            f"no role map for {args.vlc_layout}; pass --input-roles with comma-separated roles"
        )
    out = Path(args.out)
    if out.exists() and any(out.iterdir() if out.is_dir() else [out]):
        raise ValueError(f"output path already exists and is not empty: {out}")
    out.mkdir(parents=True, exist_ok=True)

    paths = {
        "project_xml": Path("source_docs/spatgris_project.xml"),
        "speaker_setup_xml": Path("source_docs/speaker_setup.xml"),
        "source_positions_osc": Path("source_docs/source_positions.osc.txt"),
        "source_positions": Path("canonical/source_positions.json"),
        "speaker_setup": Path("canonical/speaker_setup.normalized.json"),
        "project_slots": Path("canonical/project_slots.normalized.json"),
        "matrix_file": Path("runtime/matrix.f32"),
        "matrix_json": Path("runtime/matrix.json"),
        "output_patch_map": Path("patches/output_patch_map.json"),
    }
    copy_into(Path(args.project), out / paths["project_xml"])
    copy_into(Path(args.speakers), out / paths["speaker_setup_xml"])
    copy_into(Path(args.source_osc), out / paths["source_positions_osc"])
    copy_into(Path(args.canonical_source_positions), out / paths["source_positions"])
    copy_into(Path(args.canonical_speaker_setup), out / paths["speaker_setup"])
    copy_into(Path(args.canonical_project_slots), out / paths["project_slots"])
    copy_into(Path(args.matrix_f32), out / paths["matrix_file"])
    copy_into(Path(args.matrix_json), out / paths["matrix_json"])
    copy_into(Path(args.output_patch), out / paths["output_patch_map"])

    patch = json.loads((out / paths["output_patch_map"]).read_text(encoding="utf-8"))
    output_count = int(patch["output_count"])
    input_count = len(roles)
    validate_matrix(out / paths["matrix_file"], input_count, output_count)
    validate_patch_map(out / paths["output_patch_map"], output_count)

    hashes = {
        "project_xml": prefixed(sha256_file(out / paths["project_xml"])),
        "speaker_setup_xml": prefixed(sha256_file(out / paths["speaker_setup_xml"])),
        "source_positions_osc": prefixed(
            sha256_file(out / paths["source_positions_osc"], text_lf=True)
        ),
        "source_positions": prefixed(sha256_file(out / paths["source_positions"])),
        "speaker_setup": prefixed(sha256_file(out / paths["speaker_setup"])),
        "project_slots": prefixed(sha256_file(out / paths["project_slots"])),
        "matrix_file": prefixed(sha256_file(out / paths["matrix_file"])),
        "output_patch_map": prefixed(sha256_file(out / paths["output_patch_map"])),
    }
    deterministic = {
        "algorithm": {"name": "spatgris-mbap", "version": "1.0"},
        "vlc_layout": args.vlc_layout,
        "input_roles": roles,
        "input_count": input_count,
        "output_count": output_count,
        "hashes": hashes,
        "matrix_provenance": args.matrix_provenance,
    }
    deterministic_hash = sha256_bytes(
        json.dumps(deterministic, sort_keys=True, separators=(",", ":")).encode("utf-8")
    )
    kernel_id = (
        f"spatgris-mbap-v1.0:{normalized_layout_name(args.vlc_layout)}:"
        f"sha256-{deterministic_hash}"
    )
    role_lines = "\n".join(f"    - {role}" for role in roles)
    manifest = f"""schema: vlc2ss-kernel-manifest-v1
algorithm:
  name: spatgris-mbap
  version: "1.0"
kernel:
  id: {kernel_id}
  deterministic_inputs_hash: sha256:{deterministic_hash}
vlc:
  input_layout_name: {args.vlc_layout}
  input_roles:
{role_lines}
source_docs:
  project_xml: {paths["project_xml"].as_posix()}
  project_xml_hash: {hashes["project_xml"]}
  speaker_setup_xml: {paths["speaker_setup_xml"].as_posix()}
  speaker_setup_xml_hash: {hashes["speaker_setup_xml"]}
  source_positions_osc: {paths["source_positions_osc"].as_posix()}
  source_positions_osc_hash: {hashes["source_positions_osc"]}
canonical:
  source_positions: {paths["source_positions"].as_posix()}
  source_position_hash: {hashes["source_positions"]}
  speaker_setup: {paths["speaker_setup"].as_posix()}
  speaker_setup_hash: {hashes["speaker_setup"]}
  project_slots: {paths["project_slots"].as_posix()}
  project_slots_hash: {hashes["project_slots"]}
runtime:
  mode: static-matrix
  sample_format: float32
  matrix_file: {paths["matrix_file"].as_posix()}
  matrix_hash: {hashes["matrix_file"]}
  matrix_layout: row-major-input-source-by-speaker-output
  input_count: {input_count}
  output_count: {output_count}
  matrix_provenance: {args.matrix_provenance}
patching:
  output_patch_map: {paths["output_patch_map"].as_posix()}
  output_patch_map_hash: {hashes["output_patch_map"]}
"""
    (out / "manifest.yaml").write_text(manifest, encoding="utf-8", newline="\n")
    validate_package(out)
    print(kernel_id)
    return 0


def command_validate(args: argparse.Namespace) -> int:
    m = validate_package(Path(args.package))
    print(f"valid: {m['kernel']['id']}")
    return 0


def command_inspect(args: argparse.Namespace) -> int:
    m = validate_package(Path(args.package))
    print(json.dumps(m, indent=2, sort_keys=True))
    return 0


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(prog="vlc2ss_kernel.py")
    sub = parser.add_subparsers(dest="command", required=True)

    pack = sub.add_parser("pack-spatgris-mbap")
    pack.add_argument("--project", required=True)
    pack.add_argument("--speakers", required=True)
    pack.add_argument("--source-osc", required=True)
    pack.add_argument("--canonical-source-positions", required=True)
    pack.add_argument("--canonical-speaker-setup", required=True)
    pack.add_argument("--canonical-project-slots", required=True)
    pack.add_argument("--vlc-layout", required=True)
    pack.add_argument("--input-roles", type=lambda s: [x.strip() for x in s.split(",") if x.strip()])
    pack.add_argument("--output-patch", required=True)
    pack.add_argument("--matrix-f32", required=True)
    pack.add_argument("--matrix-json", required=True)
    pack.add_argument("--matrix-provenance", default="spatgris-exported")
    pack.add_argument("--out", required=True)
    pack.set_defaults(func=command_pack)

    validate = sub.add_parser("validate")
    validate.add_argument("package")
    validate.set_defaults(func=command_validate)

    inspect = sub.add_parser("inspect")
    inspect.add_argument("package")
    inspect.set_defaults(func=command_inspect)
    return parser


def main(argv: list[str]) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    try:
        return args.func(args)
    except Exception as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
