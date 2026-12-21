#!/usr/bin/env bash
# Builds KrtuworksStoreKit.xcframework (device + simulator) from KrtuworksStoreKit/. Run on a Mac with Xcode 15 or later:
#   ./build-storekit.sh
# The xcframework lands next to this script, where the KrtuworksMobile module looks for it.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

cd "$here/KrtuworksStoreKit"
for sdk in iphoneos iphonesimulator; do
  xcodebuild archive \
    -scheme KrtuworksStoreKit \
    -destination "generic/platform=$( [ "$sdk" = iphoneos ] && echo iOS || echo 'iOS Simulator' )" \
    -archivePath "$work/$sdk" \
    SKIP_INSTALL=NO BUILD_LIBRARY_FOR_DISTRIBUTION=YES
done

rm -rf "$here/KrtuworksStoreKit.xcframework"
xcodebuild -create-xcframework \
  -framework "$work/iphoneos.xcarchive/Products/Library/Frameworks/KrtuworksStoreKit.framework" \
  -framework "$work/iphonesimulator.xcarchive/Products/Library/Frameworks/KrtuworksStoreKit.framework" \
  -output "$here/KrtuworksStoreKit.xcframework"
echo "Built $here/KrtuworksStoreKit.xcframework"
