#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""从 Arduino sketch 里抽出 web 页面的 HTML（html = "..." / html += "..." 序列），
把 C++ 拼接里的动态表达式换成 {{占位符}}，交 IDF 版 http 服务器在请求时填。

做法：先把已知表达式整体替换成 \x01NAME\x02 标记（避免表达式里的引号被当成页面文本），
再按 C++ 字符串拼接规则拆开。

用法: python extract_pages.py <sketch.ino> <输出目录>
"""
import re
import sys
import pathlib

SRC = pathlib.Path(sys.argv[1])
OUT = pathlib.Path(sys.argv[2])
OUT.mkdir(parents=True, exist_ok=True)
lines = SRC.read_text(encoding='utf-8', errors='replace').split('\n')

HANDLERS = ['handleConfigIndex', 'handleRoot', 'handleJoystick']

# C++ 表达式 -> 占位符名（名字要和 web.cc 里 page() 的替换表一致）
EXPR_MAP = {
    'modeBtnText': 'MODE_BTN_TEXT',
    'String(pwmLocked ? "locked" : "")': 'LOCK_CLASS',
    '(pwmLocked ? "已锁定" : "点击锁定")': 'LOCK_TEXT',
    'String(currentPWM)': 'PWM',
    '(pwmLocked ? "disabled" : "")': 'PWM_DISABLED',
    'String(leftFactor * 100)': 'LEFT_PCT',
    'String(leftFactor, 2)': 'LEFT_F',
    'String(rightFactor * 100)': 'RIGHT_PCT',
    'String(rightFactor, 2)': 'RIGHT_F',
    'String(currentMotorMode == MODE_SLEEP ? "active" : "")': 'ACTIVE_SLEEP',
    'String(currentMotorMode == MODE_WIGGLE ? "active" : "")': 'ACTIVE_WIGGLE',
    'String(currentMotorMode == MODE_CURIOUS ? "active" : "")': 'ACTIVE_CURIOUS',
    'String(currentMotorMode == MODE_DANCE ? "active" : "")': 'ACTIVE_DANCE',
    '(currentMotorMode == MODE_CLOCK || currentMotorMode == MODE_WEATHER_CLOCK) ? "active" : ""':
        'MODE_CLOCK_ACTIVE',
    '(currentMotorMode == MODE_WEATHER_CLOCK) ? "天气时钟" : "时钟模式"': 'WEATHER_CLOCK_LABEL',
    'String(lightState ? "关灯" : "开灯")': 'LIGHT_TEXT',
    'String(isCyclops ? "独眼" : "双眼")': 'CYCLOPS_TEXT',
    'String(curiousMode ? "好奇开" : "好奇关")': 'CURIOUS_TEXT',
    'String(autoBlinkMode ? "眨眼开" : "眨眼关")': 'BLINK_TEXT',
    'String(sweatMode ? "出汗开" : "出汗关")': 'SWEAT_TEXT',
    'String(currentMood == MOOD_DEFAULT ? "active" : "")': 'ACTIVE_MOOD_DEFAULT',
    'String(currentMood == MOOD_TIRED ? "active" : "")': 'ACTIVE_MOOD_TIRED',
    'String(currentMood == MOOD_ANGRY ? "active" : "")': 'ACTIVE_MOOD_ANGRY',
    'String(currentMood == MOOD_HAPPY ? "active" : "")': 'ACTIVE_MOOD_HAPPY',
    'String(turnDelay)': 'TURN_MS',
    'String(moveDelay)': 'MOVE_MS',
}

MARK_A, MARK_B = '\x01', '\x02'


def norm(s):
    return re.sub(r'\s+', ' ', s)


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


def premark(rhs):
    """把已知动态表达式换成标记，返回 (标记化后的串, 未识别列表)。"""
    unknown = []
    # 长的先替换，避免短表达式先命中把长的拆坏
    for src in sorted(EXPR_MAP, key=len, reverse=True):
        rhs = rhs.replace(src, MARK_A + EXPR_MAP[src] + MARK_B)
    return rhs, unknown


def parse_concat(expr):
    """把 C++ 字符串拼接拆成 [('lit', 文本) | ('expr', 源码)]；标记原样留在 expr 里。"""
    parts, buf = [], []
    i, n = 0, len(expr)
    lit = False
    litbuf = []
    while i < n:
        c = expr[i]
        if lit:
            if c == '\\' and i + 1 < n:
                nxt = expr[i + 1]
                litbuf.append({'n': '\n', 't': '\t', '"': '"', "'": "'", '\\': '\\'}.get(nxt, nxt))
                i += 2
                continue
            if c == '"':
                parts.append(('lit', ''.join(litbuf)))
                litbuf = []
                lit = False
                i += 1
                continue
            litbuf.append(c)
            i += 1
            continue
        if c == '"':
            parts.append(('expr', norm(''.join(buf)).strip().strip('+')))
            buf = []
            lit = True
            i += 1
            continue
        buf.append(c)
        i += 1
    parts.append(('expr', norm(''.join(buf)).strip().strip('+')))
    return [p for p in parts if p[1] != '' or p[0] == 'lit']


def render(items, unknown):
    out = []
    for kind, val in items:
        if kind == 'lit':
            out.append(val)
            continue
        s = val.strip()
        if s in EXPR_MAP:
            out.append('{{' + EXPR_MAP[s] + '}}')
        elif s.startswith(MARK_A) and s.endswith(MARK_B):
            out.append('{{' + s[1:-1] + '}}')
        else:
            unknown.append(s)
            out.append('')
    return ''.join(out)


for name in HANDLERS:
    s = find_func(name)
    if s is None:
        print('未找到', name)
        continue
    html_parts, dyn, mixed, unknown = [], [], [], []
    for lineno, ln in func_body(s):
        st = ln.strip()
        m = re.match(r'html\s*\+?=\s*(.*?);\s*(//.*)?$', st)
        if m:
            marked, _ = premark(m.group(1).strip())
            items = parse_concat(marked)
            html_parts.append(render(items, unknown))
            if any(k == 'expr' for k, _ in items):
                mixed.append((lineno, st))
            continue
        if st.startswith('//') or st == '':
            continue
        if re.match(r'(if|else|for|while|switch|case|break)\b', st) or st.startswith('String html'):
            dyn.append((lineno, st))

    joined = ''.join(html_parts)
    (OUT / (name + '.html.partial')).write_text(joined, encoding='utf-8')
    (OUT / (name + '.dynamic.txt')).write_text(
        '\n'.join('L%d: %s' % (a, b) for a, b in dyn), encoding='utf-8')
    (OUT / (name + '.mixed.txt')).write_text(
        '\n'.join('L%d: %s' % (a, b) for a, b in mixed), encoding='utf-8')
    print('%s: HTML %d 字符，动态行 %d 条，带变量拼接 %d 条' % (name, len(joined), len(dyn), len(mixed)))
    if unknown:
        print('  !! 未识别的表达式（要在 EXPR_MAP 里补一条）:')
        for u in dict.fromkeys(unknown):
            print('    ', u)