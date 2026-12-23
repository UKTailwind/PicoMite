#!/usr/bin/env python3
"""Build RC9 manual from the upstream RC7 PDF and current fork documentation.

Requires pypdf and reportlab (same dependencies as build_rc7_pdf.py).
The base is read from the merged upstream commit, so re-running does not
duplicate an appendix.
"""
from __future__ import annotations

import argparse
import io
import subprocess
from pathlib import Path

from pypdf import PdfReader, PdfWriter
from reportlab.lib.units import mm
from reportlab.platypus import Paragraph, SimpleDocTemplate, Spacer

from build_rc7_pdf import markdown_story, styled

# Upstream's manual as merged in RC9; a day newer than its PicoMite_User_ManualV8.00.00RC7.pdf.
BASE_COMMIT = "798ba961df0ddf762607a98f24581a48686326ad"
OUTPUT = "PDF/PicoMite_User_Manual.pdf"
SOURCES = (
    "docs/PicoMite-V8.00.00-tcc-elf-RC9.md",
    "docs/PicoMite-V8-RC9-build-and-flash.md",
    "docs/PicoMite-native-C-support.md",
    "docs/HDMI_PIO_User_Manual.md",
)
TITLE = "PicoMite V8.00.00 native C/TCC/ELF RC9"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path, default=Path(__file__).resolve().parents[2])
    args = parser.parse_args()
    root = args.repo.resolve()
    out = root / OUTPUT
    for path in (root / source for source in SOURCES):
        if not path.is_file():
            parser.error(f"Missing input: {path}")
    base = subprocess.run(["git", "-C", str(root), "show", f"{BASE_COMMIT}:{OUTPUT}"],
                          check=True, capture_output=True).stdout

    original = PdfReader(io.BytesIO(base))
    styles = styled()
    story = [Paragraph(TITLE, styles["RC7H1"]),
             Paragraph("Fork supplement: upstream RC7 manual followed by RC9 release, "
                       "build, native C and PIO HDMI documentation.", styles["RC7Body"])]
    for source in SOURCES:
        story.append(Spacer(1, 12))
        story.append(Paragraph("Source: " + source, styles["RC7Small"]))
        story.extend(markdown_story((root / source).read_text(encoding="utf-8"), styles))
    buf = io.BytesIO()
    page = original.pages[0].mediabox
    SimpleDocTemplate(buf, pagesize=(float(page.width), float(page.height)),
                      leftMargin=18*mm, rightMargin=18*mm,
                      topMargin=19*mm, bottomMargin=18*mm,
                      title=TITLE).build(story)
    buf.seek(0)
    appendix = PdfReader(buf)
    writer = PdfWriter(clone_from=original)
    start = len(writer.pages)
    for page in appendix.pages:
        writer.add_page(page)
    writer.add_outline_item("RC9 fork supplement", start)
    writer.add_metadata({"/Title": TITLE, "/Subject": "Upstream RC7 and RC9 fork documentation"})
    temporary = out.with_suffix(".tmp.pdf")
    try:
        with temporary.open("wb") as f:
            writer.write(f)
        if len(PdfReader(str(temporary)).pages) != start + len(appendix.pages):
            raise RuntimeError("Unexpected output page count")
        temporary.replace(out)
    finally:
        temporary.unlink(missing_ok=True)
    print(f"Preserved {start} upstream pages; appended {len(appendix.pages)} RC9 pages")
    print("PDF:", out)


if __name__ == "__main__":
    main()
