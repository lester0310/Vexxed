#!/bin/sh
# Makes the key that signs the public Android builds. Run it once, and never again: Android installs an update only if it has the same
# key as the app that is there. See docs/notes/android.md.
#
#   tools/make_android_key.sh [FOLDER]
#
# keytool asks for a password. The key never belongs in the repository: whoever has both can make an update that Android takes for ours.
set -eu

folder="${1:-$HOME/.vexxed}"
key="$folder/vexxed-android.p12"
keytool="${JAVA_HOME:+$JAVA_HOME/bin/}keytool"

if [ -e "$key" ]; then
  echo "There is a key already: $key" >&2
  exit 1
fi
umask 077
mkdir -p "$folder"
if git -C "$folder" rev-parse --is-inside-work-tree > /dev/null 2>&1; then
  echo "$folder is inside a Git repository. Choose another folder." >&2
  exit 1
fi
"$keytool" -genkeypair -keystore "$key" -storetype PKCS12 -alias vexxed -keyalg RSA -keysize 4096 -validity 10000 -dname "CN=Vexxed"

cat << EOF

The key is $key
Keep a copy of it and of its password in a safe place. If one of them is lost, players must uninstall the app to get a new version,
which deletes their saved games.

For the builds on GitHub, add two secrets under Settings > Secrets and variables > Actions:
  ANDROID_KEYSTORE      the key as text, which this prints:  base64 < "$key"
  ANDROID_KEY_PASSWORD  its password
EOF
