"""Embed the maintained profile asset without runtime path assumptions."""
from pathlib import Path
import sys

raw = Path(sys.argv[1]).read_bytes()
rows = [", ".join(str(byte) for byte in raw[i:i + 24]) for i in range(0, len(raw), 24)]
Path(sys.argv[2]).write_text("static const unsigned char avatar_png[] = {\n" + ",\n".join(rows) + "\n};\n")
