#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# prepare.sh - run this BEFORE "sudo ./sp7cam install".
#
#   ./prepare.sh --check   show what is missing, change nothing
#   ./prepare.sh           fix it, asking before every change
#
# Run it as your normal user; it calls sudo where root is needed. Running it
# again is safe: whatever is already in place is skipped.
set -euo pipefail

HERE=$(cd "$(dirname "$(readlink -f "$0")")" && pwd)
MODULES=/lib/modules
GRUB_DEFAULT=/etc/default/grub
GRUB_CFG=/boot/grub/grub.cfg
CMDLINE=/proc/cmdline
IPU_DEV=/sys/bus/pci/devices/0000:00:05.0
AUR=https://aur.archlinux.org/osslsigncode.git
PARAM=intel_iommu=on
CHECK=0
TODO=0
REBOOT=0

say()  { printf '%s\n' "$*"; }
ok()   { printf '  ok    %s\n' "$*"; }
todo() { printf '  TODO  %s\n' "$*"; TODO=$((TODO + 1)); }
note() { printf '  note  %s\n' "$*"; }
die()  { printf 'STOP: %s\n' "$*" >&2; exit 1; }
ask() {
	local a
	read -rp "  $1 [y/N] " a || a=n
	case "$a" in y|Y|yes) return 0 ;; *) return 1 ;; esac
}

case "${1:-}" in
"") ;;
--check) CHECK=1 ;;
*) say "usage: $0 [--check]"; exit 2 ;;
esac
[ "$(id -u)" -ne 0 ] || die "run this as your normal user, without sudo"
[ "$CHECK" -eq 1 ] || [ -t 0 ] || die "run this in a terminal; it asks before every change"

distro() {
	local ID="" ID_LIKE=""
	# shellcheck disable=SC1091
	[ -r /etc/os-release ] && . /etc/os-release
	case " $ID $ID_LIKE " in
	*" arch "*)                echo arch ;;
	*" debian "*|*" ubuntu "*) echo debian ;;
	*" fedora "*)              echo fedora ;;
	*)                         echo other ;;
	esac
}
DISTRO=$(distro)

# --- 1. the right computer
check_hardware() {
	say "== 1/5 hardware"
	local id
	id=$(cat "$IPU_DEV/device" 2>/dev/null || echo none)
	case "$id" in
	0x8a19) ok "Surface Pro 7 camera processor" ;;
	0x9a19) die "this is a Surface Pro 7+; this driver is not for it" ;;
	*) die "no Surface Pro 7 camera processor here; nothing was changed" ;;
	esac
	[ "$DISTRO" != other ] || die "unknown distribution; see the README for what to install by hand"
}

# --- 2. system update
update_system() {
	say "== 2/5 system update"
	if [ "$CHECK" -eq 1 ]; then note "would offer a full system update"; return; fi
	if [ "$DISTRO" = arch ]; then
		note "Arch needs a full update before new packages are added"
		ask "Update the system now (pacman -Syu)?" || die "not updated; nothing else was changed"
		sudo pacman -Syu
	elif ask "Update the system now?"; then
		case "$DISTRO" in
		debian) sudo apt-get update; sudo apt-get upgrade ;;
		fedora) sudo dnf upgrade ;;
		esac
	elif [ "$DISTRO" = debian ]; then
		sudo apt-get update
	fi
}

# --- 3. headers for EVERY installed 7.x kernel, not only the running one
headers_package() {
	local k=$1 base
	case "$DISTRO" in
	arch)
		# pkgbase names the package that installed this kernel
		base=$(cat "$MODULES/$k/pkgbase" 2>/dev/null) || return 1
		echo "$base-headers" ;;
	debian) echo "linux-headers-$k" ;;
	fedora)
		case "$k" in
		*surface*) echo "kernel-surface-devel-$k" ;;
		*)         echo "kernel-devel-$k" ;;
		esac ;;
	esac
}

install_pkg() {
	case "$DISTRO" in
	arch)   sudo pacman -S --needed "$@" ;;
	debian) sudo apt-get install "$@" ;;
	fedora) sudo dnf install "$@" ;;
	esac
}

