#!/bin/bash
# Follows real apt and dpkg runs through onyzos-installs in a plain Debian 13
# container (no PackageKit, no systemd), with the system bus started by
# hand and the service started by bus activation, as on a PC.
#
#   docker run --rm -v "$PWD/out/debs":/debs:ro debian:trixie \
#       bash /debs/../../packages/onyzos-installs/tests/apt-run.sh
# or with the script mounted anywhere: bash apt-run.sh /path/to/debs
set -u
DEBS=${1:-/debs}
export DEBIAN_FRONTEND=noninteractive

step() { printf '\n===== %s\n' "$*"; }

step "setting up"
apt-get update -qq >/dev/null
apt-get install -y -qq dbus-daemon dbus-bin systemd procps >/dev/null 2>&1
apt-get install -y -qq "$DEBS"/onyzos-installs_*.deb >/dev/null 2>&1 || {
    echo "could not install onyzos-installs"; exit 1; }
ls -l /etc/apt/apt.conf.d/20onyzos-installs /etc/dpkg/dpkg.cfg.d/onyzos-installs
mkdir -p /run/dbus
dbus-daemon --system --fork
sleep 0.5

monitor() {
    dbus-monitor --system "interface='org.onyzos.Installs1'" > /tmp/signals.txt 2>&1 &
    MON=$!
    sleep 0.5
}
stop_monitor() {
    sleep 1.5
    kill "$MON" 2>/dev/null
    wait "$MON" 2>/dev/null
}
summary() {
    # Signal name, then its arguments on one line, for reading.
    awk '/^signal/ { if (line) print line; match($0, /member=[A-Za-z]+/); line = substr($0, RSTART + 7, RLENGTH - 7) ":"; next }
         /^method/ { if (line) print line; line = ""; next }
         line && /string "|double |uint32 |boolean / { gsub(/^ +/, ""); line = line " " $0 }
         END { if (line) print line }' /tmp/signals.txt
}

step "1. apt install hello (service not running yet: the hook starts it)"
pgrep -x onyzos-installs && echo "unexpected: already running"
monitor
start=$(date +%s.%N)
apt-get install -y hello > /tmp/apt1.txt 2>&1
rc=$?
end=$(date +%s.%N)
stop_monitor
echo "apt-get exit: $rc, took $(echo "$end - $start" | bc 2>/dev/null || echo "?")s"
pgrep -ax onyzos-installs || echo "service not running"
summary

step "2. the CLI: begin, update with stages, log, ask/answer, finish"
monitor
ID=$(onyzos-installs-report begin --app "Test driver" --icon cpu --state setup \
    --stage "Download the driver=done" --stage "Build it for this PC=active" --stage-hint "The long step.")
echo "id: $ID"
onyzos-installs-report update "$ID" --progress 40% --left "Building" --right "2 of 5"
echo "a line from a helper" | onyzos-installs-report log "$ID" - > /dev/null
( sleep 1; busctl call org.onyzos.Installs /org/onyzos/Installs org.onyzos.Installs1 Answer ss "$ID" "yes please" ) &
echo "ask answered: $(onyzos-installs-report ask "$ID" "Replace the driver installed now?")"
busctl call org.onyzos.Installs /org/onyzos/Installs org.onyzos.Installs1 Log s "$ID"
onyzos-installs-report finish "$ID" failed "Your PC asks for a code at the next restart: 1234"
stop_monitor
summary

step "3. a non-root caller cannot Begin, can read Jobs"
useradd -m tester 2>/dev/null
su tester -c 'busctl call org.onyzos.Installs /org/onyzos/Installs org.onyzos.Installs1 Begin "a{sv}" 1 app s x' 2>&1 | head -2
su tester -c 'busctl call org.onyzos.Installs /org/onyzos/Installs org.onyzos.Installs1 Jobs' 2>&1 | head -2

step "4. dpkg -i by hand"
apt-get download -qq cowsay >/dev/null 2>&1
monitor
dpkg -i ./cowsay_*.deb > /tmp/dpkg.txt 2>&1
echo "dpkg exit: $?"
stop_monitor
summary

step "4b. apt-get -f install finishes it (pulls in what cowsay needs)"
monitor
apt-get -f install -y > /tmp/fix.txt 2>&1
echo "apt-get exit: $?"
stop_monitor
summary

step "5. apt with the service killed mid-run"
apt-get remove -y -qq hello >/dev/null 2>&1
( sleep 0.3; pkill -9 -x onyzos-installs ) &
apt-get install -y hello > /tmp/apt5.txt 2>&1
echo "apt-get exit: $?"; grep -E "^E:" /tmp/apt5.txt
dpkg -s hello | grep Status

step "6. apt with the service binary absent (bus activation fails)"
pkill -x onyzos-installs; sleep 0.3
mv /usr/libexec/onyzos/onyzos-installs /tmp/wi.bin
apt-get remove -y -qq hello >/dev/null 2>&1
apt-get install -y hello > /tmp/apt6.txt 2>&1
echo "apt-get exit: $?"; grep -E "^E:" /tmp/apt6.txt
mv /tmp/wi.bin /usr/libexec/onyzos/onyzos-installs

step "7. apt with no system bus at all"
pkill -x dbus-daemon; sleep 0.3
rm -f /run/dbus/system_bus_socket /run/dbus/pid
apt-get remove -y -qq hello >/dev/null 2>&1
apt-get install -y hello > /tmp/apt7.txt 2>&1
echo "apt-get exit: $?"; grep -E "^E:" /tmp/apt7.txt
ls /run/onyzos-installs/ 2>/dev/null | wc -l | sed 's/^/lists left behind: /'

step "8. hook timing (100 runs, bus up, service up)"
mkdir -p /run/dbus; dbus-daemon --system --fork; sleep 0.5
list=$(printf 'hello - < 2.10 /var/cache/apt/archives/hello_2.10_amd64.deb\n')
t0=$(date +%s%N)
for i in $(seq 100); do printf 'VERSION 2\nA=B\n\n%s\n' "$list" | /usr/libexec/onyzos/installs-apt-hook apt; done
t1=$(date +%s%N)
echo "per run: $(( (t1 - t0) / 100000 ))0 us"
sleep 2
pkill -x onyzos-installs

step "9. removing the package leaves apt working"
apt-get remove -y -qq onyzos-installs >/dev/null 2>&1
ls /etc/apt/apt.conf.d/20onyzos-installs 2>&1 | head -1
apt-get install -y -qq sl >/dev/null 2>&1; echo "apt-get exit: $?"
