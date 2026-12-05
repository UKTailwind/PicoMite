#!/usr/bin/env python3
"""Update the PicoMite RC6 PDF to RC7 without any office suite.

Keeps the upstream-manual pages from the RC6 PDF and regenerates the native-C
appendix from current Markdown plus RC7 release/build notes.
Dependencies: pypdf, reportlab.
"""
from __future__ import annotations

import argparse
import html
import io
import re
from pathlib import Path

from pypdf import PdfReader, PdfWriter
from reportlab.lib import colors
from reportlab.lib.enums import TA_LEFT
from reportlab.lib.styles import getSampleStyleSheet, ParagraphStyle
from reportlab.lib.units import mm
from reportlab.platypus import (SimpleDocTemplate, Paragraph, Spacer, Preformatted,
                                LongTable, TableStyle, KeepTogether)

SOURCES = (
    'docs/PicoMite-V8.00.00-tcc-elf-RC7.md',
    'docs/PicoMite-V8-merge-build-and-flash.md',
    'docs/PicoMite-native-C-support.md',
)
DEFAULT_BASE = 'docs/PicoMite_User_Manual_Native_C_RC6.pdf'
DEFAULT_OUTPUT = 'docs/PicoMite_User_Manual_Native_C_RC7.pdf'


def section_begin(reader):
    for index, page in enumerate(reader.pages):
        # Only remove the original, explicitly versioned appendix. Don't
        # truncate on an incidental mention of native C elsewhere in the manual.
        text = (page.extract_text() or '').casefold()
        if ('native c' in text and 'tcc' in text and 'elf' in text
                and ('rc6' in text or 'v7.00.00' in text)):
            return index
    raise ValueError('RC6 appendix title not found in the source PDF. '
                     'Source PDF left unchanged; specify the expected RC6 PDF.')


def styled():
    s = getSampleStyleSheet()
    s.add(ParagraphStyle(name='RC7Body', parent=s['BodyText'], fontName='Helvetica',
                         fontSize=9, leading=12.5, spaceAfter=6))
    s.add(ParagraphStyle(name='RC7H1', parent=s['Heading1'], fontSize=16,
                         leading=19, spaceBefore=15, spaceAfter=9, keepWithNext=True))
    s.add(ParagraphStyle(name='RC7H2', parent=s['Heading2'], fontSize=12,
                         leading=15, spaceBefore=12, spaceAfter=7, keepWithNext=True))
    s.add(ParagraphStyle(name='RC7H3', parent=s['Heading3'], fontSize=10,
                         leading=12, spaceBefore=9, spaceAfter=5, keepWithNext=True))
    s.add(ParagraphStyle(name='RC7Code', fontName='Courier', fontSize=7,
                         leading=9, leftIndent=8, spaceAfter=6))
    s.add(ParagraphStyle(name='RC7Cell', fontName='Helvetica', fontSize=7,
                         leading=9, spaceAfter=0))
    s.add(ParagraphStyle(name='RC7Small', parent=s['RC7Body'], fontSize=8,
                         leading=11))
    return s


def inline(text):
    """Convert inline Markdown without interpreting emphasis inside code spans.

    Markdown such as `pm_serial_*`, `pm_i2c_*` must remain literal: applying
    the italic regex before recognizing code spans generates crossed tags
    (<font>...<i></font>...</i>), which ReportLab cannot parse.
    """
    parts = re.split(r'(`[^`\n]+`)', text.strip())
    converted = []
    for part in parts:
        if part.startswith('`') and part.endswith('`') and len(part) > 2:
            converted.append('<font name="Courier">' +
                             html.escape(part[1:-1], quote=False) + '</font>')
            continue
        part = html.escape(part, quote=False)
        part = re.sub(r'\[([^\]]+)\]\(([^)]+)\)', r'\1 (\2)', part)
        part = re.sub(r'\*\*(.+?)\*\*', r'<b>\1</b>', part)
        # Only standalone emphasis markers, not wildcards in identifiers.
        part = re.sub(r'(?<![\w*])\*([^\s*](?:[^*]*?[^\s*])?)\*(?![\w*])',
                      r'<i>\1</i>', part)
        converted.append(part)
    return ''.join(converted)


