"""Pack worlds/nsmbu into nsmbu.apworld."""
import zipfile
from pathlib import Path

here = Path(__file__).resolve().parents[1]
with zipfile.ZipFile(here / 'nsmbu.apworld', 'w', zipfile.ZIP_DEFLATED) as z:
    for path in sorted((here / 'worlds/nsmbu').rglob('*')):
        if path.is_file() and '__pycache__' not in path.parts:
            z.write(path, path.relative_to(here / 'worlds').as_posix())
