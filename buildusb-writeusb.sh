#!/usr/bin/env bash
# Build the bare-metal llm.asm USB image for a model and write it to a USB drive.
#
#   ./buildusb-writeusb.sh MODEL [DRIVE] [options]
#
#   MODEL   short name (see --list) or a path to a .gguf file. Several, separated by
#           commas (qwen4,9b,0.8b), go on one drive: the machine then shows a menu at
#           boot and starts the first one if no key is pressed. At most 9.
#   DRIVE   sdX or /dev/sdX. Must be a whole USB disk (<= 64 GB). Leave it out
#           when exactly one qualifying USB disk is plugged in. Internal disks
#           and USB drives over 64 GB are refused.
#
# Options:
#   --target ad10x|ga10x|gp10x   GPU family: ad10x = RTX 40xx (default), ga10x = RTX 30xx, gp10x = GTX 10xx (scaffold)
#   --build-only           build the image, don't write it
#   --yes                  don't ask for confirmation before writing
#   --list                 list the model names and the USB disks, then exit
#   --image FILE [DRIVE]   write a prebuilt image (macOS or Linux), no model or build
#
# Examples:
#   ./buildusb-writeusb.sh 9b              # Qwen3.5-9B Q8_0 to the only USB disk
#   ./buildusb-writeusb.sh 2b sdb
#   ./buildusb-writeusb.sh qwen4 --target ga10x --build-only
#   ./buildusb-writeusb.sh qwen4,9b,0.8b   # three models, picked from a menu at boot
set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BM="$REPO/00-engine/baremetal"
HF="${HF_HUB_CACHE:-${HF_HOME:-$HOME/.cache/huggingface}/hub}"
FIRMWARE="${FIRMWARE:-$HOME/.cache/llm.asm/firmware/610.43.02/gsp_ga10x.bin}"
TEST_MODEL="${TEST_MODEL:-$REPO/models/qwen3-0.6b-q8_0.asmbin}"   # only feeds the build's test manifest
OUT_DIR="$REPO/scratch/usb"

die()  { echo "error: $*" >&2; exit 1; }
info() { echo "==> $*"; }

MAX_BYTES=$((64 * 1024 * 1024 * 1024))
OS=$(uname -s)

candidates() {
    case "$OS" in
        Darwin)
            local d info size
            for d in $(diskutil list external physical | awk '/^\/dev\/disk/ {sub("/dev/","",$1); print $1}'); do
                info=$(diskutil info "$d")
                size=$(awk -F'[(]| Bytes' '/Disk Size:/ {print $2; exit}' <<<"$info")
                grep -q 'Removable Media:.*\(Removable\|Yes\)\|Protocol:.*USB' <<<"$info" || continue
                (( size > 0 && size <= MAX_BYTES )) && echo "$d"
            done ;;
        Linux)
            lsblk -bdn -o NAME,TYPE,SIZE,TRAN | awk -v max="$MAX_BYTES" '$2=="disk" && $4=="usb" && $3+0>0 && $3+0<=max {print $1}' ;;
        *) die "unsupported OS: $OS" ;;
    esac
}

