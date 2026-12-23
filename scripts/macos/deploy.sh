#!/bin/bash
set -euo pipefail

if [[ $# -lt 3 || $# -gt 5 || (${5:-} != "" && ${5:-} != "--apps-only") ]]; then
    echo "Usage: $0 <unsigned-directory> <dist-directory> <version> [identity] [--apps-only]" >&2
    exit 2
fi
unsigned=$1
dist=$2
version=$3
identity=${4:-}
apps_only=${5:-}
if [[ ! -d "$unsigned" ]]; then
    echo "Folder not found: $unsigned" >&2
    exit 2
fi
if [[ ! "$version" =~ ^[0-9][0-9a-zA-Z.+_-]*$ ]]; then
    echo "Invalid version: $version" >&2
    exit 2
fi
apps=()
for app in "$unsigned"/*.app; do
    if [[ -x "$app/Contents/MacOS/$(basename "$app" .app)" && -f "$app/Contents/Info.plist" ]] &&
        [[ $(/usr/bin/plutil -extract CFBundleIdentifier raw "$app/Contents/Info.plist" 2>/dev/null) == org.opennumen.* ]]; then
        apps+=("$app")
    fi
done
if [[ ${#apps[@]} -eq 0 ]]; then
    echo "No Open Numen apps in $unsigned" >&2
    exit 2
fi

developer_id=""
if [[ "$identity" == "Developer ID Application:"* ]]; then
    developer_id=1
fi
if [[ -z "$identity" ]]; then
    identities=$(/usr/bin/security find-identity -v -p codesigning 2>/dev/null || true)
    identity=$(/usr/bin/awk '/Developer ID Application:/ {print $2; exit}' <<< "$identities")
    if [[ -n "$identity" ]]; then
        developer_id=1
    else
        identity=$(/usr/bin/awk '/Apple Development:/ {print $2; exit}' <<< "$identities")
    fi
    identity=${identity:--}
fi
sign_options=(--force --sign "$identity")
if [[ -n "$developer_id" ]]; then
    sign_options+=(--options runtime --timestamp)
else
    sign_options+=(--timestamp=none)
fi

mkdir -p "$dist"
work=$(/usr/bin/mktemp -d "$dist/.deploy.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
stage="$work/staging"
mkdir "$stage"
for app in "${apps[@]}"; do
    name=$(basename "$app")
    /usr/bin/ditto "$app" "$stage/$name"
    /usr/bin/find "$stage/$name" -name .DS_Store -delete
    /usr/bin/xattr -cr "$stage/$name" 2>/dev/null || true
    while IFS= read -r -d '' nested; do
        /usr/bin/codesign "${sign_options[@]}" "$nested"
    done < <(/usr/bin/find "$stage/$name/Contents" \( -name '*.dylib' -o -name '*.so' \) -type f -print0)
    /usr/bin/codesign "${sign_options[@]}" "$stage/$name"
    /usr/bin/codesign --verify --deep --strict "$stage/$name"
done

install_apps() {
    for app in "${apps[@]}"; do
        name=$(basename "$app")
        if [[ -e "$dist/$name" ]]; then mv "$dist/$name" "$work/prior-$name"; fi
        if ! mv "$stage/$name" "$dist/$name"; then
            if [[ -e "$work/prior-$name" ]]; then mv "$work/prior-$name" "$dist/$name"; fi
            return 1
        fi
        printf 'App: %s\n' "$dist/$name"
    done
}

if [[ "$apps_only" == "--apps-only" ]]; then
    install_apps
    exit 0
fi

image="$work/Open-Numen-Examples-$version.dmg"
/usr/bin/hdiutil create -volname "Open Numen Examples" -srcfolder "$stage" -format UDZO "$image"
/usr/bin/hdiutil verify "$image"
if [[ -n "$developer_id" ]]; then
    /usr/bin/codesign --force --sign "$identity" --timestamp "$image"
    /usr/bin/codesign --verify "$image"
fi

install_apps
mv -f "$image" "$dist/$(basename "$image")"
printf 'DMG: %s\n' "$dist/$(basename "$image")"
