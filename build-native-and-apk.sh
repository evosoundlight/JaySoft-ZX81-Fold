#!/usr/bin/env bash
# Build from corresponding source; no official signing material required.
set -euo pipefail
cd "$(dirname "$0")"
: "${ANDROID_HOME:?Set ANDROID_HOME to your Android SDK}"
ndk="$ANDROID_HOME/ndk/28.2.13676358"
tc="$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin"
test -x "$tc/clang"
r="${JAYSOFT_NATIVE_BUILD_DIR:-$PWD/.native-build}"
mkdir -p "$r/u18" "$r/template" "$r/upstream"
# Match qualification include paths when requested; never change header bytes.
cp third-party/chips/z80.h "$r/upstream/z80.h"
test "$(git hash-object third-party/chips/z80.h)" = 055d581d6b7042dee217908566a772a4502d8b12
for pair in 'derive-floooh-halt-next-pc.py z80.h' 'generate-floooh-intents.py intents.h' 'generate-floooh-boundaries.py boundaries.h' 'generate-floooh-io-setup.py io-setup.h'; do
  read -r script out <<< "$pair"
  python3 "clean-slate/tests/$script" "$r/upstream/z80.h" "$r/u18/$out"
done
python3 clean-slate/compiled/derive-portable-cpu.py clean-slate/native-bus-bridge.c "$r/portable-cpu.c"
python3 - "$r" <<'PY'
import pathlib,sys,base64,re,hashlib
r=pathlib.Path(sys.argv[1])
s=pathlib.Path('clean-slate/compiled/derive-cold-machine.py').read_text()
a=s.index('void* zx_create(void){')
b=s.index("\n'''",a)
constructor=s[a:b]
assert 'irq_handover_init(&st->handover,z80_init(&st->cpu));' in constructor
assert 'st->handover.machine.phase.complete_irq=true;' in constructor
with (r/'portable-cpu.c').open('a') as f:f.write('\n'+constructor+'\n')
rom=base64.b64decode(re.search(r"const ROM_B64 = '([^']+)'",pathlib.Path('app/src/main/assets/index.html').read_text()).group(1))
assert len(rom)==8192 and hashlib.sha256(rom).hexdigest()=='14ad84f4243efcd41587ff46ab932d11087043e8d455a1ed2a227b9657828dfa'
assert rom==pathlib.Path('ROM-SOURCE/zx81.rom').read_bytes()
(r/'sinclair.rom').write_bytes(rom)
PY
cat clean-slate/native-hmi/direct-load.c.inc clean-slate/native-hmi/save-name.c.inc >> "$r/portable-cpu.c"
"$tc/clang" --target=x86_64-linux-gnu -std=c11 -O3 -fPIC -flto=thin -I"$r/u18" -Iclean-slate -c "$r/portable-cpu.c" -o "$r/host-cpu.o"
"$tc/clang++" --target=x86_64-linux-gnu -std=c++20 -O3 -DF037_DIRECT_J1 -DF037_SAVE_H2 -DF037_WORKSHOP_W1 -DBC024B_ROM_REUSE -flto=thin --ld-path="$tc/ld.lld" -stdlib=libstdc++ clean-slate/native-hmi/capture-workshop-template.cpp "$r/host-cpu.o" -o "$r/capture-template"
"$r/capture-template" "$r/sinclair.rom" "$r/template"
echo "27fc102f52824131bcd4fd7c7c82fb0c3eb9ff350ec97d6380f418c78c0ce164  $r/template/reference.p" | sha256sum -c -
python3 - "$r/template/reference.p" <<'PY'
import pathlib,sys,base64
b=pathlib.Path(sys.argv[1]).read_bytes()
p=pathlib.Path('app/src/main/java/com/zx81fold/emulator/WorkshopTemplate.java')
p.write_text('package com.zx81fold.emulator;\nfinal class WorkshopTemplate { static byte[] image(){return java.util.Base64.getDecoder().decode("'+base64.b64encode(b).decode()+'");}}\n')
PY
mkdir -p app/src/main/jniLibs/arm64-v8a
lib=app/src/main/jniLibs/arm64-v8a/libzx81machine.so
"$tc/aarch64-linux-android26-clang" -std=c11 -O3 -flto=thin -fPIC -I"$r/u18" -Iclean-slate -c "$r/portable-cpu.c" -o "$r/arm64-cpu.o"
"$tc/aarch64-linux-android26-clang++" -std=c++20 -O3 -fPIC -flto=thin -I"$r/upstream" -c clean-slate/native-hmi/workshop-decimal.cpp -o "$r/arm64-decimal.o"
"$tc/aarch64-linux-android26-clang++" -std=c++20 -O3 -DF037_DIRECT_J1 -DF037_SAVE_H2 -DF037_WORKSHOP_W1 -DBC024B_ROM_REUSE -flto=thin -fPIC -shared -static-libstdc++ -Wl,-z,max-page-size=16384 clean-slate/native-hmi/native-session.cpp "$r/arm64-cpu.o" "$r/arm64-decimal.o" -o "$lib"
"$tc/llvm-readelf" -h "$lib" | grep AArch64
# No private signing material required or distributed. Debug is for local use.
unset ZX81_KEYSTORE_PATH ZX81_KEYSTORE_PASSWORD ZX81_KEY_ALIAS ZX81_KEY_PASSWORD
gradle --no-daemon :app:assembleRelease
