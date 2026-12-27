#!/usr/bin/env python3
"""Каталог блоков и текстов ошибок для страницы «Диагностика» из СВОИХ файлов SGBD.

python catalog.py ECU_DIR TEXTS_DIR OUT_DIR
  ECU_DIR    папка EDIABAS\\Ecu (T_GRTB.prg и SGBD блоков), только чтение
  TEXTS_DIR  index.tsv (номер, SGBD, немецкий) и done/*.tsv (номер, русский, английский), fixes.tsv (немецкий, рус, англ)
  OUT_DIR    ecu.txt и dtc/<SGBD>.txt для /mnt/hbdebug/diag
Результат содержит данные BMW: только для личной сборки, в публичный репозиторий не класть."""
import os, re, sys
from pathlib import Path
sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).parent))
import prg
sys.stdout.reconfigure(encoding='utf-8')

# Адреса 12, 18, 29: у других серий десятки моторных и тормозных SGBD, здесь нужны только E60.
E60_ONLY = {'12', '18', '29'}


def norm(code, text):
    """Немецкий текст без номера кода в начале: так же, как строки готовились к переводу."""
    s = re.sub(r'\s+', ' ', text).strip()
    return re.sub(r'^(0x)?' + re.escape(code[2:].upper()) + r'\s*[-:]?\s*', '', s, flags=re.I).strip()


def addresses(core):
    return {m.upper() for m in re.findall(r'\{0x([0-9A-Fa-f]{2}), "', core.read_text(encoding='utf-8'))}


def main():
    ecu, texts, out = map(Path, sys.argv[1:4])
    asked = addresses(Path(__file__).parents[1] / 'src/dg_core.h')
    have = {f.lower(): f for f in os.listdir(ecu)}
    de = {}
    for line in (texts / 'index.tsv').read_text(encoding='utf-8').splitlines():
        n, _, g = line.split('\t')
        de[n] = g
    tr = {}
    for f in sorted((texts / 'done').glob('*.tsv')):
        for line in f.read_text(encoding='utf-8').splitlines():
            n, ru, en = line.split('\t')
            tr[de[n]] = (ru.strip(), en.strip())
    if (texts / 'fixes.tsv').exists():
        for line in (texts / 'fixes.tsv').read_text(encoding='utf-8').splitlines():
            g, ru, en = line.split('\t')
            assert g in tr, g
            tr[g] = (ru, en)
    rows, names, missing = [], {}, set()
    for key, sgbd, _, series, _ in prg.tables(str(ecu / have['t_grtb.prg']))['ZUORDNUNGSTABELLE'][1:]:
        addr, var, diag = key[:2].upper(), key[3:7], key[-4:].upper()
        if addr not in asked or (addr in E60_ONLY and series != 'E60' and sgbd not in ('GS19',)
                                 and not (addr == '12' and sgbd == 'D62M57B0')):
            continue
        if sgbd.lower() + '.prg' not in have:
            missing.add(f'{addr} {diag} {sgbd}')
            continue
        v = var[1:3] if var.strip('.-') else '*'
        if v != '*' and not re.fullmatch('[0-9A-Z]{2}', v):
            print('непонятный вариант, пропущен:', key, sgbd)
            continue
        row = f'{addr}\t{diag}\t{v}\t{sgbd}'
        if row not in rows:
            rows.append(row)
        names[sgbd] = have[sgbd.lower() + '.prg']
    (out / 'dtc').mkdir(parents=True, exist_ok=True)
    total = done = size = 0
    part = []
    for sgbd, f in sorted(names.items()):
        lines, seen, hit = [], set(), 0
        for r in prg.tables(str(ecu / f)).get('FORTTEXTE', [[]])[1:]:
            if not re.fullmatch(r'0x[0-9A-Fa-f]{4}', r[0]) or r[0].upper() == '0XFFFF':
                continue
            code = r[0][2:].upper()
            g = norm(r[0], r[1])
            if code in seen or not g:
                continue
            seen.add(code)
            ru, en = tr.get(g, (g, ''))
            hit += g in tr
            lines.append(f'{code}\t{ru}\t{en}')
        data = ('\n'.join(lines) + '\n').encode() if lines else b''
        (out / 'dtc' / (sgbd + '.txt')).write_bytes(data)
        size += len(data); total += len(lines); done += hit
        if 0 < hit < len(lines): part.append(f'{sgbd} {hit}/{len(lines)}')
    (out / 'ecu.txt').write_bytes(('\n'.join(rows) + '\n').encode())
    print(f'блоков в таблице {len(rows)}, SGBD {len(names)}, кодов {total}, переведено {done}, {size // 1024} КБ')
    print('переведены не полностью:', ', '.join(part) or 'нет')
    print('нет файла SGBD:', ', '.join(sorted(missing)) or 'нет')


if __name__ == '__main__':
    main()
