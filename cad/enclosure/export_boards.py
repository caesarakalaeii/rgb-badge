#!/usr/bin/env python3
"""Exports the matrix board and the PDB from KiCad as STEP, placed where
enclosure.py puts them, into boards.step: import it into Onshape next to
enclosure.step and the parts line up. Then reports where a real part collides
with either back shell or either fan, which the simple blocks in enclosure.py
can miss.

Most parts need the KiCad 3D model library in /usr/share/kicad/3dmodels (Arch:
kicad-library-3d); the JLCPCB and Espressif models come from kicad-libs/. Run:

    uv run --python 3.13 --with 'build123d<0.15' python cad/enclosure/export_boards.py
"""

import os
import re
import subprocess
import tempfile
from pathlib import Path

from build123d import Compound, Location, Pos, Rot, export_step, import_step

import enclosure

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
OFFICIAL_MODELS = Path("/usr/share/kicad/3dmodels")
THIRD_PARTY = {  # as the KiCad plugin manager would install them
    "com_github_CDFER_JLCPCB-Kicad-Library": REPO / "kicad-libs/JLCPCB-Kicad-Library/3dmodels",
    "com_github_espressif_kicad-libraries": REPO / "kicad-libs/kicad-libraries/3dmodels",
}
# The matrix's tall parts only: its 2560 LEDs and 640 0603 caps (0.8 and 0.9 mm)
# would make Onshape slow and matter to no wall.
MATRIX_PARTS = "C65*,J*,U*,TVS*,R*"


def user_models(board, root):
    """Fills root as the board's USER_3DMODEL_DIR. Its VRML models are gone from
    KiCad's library, and --subst-models only swaps in the STEP next to a VRML
    file that exists, so each gets an empty placeholder beside a link to the STEP."""
    refs = re.findall(r'\$\{USER_3DMODEL_DIR\}/([^/"]+)/([^/"]+)\.wrl', board.read_text())
    for lib, name in set(refs):
        step = OFFICIAL_MODELS / lib / f"{name}.step"
        if step.exists() and not (root / lib / f"{name}.wrl").exists():
            (root / lib).mkdir(parents=True, exist_ok=True)
            (root / lib / f"{name}.step").symlink_to(step)
            (root / lib / f"{name}.wrl").touch()


def export(board, out, third_party, parts=""):
    """KiCad's STEP of a board, in its own coordinates. Returns the models KiCad couldn't find."""
    user_models(board, third_party / "user")
    env = {**os.environ, "KICAD9_3DMODEL_DIR": str(OFFICIAL_MODELS),
           "USER_3DMODEL_DIR": str(third_party / "user"), "KICAD8_3RD_PARTY": str(third_party)}
    cmd = ["kicad-cli", "pcb", "export", "step", "--subst-models", "--force",
           "--user-origin", "0x0mm", "-o", str(out), str(board)]
    if parts:
        cmd[4:4] = ["--component-filter", parts]
    log = subprocess.run(cmd, env=env, capture_output=True, text=True, check=True)
    found = set(re.findall(r"[\w.-]+\.(?:step|stp|wrl)", log.stdout + log.stderr, re.I))
    return sorted(found - {out.name})


def flattened(step, move, label):
    """The board in step, moved by move, as one part per component with the
    move written into the geometry: Onshape lost the fan's placement when it
    was left as a location on top of the parts."""
    parts = []
    for component in import_step(step).children:
        solids = [enclosure.baked(s.located(Location()), move * s.location) for s in component.solids()]
        parts.append(Compound(solids, label=component.label))
    return Compound(children=parts, label=label)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        (tmp / "3dmodels").mkdir()
        for name, path in THIRD_PARTY.items():
            (tmp / "3dmodels" / name).symlink_to(path)
        missing = export(REPO / "cad/led_bage.kicad_pcb", tmp / "matrix.step", tmp, MATRIX_PARTS)
        missing += export(REPO / "cad/pdb/pdb.kicad_pcb", tmp / "pdb.step", tmp)
        # KiCad puts a board's back at Z = 0, its front at +1.6, and turns y
        # into -Y like enclosure.py does.
        matrix = flattened(tmp / "matrix.step", Pos(0, 0, enclosure.Z_BACK), "matrix board")
        # The PDB hangs parts-down behind the matrix: turned over about Y, its
        # top-left corner at (69.33, 19.0), its back towards the matrix.
        pdb = flattened(tmp / "pdb.step", Pos(69.33, -19.0, enclosure.Z_PDB) * Rot(0, 180, 0), "PDB")
    out = HERE / "boards.step"
    export_step(Compound(children=[matrix, pdb]), out)
    print(f"wrote {out}")
    if missing:
        missing = sorted(set(missing))
        print(f"{len(missing)} 3D models not found, those parts are missing:", ", ".join(missing))

    walls = {"back shell": enclosure.back_shell(), "fan": enclosure.FAN_SOLID,
             "left fan's back shell": enclosure.back_shell(enclosure.LEFT_FAN), "left fan": enclosure.LEFT_FAN}
    clashes = 0
    for board in (matrix, pdb):
        for part in board.children:
            for wall, other in walls.items():
                overlap = part & other
                if overlap.volume > 1e-3:
                    c = overlap.bounding_box().center()
                    print(f"{board.label} {part.label} runs into the {wall} by {overlap.volume:.2f} mm³ "
                          f"at board x {c.X:.1f}, y {-c.Y:.1f}, depth {c.Z:.1f}")
                    clashes += 1
    print(f"{clashes} clashes" if clashes else "no part runs into either back shell or fan")


if __name__ == "__main__":
    main()
