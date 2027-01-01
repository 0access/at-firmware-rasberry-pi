#!/bin/bash
# Runs in the container of tests/netboot.sh. The output of every machine is in <name>.log.
set -euo pipefail
cd "$(mktemp -d)"
tar -xf -
truncate -s 64M QEMU_EFI.fd QEMU_EFI_NVME.fd QEMU_VARS.fd
A=52:54:00:00:00:0a B=52:54:00:00:00:0b

hex() { tr -d : <<< "$1" | tr a-f A-F; }

# machine <name> <MAC address> <settings> <now|late|lan9514|lan7515|gem>: start a machine and wait until it runs the program from
# the network. lan*: with the USB network chip of a Raspberry Pi 3B or 3B+, played by usb-lan.py. gem: another machine, with the
# Ethernet controller of a Raspberry Pi 5.
# A restart ends the machine: settings would be lost, so on a Raspberry Pi without storage it would never stop.
machine() {
  local name=$1 mac=$2 nic="usb-net,netdev=net,mac=$2" result='no network boot' s i pid
  cp "$3" "$name.fd"
  : > "$name.log"
  local args=(-device "virtio-net-pci,netdev=net,romfile=,mac=$mac")
  [ "$4" = now ] || args=()
  if [[ $4 == lan* ]]; then
    mkdir "$name"
    usb-lan "$4" "$mac" "$name" > "$name.chip" 2>&1 &
    for ((i = 0; i < 50; i++)); do grep -q ready "$name.chip" && break; sleep 0.1; done
    args=(-netdev "stream,id=cable,server=off,addr.type=unix,addr.path=$name/net.sock"
      -netdev "hubport,id=a,hubid=0,netdev=net" -netdev "hubport,id=b,hubid=0,netdev=cable"
      -chardev "socket,id=usb,path=$name/usb.sock" -device "usb-redir,chardev=usb")
  fi
  # cpu max: UEFI only loads its network drivers when there is a random number generator
  local net=user,id=net,tftp=/tftp,bootfile=boot.efi
  if [ "$4" = gem ]; then
    # the second serial port gets the debug output
    args=(-M xlnx-versal-virt -kernel VERSAL_EFI.fd -device virtio-rng-device -nic "$net,mac=$mac" -serial "file:$name.debug")
  else
    args=(-M virt -cpu max -device qemu-xhci -netdev "$net" "${args[@]}"
      -drive "if=pflash,format=raw,readonly=on,file=QEMU_EFI.fd" -drive "if=pflash,format=raw,file=$name.fd")
  fi
  qemu-system-aarch64 -m 1G -display none -no-reboot -monitor "unix:$name.sock,server,nowait" -serial "file:$name.log" \
    "${args[@]}" > "$name.qemu" 2>&1 &
  pid=$!
  for ((s = 0; s < LIMIT; s++)); do
    if grep -aqi "NETBOOT-OK.*$mac" "$name.log"; then result=ok; break; fi
    # The RNDIS driver of EDK2 cannot receive from the USB adapter of QEMU, so there it counts that UEFI tries to boot from it
    if [ "$4" = "done" ] && grep -aq "Booting UEFI PXEv4 (MAC:$(hex "$mac"))" "$name.log"; then result=ok; break; fi
    if grep -aqsE 'Synchronous Exception|ASSERT \[' "$name.log" "$name.debug"; then result=crash; break; fi
    kill -0 $pid 2>/dev/null || { result=restart; break; }
    if [ "$4" = late ] && grep -aq 'trying again' "$name.log"; then
      echo "device_add $nic" | socat -t 1 - "unix-connect:$name.sock" >/dev/null
      set -- "$1" "$2" "$3" "done"
    fi
    sleep 1
  done
  kill $pid 2>/dev/null || true; wait $pid 2>/dev/null || true
  if [[ $4 == lan* ]]; then
    for ((i = 0; i < 20; i++)); do grep -q sent= "$name.chip" && break; sleep 0.1; done
    sed 's/^/      chip: /' "$name.chip" | tail -8
    # it got past packets with an error, and filled up a transfer that would not have ended
    [ "$result" != ok ] || grep -Eq 'bad=[1-9].* filled=[1-9]' "$name.chip" || result='not everything was tested'
  fi
  if [ "$result" != ok ]; then
    echo "FAIL  $name: $result after ${s}s. QEMU and the last lines of the serial port:"
    cat "$name.qemu"
    cat "$name.debug" "$name.log" 2>/dev/null | tr -d '\000\r' | sed 's/\x1b\[[0-9;?]*[A-Za-z]//g' | grep -aE '.' | grep -avE '^VirtioInput|^Loading driver|^add-symbol|^InstallProtocol|^Protect|^  - 0x' | tail -25
    return 1
  fi
  if [ "$4" = "done" ]; then echo "OK    $name: found, and UEFI tries to boot from it after ${s}s"
  else echo "OK    $name: started from the network after ${s}s"; fi
}

