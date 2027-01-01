#!/bin/bash
# Builds OrbitLink.apk with the tools that come with Android Studio. Usage: ./build.sh
set -euo pipefail
cd "$(dirname "$0")"
SDK="${ANDROID_HOME:-$HOME/Library/Android/sdk}"
export JAVA_HOME="${JAVA_HOME:-/Applications/Android Studio.app/Contents/jbr/Contents/Home}"
TOOLS="$(ls -d "$SDK"/build-tools/* | sort -V | tail -1)"; JAR="$(ls -d "$SDK"/platforms/android-*/android.jar | sort -V | tail -1)"
rm -rf build; mkdir -p build/gen build/classes build/dex
"$TOOLS/aapt2" compile --dir res -o build/res.zip
"$TOOLS/aapt2" link -o build/base.apk -I "$JAR" --manifest AndroidManifest.xml --java build/gen --min-sdk-version 26 --target-sdk-version 36 --version-code 7 --version-name 1.5.1 build/res.zip
"$JAVA_HOME/bin/javac" -nowarn --release 17 -classpath "$JAR" -d build/classes $(find src build/gen -name '*.java')
"$TOOLS/d8" --release --min-api 26 --lib "$JAR" --output build/dex $(find build/classes -name '*.class')
(cd build/dex && zip -q ../base.apk classes.dex)
"$TOOLS/zipalign" -f -p 4 build/base.apk build/aligned.apk
# Android's standard key for apps you build yourself, the same one Android Studio uses
KEY="$HOME/.android/debug.keystore"
"$TOOLS/apksigner" sign --ks "$KEY" --ks-pass pass:android --key-pass pass:android --out OrbitLink.apk build/aligned.apk
rm -f OrbitLink.apk.idsig
"$TOOLS/apksigner" verify --verbose OrbitLink.apk | grep -E '^Verifies|v[23] scheme.*true'
echo "Built $(pwd)/OrbitLink.apk"