system_disks() {   # Linux: whole disks behind /, /boot, /boot/efi, /home and active swap
    local mp src d disks=""
    local -a sources=()
    for mp in / /boot /boot/efi /home; do
        [[ -e $mp ]] || continue
        src=$(findmnt -rn -o SOURCE --target "$mp") || die "failed to resolve mount source for $mp"
        src=${src%%\[*}
        [[ $src == /dev/* ]] && sources+=("$src")
    done
    if [[ -r /proc/swaps ]]; then
        while read -r src; do [[ $src == /dev/* ]] && sources+=("$src"); done < <(awk 'NR>1{print $1}' /proc/swaps)
    fi
    for src in "${sources[@]}"; do
        d=$(lsblk -rn -s -o KNAME,TYPE "$src") || die "failed to inspect ancestor disks for $src"
        disks+=$(awk '$2=="disk"{print $1}' <<<"$d")$'\n'
    done
    printf '%s' "$disks" | awk 'NF' | sort -u
}

check_drive() {
    local c ok=0
    while IFS= read -r c; do [[ $c == "$1" ]] && ok=1; done < <(candidates)
    (( ok )) || die "$1 is not a USB disk of at most 64 GiB; refusing"
    if [[ $OS == Linux ]]; then
        [[ -b /dev/$1 ]] || die "/dev/$1 is not a block device"
        readlink -f "/sys/block/$1" | grep -q '/usb[0-9]*/' || die "/dev/$1 is not on a USB bus in sysfs; refusing"
        ! grep -qx "$1" <<<"$(system_disks)" || die "/dev/$1 holds the running system; refusing"
    fi
}

usb_disks() { candidates; }

write_image() {   # IMAGE DRIVE YES
    local IMAGE=$1 DRIVE=$2 YES=$3 IMG_SIZE RAW BLK DEV_SIZE CAND c p ans chk
    [[ -f $IMAGE ]] || die "image not found: ${IMAGE:-<none>}"
    IMG_SIZE=$(wc -c <"$IMAGE" | tr -d ' ')

    if [[ -z $DRIVE ]]; then
        CAND=(); while IFS= read -r c; do [[ -n $c ]] && CAND+=("$c"); done < <(candidates)
        (( ${#CAND[@]} == 1 )) || die "need exactly one USB disk, found ${#CAND[@]} (${CAND[*]:-none}); pass the disk name after the image path (e.g. disk4 or sdb)"
        DRIVE=${CAND[0]}
    fi
    check_drive "$DRIVE"

    case "$OS" in
        Darwin)
            RAW=/dev/r$DRIVE; BLK=/dev/$DRIVE
            DEV_SIZE=$(diskutil info "$DRIVE" | awk -F'[(]| Bytes' '/Disk Size:/ {print $2; exit}')
            diskutil info "$DRIVE" | grep -E 'Device / Media Name|Disk Size' ;;
        Linux)
            RAW=/dev/$DRIVE; BLK=/dev/$DRIVE
            DEV_SIZE=$(lsblk -bdn -o SIZE "$BLK")
            lsblk -o NAME,SIZE,FSTYPE,LABEL,MOUNTPOINTS "$BLK" ;;
    esac
    (( IMG_SIZE <= DEV_SIZE )) || die "image ($((IMG_SIZE >> 20)) MiB) is larger than $BLK ($((DEV_SIZE >> 20)) MiB)"

    info "Image: $IMAGE ($((IMG_SIZE >> 20)) MiB) -> $BLK"
    if (( ! YES )); then
        read -r -p "All data on $DRIVE is erased. Type the drive name to continue: " ans
        [[ $ans == "$DRIVE" ]] || die "aborted"
    fi

    case "$OS" in
        Darwin)
            diskutil unmountDisk "$BLK"
            sudo dd if="$IMAGE" of="$RAW" bs=1m
            sync
            info "Verifying all $IMG_SIZE bytes before ejecting $DRIVE"
            sudo head -c "$IMG_SIZE" "$BLK" | cmp "$IMAGE" - || die "read-back of $BLK differs from the image"
            diskutil eject "$BLK" ;;
        Linux)
            for p in $(lsblk -rn -o KNAME,MOUNTPOINTS "$BLK" | awk 'NF>1{print $1}' | sort -u); do
                sudo umount --all-targets "/dev/$p" || die "failed to unmount /dev/$p"
            done
            [[ -z $(lsblk -rn -o MOUNTPOINTS "$BLK" | awk 'NF') ]] || die "$BLK still has mounted filesystems; refusing to write"
            sudo dd if="$IMAGE" of="$RAW" bs=4M oflag=direct conv=fsync status=progress
            sync
            info "Verifying the boot area"
            chk=$(( IMG_SIZE < 109056000 ? IMG_SIZE : 109056000 ))
            cmp -n "$chk" "$IMAGE" <(sudo dd if="$RAW" bs=4M iflag=direct count=$(( (chk + 4194303) / 4194304 )) status=none) || die "read-back of $BLK differs from the image" ;;
    esac
    info "Done: $DRIVE written. Safe to remove."
}

# Image-only mode: write a prebuilt image (bash 3.2 safe, runs before the bash 4 sections).
if [[ ${1:-} == --image ]]; then
    img=${2:-}; drv=""; yes=0; shift 2 || die "--image needs a file"
    for a in "$@"; do case "$a" in --yes|-y) yes=1 ;; -*) die "unknown option $a" ;; *) drv=${a#/dev/} ;; esac; done
    [[ $drv != DRIVE=* ]] || die "pass the disk name after the image path without the DRIVE= prefix"
    write_image "$img" "$drv" "$yes"
    exit 0
fi

# ---------------------------------------------------------------------------
# Models: short name -> "description|gguf glob|ple glob(s) (optional, :-separated)"
# ---------------------------------------------------------------------------
declare -A MODELS=(
    [0.8b]="Qwen3.5-0.8B Q8_0|models--unsloth--Qwen3.5-0.8B-GGUF/snapshots/*/Qwen3.5-0.8B-Q8_0.gguf|"
    [2b]="Qwen3.5-2B Q8_0|models--unsloth--Qwen3.5-2B-GGUF/snapshots/*/Qwen3.5-2B-Q8_0.gguf|"
    [4b]="Qwen3.5-4B Q8_0|models--unsloth--Qwen3.5-4B-GGUF/snapshots/*/Qwen3.5-4B-Q8_0.gguf|"
    [9b]="Qwen3.5-9B Q8_0|models--unsloth--Qwen3.5-9B-GGUF/snapshots/*/Qwen3.5-9B-Q8_0.gguf|"
    [qwen4]="Qwen4-35B-A3B UD-IQ4_XS + PLE n-gram|models--unsloth--Qwen4-35B-A3B-GGUF/snapshots/*/UD-IQ4_XS/Qwen4-35B-A3B-UD-IQ4_XS-00001-of-00002.gguf|models--alesha-pro--Qwen4-35B-A3B-GSQ-RCO-Uncensored-GGUF/snapshots/*/ngram/Qwen4-35B-A3B-ngram-IQ4_NL.gguf:models--unsloth--Qwen4-35B-A3B-GGUF/snapshots/*/UD-IQ4_XS/Qwen4-35B-A3B-UD-IQ4_XS-00002-of-00002.gguf"
)
MODEL_ORDER=(0.8b 2b 4b 9b qwen4)

first_match() {   # :-separated globs relative to $HF -> newest match or fail
    local pats pat m
    IFS=':' read -ra pats <<<"$1"
    for pat in "${pats[@]}"; do
        # shellcheck disable=SC2012,SC2086
        m=$(ls -1t "$HF"/$pat 2>/dev/null | head -1 || true)
        if [[ -n $m ]]; then
            echo "$m"
            return 0
        fi
    done
    return 1
}

resolve_model() {   # sets GGUF, PLE, MODEL_DESC, MODEL_TAG
    local key="${1,,}" g p
    case "$key" in
        0.8|0.8b|08b) key=0.8b ;;
        2|2b) key=2b ;;
        4|4b) key=4b ;;
        9|9b) key=9b ;;
        q4|qwen4|qwen4-35b|35b) key=qwen4 ;;
    esac
    if [[ -n ${MODELS[$key]+x} ]]; then
        IFS='|' read -r MODEL_DESC g p <<<"${MODELS[$key]}"
        GGUF=$(first_match "$g") || die "$MODEL_DESC is not in $HF (pattern $g)"
        PLE=""
        if [[ -n $p ]]; then
            PLE=$(first_match "$p") || die "$MODEL_DESC needs its PLE file, not found (pattern $p)"
        fi
        MODEL_TAG=$key
    elif [[ -f $1 && $1 == *.gguf ]]; then
        GGUF=$(readlink -f "$1"); PLE=""; MODEL_DESC=$(basename "$1"); MODEL_TAG=custom
    else
        die "unknown model '$1' (try --list)"
    fi
}

