#!/bin/bash
# What the disk unlock screen's "Other ways to start" list needs in the
# start-up files: the helper that does what the screen asks for, and this
# PC's keyboard layouts, as console keymaps and as pictures of their names.
#
# Without this the start-up files hold no layout at all (Debian writes one to
# /etc/default/keyboard, which nothing copies in), so the disk password was
# typed on a US keyboard whatever the PC's own layout was.

check() {
    [[ $hostonly ]] || return 255
    grep -qsE '^[[:space:]]*[^#[:space:]]' "$dracutsysrootdir/etc/crypttab" || return 255
    require_binaries loadkeys ckbcomp cryptsetup plymouth || return 1
    return 0
}

depends() {
    echo plymouth systemd-cryptsetup
}

installkernel() {
    # The battery's level, for the corner of the screen.
    hostonly='' instmods battery
    # /boot, where the helper corrects GRUB's count of starts.
    local type
    type=$(findmnt -no FSTYPE /boot 2>/dev/null) && [[ $type ]] && hostonly='' instmods "$type"
    return 0
}

# This PC's layouts as "layout variant" lines: the one it starts with, those
# each account has in Settings > Keyboard, then widely used ones. Eight fit
# above the keys along the bottom.
layouts() {
    (
        XKBLAYOUT="" XKBVARIANT=""
        # shellcheck disable=SC1091
        [[ -r $dracutsysrootdir/etc/default/keyboard ]] && . "$dracutsysrootdir/etc/default/keyboard"
        pairs "${XKBLAYOUT:-us}" "$XKBVARIANT"
        for file in "$dracutsysrootdir"/home/*/.config/kxkbrc; do
            [[ -f $file && ! -L $file ]] || continue
            pairs "$(sed -n 's/^LayoutList=//p' "$file" | head -n 1)" "$(sed -n 's/^VariantList=//p' "$file" | head -n 1)"
        done
        printf '%s \n' us gb de fr es it pt se
    ) | awk '/^[a-z][a-z0-9_]* [A-Za-z0-9_-]*$/ && !seen[$0]++' | head -n 8
}

pairs() {
    local -a names variants
    local i
    IFS=, read -r -a names <<< "$1"
    IFS=, read -r -a variants <<< "$2"
    for i in "${!names[@]}"; do
        echo "${names[i]// /} ${variants[i]// /}"
    done
}

install() {
    local model uuid n=0 layout variant fs dir=$initdir/usr/lib/wildos/layouts
    inst_multiple bash loadkeys cryptsetup plymouth systemctl sleep mkfifo
    inst_multiple "$systemdutildir/systemd-reply-password"
    inst_script "$moddir/unlock-helper.sh" /usr/lib/wildos/unlock-helper
    inst_simple "$moddir/wildos-unlock.service" "$systemdsystemunitdir/wildos-unlock.service"
    $SYSTEMCTL -q --root "$initdir" add-wants sysinit.target wildos-unlock.service

    # Tells the start-up screen that this disk's password comes first, so it
    # shows the prompt without the animation's opening. Any picture will do.
    for fs in "${host_fs_types[@]}"; do
        [[ $fs == crypto_LUKS ]] || continue
        inst_simple /usr/share/icons/hicolor/16x16/apps/wildos.png \
            /usr/share/plymouth/themes/wildos/locked.png
        break
    done

    # Only a /boot of its own: one inside the encrypted disk can't be read yet.
    uuid=$(findmnt -no UUID /boot 2>/dev/null)
    if [[ $uuid ]] && command -v grub-editenv > /dev/null; then
        inst_multiple grub-editenv mount umount uname mkdir
        echo "/dev/disk/by-uuid/$uuid" > "$initdir/usr/lib/wildos/boot-disk"
    fi

    model=$(sed -n 's/^XKBMODEL="\{0,1\}\([A-Za-z0-9_+-]*\).*/\1/p' "$dracutsysrootdir/etc/default/keyboard" 2>/dev/null)
    mkdir -p "$dir"
    local -a chosen=()
    while read -r layout variant; do
        # A layout that can't be made for the console is left out of the list.
        ckbcomp -model "${model:-pc105}" "$layout" ${variant:+"$variant"} > "$dir/$n.map" 2>/dev/null
        if ! grep -q '^keycode' "$dir/$n.map"; then
            : > "$dir/$n.map"
            continue
        fi
        chosen+=("$layout:$variant")
        n=$((n + 1))
    done < <(layouts)
    # Their names, drawn in the theme's own sizes (wildos-ui).
    if [[ -x /usr/libexec/wildos/boot-words && $n -gt 0 ]]; then
        QT_QPA_PLATFORM=offscreen HOME=/nonexistent XDG_RUNTIME_DIR='' \
            /usr/libexec/wildos/boot-words --layouts \
            "$initdir/usr/share/plymouth/themes/wildos/layouts" "${chosen[@]}" > /dev/null 2>&1 \
            || dwarn "wildos-unlock: the keyboard layouts' names were not drawn"
    fi
}
