#!/bin/bash
# Bien dich plugin va dong goi thanh AOE-Multiview-Setup.exe
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd -W)"; OUT="$ROOT/_build/out"
bash "$ROOT/src/build.sh" "$OUT"
cd "$ROOT/src"
MSYS_NO_PATHCONV=1 /c/Windows/Microsoft.NET/Framework64/v4.0.30319/csc.exe /nologo /utf8output /codepage:65001 /target:winexe /optimize+ \
  "/out:$ROOT/AOE-Multiview-Setup.exe" "/win32manifest:installer.manifest" "/win32icon:icon.ico" \
  "/resource:$OUT/aoe-multiview.dll,plugin.dll" /r:System.Windows.Forms.dll /r:System.Drawing.dll Installer.cs
ls -la "$ROOT/AOE-Multiview-Setup.exe"
