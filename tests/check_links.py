#!/usr/bin/env python3
"""Check local Markdown/HTML links and stale references to the removed documentation tree."""
from pathlib import Path
import re
import sys
from urllib.parse import unquote

ROOT = Path(__file__).resolve().parents[1]
SKIP_ROOT = {'build', '__pycache__'}
LINK_EXTENSIONS = {'.md', '.html', '.htm'}
TEXT_EXTENSIONS = LINK_EXTENSIONS | {
    '.txt', '.py', '.ps1', '.cpp', '.hpp', '.h', '.in', '.sh', '.cmake', '.xml',
}
SCHEME = re.compile(r'^[A-Za-z][A-Za-z0-9+.-]+:')
FENCED = re.compile(r'^(\s*)(```|~~~)')
INLINE_LINK = re.compile(r'!?\[[^\]\n]*\]\(([^)\n]+)\)')
REF_LINK = re.compile(r'^\s{0,3}\[[^\]\n]+\]:\s*(\S+)', re.M)
HTML_LINK = re.compile(r'(?:href|src)\s*=\s*["\']([^"\']+)["\']', re.I)
DOCS_REF = re.compile(r'(?<![A-Za-z0-9_.-])docs[/\\]')


def source_files(extensions):
    files = []
    for path in sorted(ROOT.rglob('*')):
        if not path.is_file():
            continue
        rel = path.relative_to(ROOT)
        if rel.parts[0] in SKIP_ROOT or rel.parts[0] == '.git' or '__pycache__' in rel.parts:
            continue
        if path.suffix.lower() in extensions:
            files.append((path, rel))
    return files


def strip_fences(text):
    lines = []
    fence = None
    for line in text.splitlines(keepends=True):
        m = FENCED.match(line)
        if m:
            marker = m.group(2)
            if fence is None:
                fence = marker
            elif fence == marker:
                fence = None
            lines.append('\n' if line.endswith('\n') else '')
            continue
        lines.append(('\n' if line.endswith('\n') else '') if fence else line)
    return ''.join(lines)


def normalize_target(raw):
    raw = raw.strip()
    if raw.startswith('<') and '>' in raw:
        target = raw[1:raw.index('>')]
    else:
        target = raw.split(None, 1)[0] if raw else ''
    target = unquote(target)
    if not target or target.startswith(('#', '//')) or SCHEME.match(target):
        return None
    if any(ch in target for ch in '{}*$<>|'):
        return None
    path = target.split('#', 1)[0].split('?', 1)[0]
    return path or None


def exists_local(source, target):
    if target.startswith('/'):
        candidate = ROOT / target.lstrip('/')
    else:
        candidate = (source.parent / target).resolve()
    return candidate.exists()


def main():
    errors = []
    for path, rel in source_files(LINK_EXTENSIONS):
        try:
            text = path.read_text('utf8')
        except UnicodeDecodeError:
            continue
        if path.suffix.lower() in {'.md', '.html', '.htm'}:
            scan = strip_fences(text)
        else:
            scan = text
        matches = []
        for regex in (INLINE_LINK, REF_LINK, HTML_LINK):
            for m in regex.finditer(scan):
                line = scan.count('\n', 0, m.start()) + 1
                matches.append((line, m.group(1)))
        for line, raw in matches:
            target = normalize_target(raw)
            if target is None:
                continue
            if not exists_local(path, target):
                errors.append(f'{rel.as_posix()}:{line}: broken local link: {raw.strip()}')

    for path, rel in source_files(TEXT_EXTENSIONS):
        try:
            text = path.read_text('utf8')
        except UnicodeDecodeError:
            continue
        for m in DOCS_REF.finditer(text):
            line = text.count('\n', 0, m.start()) + 1
            errors.append(f'{rel.as_posix()}:{line}: reference to removed documentation directory')

    if errors:
        print('\n'.join(errors))
        print(f'check_links FAILED: {len(errors)} problem(s)')
        return 1
    print('check_links OK')
    return 0


if __name__ == '__main__':
    sys.exit(main())
