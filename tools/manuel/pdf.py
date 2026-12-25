"""Convertit docs/manuel/README.md en docs/manuel/manuel.pdf, le manuel embarqué dans le plugin.

Le PDF est indexé : signets (un par titre, issus de la structure du document) et sommaire cliquable.
Les images sont réduites en JPEG pour garder un fichier léger (quelques Mo : il est compilé dans le plugin).
Demande Microsoft Edge ou Google Chrome (impression en PDF sans interface) et Pillow.

    python tools/manuel/pdf.py
"""

import importlib.util
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
FOLDER = ROOT / "docs" / "manuel"
BROWSERS = [
    r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
    r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",
    r"C:\Program Files\Google\Chrome\Application\chrome.exe",
]
MAX_WIDTH = 1100  # pixels : lisible à l'écran, pas de poids inutile
PDF_STYLE = """
@page { size: A4; margin: 16mm 14mm 18mm 14mm; }
body { font-size: 10.5pt; line-height: 1.45; max-width: none; padding: 0; }
h1 { font-size: 24pt; margin-top: 0; } h2 { font-size: 16pt; margin-top: 22pt; break-after: avoid; }
h3 { font-size: 12.5pt; break-after: avoid; }
img { max-width: 100%; max-height: 120mm; width: auto; margin: 8pt auto; break-inside: avoid; }
table { font-size: 9.5pt; } th, td { padding: 3px 6px; }
tr { break-inside: avoid; } pre, code { font-size: 9.5pt; }
"""


def load_converter():
    # html.py porte le nom d'un module standard : on le charge par son chemin, sous un autre nom.
    spec = importlib.util.spec_from_file_location("manuel_html", ROOT / "tools" / "manuel" / "html.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def shrink(images: Path, work: Path) -> None:
    for source in images.glob("*.png"):
        with Image.open(source) as image:
            image = image.convert("RGB")
            if image.width > MAX_WIDTH:
                image = image.resize((MAX_WIDTH, round(image.height * MAX_WIDTH / image.width)), Image.LANCZOS)
            image.save(work / (source.stem + ".jpg"), quality=82, optimize=True)


def wait_for(target: Path, seconds: int = 180) -> bool:
    # Edge peut rendre la main avant d'avoir écrit : on attend le fichier, complet et de taille stable.
    size = -1
    for _ in range(seconds):
        time.sleep(1)
        now = target.stat().st_size if target.exists() else -1
        if now > 0 and now == size and target.read_bytes().rstrip().endswith(b"%%EOF"):
            return True
        size = now
    return False


def main() -> int:
    browser = next((b for b in BROWSERS if Path(b).exists()), None)
    if browser is None:
        print("Edge ou Chrome introuvable")
        return 1

    converter = load_converter()
    body = converter.convert((FOLDER / "README.md").read_text(encoding="utf-8"))
    body = body.replace(".png\"", ".jpg\"")

    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as temp:
        work = Path(temp)
        (work / "images").mkdir()
        shrink(FOLDER / "images", work / "images")
        page = work / "manuel.html"
        page.write_text(
            '<!DOCTYPE html>\n<html lang="en">\n<head>\n<meta charset="utf-8">\n<title>HEXADECA: user manual</title>\n'
            f"<style>{converter.STYLE}{PDF_STYLE}</style>\n</head>\n<body>\n{body}\n</body>\n</html>\n",
            encoding="utf-8")
        target = FOLDER / "manuel.pdf"
        profile = work / "profile"
        previous = target.read_bytes() if target.exists() else None
        target.unlink(missing_ok=True)  # sinon un échec passerait pour un succès
        subprocess.run([browser, "--headless", "--disable-gpu", f"--user-data-dir={profile}",
                        "--no-pdf-header-footer", "--generate-pdf-document-outline",
                        f"--print-to-pdf={target}", page.as_uri()],
                       check=True, timeout=180, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

        if not wait_for(target):
            if previous is not None:
                target.write_bytes(previous)
            print("docs/manuel/manuel.pdf : non écrit par le navigateur")
            return 1

    data = target.read_bytes()
    print(f"docs/manuel/manuel.pdf : {len(data) / 1e6:.1f} Mo, signets : {'oui' if b'/Outlines' in data else 'NON'}")
    return 0 if b"/Outlines" in data else 2


if __name__ == "__main__":
    sys.exit(main())
