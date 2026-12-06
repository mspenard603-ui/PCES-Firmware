"""Check a packaged make_delta (make_delta.exe) against make_delta.py: the same .mota, the same exit codes.

    python tools/mota/check_exe.py dist/make_delta.exe

Uses made-up images (test_make_delta.py's helpers), so it needs no release and no network.
"""

import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_delta  # noqa: E402
import test_make_delta as images  # noqa: E402

BOARD = make_delta.BOARDS[1]


def run_exe(exe: str, old: Path, new: Path, out: Path) -> int:
    result = subprocess.run([exe, str(old), str(new), "-o", str(out)], capture_output=True, text=True)
    print(result.stdout + result.stderr)
    return result.returncode


def main() -> int:
    exe = sys.argv[1]
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        old_body = images.body_bytes(21, 200_000)
        old = images.write_hex(root / "old.hex", images.image_bytes(old_body, BOARD, "v1.18.0-pces_v1.0.0"),
                               BOARD.app_base)
        new = images.write_hex(root / "new.hex",
                               images.image_bytes(images.small_change(old_body, 22), BOARD, "v1.18.0-pces_v1.1.0"),
                               BOARD.app_base)
        if run_exe(exe, old, new, root / "exe.mota") != make_delta.EXIT_OK:
            print("FAIL: the exe did not write a delta")
            return 1
        if make_delta.main([str(old), str(new), "-o", str(root / "py.mota")]) != make_delta.EXIT_OK:
            print("FAIL: make_delta.py did not write a delta")
            return 1
        if (root / "exe.mota").read_bytes() != (root / "py.mota").read_bytes():
            print("FAIL: the exe and make_delta.py made different .mota files")
            return 1

        other = images.write_hex(root / "other.hex", images.image_bytes(images.body_bytes(23, 200_000), BOARD),
                                 BOARD.app_base)
        if run_exe(exe, old, other, root / "big.mota") != make_delta.EXIT_TOO_BIG:
            print("FAIL: a delta too big to stage did not exit 2")
            return 1
    print("make_delta exe: OK (same .mota as make_delta.py, too big exits 2)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
