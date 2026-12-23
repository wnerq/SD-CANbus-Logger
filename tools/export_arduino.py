
Import("env")

from pathlib import Path
import shutil


PROJECT_DIR = Path(env.subst("$PROJECT_DIR"))

SOURCE_FILE = PROJECT_DIR / "src" / "main.cpp"

ARDUINO_FILE = (
    PROJECT_DIR
    / "Arduino"
    / "SD-CANbus-Logger"
    / "SD-CANbus-Logger.ino"
)


def export_arduino_sketch(source, target, env):
    if not SOURCE_FILE.is_file():
        print("Arduino export skipped: source file not found.")
        return

    ARDUINO_FILE.parent.mkdir(parents=True, exist_ok=True)

    shutil.copyfile(SOURCE_FILE, ARDUINO_FILE)

    print("Arduino sketch synchronized:")
    print(f"  Source:      {SOURCE_FILE}")
    print(f"  Destination: {ARDUINO_FILE}")


# Synchronize only after a successful firmware binary build.
env.AddPostAction(
    "$BUILD_DIR/${PROGNAME}.bin",
    export_arduino_sketch
)