check_headers() {
	say "== 3/5 headers for every installed kernel"
	local d k major pkg found=0
	local missing=()
	for d in "$MODULES"/*/; do
		k=$(basename "$d")
		[ -d "$d/kernel" ] || continue
		major=${k%%.*}
		case "$major" in ''|*[!0-9]*) continue ;; esac
		if [ "$major" -lt 7 ]; then note "$k: skipped, the driver needs 7.x"; continue; fi
		found=1
		if [ -f "$d/build/Makefile" ]; then ok "$k"; continue; fi
		if pkg=$(headers_package "$k"); then
			todo "$k needs $pkg"
			missing+=("$pkg")
		else
			todo "$k: cannot tell which package has its headers; install them by hand"
		fi
	done
	[ "$found" -eq 1 ] || die "no 7.x kernel is installed"
	if [ "$CHECK" -eq 0 ] && [ "${#missing[@]}" -gt 0 ]; then
		ask "Install ${missing[*]}?" || die "the driver cannot be built without them"
		install_pkg "${missing[@]}"
		TODO=$((TODO - ${#missing[@]}))
	fi
	# After an update the running kernel's modules may be gone until a reboot.
	[ -d "$MODULES/$(uname -r)/kernel" ] || REBOOT=1
}

# --- 4. tools
aur_osslsigncode() {
	local work
	note "osslsigncode checks Microsoft's signature on the firmware. It is in the AUR,"
	note "where anyone can publish, so read its build file before you agree."
	command -v git >/dev/null || install_pkg git
	work=$(mktemp -d)
	git clone -q --depth 1 "$AUR" "$work/osslsigncode"
	say "---------------- PKGBUILD ----------------"
	cat "$work/osslsigncode/PKGBUILD"
	say "------------------------------------------"
	ask "Did you read it, and do you want to build it?" || die "osslsigncode is required"
	( cd "$work/osslsigncode" && makepkg -si )
	rm -rf "${work:?}"
}

check_tools() {
	say "== 4/5 tools"
	local c
	local missing=()
	for c in make gcc curl msiextract openssl setfacl fuser cam; do
		if command -v "$c" >/dev/null; then ok "$c"; else todo "$c"; missing+=("$c"); fi
	done
	if [ "$CHECK" -eq 0 ] && [ "${#missing[@]}" -gt 0 ]; then
		ask "Install the packages that provide them?" || die "they are required"
		sudo bash "$HERE/sp7cam" packages
		for c in "${missing[@]}"; do command -v "$c" >/dev/null || die "$c is still missing"; done
		TODO=$((TODO - ${#missing[@]}))
	fi
	if command -v osslsigncode >/dev/null; then ok "osslsigncode"
	elif [ "$CHECK" -eq 1 ]; then todo "osslsigncode"
	elif [ "$DISTRO" = arch ] && ! pacman -Si osslsigncode >/dev/null 2>&1; then aur_osslsigncode
	else install_pkg osslsigncode; fi
}

# --- 5. IOMMU, for all kernels
grub_has_param() { grep -Eq "^GRUB_CMDLINE_LINUX(_DEFAULT)?=.*$PARAM" "$GRUB_DEFAULT"; }

grub_rebuild() {
	if command -v update-grub >/dev/null; then sudo update-grub
	else sudo grub-mkconfig -o "$GRUB_CFG"; fi
}

grub_enable() {
	local stamp
	stamp=$(date +%Y%m%d-%H%M%S)
	sudo cp -a "$GRUB_DEFAULT" "$GRUB_DEFAULT.sp7-$stamp"
	sudo cp -a "$GRUB_CFG" "$GRUB_CFG.sp7-$stamp"
	if ! grub_has_param; then
		sudo sed -i -E '/^GRUB_CMDLINE_LINUX_DEFAULT=/s/[[:space:]]*(["\x27])[[:space:]]*$/ intel_iommu=on\1/' "$GRUB_DEFAULT"
	fi
	if grub_has_param && bash -n "$GRUB_DEFAULT" && grub_rebuild &&
	   sudo grep -q "$PARAM" "$GRUB_CFG"; then
		ok "set for every kernel; backups end in .sp7-$stamp"
		return
	fi
	sudo cp -a "$GRUB_DEFAULT.sp7-$stamp" "$GRUB_DEFAULT"
	sudo cp -a "$GRUB_CFG.sp7-$stamp" "$GRUB_CFG"
	die "could not set $PARAM in GRUB; both files were put back as they were"
}

check_iommu() {
	say "== 5/5 IOMMU protection"
	if [ -e "$IPU_DEV/iommu_group/type" ]; then ok "active now"
	else REBOOT=1; fi
	if grep -qw "$PARAM" "$CMDLINE" && [ ! -e "$IPU_DEV/iommu_group/type" ]; then
		die "$PARAM is set but the IOMMU is not active; look at: sudo dmesg | grep -i dmar"
	fi

	if [ "$DISTRO" = fedora ] && command -v grubby >/dev/null; then
		if ! sudo grubby --info=ALL | grep '^args=' | grep -vq "$PARAM"; then ok "saved for every kernel"; return; fi
		todo "$PARAM is not saved for every kernel"
		[ "$CHECK" -eq 0 ] || return 0
		ask "Add it?" || die "the driver does not load without it"
		sudo grubby --update-kernel=ALL --args="$PARAM"
		TODO=$((TODO - 1))
	elif [ -f "$GRUB_DEFAULT" ] && [ -d "${GRUB_CFG%/*}" ]; then
		if grub_has_param && { [ "$CHECK" -eq 1 ] || sudo grep -q "$PARAM" "$GRUB_CFG"; }; then
			ok "saved in GRUB for every kernel"; return
		fi
		todo "$PARAM is not saved in GRUB"
		[ "$CHECK" -eq 0 ] || return 0
		note "To undo it for one boot: press e in the GRUB menu, delete $PARAM, press Ctrl+X"
		ask "Add it for every kernel (backups are kept)?" || die "the driver does not load without it"
		grub_enable
		TODO=$((TODO - 1))
	elif grep -qw "$PARAM" "$CMDLINE"; then
		ok "set for this boot; make sure your boot loader keeps it"
	else
		todo "add $PARAM to your boot loader's kernel options by hand (this script only edits GRUB)"
		note "systemd-boot: the options line in /boot/loader/entries/*.conf"
		note "unified kernel images: /etc/kernel/cmdline, then sudo mkinitcpio -P"
	fi
}

check_hardware
update_system
check_headers
check_tools
check_iommu

say ""
if [ "$TODO" -gt 0 ]; then
	say "$TODO thing(s) left to do; see the TODO lines."
	[ "$CHECK" -eq 0 ] || say "Run ./prepare.sh to fix them."
	exit 1
fi
if [ "$REBOOT" -eq 1 ]; then
	say "Prepared. Now REBOOT. Then test touch, pen, Wi-Fi, sound and sleep, and run:"
else
	say "Prepared. Now run:"
fi
say "    ./sp7cam check && sudo ./sp7cam install"
