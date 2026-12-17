"""Stage this project in a path without spaces; keep private setup credentials out of Git."""
import argparse
from pathlib import Path
import shutil
import tempfile
import os


def copy_changed(source, destination):
    # A source edit can predate a previous staged build. Preserve no stale timestamp:
    # changed content must be newer than cached objects; unchanged files stay untouched.
    source, destination = Path(source), Path(destination)
    if not destination.is_file() or source.read_bytes() != destination.read_bytes():
        shutil.copyfile(source, destination)
    return str(destination)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    temp_root = Path.home() / "AppData/Local/Temp" if os.name == "nt" else Path(tempfile.gettempdir())
    parser.add_argument("--stage", type=Path, default=temp_root / "slideguitar-servo-playback-1.0.58-dev")
    parser.add_argument("--credentials", type=Path,
                        default=Path.home() / "esp-projects/esp32_ota/main/setup_credentials.h")
    args = parser.parse_args()
    source = Path(__file__).resolve().parents[1]
    stage = args.stage.resolve()
    if " " in str(stage):
        parser.error("Choose a staging path without spaces for ESP-IDF.")
    if stage == source or stage in source.parents or source in stage.parents:
        parser.error("The build stage must be separate from the source project.")
    if not args.credentials.is_file():
        parser.error("Setup credentials file is missing; pass its local path with --credentials.")
    marker = stage / ".source-project"
    if stage.exists() and any(stage.iterdir()):
        if not marker.is_file() or marker.read_text(encoding="utf-8").strip() != str(source):
            parser.error("The staging directory contains unrelated files; choose an empty directory.")
    stage.mkdir(parents=True, exist_ok=True)
    marker.write_text(str(source) + "\n", encoding="utf-8")
    for name in ("CMakeLists.txt", "sdkconfig.defaults", "README.md", "PROTOCOL.md", "BASELINE.json", "build_combined.cmd", "TEAM_HANDOFF.md", "SCHEDULER_REFACTOR.md", "REFACTOR_BASELINE.json", "RAIL_BASELINE.json", "RAIL_REFACTOR.md"):
        copy_changed(source / name, stage / name)
    if (source / "VALIDATION.md").exists():
        copy_changed(source / "VALIDATION.md", stage / "VALIDATION.md")
    shutil.copytree(source / "main", stage / "main", dirs_exist_ok=True, copy_function=copy_changed,
                    ignore=shutil.ignore_patterns("setup_credentials.h"))
    shutil.copytree(source / "tests", stage / "tests", dirs_exist_ok=True, copy_function=copy_changed,
                    ignore=shutil.ignore_patterns(".tmp", "__pycache__"))
    copy_changed(args.credentials, stage / "main/setup_credentials.h")
    print(f"Prepared {stage}")
    print("The setup password was copied privately and was not printed.")
    print("Build in an ESP-IDF 6.1.1 terminal: idf.py build")
    print("This command does not flash the board or publish an OTA image.")


if __name__ == "__main__":
    main()
