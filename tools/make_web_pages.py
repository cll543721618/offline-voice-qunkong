#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""把抽出来的 HTML 片段打包成 C++ 头（原始字符串字面量），供 IDF 版 http 服务器直接 send。

用法: python make_web_pages.py <pages_raw 目录> <输出 web_pages.h>
"""
import sys
import pathlib

RAW = pathlib.Path(sys.argv[1])
OUT = pathlib.Path(sys.argv[2])

HEADER_PREFIX = {
    'handleConfigIndex': "<!DOCTYPE html><html><meta charset='utf-8'>"
                         "<meta name='viewport' content='width=device-width,initial-scale=1'>",
    'handleRoot': "<!DOCTYPE html><html lang='zh-CN'>",
}
VARNAME = {
    'handleConfigIndex': 'kPageConfig',
    'handleRoot': 'kPageControl',
}

parts = ['// 由 tools/make_web_pages.py 从 QUNKONG2.2.ino 自动生成，不要手改',
         '// 页面里的 {{XXX}} 是运行期替换的占位符',
         '#pragma once',
         '#include <string>',
         '']

for name, var in VARNAME.items():
    p = RAW / f'{name}.html.partial'
    if not p.exists():
        print('缺少', p)
        continue
    html = HEADER_PREFIX[name] + p.read_text(encoding='utf-8')
    parts.append(f'// 原 Arduino 版 {name}()')
    parts.append(f'static const char {var}[] = R"HTMLPAGE({html})HTMLPAGE";')
    parts.append('')

OUT.write_text('\n'.join(parts), encoding='utf-8')
print(f'写出 {OUT}（{OUT.stat().st_size} 字节）')
