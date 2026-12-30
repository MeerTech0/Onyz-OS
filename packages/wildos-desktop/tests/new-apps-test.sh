#!/bin/sh
# Checks that files/new-apps gives a PC each new app once, against a made-up
# apt and dpkg.

set -eu

here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

cat > "$tmp/dpkg-query" <<EOF
#!/bin/sh
for last; do :; done
grep -qx "\$last" "$tmp/installed" && printf installed
EOF
cat > "$tmp/apt-get" <<EOF
#!/bin/sh
for last; do :; done
[ -e "$tmp/offline" ] && exit 100
echo "\$last" >> "$tmp/asked"
echo "\$last" >> "$tmp/installed"
EOF
chmod +x "$tmp/dpkg-query" "$tmp/apt-get"
export PATH="$tmp:$PATH" WILDOS_NEW_APPS_LIST="$tmp/list" WILDOS_NEW_APPS_GIVEN="$tmp/state/given" WILDOS_DPKG_LOGS="$tmp/dpkg.log $tmp/none"
printf '# a comment\none\ntwo\n' > "$tmp/list"

fresh() {
    : > "$tmp/installed"; : > "$tmp/asked"; : > "$tmp/dpkg.log"
    rm -rf "$tmp/state" "$tmp/offline"
}
expect() {
    got=$(paste -sd' ' "$tmp/asked")
    [ "$got" = "$2" ] || { echo "new-apps: $1: asked for '$got', not '$2'" >&2; exit 1; }
}

fresh; sh "$here/../files/new-apps"; expect "an update" "one two"
sh "$here/../files/new-apps"; expect "a second run" "one two"
: > "$tmp/installed"; sh "$here/../files/new-apps"; expect "removed afterwards" "one two"
echo three >> "$tmp/list"; sh "$here/../files/new-apps"; expect "a later app" "one two three"
printf 'one\ntwo\n' > "$tmp/list"

fresh; sh "$here/../files/new-apps" --mark; sh "$here/../files/new-apps"; expect "a new installation" ""
fresh; echo one > "$tmp/installed"; sh "$here/../files/new-apps"; expect "one from the Store" "two"
fresh; echo '2026-12-28 10:00:00 remove two:amd64 0.1.1 <none>' > "$tmp/dpkg.log"
sh "$here/../files/new-apps"; expect "removed before" "one"

fresh; touch "$tmp/offline"
if sh "$here/../files/new-apps"; then echo "new-apps: offline counted as done" >&2; exit 1; fi
mv "$tmp/offline" "$tmp/online"; sh "$here/../files/new-apps"; expect "back online" "one two"
echo "new-apps: ok"
