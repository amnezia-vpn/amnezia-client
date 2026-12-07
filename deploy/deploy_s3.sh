#!/bin/bash
set -e

# Usage: deploy_s3.sh <VERSION> [--skip-release] [--from-dir <path>]
#
#   --skip-release  no GitHub release required: empty CHANGELOG, RELEASE_DATE = now
#   --from-dir      take the artifacts from <path> instead of the GitHub release

VERSION=$1

if [[ -z "$VERSION" ]]; then
    echo '::error::VERSION does not set. Exiting with error...'
    exit 1
fi
shift

SKIP_RELEASE=false
FROM_DIR=""

while [[ $# -gt 0 ]]; do
    case "$1" in
        --skip-release) SKIP_RELEASE=true; shift ;;
        --from-dir)
            if [[ -z "$2" ]]; then
                echo '::error::--from-dir requires a path. Exiting with error...'
                exit 1
            fi
            FROM_DIR="$2"; shift 2 ;;
        *)
            echo "::error::Unknown argument: $1. Exiting with error..."
            exit 1 ;;
    esac
done

mkdir -p dist

cd dist

echo $VERSION > VERSION

if [[ "$SKIP_RELEASE" == true ]]; then
    echo "" > CHANGELOG
    date -u +"%Y-%m-%dT%H:%M:%SZ" > RELEASE_DATE
else
    RELEASE_JSON=$(curl -s https://api.github.com/repos/amnezia-vpn/amnezia-client/releases/tags/$VERSION)
    echo "$RELEASE_JSON" | jq -r .published_at > RELEASE_DATE
    echo "$RELEASE_JSON" | jq -r .body | tr -d '\r' > CHANGELOG

    if [[ $(cat CHANGELOG) = null ]]; then
        echo '::error::Release does not exists. Exiting with error...'
        exit 1
    fi
fi

# Download files with error handling
download_file() {
    local url=$1
    local filename=$(basename "$url")
    echo "Downloading $filename..."
    if ! wget -q "$url"; then
        echo "::error::Failed to download $filename from $url"
        exit 8
    fi
    echo "Successfully downloaded $filename"
}

if [[ -n "$FROM_DIR" ]]; then
    for f in "$FROM_DIR"/AmneziaVPN_${VERSION}_*; do
        if [[ -f "$f" ]]; then
            cp "$f" .
            echo "Copied $(basename "$f")"
        fi
    done
else
    download_file https://github.com/amnezia-vpn/amnezia-client/releases/download/${VERSION}/AmneziaVPN_${VERSION}_linux_x64.run
    download_file https://github.com/amnezia-vpn/amnezia-client/releases/download/${VERSION}/AmneziaVPN_${VERSION}_macos_x64.pkg
    download_file https://github.com/amnezia-vpn/amnezia-client/releases/download/${VERSION}/AmneziaVPN_${VERSION}_windows_x64.exe

    for label in android11+ android9-10; do
        for abi in arm64-v8a armeabi-v7a x86 x86_64; do
            apk=AmneziaVPN_${VERSION}_${label}_${abi}.apk
            download_file https://github.com/amnezia-vpn/amnezia-client/releases/download/${VERSION}/${apk}
            download_file https://github.com/amnezia-vpn/amnezia-client/releases/download/${VERSION}/${apk}.sha256
        done
    done
fi

# sync deletes whatever is missing from dist/, so refuse to run on an incomplete set
for required in linux_x64.run macos_x64.pkg windows_x64.exe; do
    if [[ ! -s "AmneziaVPN_${VERSION}_${required}" ]]; then
        echo "::error::AmneziaVPN_${VERSION}_${required} is missing. Refusing to sync..."
        exit 1
    fi
done

cd ../

# "*/**" keeps sync to the bucket root, so subdirectories such as amneziawg/ are not deleted
echo "Syncing to R2..."
if ! rclone sync ./dist/ r2:/updates/ --exclude "*/**"; then
    echo "::error::Failed to sync files to R2"
    exit 8
fi

echo "Deployment completed successfully!"
