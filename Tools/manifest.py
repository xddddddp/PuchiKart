"""Regenerate after intentionally changing runtime data. No Unreal caches or absolute paths."""
from pathlib import Path
import hashlib, json
game=Path(__file__).resolve().parents[1]
assets=[]
for root in ('Content/Puchi','MediaSource','ThirdParty/SDL3'):
    for path in sorted((game/root).rglob('*')):
        if path.is_file() and path.suffix.lower() in ('.pkm','.pkr','.pkd','.png','.hdr','.wav','.csv','.json','.dll','.txt'):
            assets.append(dict(name=path.relative_to(game).as_posix(),bytes=path.stat().st_size,
                               sha256=hashlib.sha256(path.read_bytes()).hexdigest()))
(game/'Tools/ContentManifest.json').write_bytes((json.dumps(dict(version=6,assets=assets),indent=2)+'\n').encode())
print(len(assets),'runtime sources')
