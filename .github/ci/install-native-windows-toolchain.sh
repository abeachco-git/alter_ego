#!/usr/bin/env bash
# Pinned, qualified Linux-hosted GCC win32/UCRT toolchain, CI only.
# Run in a disposable root-owned CI container, not on a developer workstation.
set -euo pipefail
tag=current-16-20261031-r0
asset=x-mingw64-win32-$tag.tar.zst
digest=2acd7b9f7ab2db7f9691463b0db6c5c7421c5faf2d5491293567e6239e8d5672
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
python3 - "$tmp/$asset" "$tag" "$asset" <<'PY'
import sys, urllib.request
path, tag, asset = sys.argv[1:]
urllib.request.urlretrieve(f"https://github.com/redpanda-cpp/mingw-lite/releases/download/{tag}/{asset}", path)
PY
echo "$digest  $tmp/$asset" | sha256sum -c -
mkdir "$tmp/parts"
tar --zstd -xf "$tmp/$asset" -C "$tmp/parts"
# Upstream target layers, same order as the successful qualification.
for layer in winpthreads mcfgthread headers gcc-lib gcc crt-target binutils; do
    mapfile -t dirs < <(find "$tmp/parts" -type d -path "*/$layer/usr/local")
    if [ "${#dirs[@]}" = 0 ] && { [ "$layer" = mcfgthread ] || [ "$layer" = winpthreads ]; }; then continue; fi
    test "${#dirs[@]}" = 1
    cp -a "${dirs[0]}/." /usr/local/
done
# Explicit compiler paths; no wrapper whose content could mask compiler identity in ccache.
for tool in gcc g++ windres objdump; do
    test -x "/usr/local/bin/x86_64-w64-mingw32-$tool"
done
/usr/local/bin/x86_64-w64-mingw32-g++ -v 2>&1 | tee "$tmp/compiler.txt"
grep -Fx 'Thread model: win32' "$tmp/compiler.txt"
cat > "$tmp/check.cpp" <<'CPP'
#include <thread>
#include <mutex>
int main(){ std::mutex m; std::thread t([&]{std::lock_guard<std::mutex> l(m);}); t.join(); }
CPP
/usr/local/bin/x86_64-w64-mingw32-g++ -std=c++17 -static -static-libgcc -static-libstdc++ "$tmp/check.cpp" -o "$tmp/check.exe" -Wl,-Map,"$tmp/check.map"
/usr/local/bin/x86_64-w64-mingw32-objdump -p "$tmp/check.exe" > "$tmp/imports"
grep -Ei 'DLL Name: (ucrtbase.dll|api-ms-win-crt-)' "$tmp/imports"
if grep -Ei 'DLL Name: (msvcrt.dll|libwinpthread-1.dll|libstdc\+\+-6.dll|libgcc_s_seh-1.dll)' "$tmp/imports"; then exit 1; fi
if grep -E 'lib(winpthread|pthread)\.a\(' "$tmp/check.map"; then exit 1; fi
# Retain existing command name for verifier/profiler callers, but configure
# the compiler itself with its actual path so ccache sees the compiler binary.
ln -sf /usr/local/bin/x86_64-w64-mingw32-objdump /usr/local/bin/x86_64-w64-mingw32ucrt-objdump
echo "AE_WINDOWS_NATIVE_THREADS=1" >> "$GITHUB_ENV"
echo "AE_WINDOWS_TOOLCHAIN_PREFIX=/usr/local/bin/x86_64-w64-mingw32" >> "$GITHUB_ENV"
echo "AE_WINDOWS_TOOLCHAIN_ID=mingw-lite-$tag-$digest" >> "$GITHUB_ENV"
