#!/bin/bash
# Bien dich plugin va dong goi thanh XScan-Man-Doc-Setup.exe
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd -W)"; OUT="$ROOT/_build/out-xscan-man-doc"
bash "$ROOT/xscan/man-doc/build.sh" "$OUT"
cd "$ROOT/xscan/man-doc"
MSYS_NO_PATHCONV=1 /c/Windows/Microsoft.NET/Framework64/v4.0.30319/csc.exe /nologo /utf8output /codepage:65001 /target:winexe /optimize+ \
  "/out:$ROOT/xscan/XScan-Man-Doc-Setup.exe" "/win32manifest:installer.manifest" "/win32icon:icon.ico" \
  "/resource:$OUT/man-doc-916.dll,plugin.dll" /r:System.Windows.Forms.dll /r:System.Drawing.dll Installer.cs
ls -la "$ROOT/xscan/XScan-Man-Doc-Setup.exe"
