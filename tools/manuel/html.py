"""Convertit docs/manuel/README.md en docs/manuel/manuel.html (à ouvrir dans un navigateur).

Ne gère que ce que le manuel utilise : titres, paragraphes, listes, tableaux, images seules sur
leur ligne, gras, code et le sommaire numéroté. Aucune dépendance.
"""

import re
import sys
from pathlib import Path

# Ce script s'appelle html.py : sans retirer son dossier de la recherche, « import html » se
# trouverait lui-même au lieu du module standard.
sys.path = [p for p in sys.path if Path(p or ".").resolve() != Path(__file__).resolve().parent]
sys.modules.pop("html", None)

import html  # noqa: E402

FOLDER = Path(__file__).resolve().parents[2] / "docs" / "manuel"

STYLE = """
body { font: 16px/1.55 "Segoe UI", sans-serif; color: #1d1f23; background: #fff; margin: 0 auto;
       max-width: 900px; padding: 24px 20px 80px; }
h1 { font-size: 30px; } h2 { margin-top: 44px; border-bottom: 2px solid #9b6cff; padding-bottom: 4px; }
h3 { margin-top: 28px; }
img { max-width: 100%; height: auto; border-radius: 6px; display: block; margin: 14px 0; }
table { border-collapse: collapse; margin: 14px 0; width: 100%; }
th, td { border: 1px solid #d5d8dd; padding: 6px 10px; text-align: left; vertical-align: top; }
th { background: #f1f2f4; }
code { background: #f1f2f4; border-radius: 3px; padding: 1px 4px; }
@media print { h2 { break-after: avoid; } img, tr { break-inside: avoid; } }
"""


def inline(text):
    text = html.escape(text, quote=False)
    text = re.sub(r"&lt;(https://[^\s&]+)&gt;", r'<a href="\1">\1</a>', text)
    text = re.sub(r"`([^`]*)`", r"<code>\1</code>", text)
    return re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", text)


def cells(line):
    return [c.strip() for c in line.strip().strip("|").split("|")]


def convert(source):
    out, lines, i = [], source.splitlines(), 0

    while i < len(lines):
        line = lines[i]

        if not line.strip():
            i += 1
        elif match := re.match(r"(#{1,3}) (.*)", line):
            level = len(match.group(1))
            number = re.match(r"(\d+)\.", match.group(2))
            anchor = f' id="s{number.group(1)}"' if level == 2 and number else ""
            out.append(f"<h{level}{anchor}>{inline(match.group(2))}</h{level}>")
            i += 1
        elif match := re.match(r"!\[(.*)\]\((.*)\)$", line):
            out.append(f'<img alt="{html.escape(match.group(1))}" src="{match.group(2)}">')
            i += 1
        elif line.startswith("|"):
            head = cells(line)
            i += 2  # ligne de séparation
            rows = []
            while i < len(lines) and lines[i].startswith("|"):
                rows.append(cells(lines[i]))
                i += 1
            out.append("<table><tr>" + "".join(f"<th>{inline(c)}</th>" for c in head) + "</tr>")
            out += ["<tr>" + "".join(f"<td>{inline(c)}</td>" for c in row) + "</tr>" for row in rows]
            out.append("</table>")
        elif match := re.match(r"(- |\d+\. )", line):
            ordered = match.group(1) != "- "
            tag = "ol" if ordered else "ul"
            pattern = r"\d+\. (.*)" if ordered else r"- (.*)"
            contents = out and out[-1].startswith('<h2') and "Contents" in out[-1]
            out.append(f"<{tag}>")
            number = 1
            while i < len(lines) and (item := re.match(pattern, lines[i])):
                text = inline(item.group(1))
                out.append(f'<li><a href="#s{number}">{text}</a></li>' if contents else f"<li>{text}</li>")
                number += 1
                i += 1
            out.append(f"</{tag}>")
        else:
            out.append(f"<p>{inline(line)}</p>")
            i += 1

    return "\n".join(out)


def main():
    body = convert((FOLDER / "README.md").read_text(encoding="utf-8"))
    page = (f'<!DOCTYPE html>\n<html lang="en">\n<head>\n<meta charset="utf-8">\n'
            f'<meta name="viewport" content="width=device-width, initial-scale=1">\n'
            f"<title>HEXADECA: user manual</title>\n<style>{STYLE}</style>\n</head>\n<body>\n{body}\n</body>\n</html>\n")
    (FOLDER / "manuel.html").write_text(page, encoding="utf-8")
    print("docs/manuel/manuel.html")


if __name__ == "__main__":
    main()
