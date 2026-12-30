# Fills the USB stick's package pool, which stays outside the image.
#
# Downloads the firmware-specific GRUB packages that the installer adds to the
# target (see wildos-installer's install-bootloader-packages). They cannot be
# in the image itself: grub-pc and grub-efi-amd64 conflict. Only packages not
# already in the image are downloaded, so the pool stays small.
for flavour in efi bios; do
    install -d /live-pool/$flavour/partial
done

apt-get install --yes --download-only --no-install-recommends \
    -o Dir::Cache::archives=/live-pool/efi \
    grub-efi-amd64 grub-efi-amd64-signed shim-signed

apt-get install --yes --download-only --no-install-recommends \
    -o Dir::Cache::archives=/live-pool/bios \
    grub-pc

# Broadcom's Wi-Fi driver and what builds it (settings-wifi-driver), for PCs
# that can't get online without it. In source form with Broadcom's closed
# part beside it, exactly as Debian ships it; the module is built on the PC.
# The driver that builds for this kernel is in Debian's development branch,
# whose lists the bootstrap hasn't fetched: wildos-base's own source and pin
# pick it here as they do on an installed PC.
install -d /live-pool/wifi/partial
apt-get update -o Dir::Etc::sourcelist=/etc/apt/sources.list.d/wildos-nvidia.sources \
    -o Dir::Etc::sourceparts=/dev/null -o APT::Get::List-Cleanup=0
kernel=$(basename "$(ls -1d /lib/modules/* | sort -V | tail -1)")
apt-get install --yes --download-only --no-install-recommends \
    -o Dir::Cache::archives=/live-pool/wifi \
    "linux-headers-$kernel" linux-headers-amd64 dkms mokutil broadcom-sta-dkms
rm -rf /live-pool/wifi/partial /live-pool/wifi/lock
# Firmware nobody may hand out must never ride along.
if ls /live-pool/wifi | grep -q '^firmware-b43'; then
    echo "ERROR: Broadcom's b43 firmware is in the pool" >&2
    exit 1
fi
(cd /live-pool/wifi && dpkg-scanpackages --multiversion . /dev/null > Packages)
grep -qx "Package: broadcom-sta-dkms" /live-pool/wifi/Packages
grep -qx "Package: linux-headers-$kernel" /live-pool/wifi/Packages

rm -rf /live-pool/efi/partial /live-pool/bios/partial /live-pool/*/lock
ls /live-pool/efi /live-pool/bios /live-pool/wifi
