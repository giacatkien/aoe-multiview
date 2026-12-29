#!/bin/bash
# Bien dich plugin va dong goi thanh XScan-AOE-Multiview-Setup.exe
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd -W)"; OUT="$ROOT/_build/out-xscan-aoe-multiview"
bash "$ROOT/xscan/aoe-multiview/build.sh" "$OUT"
cd "$ROOT/xscan/aoe-multiview"
MSYS_NO_PATHCONV=1 /c/Windows/Microsoft.NET/Framework64/v4.0.30319/csc.exe /nologo /utf8output /codepage:65001 /target:winexe /optimize+ \
  "/out:$ROOT/xscan/XScan-AOE-Multiview-Setup.exe" "/win32manifest:installer.manifest" "/win32icon:icon.ico" \
  "/resource:$OUT/aoe-multiview.dll,plugin.dll" /r:System.Windows.Forms.dll /r:System.Drawing.dll Installer.cs
ls -la "$ROOT/xscan/XScan-AOE-Multiview-Setup.exe"