# ---------------------------------------------------------------------------
# Drive description
# ---------------------------------------------------------------------------

describe_drive() {
    lsblk -dn -o SIZE,VENDOR,MODEL,SERIAL "/dev/$1" | sed 's/  */ /g;s/^ //'
}

# ---------------------------------------------------------------------------
# Usage screen
# ---------------------------------------------------------------------------
if [[ -t 1 ]]; then
    B=$'\e[1m'; D=$'\e[2m'; C=$'\e[36m'; G=$'\e[32m'; Y=$'\e[33m'; R=$'\e[31m'; N=$'\e[0m'
else
    B=""; D=""; C=""; G=""; Y=""; R=""; N=""
fi

gb() { awk -v b="$1" 'BEGIN{printf "%.1f GB", b/1e9}'; }

# Exact image size produced by qwen35/pack_usb.sh for the given file sizes (bytes):
# 104 MiB ESP/GPT + 4 KiB superblock + each payload 4 KiB-aligned, rounded up to
# 1 MiB, plus 1 MiB tail for the backup GPT.
packed_image_bytes() {
    local data_end=$(( 104*1024*1024 + 4096 )) sz
    for sz in "$@"; do
        data_end=$(( ((data_end + 4095) / 4096) * 4096 + sz ))
    done
    echo $(( ((data_end + 1048575) / 1048576) * 1048576 + 1048576 ))
}

