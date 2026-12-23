#!/usr/bin/env python3
"""Builds the PDF manual of Cobalt8M Controller from docs/manual.txt (sections start with '# ', bullets with '- ').
Usage: python3 tools/make_manual.py <ignored> <docs/manual.txt> <out.pdf>      Needs: pip install reportlab"""
import sys, re
from reportlab.lib import colors
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.units import mm
from reportlab.platypus import SimpleDocTemplate, Paragraph, Spacer, ListFlowable, ListItem

_, txt, out = sys.argv[1:4]
h1 = ParagraphStyle('h1', fontName='Helvetica-Bold', fontSize=22, leading=27, textColor=colors.HexColor('#1B0264'), spaceAfter=6)
h2 = ParagraphStyle('h2', fontName='Helvetica-Bold', fontSize=13, textColor=colors.HexColor('#7900E3'), spaceBefore=12, spaceAfter=4)
body = ParagraphStyle('b', fontName='Helvetica', fontSize=10, leading=13.5, spaceAfter=4)
esc = lambda s: s.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;')
story = [Paragraph('Cobalt8M Controller', h1), Paragraph('Studio 87. Version 0.3.0. Free and open source (AGPL-3.0-or-later).', body)]
sections, cur = [], None
for line in open(txt, encoding='utf-8').read().splitlines():
    if line.startswith('# '): cur = (line[2:].strip(), []); sections.append(cur)
    elif cur is not None: cur[1].append(line)
for title, lines in sections:
    story.append(Paragraph(esc(title), h2)); items = []; para = []
    def flush_para():
        global para
        if para: story.append(Paragraph(esc(' '.join(para)), body)); para = []
    def flush_items():
        global items
        if items: story.append(ListFlowable([ListItem(Paragraph(esc(i), body)) for i in items], bulletType='bullet', leftIndent=14)); items = []
    for l in lines:
        if l.startswith('- '): flush_para(); items.append(l[2:])
        elif not l.strip(): flush_para(); flush_items()
        else: flush_items(); para.append(l.strip())
    flush_para(); flush_items()
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
try:
    from tour_generic import gallery_story
    story += gallery_story(os.path.join(os.path.dirname(os.path.abspath(txt)), 'tour'), h2, body, esc)
except ImportError:
    pass
# every control with its MIDI address, straight from the map
import csv
from reportlab.platypus import Table, TableStyle, PageBreak
mp = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'map', 'params.csv')
cell = ParagraphStyle('c', parent=body, fontSize=8, leading=9.6, spaceAfter=0)
rows = [[Paragraph('<b>%s</b>' % t, cell) for t in ('Control', 'MIDI', 'Control', 'MIDI')]]
all_ = [(r['name'], 'CC %s' % r['a'] if r['kind'] == 'cc' else '%s / %s / %s' % (r['a'], r['b'], r['idx'])) for r in csv.DictReader(open(mp))]
half = (len(all_) + 1) // 2
for i in range(half):
    l = all_[i]; r = all_[i + half] if i + half < len(all_) else ('', '')
    rows.append([Paragraph(esc(x), cell) for x in (*l, *r)])
tb = Table(rows, colWidths=[42*mm, 45*mm, 42*mm, 45*mm], repeatRows=1)
tb.setStyle(TableStyle([('LINEBELOW', (0, 0), (-1, -1), 0.3, colors.HexColor('#dddddd')), ('TOPPADDING', (0, 0), (-1, -1), 1.2), ('BOTTOMPADDING', (0, 0), (-1, -1), 1.2)]))
story += [PageBreak(), Paragraph('All controls', h2), Paragraph('For your own controller or DAW templates. All of them are also automation parameters of the plugin. Three numbers mean four CC messages in this order: CC 99 = first number, CC 98 = second, CC 38 = the value, CC 6 = third.', body), tb]
SimpleDocTemplate(out, pagesize=A4, leftMargin=18*mm, rightMargin=18*mm, topMargin=16*mm, bottomMargin=16*mm, title='Cobalt8M Controller manual').build(story)
