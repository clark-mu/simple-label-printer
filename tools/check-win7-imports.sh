#!/usr/bin/env bash
set -euo pipefail

exe="${1:?usage: check-win7-imports.sh <exe>}"
OBJDUMP="${OBJDUMP:-objdump}"

if [ ! -f "$exe" ]; then
    echo "missing exe: $exe" >&2
    exit 2
fi

info="$("$OBJDUMP" -p "$exe")" || {
    echo "objdump failed on $exe" >&2
    exit 1
}

fail=0
allowed=" kernel32.dll user32.dll gdi32.dll comctl32.dll shell32.dll comdlg32.dll winspool.drv imm32.dll msvcrt.dll "

while IFS= read -r dll; do
    [ -n "$dll" ] || continue
    lower="$(printf '%s' "$dll" | tr '[:upper:]' '[:lower:]')"
    case "$lower" in
        *libgcc*|*libstdc++*|*libwinpthread*)
            echo "禁止的运行时 DLL 导入: $dll" >&2
            fail=1
            ;;
    esac
    case "$allowed" in
        *" $lower "*) ;;
        *)
            echo "禁止的 DLL 导入: $dll" >&2
            fail=1
            ;;
    esac
done < <(printf '%s\n' "$info" | awk '/DLL Name:/{print $3}')

forbidden=(
    GetDpiForWindow
    GetDpiForSystem
    GetDpiForMonitor
    SetProcessDpiAwareness
    SetProcessDpiAwarenessContext
    SetThreadDpiAwarenessContext
    GetSystemMetricsForDpi
    AdjustWindowRectExForDpi
    EnableNonClientDpiScaling
    GetSystemTimePreciseAsFileTime
    GetThreadDescription
    SetThreadDescription
    GetPackageFullName
    GetCurrentPackageFullName
)

for symbol in "${forbidden[@]}"; do
    if printf '%s\n' "$info" | grep -qE "[[:space:]]${symbol}([[:space:]]|$)"; then
        echo "禁止的 Win7 之后 API 导入: $symbol" >&2
        fail=1
    fi
done

if [ "$fail" -ne 0 ]; then
    exit 1
fi
echo "Win7 导入检查通过。"
