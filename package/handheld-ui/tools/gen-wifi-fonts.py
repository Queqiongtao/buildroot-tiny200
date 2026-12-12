#!/usr/bin/env python3
"""Generate MiSans subsets and two <1 MiB bitmap CJK fallback fonts.
Usage: python3 .../gen-wifi-fonts.py --converter /path/to/lv_font_conv.js
Run from the Buildroot root; font sources are in output/assets/fonts.
"""
import argparse
import pathlib
import re
import subprocess
p=argparse.ArgumentParser();p.add_argument('--converter',required=True);a=p.parse_args()
src=pathlib.Path('package/handheld-ui/src')
sources=[p for p in src.rglob('*') if p.suffix in ('.c','.h','.inc') and not p.name.startswith(('font_','img_','wallpaper_'))]
text=''.join(p.read_text() for p in sources)
symbols=''.join(sorted(set(c for c in text if ord(c)>127)))
for size in (16,18,24,28):
    path=src/f'font_mi_{size}.c'
    header=next((line for line in path.read_text().splitlines() if '--symbols ' in line), '')
    old=header.split('--symbols ',1)[1].split(' --no-compress',1)[0] if header else ''
    union=''.join(sorted(set(old+symbols)))
    subprocess.run(['node',a.converter,'--size',str(size),'--bpp','4','--format','lvgl','--font','output/assets/fonts/'+('MiSans-DemiBold.ttf' if size==24 else 'MiSans-Medium.ttf' if size==28 else 'MiSans-Regular.ttf'),'--range','0x20-0x7F','--symbols',union,'--no-compress','--no-prefilter','--lv-include','lvgl.h','--lv-font-name',f'ui_font_mi_{size}','-o',str(path)],check=True)
for suffix,ranges in [('a','0x3400-0x4dbf,0x4e00-0x67ff'),('b','0x6800-0x9fff,0x3000-0x303f,0xff00-0xffef')]:
    path=src/f'font_cjk_{suffix}.c'
    subprocess.run(['node',a.converter,'--size','18','--bpp','2','--format','lvgl','--font','output/assets/fonts/MiSans-Regular.ttf','--range',ranges,'--no-kerning','--no-compress','--no-prefilter','--lv-include','lvgl.h','--lv-font-name',f'ui_font_cjk_{suffix}','-o',str(path)],check=True)
    bitmap=path.read_text().split('glyph_bitmap[] = {',1)[1].split('};',1)[0]
    assert len(re.findall(r'0x[0-9a-fA-F]+',bitmap)) < 1024*1024, 'LVGL bitmap index overflow'
    if suffix=='a':
        s=path.read_text().replace('#include "lvgl.h"','#include "lvgl.h"\nLV_FONT_DECLARE(ui_font_cjk_b);')
        s=s.replace('.fallback = NULL','.fallback = &ui_font_cjk_b')
        path.write_text(s)

for path in src.glob("font_*.c"):
    path.write_text(path.read_text().rstrip()+"\n")
