// Test builder/tpm/Tpm2DeviceLib (Tis.c with Spi.c, or with Rp1Spi.c when RP1 is defined) on the computer that builds the
// firmware. This file plays the SPI controller of the Raspberry Pi and the registers of the TPM; swtpm runs the commands.
// tests/tpm.sh starts it.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

// --- the part of EDK2 that the driver uses
typedef uint8_t UINT8; typedef uint16_t UINT16; typedef uint32_t UINT32; typedef uint64_t UINTN; typedef uint8_t BOOLEAN;
typedef uint64_t EFI_STATUS; typedef void VOID;
typedef struct { int Unused; } TPM2_DEVICE_INTERFACE;
#define STATIC static
#define IN
#define OUT
#define EFIAPI
#define TRUE 1
#define FALSE 0
#define MAX_UINT32 0xFFFFFFFFu
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define BIT0 1u
#define BIT1 2u
#define BIT2 4u
#define BIT3 8u
#define BIT4 16u
#define BIT5 32u
#define BIT6 64u
#define BIT7 128u
#define BIT16 (1u << 16)
#define BIT17 (1u << 17)
enum { EFI_SUCCESS, EFI_INVALID_PARAMETER, EFI_UNSUPPORTED, EFI_BUFFER_TOO_SMALL, EFI_DEVICE_ERROR, EFI_NOT_FOUND, EFI_TIMEOUT };
#define EFI_ERROR(s) ((s) != EFI_SUCCESS)
#define DEBUG(x)
#define SwapBytes32 __builtin_bswap32
static UINT32 ReadUnaligned32(UINT32 *p) { UINT32 v; memcpy(&v, p, 4); return v; }
static uint64_t now;
static void MicroSecondDelay(UINTN us) { now += us; }
static UINT32 hash_mask;
#define PcdSet32S(pcd, value) (hash_mask = (value), EFI_SUCCESS)

// --- the TPM
enum { TPM, LOW, HIGH } line = TPM;   // LOW and HIGH: there is no TPM, and the line always has that level
static int swtpm, locality, state, waits, hang;   // state: 0 idle, 1 ready, 2 receiving, 3 answer
static UINT8 fifo[4096];
static int length, position;

static void execute(void) {
  if (hang) return;
  assert(write(swtpm, fifo, length) == length);
  length = read(swtpm, fifo, sizeof fifo);
  assert(length >= 10);
  position = 0; state = 3;
}
static int expects(void) { return state == 2 && (length < 6 || length < (int)__builtin_bswap32(ReadUnaligned32((UINT32 *)(fifo + 2)))); }
static UINT8 read_register(int reg, int i) {
  if (reg == 0xF00) return (UINT8[]){0xD1, 0x15, 0x1B, 0x00}[i];
  if (reg == 0) return 0x80 | (locality ? 0x20 : 0);
  assert(locality);
  if (reg == 0x24) { assert(state == 3 && position < length); return fifo[position++]; }
  int burst = 1 + (now / 100 * 7 + position + length) % 64;   // another value every time
  if (state == 3 && burst > length - position) burst = length - position;
  UINT8 sts[4] = {0x80 | (state == 1 ? 0x40 : 0) | (state == 3 && position < length ? 0x10 : 0) | (expects() ? 8 : 0), burst, 0, 0};
  assert(reg >= 0x18 && reg + i < 0x1C);
  return sts[reg - 0x18 + i];
}
static void write_register(int reg, UINT8 v) {
  if (reg == 0) { assert(v == 2); locality = 1; return; }
  assert(locality);
  if (reg == 0x24) { assert(state == 1 || state == 2); if (state == 1) length = 0; state = 2; fifo[length++] = v; return; }
  assert(reg == 0x18);
  if (v == 0x40) state = state == 0 || state == 1 ? 1 : 0;   // the first one only stops what it was doing
  else { assert(v == 0x20 && state == 2 && !expects()); execute(); }
}

// --- the SPI bus, with the TPM at chip select 1
static UINT8 header[4];
static int count, wait_left;

