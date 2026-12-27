#!/usr/bin/env bash
# Static analysis of the three user-supplied EXEs with Ghidra headless. Nothing original is executed.
# Usage: GHIDRA_HOME=... JAVA_HOME=... tools/analysis/run_ghidra.sh   (Git Bash, from the repository root)
set -u
: "${GHIDRA_HOME:?}" "${JAVA_HOME:?}"
ROOT=$(cygpath -w "$PWD")
export PATH="$(cygpath -u "$JAVA_HOME")/bin:$PATH" GHIDRA_HEADLESS_MAXMEM=2G MSYS_NO_PATHCONV=1
mkdir -p analysis/decompilation
run() {
    local n=$1 dgroup=$2
    mkdir -p "analysis/ghidra/p$n"
    python tools/analysis/tdinfo.py "data/JJFILE$n.EXE" > "analysis/decompilation/jjfile$n.symbols.txt"
    cmd.exe /c "$(cygpath -w "$GHIDRA_HOME")\\support\\analyzeHeadless.bat" "$ROOT\\analysis\\ghidra\\p$n" "jill$n" \
        -import "$ROOT\\data\\JJFILE$n.EXE" -overwrite -scriptPath "$ROOT\\tools\\analysis\\ghidra" \
        -preScript ApplyTdinfo.java "$ROOT\\analysis\\decompilation\\jjfile$n.symbols.txt" "$dgroup" \
        -preScript FixSwitches.java \
        -postScript DumpDecompiled.java "$ROOT\\analysis\\decompilation\\jjfile$n.c" \
        -analysisTimeoutPerFile 300 > "analysis/ghidra/log$n.txt" 2>&1
    echo "episode $n: exit $?"
}
run 1 1dca & run 2 1d75 & run 3 1d75 & wait
grep -hE 'TDINFO applied|Switches:|UNRESOLVED|Decompiled|ERROR' analysis/ghidra/log?.txt
