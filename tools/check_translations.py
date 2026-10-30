#!/usr/bin/env python3
"""Проверка словарей translations/*.tsv: покрытие строк B_TRANSLATE в
исходниках, одинаковые плейсхолдеры (%name%), нет табуляций/пустых значений."""
import glob, os, re, sys

root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
pat = re.compile(r'B_TRANSLATE\("((?:[^"\\]|\\.)*)"\)')
src = []
for f in sorted(glob.glob(os.path.join(root, "*.cpp"))):
    for m in pat.finditer(open(f, encoding="utf-8").read()):
        if m.group(1) not in src:
            src.append(m.group(1))

ph = lambda s: sorted(re.findall(r"%\w+%", s))
bad = 0
for tsv in sorted(glob.glob(os.path.join(root, "translations", "*.tsv"))):
    code = os.path.basename(tsv)[:-4]
    d = {}
    for ln, line in enumerate(open(tsv, encoding="utf-8").read().split("\n"), 1):
        if not line:
            continue
        parts = line.split("\t")
        if len(parts) != 2 or not parts[1].strip():
            print(f"[{code}] строка {ln}: нужен ровно один TAB и непустой перевод"); bad += 1; continue
        d[parts[0]] = parts[1]
    for s in src:
        if s not in d:
            print(f"[{code}] нет перевода: {s!r}"); bad += 1
        elif ph(s) != ph(d[s]):
            print(f"[{code}] не совпадают плейсхолдеры: {s!r} -> {d[s]!r}"); bad += 1
    for s in d:
        if s not in src:
            print(f"[{code}] лишняя строка (нет в исходниках): {s!r}"); bad += 1
print("строк в исходниках:", len(src), "| проблем:", bad)
sys.exit(1 if bad else 0)