static UINT8 exchange(UINT8 out) {
  if (line != TPM) return line == LOW ? 0 : 0xFF;
  int n = count++;
  if (n < 3) { header[n] = out; return 0; }
  if (n == 3) { header[3] = out; assert(header[1] == 0xD4); wait_left = waits; return wait_left == 0; }
  if (wait_left > 0) { count--; return --wait_left == 0; }
  int i = n - 4, reg = header[2] << 8 | header[3];
  assert(i <= (header[0] & 0x3F));
  if (header[0] & 0x80) return read_register(reg, i);
  write_register(reg, out);
  return 0;
}
// the chip select ends: no transfer stops early
static void deselect(void) { if (line == TPM && !hang) assert(count == 5 + (header[0] & 0x3F)); }

#ifdef RP1
// --- the RP1: the part that the driver uses of its PCI configuration, pins and SPI controller
#define PCI_SEGMENT_LIB_ADDRESS(s, b, d, f, r) (assert((s) == 2 && (d) == 0 && (f) == 0), (uint64_t)(b) << 20 | (r))
enum { PCI_VENDOR_ID_OFFSET = 0, PCI_COMMAND_OFFSET = 4, PCI_BASE_ADDRESSREG_OFFSET = 0x10, RP1_PERIPHERAL_BAR_INDEX = 1 };
enum { PCI_VENDOR_ID_RPILTD = 0x1DE4, PCI_DEVICE_ID_RP1 = 1, EFI_PCI_COMMAND_MEMORY_SPACE = 2, EFI_PCI_COMMAND_BUS_MASTER = 4 };
#define BCM2712_BRCMSTB_PCIE2_BASE 0x1000120000
#define BCM2712_BRCMSTB_PCIE2_CPU_MEM_BASE 0x1F00000000
#define PCIE_MISC_CPU_2_PCIE_MEM_WIN0_LO 0x400C
enum { RP1_SPI0_BASE = 0x50000, RP1_IO_BANK0_BASE = 0xD0000, RP1_SYS_RIO0_BASE = 0xE0000, RP1_PADS_BANK0_BASE = 0xF0000 };
#define WINDOW 0xC0000000u

static UINT32 root_command, root_buses, root_window, rp1_command, rp1_bar, present = 1;
static UINT32 control[28], pad[28], rio_out, rio_enable, spi[0x100 / 4];
static UINT8 received[32];
static int receive_count, selected;

static void power_on(void) {
  root_command = root_buses = root_window = rp1_command = rp1_bar = rio_out = rio_enable = receive_count = selected = 0;
  memset(spi, 0, sizeof spi);
  for (int i = 0; i < 28; i++) control[i] = 0x9F, pad[i] = 0x96 | (i < 9 ? 8 : 4);
}
static UINT32 PciSegmentRead32(uint64_t a) {
  if (a >> 20) {
    if (((root_buses >> 8) & 0xFF) != 1 || !present) return MAX_UINT32;
    return a == 1 << 20 ? 0x00011DE4 : a == (1 << 20 | 4) ? rp1_command : (assert(a == (1 << 20 | 0x14)), rp1_bar);
  }
  return a == 4 ? root_command : a == 0x18 ? root_buses : (assert(a == 0x20), root_window);
}
static UINT16 PciSegmentRead16(uint64_t a) { return PciSegmentRead32(a); }
static void PciSegmentWrite32(uint64_t a, UINT32 v) {
  if (a == 0x18) root_buses = v;
  else if (a == 0x20) root_window = v & 0xFFF0FFF0;
  else { assert(a == (1 << 20 | 0x14)); rp1_bar = v & ~(0x400000 - 1); }
}
static void PciSegmentOr16(uint64_t a, UINT16 v) { if (a == 4) root_command |= v; else { assert(a == (1 << 20 | 4)); rp1_command |= v; } }

