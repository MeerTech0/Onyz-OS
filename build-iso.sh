#!/bin/bash
# Builds the Onyz OS ISO into ./out using the builder container.
# --incremental reuses the last build (see build/incremental.sh).
# ONYZOS_CACHE names the volume or directory kept between builds.
# ONYZOS_WORK names the scratch volume: one per worktree, so a build never
# wipes another worktree's work.
#
# --packages builds only the packages this checkout changed from main
# (committed or not), never all of them by accident: a full package build
# takes every core for many minutes, and with several sessions at once it froze
# the PC. ONYZOS_ONLY="a b" names them instead; ONYZOS_ALL=1 builds everything
# (publishing with --full, and CI).
# Patched Debian rebuilds and the compiler cache are shared by every build on
# the PC (onyzos-rebuilds, onyzos-ccache), so a new worktree starts warm.
# ONYZOS_REBUILDS names another volume or directory for the rebuilds (CI's).
# ONYZOS_REBUILDS_FROM=https://deb.onyz-os.vercel.app first fills it with the rebuilds
# already published there (tools/fetch-rebuilds.sh), so they aren't compiled;
# --fetch-rebuilds does only that and reports what a build would compile.
# ONYZOS_BUILD_MEMORY caps one build (10g by default): a build that needs more
# fails on its own instead of freezing every other build and VM.
#
# Builds on one PC take turns; ONYZOS_BUILD_SLOTS lets that many run at once
# (one by default). ONYZOS_PUBLISH=1 marks a publish, which has a slot of its
# own and so never waits behind a development build.
set -euo pipefail
cd "$(dirname "$0")"

# A worktree made from Windows records its git directory as a Windows path
# (gitdir: C:/...), which git under WSL cannot follow. Without git the patch
# counts below come out empty and the build misses the rebuild cache and
# compiles LibreOffice and the patched KDE libraries again for an hour.
if ! git rev-parse --git-dir >/dev/null 2>&1 && [ -f .git ] && command -v wslpath >/dev/null; then
    gitdir=$(sed -n 's/^gitdir: //p' .git | tr -d '\r')
    GIT_DIR=$(wslpath -u "$gitdir") GIT_WORK_TREE=$PWD
    export GIT_DIR GIT_WORK_TREE
fi
git rev-parse --git-dir >/dev/null 2>&1 || { echo "git cannot read this checkout, so the build would miss the rebuild cache." >&2; exit 1; }

if [ "${1:-}" = --packages ] && [ -z "${ONYZOS_ONLY+set}" ] && [ "${ONYZOS_ALL:-}" != 1 ]; then
    base=$(git merge-base HEAD origin/main 2>/dev/null || git merge-base HEAD main)
    # branding/ is copied into onyzos-branding when it builds.
    ONYZOS_ONLY=$({ git diff --name-only "$base" -- packages branding; git ls-files --others --exclude-standard -- packages branding; } |
        awk -F/ '$1 == "branding" { print "onyzos-branding"; next } NF > 2 { print $2 }' | sort -u | tr '\n' ' ')
    ONYZOS_ONLY=${ONYZOS_ONLY% }
    export ONYZOS_ONLY
    if [ -z "$ONYZOS_ONLY" ]; then
        echo "No Onyz OS package differs from main here, so there is nothing to build."
        echo "Name packages with ONYZOS_ONLY=\"onyzos-mail ...\", or set ONYZOS_ALL=1 for every package."
        exit 0
    fi
    echo "Building only what changed from main: $ONYZOS_ONLY"
fi
if [ "${ONYZOS_ALL:-}" = 1 ]; then unset ONYZOS_ONLY; fi

# One cache for every build on this PC: the Debian packages Onyz OS patches
# (Calamares, KDE libraries) take many minutes to compile and are kept there by
# recipe, so a cache per worktree compiled them again for every agent. A path
# (CI's directory) is still honoured.
cache=${ONYZOS_CACHE:-onyzos-cache}
case "$cache" in
    /*|./*|[A-Za-z]:*) ;;
    *) [ "$cache" = onyzos-cache ] || echo "Using the shared onyzos-cache volume, not $cache"; cache=onyzos-cache ;;
esac

docker build -t onyzos-builder build
mkdir -p out

# How many commits changed each set of patches Onyz OS applies to a Debian
# package, for the +onyzosN version of the rebuild (onyzos_suffix in
# build/build.sh). Counted here because the builder has no git.
patch_counts=
for dir in build/patches/*/; do
    n=$(git rev-list --count HEAD -- "$dir") || { echo "Could not count the commits in $dir" >&2; exit 1; }
    patch_counts="$patch_counts $(basename "$dir")=$n"
done

# A volume name passes as it is; a directory is mounted by its full path.
rebuilds=${ONYZOS_REBUILDS:-onyzos-rebuilds}
case "$rebuilds" in
    /*|./*) mkdir -p "$rebuilds" && rebuilds=$(cd "$rebuilds" && pwd) ;;
esac
if [ "${1:-}" = --fetch-rebuilds ] || [ -n "${ONYZOS_REBUILDS_FROM:-}" ]; then
    docker run --rm \
        -e ONYZOS_PATCH_COUNTS="$patch_counts" \
        -e ONYZOS_REBUILDS_FROM \
        -e ONYZOS_REBUILDS_PRUNE \
        -e GITHUB_ACTIONS \
        -v "$PWD":/src:ro \
        -v "$rebuilds":/rebuilds \
        onyzos-builder bash /src/tools/fetch-rebuilds.sh
    if [ "${1:-}" = --fetch-rebuilds ]; then exit 0; fi
fi

docker run --rm --privileged \
    --memory "${ONYZOS_BUILD_MEMORY:-10g}" --memory-swap "${ONYZOS_BUILD_MEMORY:-10g}" \
    -e ONYZOS_REVISION="${ONYZOS_REVISION:-}" \
    -e ONYZOS_PATCH_COUNTS="$patch_counts" \
    -e ONYZOS_ONLY \
    -e ONYZOS_PUBLISH \
    -e ONYZOS_PACKAGES_FROM \
    -e ONYZOS_BUILD_SLOTS     -e ONYZOS_UPDATES_KEY \
    -e ONYZOS_CHECKOUT="$PWD" \
    -v "$PWD":/src:ro \
    -v "$PWD/out":/out \
    -v "${ONYZOS_WORK:-onyzos-work}":/work \
    -v "$cache":/cache \
    -v "$rebuilds":/rebuilds \
    -v onyzos-ccache:/ccache \
    onyzos-builder bash /src/build/build.sh "$@"
