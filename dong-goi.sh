#!/bin/bash
# Dong goi ca hai ban: bash dong-goi.sh  ->  obs/OBS-Plugins.zip va xscan/XScan-Plugins.zip
set -e
cd "$(dirname "$0")"
for d in obs xscan; do for p in aoe-multiview man-doc; do bash $d/$p/make-installer.sh; done; done
python -X utf8 - <<'P'
import zipfile
for d, name in (('obs', 'OBS'), ('xscan', 'XScan')):
    with zipfile.ZipFile(f'{d}/{name}-Plugins.zip', 'w', zipfile.ZIP_DEFLATED) as z:
        for f in (f'{name}-AOE-Multiview-Setup.exe', f'{name}-Man-Doc-Setup.exe'):
            z.write(f'{d}/{f}', f)
        guide = open(f'{d}/HUONG-DAN.txt', encoding='utf-8').read().replace('\n', '\r\n')
        z.writestr('HUONG-DAN.txt', b'\xef\xbb\xbf' + guide.encode())
        z.write('LICENSE', 'LICENSE.txt')
P
ls -la obs/*.exe obs/*.zip xscan/*.exe xscan/*.zip