static UINT32 rp1_offset(UINTN a) {   // only gets there when both PCI devices let it through
  UINT32 bus = a - BCM2712_BRCMSTB_PCIE2_CPU_MEM_BASE + WINDOW;
  assert(a >= BCM2712_BRCMSTB_PCIE2_CPU_MEM_BASE && a < BCM2712_BRCMSTB_PCIE2_CPU_MEM_BASE + 0x40000000);
  assert((root_command & 6) == 6 && bus >= root_window << 16 && bus <= (root_window | 0xFFFFF));
  assert((rp1_command & 2) && bus - rp1_bar < 0x400000);
  return bus - rp1_bar;
}
static UINT32 *rp1_register(UINT32 a) {
  if (a >= RP1_PADS_BANK0_BASE) return &pad[(a - RP1_PADS_BANK0_BASE - 4) / 4];
  if (a >= RP1_SYS_RIO0_BASE) return a == RP1_SYS_RIO0_BASE ? &rio_out : (assert(a == RP1_SYS_RIO0_BASE + 4), &rio_enable);
  assert(a >= RP1_IO_BANK0_BASE && (a & 4));
  return &control[(a - RP1_IO_BANK0_BASE) / 8];
}
// what the TPM sees of a chip select
static int level(int pin) {
  assert((control[pin] & 0xF01F) == 5 && !(pad[pin] & 0x80) && (rio_enable >> pin & 1));
  return rio_out >> pin & 1;
}
static UINT32 MmioRead32(UINTN a) {
  if (a == BCM2712_BRCMSTB_PCIE2_BASE + PCIE_MISC_CPU_2_PCIE_MEM_WIN0_LO) return WINDOW;
  UINT32 o = rp1_offset(a);
  if (o >= RP1_IO_BANK0_BASE) return *rp1_register(o);
  if (o == RP1_SPI0_BASE + 0x24) return receive_count;
  assert(o == RP1_SPI0_BASE + 0x60 && receive_count);
  UINT8 v = received[0];
  memmove(received, received + 1, --receive_count);
  return v;
}
static void MmioWrite32(UINTN a, UINT32 v) {
  UINT32 o = rp1_offset(a);
  if (o >= RP1_IO_BANK0_BASE) {
    UINT32 *r = rp1_register(o & ~0x3000), alias = o >> 12 & 3;
    *r = alias == 0 ? v : alias == 1 ? *r ^ v : alias == 2 ? *r | v : *r & ~v;
    if (r == &rio_out && (control[7] & 0x1F) == 5) {
      assert(level(8));
      if (selected && level(7)) deselect();
      if (!selected && !level(7)) count = 0;
      selected = !level(7);
    }
    return;
  }
  o -= RP1_SPI0_BASE;
  if (o == 0x60) {
    for (int pin = 9; pin <= 11; pin++) assert((control[pin] & 0xF01F) == 0 && (pad[pin] & 0xC0) == 0x40);
    // 8 bits, mode 0, sends and receives; at most 43 MHz from 200 MHz
    assert(spi[2] == 1 && (spi[0] & 0x1F03C0) == 0x70000 && spi[4] == 2 && spi[5] >= 6 && !(spi[5] & 1) && selected);
    assert(receive_count < 32);
    received[receive_count++] = exchange(v);
    return;
  }
  assert(o == 8 || ((o == 0 || o == 0x10 || o == 0x14 || o == 0x2C) && !spi[2]));   // only while it is off
  if (o == 8 && !v) receive_count = 0;
  spi[o / 4] = v;
}
static void MmioAndThenOr32(UINTN a, UINT32 and, UINT32 or) { MmioWrite32(a, (MmioRead32(a) & and) | or); }
static int pins_ready(void) { return selected == 0 && level(7) && level(8) && (pad[9] & 0xC) == 4; }   // and the pulls stay

#include "Rp1Spi.c"
#else
// --- the SPI controller of the Raspberry Pi 3 and 4
#define BCM2836_SPI0_BASE_ADDRESS 0xFE204000u
#define GPIO_FSEL_ALT0 4
static UINT32 cs, clock_divider;
static UINT8 answer;
static int pins, unread;
static void power_on(void) {}
static void GpioPinFuncSet(UINTN pin, UINTN function) { assert(function == GPIO_FSEL_ALT0); pins |= 1 << pin; }
static int pins_ready(void) { return pins == 0xF80; }
static UINT32 MmioRead32(UINTN a) {
  if (a == BCM2836_SPI0_BASE_ADDRESS) return cs | (cs & BIT7 ? BIT16 : 0) | (unread ? BIT17 : 0);
  assert(a == BCM2836_SPI0_BASE_ADDRESS + 4 && unread);
  unread = 0;
  return answer;
}
static void MmioWrite32(UINTN a, UINT32 v) {
  if (a == BCM2836_SPI0_BASE_ADDRESS + 8) { clock_divider = v; return; }
  if (a == BCM2836_SPI0_BASE_ADDRESS + 4) { assert(cs & BIT7 && clock_divider >= 12 && !unread); answer = exchange(v); unread = 1; return; }
  assert(a == BCM2836_SPI0_BASE_ADDRESS && (v & 3) == 1);
  if ((cs & BIT7) && !(v & BIT7)) deselect();
  if (v & BIT5) unread = 0;
  cs = v & (BIT7 | 3); count = 0;
}