model_file_sizes() {   # key -> prints "<total_bytes> <packed_img_bytes>"; fails if not downloaded
    local desc g p f gsz psz
    IFS='|' read -r desc g p <<<"${MODELS[$1]}"
    f=$(first_match "$g") || return 1
    gsz=$(stat -L -c%s "$f")
    if [[ -n $p ]]; then
        f=$(first_match "$p") || return 1
        psz=$(stat -L -c%s "$f")
        echo "$(( gsz + psz )) $(packed_image_bytes "$gsz" "$psz")"
    else
        echo "$gsz $(packed_image_bytes "$gsz")"
    fi
}

list_models() {
    local usb_max=0 d sz k desc g p t img_t note
    for d in $(usb_disks); do
        sz=$(lsblk -bdn -o SIZE "/dev/$d")
        (( sz > usb_max )) && usb_max=$sz
    done
    printf "  %s%-7s %-42s %9s%s\n" "$B" "NAME" "MODEL" "SIZE" "$N"
    for k in "${MODEL_ORDER[@]}"; do
        IFS='|' read -r desc g p <<<"${MODELS[$k]}"
        if read -r t img_t < <(model_file_sizes "$k"); then
            note=""
            (( usb_max > 0 && img_t > usb_max )) && note="  ${R}too big for the USB drive${N}"
            printf "  %s%-7s%s %-42s %9s%s\n" "$C" "$k" "$N" "$desc" "$(gb "$t")" "$note"
        else
            printf "  %s%-7s %-42s %9s%s\n" "$D" "$k" "$desc" "not downloaded" "$N"
        fi
    done
    printf "  %s%-7s %s%s\n" "$D" "" "...or the path to any .gguf file" "$N"
}

