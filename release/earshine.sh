#!/bin/sh
# Starts Earshine on Linux. What is missing would otherwise only be said in a terminal, and by the system in its own words.
here="$(dirname "$(readlink -f "$0")")"
program="$here/../lib/earshine/earshine"

sorry() {
    echo "$1" >&2
    if [ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] && [ ! -t 2 ]; then
        # The first one there is. Whether it was closed with a button or with Escape says nothing.
        if command -v zenity >/dev/null; then zenity --error --title=Earshine --no-markup --text="$1"
        elif command -v kdialog >/dev/null; then kdialog --title Earshine --error "$1"
        elif command -v notify-send >/dev/null; then notify-send -a Earshine Earshine "$1"
        elif command -v xmessage >/dev/null; then xmessage "$1"; fi 2>/dev/null
    fi
    exit 1
}

if [ "$(uname -m)" = x86_64 ] && ! grep -qm1 sse4_2 /proc/cpuinfo; then
    sorry "This processor is too old for Earshine. It needs SSE4.2, which Intel has had since 2008 and AMD since 2011."
fi
list="$(LD_TRACE_LOADED_OBJECTS=1 "$program" 2>&1)"
case "$list" in
*"GLIBC_"*"not found"*) sorry "This system is too old for Earshine. It needs Ubuntu 24.04, Debian 13, Fedora 40 or newer." ;;
*"not found"*)
    sorry "Earshine needs parts of the system that are not installed: $(echo "$list" | sed -n 's/^[[:space:]]*\([^ ]*\) => not found.*/\1/p' | tr '\n' ' ')" ;;
esac
"$program" "$@"
status=$?
# The only reason for 2 is that no window opened (see app/main.blood).
if [ $status = 2 ] && [ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]; then
    sorry "Earshine could not open its window. It needs Vulkan, which comes with the graphics driver or with the package mesa-vulkan-drivers."
fi
exit $status
