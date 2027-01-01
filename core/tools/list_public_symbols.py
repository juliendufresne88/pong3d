#!/usr/bin/env python3
"""Liste les symboles publics déclarés dans core/include/*.h.

Sert à exporter uniquement l'API des en-têtes depuis pong3d_core
(.so / .dll / .dylib), sans exposer les fonctions internes du cœur.
"""
from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

HEADER_DIR = Path(__file__).resolve().parent.parent / "include"
FUNC_RE = re.compile(r"\b(pg_[A-Za-z0-9_]+)\s*\(")


def strip_comments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    text = re.sub(r"//.*?$", " ", text, flags=re.M)
    return text


def public_symbols(header_dir: Path) -> list[str]:
    names: set[str] = set()
    headers = sorted(header_dir.glob("*.h"))
    if not headers:
        raise SystemExit(f"aucun en-tête dans {header_dir}")
    for path in headers:
        body = strip_comments(path.read_text(encoding="utf-8"))
        names.update(FUNC_RE.findall(body))
    if not names:
        raise SystemExit("aucun symbole pg_* trouvé dans les en-têtes")
    return sorted(names)


def emit(fmt: str, names: list[str]) -> str:
    if fmt == "list":
        return "\n".join(names) + "\n"
    if fmt == "map":
        lines = ["{", "  global:"]
        lines.extend(f"    {name};" for name in names)
        lines.extend(["  local:", "    *;", "};", ""])
        return "\n".join(lines)
    if fmt == "def":
        lines = ["LIBRARY pong3d_core", "EXPORTS"]
        lines.extend(f"    {name}" for name in names)
        lines.append("")
        return "\n".join(lines)
    if fmt == "exp":
        return "\n".join(f"_{name}" for name in names) + "\n"
    raise SystemExit(f"format inconnu : {fmt}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--format",
        choices=("list", "map", "def", "exp"),
        default="list",
        help="list = un nom par ligne ; map = script de versions ELF ; "
        "def = fichier .def MinGW ; exp = liste Mach-O",
    )
    parser.add_argument(
        "--headers",
        type=Path,
        default=HEADER_DIR,
        help="répertoire des en-têtes publics",
    )
    parser.add_argument(
        "--output",
        type=Path,
        help="fichier de sortie (stdout par défaut)",
    )
    args = parser.parse_args()
    text = emit(args.format, public_symbols(args.headers))
    if args.output:
        args.output.write_text(text, encoding="utf-8")
    else:
        sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