# disk_machine <name> <firmware> <settings> <network option> <network|disk> <boot option>: start a machine that has a system on its
# NVMe disk. Check where its system comes from, and which boot option was the first that it tried
disk_machine() {
  local name=$1 want=$5 result=nothing first s pid
  cp "$3" "$name.fd"; cp nvme.img "$name.img"; : > "$name.log"
  qemu-system-aarch64 -M virt -cpu max -m 1G -display none -no-reboot -monitor none -serial "file:$name.log" \
    -drive "if=pflash,format=raw,readonly=on,file=$2" -drive "if=pflash,format=raw,file=$name.fd" \
    -drive "if=none,id=disk,format=raw,file=$name.img" -device nvme,drive=disk,serial=1 \
    -netdev "user,id=net$4" -device virtio-net-pci,netdev=net,romfile= > "$name.qemu" 2>&1 &
  pid=$!
  for ((s = 0; s < LIMIT; s++)); do
    if grep -aq NETBOOT-OK "$name.log"; then result=network; break; fi
    if grep -aq DISK-OK "$name.log"; then result=disk; break; fi
    kill -0 $pid 2>/dev/null || { result=restart; break; }
    sleep 1
  done
  kill $pid 2>/dev/null || true; wait $pid 2>/dev/null || true
  first=$(tr -d '\r' < "$name.log" | sed -n 's/^.*\[Bds\]Booting //p' | head -1)
  if [ "$result" = "$want" ] && [[ $first == "$6"* ]]; then echo "      $name: $result after ${s}s"; return 0; fi
  echo "FAIL  $name: system from: $result, after ${s}s; the first try was: $first"
  cat "$name.qemu"
  tr -d '\000\r' < "$name.log" | sed 's/\x1b\[[0-9;?]*[A-Za-z]//g' | grep -a . | grep -avE '^VirtioInput|^Loading|^add-symbol|^Install|^Protect|^  - 0x' | tail -25
  return 1
}

# boot_macs <settings>: the MAC addresses in the boot options that are saved there
boot_macs() { virt-fw-vars -i "$1" --print --verbose 2>/dev/null | sed -nE 's/.*title="[^"]*MAC:([0-9A-F]{12}).*/\1/p' | sort -u; }

failed=0
machine board-a $A QEMU_VARS.fd now &
first=$!
machine late-adapter $A QEMU_VARS.fd late &
late=$!
wait $first || failed=1
if [ $failed = 0 ]; then
  if [[ $(boot_macs board-a.fd) == *"$(hex $A)"* ]]; then echo "OK    board-a: its boot options contain its MAC address"
  else echo "FAIL  board-a: no MAC address in its boot options, so the next test means nothing"; failed=1; fi
  machine board-b-with-settings-of-a $B board-a.fd now || failed=1
  macs=$(boot_macs board-b-with-settings-of-a.fd)
  if [ "$macs" = "$(hex $B)" ]; then echo "OK    board-b: only its own boot options are left"
  else echo "FAIL  board-b: boot options for: ${macs:-nothing}"; failed=1; fi
fi
wait $late || failed=1

machine pi-3b 52:54:00:00:00:0c QEMU_VARS.fd lan9514 &
first=$!
machine pi-3b-plus 52:54:00:00:00:0d QEMU_VARS.fd lan7515 &
second=$!
machine pi-5 52:54:00:00:00:0e QEMU_VARS.fd gem || failed=1
wait $first || failed=1
wait $second || failed=1

# A disk with a system on it
printf 'echo "DISK-OK"\nsleep 600\n' > disk.cfg
grub-mkstandalone --disable-shim-lock -O arm64-efi -o disk.efi --modules="echo sleep" --install-modules="echo sleep normal" \
  --locales= --fonts= --themes= boot/grub/grub.cfg=disk.cfg
truncate -s 64M nvme.img
mformat -i nvme.img -F ::
mmd -i nvme.img ::/EFI ::/EFI/BOOT
mcopy -i nvme.img disk.efi ::/EFI/BOOT/BOOTAA64.EFI
# settings of an installation: its boot option is the first one
virt-fw-vars -i QEMU_VARS.fd -o installed.fd --append-boot-filepath '\EFI\BOOT\BOOTAA64.EFI' 2>/dev/null
boot=,tftp=/tftp,bootfile=boot.efi
disk_machine disk-new QEMU_EFI.fd QEMU_VARS.fd "$boot" network "UEFI PXEv4" &
first=$!
disk_machine disk-installed QEMU_EFI.fd installed.fd "$boot" network "UEFI PXEv4" &
second=$!
# every network option has to give up first, which takes about a minute
LIMIT=$((LIMIT * 2)) disk_machine disk-no-server QEMU_EFI.fd installed.fd "" disk "UEFI PXEv4" &
third=$!
disk_machine nvme-first QEMU_EFI_NVME.fd installed.fd "$boot" disk "file BOOTAA64.EFI" &
fourth=$!
if wait $first; then
  echo "OK    a system on the disk: the network is first"
  if disk_machine nvme-first-rebuilt QEMU_EFI_NVME.fd disk-new.fd "$boot" disk "UEFI QEMU NVMe"; then echo "OK    another order after a rebuild, with the old settings: the disk is first"
  else failed=1; fi
else failed=1; fi
if wait $second; then echo "OK    an installed system that put itself first: the network is first"; else failed=1; fi
if wait $third; then echo "OK    nothing on the network: the disk starts"; else failed=1; fi
if wait $fourth; then echo "OK    the order with NVMe first: the installed system starts"; else failed=1; fi
exit $failed
