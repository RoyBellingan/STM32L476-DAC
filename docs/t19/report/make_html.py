#!/usr/bin/env python3
"""clampEField.md + data/clamp_data.json + page.html -> clampEField.html (one file, works offline).

    python3 docs/t19/report/make_html.py

The text is only in the .md. The pictures of the .md become interactive charts, and page.html adds the
widgets listed in WIDGETS at the end of their section. No library: the small Markdown subset is below.
"""
import base64, html, json, os, re
H = os.path.dirname(os.path.abspath(__file__))
WIDGETS = {'3.1': ['harm'], '3.2': ['model'], '3.3': ['leak'], '4.3': ['scatter'], '4.4': ['person', 'noise'], '4.5': ['usblog'], '4.6': ['lead'], '4.8': ['shape'],
           '8.2': ['power'], '9': ['tests']}


LINK = True                                      # §4.5 becomes a link to that part


def inline(s):
    keep = []

    def code(m):
        keep.append('<code>' + html.escape(m[1]) + '</code>')
        return f'\0{len(keep) - 1}\0'
    s = re.sub(r'`([^`]+)`', code, s)
    s = html.escape(s, quote=False)
    s = re.sub(r'\[([^\]]+)\]\(([^)]+)\)', r'<a href="\2">\1</a>', s)
    s = re.sub(r'\*\*(.+?)\*\*', r'<strong>\1</strong>', s)
    s = re.sub(r'(?<!</code> )(?<!\0 )§(\d+)(?:\.(\d+))?', lambda m: f'<a href="#s{m[1]}{"-" + m[2] if m[2] else ""}">{m[0]}</a>', s) if LINK else s
    s = re.sub(r'(?<!\w)\*([^*]+)\*(?!\w)', r'<em>\1</em>', s)
    s = re.sub(r'\b([EBI]) − ([VBO])\b', '\\1\u00a0−\u00a0\\2', s)
    s = re.sub(r'(\d) (%|mrad|mV|pF|GΩ|kΩ|A|Ah|s|°C|V|W|Hz|MB)(?![\w])', '\\1\u00a0\\2', s)
    return re.sub('\0(\\d+)\0', lambda m: keep[int(m[1])], s)


def convert(md):
    """-> title, status, [(number, heading, html)] for every ## section"""
    L = md.split('\n')
    out, sec, i, cur = [], [], 0, None
    title = status = None
    tail = []                                    # widgets that wait for the end of the subsection

    def flush():
        while tail:
            out.append(f'<div class="w" data-w="{tail.pop(0)}"></div>')
    while i < len(L):
        s = L[i]
        if not s.strip():
            i += 1
        elif s.startswith('# '):
            title = s[2:]
            i += 1
        elif s.startswith('##'):
            flush()
            lev, text = len(s) - len(s.lstrip('#')), s.lstrip('#').strip()
            num = re.match(r'([\d.]+?)\.? ', text)
            num = num[1] if num else ''
            if lev == 2:
                if cur:
                    sec.append((*cur, '\n'.join(out)))
                out = []
                cur = (num, re.sub(r'^[\d.]+ ', '', text))
            else:
                out.append(f'<h3 id="s{num.replace(".", "-") or "x" + str(i)}">{inline(text)}</h3>')
            tail += WIDGETS.get(num, [])
            i += 1
        elif s.startswith('!['):
            m = re.match(r'!\[([^\]]*)\]\(([^)]+)\)', s)
            f = os.path.basename(m[2])
            if f == 't19_wiring.png':
                b = base64.b64encode(open(os.path.join(H, m[2]), 'rb').read()).decode()
                out.append(f'<figure class="paper"><img alt="{html.escape(m[1])}" src="data:image/png;base64,{b}"></figure>')
            else:
                out.append(f'<div class="w" data-w="{f[3:-4]}" aria-label="{html.escape(m[1])}"></div>')
            i += 1
        elif s.startswith('|'):
            R = []
            while i < len(L) and L[i].startswith('|'):
                R.append([c.strip() for c in L[i].strip().strip('|').split('|')])
                i += 1
            head, body = R[0], R[2:]
            th = '<thead><tr>' + ''.join(f'<th>{inline(c)}</th>' for c in head) + '</tr></thead>' if any(head) else ''
            out.append('<div class="tw"><table>' + th + '<tbody>' + ''.join(
                '<tr>' + ''.join(f'<td>{inline(c)}</td>' for c in r) + '</tr>' for r in body) + '</tbody></table></div>')
        elif s.startswith('    '):
            c = []
            while i < len(L) and (L[i].startswith('    ') or not L[i].strip()):
                c.append(L[i][4:])
                i += 1
            out.append('<pre>' + html.escape('\n'.join(c).strip('\n')) + '</pre>')
        elif s.startswith('- '):
            out.append('<ul>')
            while i < len(L) and (L[i].startswith('- ') or L[i].startswith('  ')):
                t = L[i][2:]
                i += 1
                while i < len(L) and L[i].startswith('  '):
                    t += ' ' + L[i].strip()
                    i += 1
                out.append(f'<li>{inline(t)}</li>')
            out.append('</ul>')
        else:
            p = []
            while i < len(L) and L[i].strip() and not re.match(r'(#|\||- |    |!\[)', L[i]):
                p.append(L[i].strip())
                i += 1
            t = inline(' '.join(p))
            if status is None:
                status = re.sub(r'^<strong>Status ([^:]*):\s*(.)(.*)</strong>$', lambda m: f'{m[2].upper()}{m[3]} <span class="dt">Status {m[1]}</span>', t)
            elif cur:
                out.append(f'<p>{t}</p>')
            else:
                tail_intro.append(f'<p>{t}</p>')
    flush()
    sec.append((*cur, '\n'.join(out)))
    return title, status, sec


tail_intro = []
if __name__ == '__main__':
    title, status, sec = convert(open(f'{H}/clampEField.md').read())
    body = ''.join(f'<section id="s{n}"><h2>{n}. {inline(t)}</h2>{h}</section>\n' for n, t, h in sec)
    nav = ''.join(f'<a href="#s{n}">{html.escape(t)}</a>' for n, t, _ in sec)
    data = json.dumps(json.load(open(f'{H}/data/clamp_data.json')) | {'office': json.load(open(f'{H}/data/office_antennas.json')), 'day': json.load(open(f'{H}/data/day.json'))}, separators=(',', ':')).replace('</', '<\\/')
    p = open(f'{H}/page.html').read()
    for k, v in (('TITLE', html.escape(title)), ('STATUS', status), ('INTRO', ''.join(tail_intro)), ('NAV', nav), ('BODY', body), ('DATA', data)):
        assert p.count(f'%%{k}%%') >= 1, k
        p = p.replace(f'%%{k}%%', v)
    open(f'{H}/clampEField.html', 'w').write(p)
    print('clampEField.html', len(p) // 1024, 'KB,', len(sec), 'sections')
