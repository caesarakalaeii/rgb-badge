"""PlatformIO post-script for env:badge: Doom's engine in the firmware (src/app_doom.h).

Fetches doomgeneric (GPL-2.0-or-later) at the pinned commit into .pio/doomgeneric
(git-ignored), applies doom/doomgeneric.patch (the engine's biggest tables from
internal RAM, which the badge cannot spare, to its zone in PSRAM) and links the
engine's files (upstream's own list, without its Xlib backend) and
doom/doomgeneric_badge.c as one library with their own flags. The link wraps
I_Error (back to the app instead of ending the program) and the screen wipe
(see doomgeneric_badge.c). A post-script, so that the toolchain and the
framework's flags are set up when the engine's environment is cloned; the env
defines BADGE_DOOM for the app itself.
"""
import hashlib
import re
import subprocess
from pathlib import Path

Import("env")  # noqa: F821

URL = "https://github.com/ozkl/doomgeneric"
COMMIT = "e257a09527062bfb986b6e5e0780839b6cbd5b71"  # as in test_animations/matrix_test/doom/Makefile
WRAPS = ["I_Error", "wipe_StartScreen", "wipe_EndScreen", "wipe_ScreenWipe"]

here = Path(env["PROJECT_DIR"])  # noqa: F821
src = here / ".pio" / "doomgeneric"
patch = here / "doom" / "doomgeneric.patch"
stamp = src / ".git" / "badge-patch"  # the commit and patch the tree was made from
want = COMMIT + " " + hashlib.sha256(patch.read_bytes()).hexdigest()
if not stamp.exists() or stamp.read_text() != want:
    git = ["git", "-C", str(src)]
    if not (src / ".git").exists():
        subprocess.run(["git", "clone", "-q", URL, str(src)], check=True)
    if subprocess.run(git + ["cat-file", "-e", COMMIT + "^{commit}"]).returncode:
        subprocess.run(git + ["fetch", "-q", "origin"], check=True)
    subprocess.run(git + ["checkout", "-q", "-f", COMMIT], check=True)
    subprocess.run(git + ["apply", str(patch)], check=True)
    stamp.write_text(want)

engine = src / "doomgeneric"
objects = re.search(r"^SRC_DOOM = (.*)$", (engine / "Makefile").read_text(), re.M).group(1).split()
files = [o[:-2] + ".c" for o in objects if o != "doomgeneric_xlib.o"]

doom = env.Clone()  # noqa: F821
doom.Append(CPPPATH=[str(engine)], CPPDEFINES=["CMAP256", ("DOOMGENERIC_RESX", 320), ("DOOMGENERIC_RESY", 200)],
            CCFLAGS=["-O2", "-w"])  # -O2 after the framework's -Os: Doom is the badge's heaviest frame
nodes = doom.CollectBuildFiles("$BUILD_DIR/doomgeneric", str(engine), ["-<*>"] + [f"+<{f}>" for f in files])
nodes += doom.CollectBuildFiles("$BUILD_DIR/doom", str(here / "doom"), ["-<*>", "+<doomgeneric_badge.c>"])
env.Prepend(LIBS=[doom.BuildLibrary("$BUILD_DIR/doom", None, nodes=nodes)])  # noqa: F821
env.Append(LINKFLAGS=["-Wl," + ",".join("--wrap=" + w for w in WRAPS)])  # noqa: F821