def markdown_story(source, styles):
    story = []
    lines = source.splitlines()
    para, code, table = [], [], []
    fence = None

    def flush_para():
        if para:
            story.append(Paragraph(inline(' '.join(para)), styles['RC7Body']))
            para.clear()

    def flush_code():
        if code:
            # Long lines wrap rather than clipping beyond the right margin.
            wrapped = []
            for line in code:
                if not line:
                    wrapped.append('')
                else:
                    while len(line) > 102:
                        wrapped.append(line[:102])
                        line = line[102:]
                    wrapped.append(line)
            for start in range(0, len(wrapped), 70):
                story.append(Preformatted('\n'.join(wrapped[start:start+70]), styles['RC7Code']))
            code.clear()

    def flush_table():
        if not table:
            return
        rows = []
        for line in table:
            cells = [x.strip() for x in line.strip().strip('|').split('|')]
            if cells and all(re.fullmatch(r':?-{3,}:?', c) for c in cells):
                continue
            rows.append(cells)
        table.clear()
        if not rows:
            return
        count = max(map(len, rows))
        width = 174 * mm / count
        converted = []
        for row in rows:
            converted.append([Paragraph(inline(row[i]) if i < len(row) else '', styles['RC7Cell'])
                              for i in range(count)])
        block = LongTable(converted, colWidths=[width] * count, repeatRows=1,
                          hAlign='LEFT', splitByRow=1)
        block.setStyle(TableStyle([
            ('BACKGROUND', (0,0), (-1,0), colors.HexColor('#edf1f5')),
            ('GRID', (0,0), (-1,-1), 0.3, colors.HexColor('#c8d0da')),
            ('VALIGN', (0,0), (-1,-1), 'TOP'),
            ('LEFTPADDING', (0,0), (-1,-1), 5),
            ('RIGHTPADDING', (0,0), (-1,-1), 5),
            ('TOPPADDING', (0,0), (-1,-1), 4),
            ('BOTTOMPADDING', (0,0), (-1,-1), 4),
        ]))
        story.append(block)
        story.append(Spacer(1, 7))

    for raw in lines + ['']:
        line = raw.rstrip('\r\n')
        stripped = line.strip()
        if fence:
            if stripped.startswith(fence):
                fence = None
                flush_code()
            else:
                code.append(line.expandtabs(4))
            continue
        if stripped.startswith('```') or stripped.startswith('~~~'):
            flush_para(); flush_table(); fence = stripped[:3]
            continue
        if stripped.startswith('|') and stripped.endswith('|'):
            flush_para(); table.append(stripped)
            continue
        flush_table()
        m = re.match(r'^(#{1,6})\s+(.+)$', stripped)
        if m:
            flush_para()
            level = len(m.group(1))
            style = 'RC7H1' if level == 1 else 'RC7H2' if level == 2 else 'RC7H3'
            story.append(Paragraph(inline(m.group(2)), styles[style]))
        elif not stripped:
            flush_para()
        elif re.match(r'^[-*+]\s+|^\d+[.)]\s+', stripped):
            flush_para()
            item = re.sub(r'^([-*+]\s+|\d+[.)]\s+)', '', stripped)
            story.append(Paragraph('&#8226; ' + inline(item), styles['RC7Body']))
        elif stripped.startswith('>'):
            flush_para()
            story.append(Paragraph(inline(stripped.lstrip('> ')), styles['RC7Small']))
        elif re.fullmatch(r'[-*]{3,}', stripped):
            flush_para(); story.append(Spacer(1, 7))
        else:
            para.append(stripped)
    flush_code()
    return story


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--repo', type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument('--base', type=Path, default=None)
    parser.add_argument('--out', type=Path, default=None)
    args = parser.parse_args()
    root = args.repo.resolve()
    base = args.base or root / DEFAULT_BASE
    out = args.out or root / DEFAULT_OUTPUT
    missing = [str(p) for p in [base, *(root / s for s in SOURCES)] if not p.is_file()]
    if missing:
        parser.error('Missing inputs: ' + ', '.join(missing))
    if out.resolve() == base.resolve():
        parser.error('Output must not overwrite the RC6 source PDF')
    original = PdfReader(str(base))
    cutoff = section_begin(original)
    if cutoff < 1:
        parser.error('Unexpected source PDF: no upstream manual pages before appendix')

    styles = styled()
    story = [Paragraph('Native C / TCC / ELF — PicoMite V8.00.00 RC7', styles['RC7H1']),
             Paragraph('PicoMite-V8.00.00-tcc-elf-RC7 — documentation supplement. '
                       'Main manual pages are preserved from the RC6 PDF; the appendix '
                       'is regenerated from the current repository Markdown.', styles['RC7Body'])]
    for path in SOURCES:
        story.append(Spacer(1, 12))
        story.append(Paragraph('Source: ' + html.escape(path), styles['RC7Small']))
        story.extend(markdown_story((root / path).read_text(encoding='utf-8'), styles))
    buf = io.BytesIO()
    document = SimpleDocTemplate(buf, pagesize=original.pages[0].mediabox.upper_right,
                                 leftMargin=18*mm, rightMargin=18*mm,
                                 topMargin=19*mm, bottomMargin=18*mm,
                                 title='PicoMite V8.00.00 native C/TCC/ELF RC7')
    document.build(story)
    buf.seek(0)
    appendix = PdfReader(buf)
    writer = PdfWriter()
    for page in original.pages[:cutoff]:
        writer.add_page(page)
    for page in appendix.pages:
        writer.add_page(page)
    writer.add_metadata({'/Title': 'PicoMite V8.00.00 native C/TCC/ELF RC7',
                         '/Subject': 'RC7 release notes and native C manual'})
    out.parent.mkdir(parents=True, exist_ok=True)
    with out.open('wb') as f:
        writer.write(f)
    print(f'Preserved {cutoff} upstream pages; generated {len(appendix.pages)} appendix pages')
    print('PDF:', out)


if __name__ == '__main__':
    main()
