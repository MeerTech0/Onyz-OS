#!/bin/bash
# The unlock screen (plymouth/wildos/wildos.script) can draw and read keys
# but do nothing else. It writes one line per request to this pipe, which
# only root can open:
#
#   hello          the screen is up: tell it the battery's level, and when
#                  Caps Lock goes on or off
#   layout N       type with this PC's Nth keyboard layout
#   recovery KEY   open the disk with the recovery key
#   restart, shutdown
#
# A recovery key is never written to a file, a command line or the journal.

PIPE=/run/plymouth/request
LAYOUTS=/usr/lib/wildos/layouts
ASK=/run/systemd/ask-password
REPLY=/usr/lib/systemd/systemd-reply-password

tell() {
    plymouth display-message --text="$1" 2>/dev/null
}

# The keymap is the kernel's, so it counts for every console at once.
layout() {
    [[ $1 =~ ^[0-9]$ && -s $LAYOUTS/$1.map ]] || return
    loadkeys -q -u -C /dev/tty1 "$LAYOUTS/$1.map" > /dev/null 2>&1 \
        || echo "keyboard layout $1 could not be set"
}

# The PC's own batteries, not a mouse's; the average when there are two.
level() {
    local dir kind scope part total=0 count=0
    for dir in /sys/class/power_supply/*; do
        read -r kind < "$dir/type" && [[ $kind == Battery ]] || continue
        scope=System
        [[ -r $dir/scope ]] && read -r scope < "$dir/scope"
        [[ $scope == Device ]] && continue
        read -r part < "$dir/capacity" && [[ $part =~ ^[0-9]+$ ]] || continue
        total=$((total + part))
        count=$((count + 1))
    done 2>/dev/null
    ((count)) && echo $(((total + count / 2) / count))
}

# A start left here on purpose is not one that failed. GRUB has counted it
# (wildos-recovery's 15_wildos_recovery), and would open start-up recovery
# after a few, or go back to the last kernel, so it comes off the count.
uncount() {
    local boot=/run/wildos-boot env line tries='' tried=''
    [[ -r /usr/lib/wildos/boot-disk ]] || return
    mkdir -p "$boot"
    mount -o noatime "$(< /usr/lib/wildos/boot-disk)" "$boot" || return
    env=$boot/grub/grubenv
    if [[ -f $env ]]; then
        while IFS= read -r line; do
            case $line in
                wildos_tries=*) tries=${line#*=} ;;
                wildos_kernel_tried=*) tried=${line#*=} ;;
            esac
        done < <(grub-editenv "$env" list)
        case $tries in
            2) grub-editenv "$env" set wildos_tries=1 ;;
            1) grub-editenv "$env" unset wildos_tries ;;
        esac
        [[ $tried && $tried == "$(uname -r)" ]] && grub-editenv "$env" unset wildos_kernel_tried
    fi
    umount "$boot"
}

sent=
battery() {
    local now
    now=$(level)
    [[ $now && $now != "$sent" ]] || return
    sent=$now
    tell "wildos:battery:$now"
}

# Debian's keymaps lock capitals with CtrlL_Lock, as the kernel's own Caps
# Lock leaves out letters such as É. Plymouth can't see that lock and no
# keyboard lights up for it, so the light is tied to it here (again for each
# keyboard that turns up late) and then says whether it is on.
caps=0
capitals() {
    local light now=0 on chosen
    for light in /sys/class/leds/*::capslock; do
        read -r chosen < "$light/trigger" || continue
        [[ $chosen == *"[$1]"* ]] || echo "$1" > "$light/trigger"
        read -r on < "$light/brightness" && ((on)) && now=1
    done 2>/dev/null
    [[ $now == "$caps" ]] && return
    caps=$now
    tell "wildos:caps:$now"
}

# Sets ask_socket, ask_message and ask_device to the disk question waiting
# for an answer now, which systemd-cryptsetup's own command line names.
question() {
    local file line pid
    local -a words
    for file in "$ASK"/ask.*; do
        [[ -f $file ]] || continue
        ask_socket='' ask_message='' ask_device='' pid=''
        while IFS= read -r line; do
            case $line in
                Socket=*) ask_socket=${line#Socket=} ;;
                Message=*) ask_message=${line#Message=} ;;
                PID=*) pid=${line#PID=} ;;
            esac
        done < "$file"
        [[ $ask_socket && $pid =~ ^[0-9]+$ ]] || continue
        mapfile -d '' -t words < "/proc/$pid/cmdline" || continue
        [[ ${words[0]##*/} == systemd-cryptsetup && ${words[1]} == attach ]] || continue
        ask_device=${words[3]}
        case $ask_device in
            UUID=*) ask_device=/dev/disk/by-uuid/${ask_device#UUID=} ;;
            PARTUUID=*) ask_device=/dev/disk/by-partuuid/${ask_device#PARTUUID=} ;;
        esac
        return 0
    done 2>/dev/null
    return 1
}

# The key as wildos-protect and the installer make it: capitals, in six
# groups of five with dashes between.
recovery() {
    local key=${1//[^A-Za-z0-9]/} whole='' at tries asked=''
    key=${key^^}
    if [[ ${#key} -ne 30 ]] || ! question; then
        sleep 0.3
        tell wildos:key-refused
        return
    fi
    for ((at = 0; at < 30; at += 5)); do
        whole+=${whole:+-}${key:at:5}
    done
    if ! printf %s "$whole" | cryptsetup open --test-passphrase --key-file - "$ask_device" > /dev/null 2>&1; then
        tell wildos:key-refused
        return
    fi
    # The key opens the disk, so it answers the question that is waiting. A
    # PIN is not a place for it: that question is cancelled, and
    # systemd-cryptsetup asks for the password next.
    for ((tries = 0; tries < 300; tries++)); do
        if question && [[ $ask_socket != "$asked" ]]; then
            asked=$ask_socket
            case $ask_message in
                *PIN*|*"security token"*)
                    "$REPLY" 0 "$ask_socket" < /dev/null ;;
                *)
                    printf %s "$whole" | "$REPLY" 1 "$ask_socket" && return ;;
            esac
        fi
        sleep 0.1
    done
    echo "the recovery key was right, but nothing asked for it"
    tell wildos:key-refused
}

layout 0
mkdir -p "${PIPE%/*}"
[[ -p $PIPE ]] || mkfifo -m 600 "$PIPE" || exit 1
# Open both ways, so the pipe always has a reader and never ends.
exec 3<> "$PIPE" || exit 1

# The real system's consoles look after the light themselves.
trap 'greeted=; caps=0; capitals kbd-capslock; exit 0' TERM

greeted='' checked=-30
while :; do
    request=
    IFS= read -r -t 0.2 request <&3
    case $request in
        hello) greeted=1 ;;
        layout\ *) layout "${request#layout }" ;;
        recovery\ *) recovery "${request#recovery }" ;;
        restart) uncount; systemctl --no-block --force reboot ;;
        shutdown) uncount; systemctl --no-block --force poweroff ;;
    esac
    request=
    [[ $greeted ]] || continue
    capitals kbd-ctrlllock
    if ((SECONDS - checked >= 30)); then
        checked=$SECONDS
        battery
    fi
done
