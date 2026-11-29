#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""从 Arduino sketch 里抽出 web 页面的 HTML（html = "..." / html += "..." 序列），
动态控制流（if/for/else）单独标出来，方便移植到 IDF 版。

用法: python extract_pages.py <sketch.ino> <输出目录>
"""
import re
import sys
import pathlib

SRC = pathlib.Path(sys.argv[1])
OUT = pathlib.Path(sys.argv[2])
OUT.mkdir(parents=True, exist_ok=True)
text = SRC.read_text(encoding='utf-8', errors='replace')
lines = text.split('\n')

HANDLERS = ['handleConfigIndex', 'handleRoot', 'handleJoystick']


def find_func(name):
    for i, ln in enumerate(lines):
        if re.match(r'void\s+' + name + r'\s*\(', ln):
            return i
    return None


def func_body(start):
    depth = 0
    began = False
    out = []
    for i in range(start, len(lines)):
        ln = lines[i]
        depth += ln.count('{') - ln.count('}')
        if '{' in ln:
            began = True
        out.append((i + 1, ln))
        if began and depth <= 0:
            break
    return out


for name in HANDLERS:
    s = find_func(name)
    if s is None:
        print('未找到', name)
        continue
    body = func_body(s)
    html_parts = []
    dyn = []
    mixed = []
    for lineno, ln in body:
        st = ln.strip()
        # html += "...";  // 允许行尾注释
        m = re.match(r'html\s*\+?=\s*"(.*)"\s*;\s*(//.*)?$', st)
        if m:
            html_parts.append(m.group(1))
            continue
        if st.startswith('//') or st == '':
            continue
        if re.match(r'html\s*\+=', st):
            # 带变量的拼接（三元表达式等），生成占位符交给人处理
            if 'MODE_CLOCK' in st and 'active' in st:
                html_parts.append('{{MODE_CLOCK_ACTIVE}}')
            elif 'WEATHER_CLOCK' in st:
                html_parts.append('{{WEATHER_CLOCK_LABEL}}')
            else:
                html_parts.append('')
            mixed.append((lineno, st))
            continue
        if re.match(r'(if|else|for|while|switch|case|break)\b', st) or st.startswith('String html'):
            dyn.append((lineno, st))
    joined = ''.join(html_parts).replace('\\"', '"').replace("\\'", "'")
    (OUT / f'{name}.html.partial').write_text(joined, encoding='utf-8')
    (OUT / f'{name}.dynamic.txt').write_text(
        '\n'.join(f'L{a}: {b}' for a, b in dyn), encoding='utf-8')
    (OUT / f'{name}.mixed.txt').write_text(
        '\n'.join(f'L{a}: {b}' for a, b in mixed), encoding='utf-8')
    print(f'{name}: HTML {len(joined)} 字符，动态行 {len(dyn)} 条，带变量的拼接 {len(mixed)} 条')