list_drives() {
    local d any=0 n
    mapfile -t _usb < <(usb_disks)
    n=${#_usb[@]}
    for d in "${_usb[@]}"; do
        any=1
        printf "  %s%-7s%s %s" "$C" "$d" "$N" "$(describe_drive "$d")"
        (( n == 1 )) && printf "  %s<- used when you don't name a drive%s" "$G" "$N"
        echo
    done
    (( any )) || echo "  ${Y}No USB drive (<= 64 GB) plugged in.${N} Plug one in, or use --build-only."
    echo "  ${D}Internal disks and USB drives over 64 GB are never offered and are refused if named.${N}"
}

list_all() {
    echo "${B}MODELS${N}"
    list_models
    echo
    echo "${B}USB DRIVES${N}"
    list_drives
}

usage() {
    echo "${B}buildusb-writeusb.sh${N}: build a bootable llm.asm USB stick for a model"
    echo
    echo "${B}USAGE${N}"
    echo "  ./buildusb-writeusb.sh ${C}MODEL${N} [${C}DRIVE${N}] [options]"
    echo
    list_all
    echo
    echo "${B}OPTIONS${N}"
    echo "  --target ad10x|ga10x|gp10x   GPU: ${C}ad10x${N} = RTX 40xx (default), ${C}ga10x${N} = RTX 30xx, ${C}gp10x${N} = GTX 10xx (scaffold)"
    echo "  --build-only           build the image in scratch/usb/, don't write it"
    echo "  --yes                  skip the \"type the drive name\" confirmation"
    echo "  --list                 show only the models and drives"
    echo
    echo "${B}EXAMPLES${N}"
    echo "  ./buildusb-writeusb.sh 9b                 ${D}# Qwen3.5-9B to the only USB drive${N}"
    echo "  ./buildusb-writeusb.sh 2b sdb             ${D}# Qwen3.5-2B to /dev/sdb${N}"
    echo "  ./buildusb-writeusb.sh 4b --build-only    ${D}# just make the image${N}"
    echo "  ./buildusb-writeusb.sh qwen4,9b,0.8b      ${D}# several models, menu at boot (first = default)${N}"
}

# ---------------------------------------------------------------------------
# Arguments
# ---------------------------------------------------------------------------
TARGET=nvidia-ad10x; BUILD_ONLY=0; YES=0; MODEL_ARG=""; DRIVE=""
while (( $# )); do
    case "$1" in
        --target) shift; case "${1:-}" in
                      ad10x|nvidia-ad10x|4090|40*) TARGET=nvidia-ad10x ;;
                      ga10x|nvidia-ga10x|3090|30*) TARGET=nvidia-ga10x ;;
                      gp10x|nvidia-gp10x|1060|10*) TARGET=nvidia-gp10x ;;
                      *) die "--target must be ad10x, ga10x or gp10x" ;;
                  esac ;;
        --build-only) BUILD_ONLY=1 ;;
        --yes|-y) YES=1 ;;
        --list|-l) list_all; exit 0 ;;
        -h|--help) usage; exit 0 ;;
        -*) die "unknown option $1" ;;
        *) if [[ -z $MODEL_ARG ]]; then MODEL_ARG=$1
           elif [[ -z $DRIVE ]]; then DRIVE=${1#/dev/}
           else die "unexpected argument $1"; fi ;;
    esac
    shift
done
[[ -n $MODEL_ARG ]] || { usage; exit 0; }

# One or more models; the first is the boot menu's default.
[[ $MODEL_ARG != *, ]] || die "empty model name in '$MODEL_ARG'"
IFS=',' read -ra _models <<<"$MODEL_ARG"
(( ${#_models[@]} >= 1 && ${#_models[@]} <= 9 )) || die "give 1 to 9 models"
GGUFS=(); PLES=(); DESCS=(); TAGS=()
for _m in "${_models[@]}"; do
    [[ -n $_m ]] || die "empty model name in '$MODEL_ARG'"
    resolve_model "$_m"
    GGUFS+=("$GGUF"); PLES+=("$PLE"); DESCS+=("$MODEL_DESC"); TAGS+=("$MODEL_TAG")
done
MODEL_TAG=$(IFS=+; echo "${TAGS[*]}")
MODEL_DESC=$(IFS=,; echo "${DESCS[*]}"); MODEL_DESC=${MODEL_DESC//,/, }

# Pick and check the drive before the (long) build, so a mistake fails fast.
if (( ! BUILD_ONLY )); then
    if [[ -z $DRIVE ]]; then
        mapfile -t found < <(usb_disks)
        (( ${#found[@]} == 1 )) || { echo "${B}USB DRIVES${N}"; list_drives; die "found ${#found[@]} USB drives; name one (e.g. sdb)"; }
        DRIVE=${found[0]}
    fi
    check_drive "$DRIVE"
fi

# ---------------------------------------------------------------------------
# Build
# ---------------------------------------------------------------------------
[[ $TARGET == nvidia-gp10x || -f $FIRMWARE ]] || die "GSP firmware not found: $FIRMWARE (set FIRMWARE=...)"
[[ -f $TEST_MODEL ]] || die "build test model not found: $TEST_MODEL (set TEST_MODEL=...)"
for n in "$REPO/.tools/nasm/bin" "$REPO/scratch/nasm/bin"; do [[ -x $n/nasm ]] && { export PATH="$n:$PATH"; break; }; done
nasm -v 2>/dev/null | grep -qE 'version (2\.(1[6-9]|[2-9][0-9])|[3-9]\.)' || die "NASM 2.16+ needed"

mkdir -p "$OUT_DIR"
IMG="$OUT_DIR/llm-asm-${TARGET#nvidia-}-$MODEL_TAG.img"

payload_sizes=()
for _i in "${!GGUFS[@]}"; do
    payload_sizes+=("$(stat -L -c%s "${GGUFS[_i]}")")
    [[ -n ${PLES[_i]} ]] && payload_sizes+=("$(stat -L -c%s "${PLES[_i]}")")
done
img_need=$(packed_image_bytes "${payload_sizes[@]}")
host_need=$(( img_need + 128*1024*1024 ))
free=$(df -B1 --output=avail "$OUT_DIR" | tail -1)
(( free > host_need )) || die "not enough space in $OUT_DIR for the image ($((host_need>>30)) GiB needed, $((free>>30)) GiB free)"
if (( ! BUILD_ONLY )); then   # before the long build, not after it
    dev_sz=$(lsblk -bdn -o SIZE "/dev/$DRIVE")
    (( img_need <= dev_sz )) || die "$MODEL_DESC ($((img_need>>20)) MiB) will not fit on /dev/$DRIVE ($((dev_sz>>20)) MiB)"
fi

for _i in "${!GGUFS[@]}"; do
    info "Model:  ${DESCS[_i]}"
    info "        ${GGUFS[_i]}"
    [[ -n ${PLES[_i]} ]] && info "PLE:    ${PLES[_i]}"
done
info "Target: $TARGET"

mk=(make -s -C "$BM" TARGET="$TARGET" MODEL="$TEST_MODEL")
[[ $TARGET == nvidia-gp10x ]] || mk+=(FIRMWARE="$FIRMWARE" GSP_FIRMWARE="$FIRMWARE")
info "Building the EFI loader and engine"
"${mk[@]}" qwen35-efi
info "Packing $IMG"
pack=("${GGUFS[0]}" "$IMG" build/BOOTX64_QWEN35.EFI build/GSP.DAT "${PLES[0]}" --name "${DESCS[0]}")
for (( _i = 1; _i < ${#GGUFS[@]}; _i++ )); do
    pack+=(--add "${GGUFS[_i]}" "${PLES[_i]}" "${DESCS[_i]}")
done
( cd "$BM" && bash qwen35/pack_usb.sh "${pack[@]}" )

if (( BUILD_ONLY )); then
    info "Built $IMG (not written: --build-only)"
    exit 0
fi

# ---------------------------------------------------------------------------
# Write
# ---------------------------------------------------------------------------
check_drive "$DRIVE"   # again: the stick could have been swapped during the build
write_image "$IMG" "$DRIVE" "$YES"