#include "Spi.c"
#endif
#include "Tis.c"

#ifdef RP1
#define DRIVER "SPI driver of the Raspberry Pi 5"
#else
#define DRIVER "SPI driver"
#endif
static int failed;
static void check(const char *name, int good) { printf("%s  " DRIVER ": %s\n", good ? "OK  " : "FAIL", name); failed |= !good; }

int main(int argc, char **argv) {
  struct sockaddr_un address = {.sun_family = AF_UNIX};
  UINT8 out[1024], command[1100] = {0x80, 0x01, 0, 0, 0x03, 0xFC, 0, 0, 0x01, 0x7D, 0x03, 0xE8};
  UINT8 tail[6] = {0x00, 0x0B, 0x40, 0x00, 0x00, 0x07};   // SHA-256, TPM_RH_NULL
  // SHA-256 of 1000 times "a"
  UINT8 want[32] = {0x41, 0xed, 0xec, 0xe4, 0x2d, 0x63, 0xe8, 0xd9, 0xbf, 0x51, 0x5a, 0x9b, 0xa6, 0x93, 0x2e, 0x1c,
                    0x20, 0xcb, 0xc9, 0xf5, 0xa5, 0xd1, 0x34, 0x64, 0x5a, 0xdb, 0x5d, 0xb1, 0xb9, 0x73, 0x7e, 0xa3};
  UINT32 size = sizeof out;
  assert(argc == 2);
  strcpy(address.sun_path, argv[1]);
  swtpm = socket(AF_UNIX, SOCK_STREAM, 0);
  assert(connect(swtpm, (struct sockaddr *)&address, sizeof address) == 0);

  power_on();
  line = LOW; check("no TPM, line low", Tpm2RequestUseTpm() == EFI_NOT_FOUND);
  line = HIGH; check("no TPM, line high", Tpm2RequestUseTpm() == EFI_NOT_FOUND);
  check("gives up within a second", now < 1000000);
  check("no commands without a TPM", Tpm2SubmitCommand(12, command, &size, out) == EFI_NOT_FOUND);

  line = TPM;
  check("starts the TPM", Tpm2RequestUseTpm() == EFI_SUCCESS && pins_ready());
  check("finds the hash algorithms, SHA-1 and SHA-256", hash_mask == 3);
  mStarted = FALSE;
  check("accepts a TPM that was already started", Tpm2RequestUseTpm() == EFI_SUCCESS);
  memset(command + 12, 'a', 1000);
  memcpy(command + 1012, tail, 6);
  command[4] = 1018 >> 8; command[5] = 1018 & 0xFF;
  for (waits = 0; waits < 4; waits += 3) {
    size = sizeof out;
    check(waits ? "long command, TPM makes the bus wait" : "long command",
          Tpm2SubmitCommand(1018, command, &size, out) == EFI_SUCCESS && size > 44 && !memcmp(out + 12, want, 32));
  }
  size = 20;
  check("answer that does not fit", Tpm2SubmitCommand(1018, command, &size, out) == EFI_BUFFER_TOO_SMALL);
  size = sizeof out;
  check("works again after that", Tpm2SubmitCommand(1018, command, &size, out) == EFI_SUCCESS && !memcmp(out + 12, want, 32));
#ifdef RP1
  for (int i = 0; i < 3; i++) {
    // UEFI finds the RP1 and gives it an address, and takes it away again
    root_buses = i == 2 ? 0 : 0x010100; root_window = i == 2 ? 0 : 0xC8F0C800; root_command = rp1_command = i == 1 ? 0 : 6;
    rp1_bar = i == 2 ? 0 : 0xC8800000;
    size = sizeof out;
    check((const char *[]){"UEFI moves the RP1", "UEFI turns the RP1 off", "the RP1 has no address"}[i],
          Tpm2SubmitCommand(1018, command, &size, out) == EFI_SUCCESS && !memcmp(out + 12, want, 32) && (i != 0 || rp1_bar == 0xC8800000));
  }
  present = 0; size = sizeof out;
  check("no RP1", Tpm2SubmitCommand(1018, command, &size, out) == EFI_DEVICE_ERROR);
  present = 1;
#endif
  hang = 1; size = sizeof out; now = 0;
  check("TPM that never answers", Tpm2SubmitCommand(1018, command, &size, out) == EFI_DEVICE_ERROR && now > 100000000);
  return failed;
}
