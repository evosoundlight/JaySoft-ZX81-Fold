# Build JaySoft ZX81 Fold 1.0

This is the corresponding source export for the official signed ARM64 version 1.0 (101), accepted on 8 December 2026. No signing secrets or development history are included.

## Requirements
Linux x86_64 host (or Linux environment on Windows), JDK 17, Gradle 8.13, Python 3, Git, GNU coreutils, C/C++ host development libraries (including libstdc++), Android SDK command-line tools, SDK platform 36, build-tools 35.0.0 and NDK 28.2.13676358. Set ANDROID_HOME; install SDK packages with sdkmanager. AGP 8.13.2 is pinned in build.gradle. Gradle may need internet access to resolve build tools.

## Build
From the extracted source directory:
```sh
sdkmanager 'platforms;android-36' 'build-tools;35.0.0' 'ndk;28.2.13676358'
bash build-native-and-apk.sh
```
The script derives the qualified 32-field native CPU bridge from the included upstream header, extracts and checks the ROM, regenerates the ROM-derived Workshop template, compiles the ARM64 native library, and assembles an unsigned release APK under app/build/outputs/apk/release/. No official signing key is needed. For an installable locally signed debug build after native generation, run gradle --no-daemon :app:assembleDebug. Local builds cannot replace the official signed installation unless signed with the same certificate. Keep private keys private.

The official binary was signed separately from the qualified native payload. A locally built APK is not guaranteed to be byte-identical to the signed APK. See SOURCE-MANIFEST.sha256 for the export inventory and RELEASE-PROVENANCE.txt for qualified inputs.

The original Open81 ROM assembly and GPL notice are included, together with the exact 8192-byte ROM. To assemble it independently install Pasmo and run `pasmo ROM-SOURCE/open81.asm open81.rom`; compare the resulting bytes to ROM-SOURCE/zx81.rom. The supplied release build uses the exact embedded ROM, not a newly assembled substitute.
