#!/bin/bash
# Runs in the container of tests/device-tree.sh.
set -euo pipefail
cd "$(mktemp -d)"
tar -xf -
for h in Uefi Library/{BaseLib,BaseMemoryLib,FdtLib}; do install -D /dev/null "include/$h.h"; done
gcc -Wall -Werror -fsanitize=address,undefined -Iinclude -I. -o sync device-tree.c -lfdt

# rp1 <dtb>: the node of Raspberry Pi as text
rp1() { dtc -q -I dtb -O dts "$1" | awk '/^\t\t\trp1: rp1 \{|^\t\t\trp1 \{/ { on = 1 } on { print } on && /^\t\t\t\};/ { exit }'; }
nexus=/axi/pcie@1000120000/pci@0,0/rp1_nexus@0,0/pci-ep-bus@1
eth=$nexus/ethernet@40100000
failed=0
for dtb in *.dtb; do
  fail() { echo "FAIL  $dtb: $*"; failed=1; }
  fdtoverlay -i "$dtb" -o merged "$OVERLAY.dtbo" || { fail "the overlay does not fit on it"; continue; }
  (( $(stat -c %s merged) <= LIMIT )) || fail "with the overlay it is larger than $LIMIT bytes"
  ./sync merged out || { fail "Rp1Ethernet.c: error $?"; continue; }
  # the kernel of Raspberry Pi: its node did not change, apart from the MAC address
  [ -n "$(rp1 "$dtb")" ] || fail "there is no node rp1"
  diff <(rp1 "$dtb" | grep -v local-mac-address) <(rp1 out | grep -v local-mac-address) > changes || { fail "the node rp1 changed"; head changes; }
  # the standard kernel: the port has the MAC address and the PHY of this board
  [ "$(fdtget -t bx out $eth local-mac-address)" = "2 0 0 0 0 2a" ] || fail "wrong MAC address"
  old=$(fdtget out /__symbols__ phy1)
  [ "$(fdtget out $eth/mdio/ethernet-phy@1 reg)" = "$(fdtget out "$old" reg)" ] || fail "not the PHY of $old"
  [ "$(fdtget out /aliases ethernet0)" = $eth ] || fail "ethernet0 is another port"
  # what the nodes refer to exists
  [ "$(fdtget out $eth phy-handle)" = "$(fdtget out $eth/mdio/ethernet-phy@1 phandle)" ] || fail "phy-handle"
  clock=$(fdtget out $nexus/clocks@40018000 phandle)
  [ "$(fdtget out $eth clocks)" = "$clock 12 $clock 12 $clock 16 $clock 29" ] || fail "clocks of the port"
  [ "$(fdtget out $nexus/clocks@40018000 clocks)" = "$(fdtget out "$(fdtget out /__symbols__ clk_xosc)" phandle)" ] || fail "clock of the RP1"
  # the TPM: only on with the option tpm
  spi=$nexus/spi@40050000
  want=disabled; [ -z "$TPM" ] || want=okay
  [ "$(fdtget out $spi status)" = $want ] || fail "the SPI bus of the TPM is not $want"
  [ "$(fdtget out $spi clocks)" = "$clock 12" ] || fail "clock of the SPI bus"
  [ "$(fdtget out $spi/tpm@1 reg)" = 1 ] || fail "the TPM is not at chip select 1"
  echo "checked $dtb, PHY $(fdtget out "$old" reg), TPM $want"
done
exit $failed
