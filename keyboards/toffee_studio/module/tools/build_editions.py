#!/usr/bin/env python3
"""Build edition-specific Module firmware, without accessing any USB devices."""
import argparse
from hashlib import sha256
from pathlib import Path
from shutil import copyfile
from subprocess import run

ROOT = Path(__file__).resolve().parents[4]
EDITIONS = {"white": 1, "blue": 2, "black": 3}
PROFILES = {"usb-500ma": [], "normal": ["MODULE_DEBUG_940MA=yes"],
            "current-unlimited": ["MODULE_CURRENT_UNLIMITED=yes"]}


def build(edition: str, profile: str, output: Path) -> None:
    name = f"{profile}-{edition}"
    directory = Path(".build/editions") / name
    run(["make", "toffee_studio/module:via:uf2", "-j1", f"BUILD_DIR={directory}",
         f"MODULE_EDITION={EDITIONS[edition]}", *PROFILES[profile]], cwd=ROOT, check=True)
    target = output / f"{name}.uf2"
    copyfile(ROOT / directory / "toffee_studio_module_via.uf2", target)
    print(sha256(target.read_bytes()).hexdigest(), target, flush=True)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--edition", required=True, choices=[*EDITIONS, "all"])
    parser.add_argument("--profile", choices=[*PROFILES, "all"], default="usb-500ma",
                        help="normal means Debug 940 mA. The frozen measurement image is never rebuilt.")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    editions = EDITIONS if args.edition == "all" else [args.edition]
    profiles = PROFILES if args.profile == "all" else [args.profile]
    for edition in editions:
        for profile in profiles:
            build(edition, profile, args.output)


if __name__ == "__main__":
    main()
