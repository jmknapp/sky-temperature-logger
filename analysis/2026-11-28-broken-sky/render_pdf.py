"""Render report.md to report.pdf using Microsoft Edge's headless print.

    python render_pdf.py

Standard library only, plus Edge (installed with Windows).
"""

import html
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "report.md")
HTML_PATH = os.path.join(HERE, "report.html")
PDF_PATH = os.path.join(HERE, "report.pdf")
EDGE = os.path.join(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"),
                    "Microsoft", "Edge", "Application", "msedge.exe")


def inline(text):
    text = html.escape(text)
    text = re.sub(r"`([^`]+)`", r"<code>\1</code>", text)
    text = re.sub(r"\*\*([^*]+)\*\*", r"<strong>\1</strong>", text)
    text = re.sub(r"(?<!\*)\*([^*]+)\*(?!\*)", r"<em>\1</em>", text)
    text = re.sub(r"\[([^\]]+)\]\(([^)]+)\)", r'<a href="\2">\1</a>', text)
    text = re.sub(r"(https?://[^\s<&]+)", r'<a href="\1">\1</a>', text)
    return text


def blocks(lines):
    i, n = 0, len(lines)
    while i < n:
        line = lines[i]
        if not line.strip():
            i += 1
            continue
        if line.startswith("```"):
            buf = []
            i += 1
            while i < n and not lines[i].startswith("```"):
                buf.append(lines[i])
                i += 1
            i += 1
            yield ("code", "\n".join(buf))
            continue
        if line.startswith("|"):
            rows = []
            while i < n and lines[i].startswith("|"):
                rows.append(lines[i])
                i += 1
            yield ("table", rows)
            continue
        if line.startswith("!["):
            yield ("image", line)
            i += 1
            continue
        if line.startswith("#"):
            level = len(line) - len(line.lstrip("#"))
            yield ("heading", level, line[level:].strip())
            i += 1
            continue
        if re.match(r"[-] ", line) or re.match(r"\d+\. ", line):
            ordered = bool(re.match(r"\d+\. ", line))
            items = []
            while i < n and (re.match(r"[-] ", lines[i]) or re.match(r"\d+\. ", lines[i])):
                items.append(re.sub(r"^([-*]|\d+\.) ", "", lines[i]))
                i += 1
            yield ("list", ordered, items)
            continue
        buf = [line]
        i += 1
        while i < n and lines[i].strip() and not lines[i].startswith(("#", "|", "!", "`", "- ")) \
                and not re.match(r"\d+\. ", lines[i]):
            buf.append(lines[i])
            i += 1
        yield ("para", " ".join(s.strip() for s in buf))


def to_html(text):
    parts = []
    pending_image = None
    for block in blocks(text.splitlines()):
        kind = block[0]
        if pending_image and not (kind == "para" and block[1].startswith("*Figure")):
            alt, src = pending_image
            parts.append(f'<figure><img src="{html.escape(src)}" alt="{html.escape(alt)}"></figure>')
            pending_image = None
        if kind == "heading":
            level, title = block[1], block[2]
            tag = "h1" if level == 1 else ("h2" if level == 2 else "h3")
            parts.append(f"<{tag}>{inline(title)}</{tag}>")
        elif kind == "para":
            if pending_image and block[1].startswith("*Figure"):
                alt, src = pending_image
                pending_image = None
                parts.append(
                    f'<figure><img src="{html.escape(src)}" alt="{html.escape(alt)}">'
                    f"<figcaption>{inline(block[1])}</figcaption></figure>")
            else:
                parts.append(f"<p>{inline(block[1])}</p>")
        elif kind == "image":
            m = re.match(r"!\[([^\]]*)\]\(([^)]+)\)", block[1])
            pending_image = (m.group(1), m.group(2)) if m else None
        elif kind == "list":
            tag = "ol" if block[1] else "ul"
            items = "".join(f"<li>{inline(item)}</li>" for item in block[2])
            parts.append(f"<{tag}>{items}</{tag}>")
        elif kind == "code":
            parts.append(f"<pre><code>{html.escape(block[1])}</code></pre>")
        elif kind == "table":
            rows = []
            for raw in block[1]:
                cells = [c.strip() for c in raw.strip().strip("|").split("|")]
                if all(re.fullmatch(r":?-{3,}:?", c) for c in cells):
                    continue
                rows.append(cells)
            head, body = rows[0], rows[1:]
            thead = "<tr>" + "".join(f"<th>{inline(c)}</th>" for c in head) + "</tr>"
            tbody = "".join(
                "<tr>" + "".join(f"<td>{inline(c)}</td>" for c in row) + "</tr>" for row in body)
            parts.append(f"<table><thead>{thead}</thead><tbody>{tbody}</tbody></table>")
    if pending_image:
        alt, src = pending_image
        parts.append(f'<figure><img src="{html.escape(src)}" alt="{html.escape(alt)}"></figure>')
    return "\n".join(parts)


CSS = """
@page { size: letter; margin: 0.75in 0.8in 0.85in; }
* { box-sizing: border-box; }
html { color-scheme: light; -webkit-print-color-adjust: exact; print-color-adjust: exact; }
body { font: 11pt/1.45 "Segoe UI", Calibri, sans-serif; color: #1c1c1c; background: #fff; margin: 0; }
h1 { font-size: 18pt; line-height: 1.25; margin: 0 0 0.6em; }
h2 { font-size: 14pt; margin: 1.3em 0 0.4em; break-after: avoid; }
h3 { font-size: 12pt; margin: 1.1em 0 0.3em; break-after: avoid; }
p { margin: 0.45em 0; }
ul, ol { margin: 0.4em 0 0.6em; padding-left: 1.3em; }
li { margin: 0.2em 0; }
code { font-family: Consolas, monospace; font-size: 0.9em; background: #f3f3f3; padding: 0 0.2em; }
pre { background: #f3f3f3; padding: 0.6em 0.8em; break-inside: avoid; }
pre code { background: none; padding: 0; }
a { color: #1f4e79; text-decoration: none; }
table { border-collapse: collapse; width: 100%; margin: 0.6em 0 0.8em; font-size: 9.5pt; break-inside: avoid; }
th, td { border: 1px solid #c8c8c8; padding: 0.25em 0.45em; text-align: left; vertical-align: top; }
th { background: #eef2f6; }
figure { margin: 0.8em 0 1em; break-inside: avoid; }
img { width: 100%; height: auto; }
figcaption { font-size: 9.5pt; color: #333; margin-top: 0.35em; }
"""


def main():
    body = to_html(open(SRC, encoding="utf-8").read())
    page = f"<!DOCTYPE html><html><head><meta charset='utf-8'><style>{CSS}</style></head><body>{body}</body></html>"
    with open(HTML_PATH, "w", encoding="utf-8") as fh:
        fh.write(page)
    if os.path.exists(PDF_PATH):
        os.remove(PDF_PATH)
    url = "file:///" + HTML_PATH.replace("\\", "/")
    cmd = [EDGE, "--headless", "--disable-gpu", "--no-pdf-header-footer",
           "--user-data-dir=" + tempfile.mkdtemp(prefix="sky-report-"),
           "--print-to-pdf=" + PDF_PATH, url]
    subprocess.run(cmd, check=True, timeout=60)
    if not os.path.exists(PDF_PATH) or os.path.getsize(PDF_PATH) < 10000:
        sys.exit("PDF was not written")
    print(f"{PDF_PATH}  {os.path.getsize(PDF_PATH)} bytes")


if __name__ == "__main__":
    main()
