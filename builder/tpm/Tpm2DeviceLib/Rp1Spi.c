/** @file
  The TPM on SPI bus 0 of a Raspberry Pi 5, at chip select 1: the same pins as on a Raspberry Pi 4 (Spi.c). The SPI controller is
  in the RP1 chip, a PCI device. The TPM is needed before UEFI gives PCI devices their addresses, and these can change later. So
  every transfer looks where the RP1 is, and gives it an address when it has none.

  Registers: the data sheet of the RP1, and of the DW_apb_ssi in the RP2040, which is the same kind of SPI controller.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include <IndustryStandard/Bcm2712.h>
#include <IndustryStandard/Bcm2712Pcie.h>
#include <IndustryStandard/Pci.h>
#include <Library/BaseLib.h>
#include <Library/IoLib.h>
#include <Library/PciSegmentLib.h>
#include <Library/TimerLib.h>
#include <Rp1.h>

#include "Tis.h"

// The RP1 is the only device behind the third PCI controller
#define PCI_ROOT(Register)  PCI_SEGMENT_LIB_ADDRESS (2, 0, 0, 0, Register)
#define PCI_RP1(Register)   PCI_SEGMENT_LIB_ADDRESS (2, 1, 0, 0, Register)
#define RP1_ID              (PCI_VENDOR_ID_RPILTD | (PCI_DEVICE_ID_RP1 << 16))
#define RP1_BAR             (PCI_BASE_ADDRESSREG_OFFSET + 4 * RP1_PERIPHERAL_BAR_INDEX)
#define RP1_SIZE            0x00400000
#define ROOT_BUSES          0x18         // primary, secondary and subordinate bus
#define   ROOT_BUSES_RP1    0x00010100
#define ROOT_WINDOW         0x20         // the memory addresses behind the controller, in MB
#define PCI_COMMAND_ON      (EFI_PCI_COMMAND_MEMORY_SPACE | EFI_PCI_COMMAND_BUS_MASTER)
// Where the processor sees the first address of the controller
#define WINDOW_CPU          BCM2712_BRCMSTB_PCIE2_CPU_MEM_BASE
#define WINDOW_BUS          (BCM2712_BRCMSTB_PCIE2_BASE + PCIE_MISC_CPU_2_PCIE_MEM_WIN0_LO)

// GPIO 7 is chip select 1, 8 is chip select 0, 9 to 11 are MISO, MOSI and the clock
#define PIN_CS_1             7
#define PIN_CS_0             8
#define FIRST_PIN            7
#define LAST_PIN             11
#define PIN_CONTROL(Pin)     (RP1_IO_BANK0_BASE + 8 * (Pin) + 4)
#define   PIN_FUNCTION       0x1F
#define   PIN_FUNCTION_SPI   0
#define   PIN_FUNCTION_RIO   5           // controlled with the registers below
#define   PIN_OVERRIDE       (0xF << 12)
#define PIN_PAD(Pin)         (RP1_PADS_BANK0_BASE + 4 + 4 * (Pin))
#define   PIN_PAD_OUTPUT_OFF BIT7
#define   PIN_PAD_INPUT      BIT6
#define RIO_OUT              (RP1_SYS_RIO0_BASE + 0x0)
#define RIO_OUT_ENABLE       (RP1_SYS_RIO0_BASE + 0x4)
#define RIO_SET              0x2000
#define RIO_CLEAR            0x3000

#define SPI_FORMAT           (RP1_SPI0_BASE + 0x00)
#define   SPI_FORMAT_8_BIT   ((7 << 16) | 7)   // the place of the size depends on the version: the other one is not used
#define SPI_ENABLE           (RP1_SPI0_BASE + 0x08)
#define SPI_CHIP             (RP1_SPI0_BASE + 0x10)
#define   SPI_CHIP_1         BIT1
#define SPI_DIVIDER          (RP1_SPI0_BASE + 0x14)
#define SPI_RECEIVED         (RP1_SPI0_BASE + 0x24)
#define SPI_INTERRUPTS       (RP1_SPI0_BASE + 0x2C)
#define SPI_DATA             (RP1_SPI0_BASE + 0x60)

// 4 MHz from the 200 MHz of the RP1. The TPM can do 43 MHz.
#define CLOCK_DIVIDER  50

#define TIMEOUT          10000  // microseconds
#define MAX_WAIT_STATES  10000  // bytes
#define TPM_ADDRESS      0xD4   // registers are at 0xD4xxxx

// Find the registers of the RP1 for the processor
STATIC
EFI_STATUS
FindRp1 (
  OUT UINTN  *Rp1
  )
{
  UINT32  First;
  UINT32  Bar;
  UINT32  Window;

  if (((PciSegmentRead32 (PCI_ROOT (ROOT_BUSES)) >> 8) & 0xFF) != 1) {
    PciSegmentWrite32 (PCI_ROOT (ROOT_BUSES), ROOT_BUSES_RP1);
  }

  if (PciSegmentRead32 (PCI_RP1 (PCI_VENDOR_ID_OFFSET)) != RP1_ID) {
    return EFI_NOT_FOUND;
  }

  First  = MmioRead32 (WINDOW_BUS);
  Bar    = PciSegmentRead32 (PCI_RP1 (RP1_BAR)) & ~0xFU;
  Window = PciSegmentRead32 (PCI_ROOT (ROOT_WINDOW));
  if (  ((PciSegmentRead16 (PCI_ROOT (PCI_COMMAND_OFFSET)) & PCI_COMMAND_ON) != PCI_COMMAND_ON)
     || ((PciSegmentRead16 (PCI_RP1 (PCI_COMMAND_OFFSET)) & EFI_PCI_COMMAND_MEMORY_SPACE) == 0)
     || (Bar < First)
     || (Bar < ((Window & 0xFFF0) << 16))
     || (Bar + RP1_SIZE - 1 > (Window | 0xFFFFF)))
  {
    // UEFI did not get to this yet. It does not mind that there is something already.
    Bar = First;
    PciSegmentWrite32 (PCI_ROOT (ROOT_WINDOW), ((Bar + RP1_SIZE - 1) & 0xFFF00000) | (Bar >> 16));
    PciSegmentWrite32 (PCI_RP1 (RP1_BAR), Bar);
    PciSegmentOr16 (PCI_ROOT (PCI_COMMAND_OFFSET), PCI_COMMAND_ON);
    PciSegmentOr16 (PCI_RP1 (PCI_COMMAND_OFFSET), EFI_PCI_COMMAND_MEMORY_SPACE);
  }

  *Rp1 = WINDOW_CPU + (Bar - First);
  return EFI_SUCCESS;
}

// Send one byte and receive one at the same time
STATIC
EFI_STATUS
Exchange (
  IN  UINTN  Rp1,
  IN  UINT8  Out,
  OUT UINT8  *In
  )
{
  UINTN  Time;

  MmioWrite32 (Rp1 + SPI_DATA, Out);
  for (Time = 0; MmioRead32 (Rp1 + SPI_RECEIVED) == 0; Time++) {
    if (Time >= TIMEOUT) {
      return EFI_TIMEOUT;
    }

    MicroSecondDelay (1);
  }

  *In = (UINT8)MmioRead32 (Rp1 + SPI_DATA);
  return EFI_SUCCESS;
}

EFI_STATUS
TisOpen (
  VOID
  )
{
  EFI_STATUS  Status;
  UINTN       Rp1;
  UINTN       Pin;

  Status = FindRp1 (&Rp1);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  // The controller ends the chip select when it has nothing to send, and the TPM does not allow that. So this does it by hand.
  MmioWrite32 (Rp1 + RIO_OUT + RIO_SET, (1 << PIN_CS_0) | (1 << PIN_CS_1));
  MmioWrite32 (Rp1 + RIO_OUT_ENABLE + RIO_SET, (1 << PIN_CS_0) | (1 << PIN_CS_1));
  for (Pin = FIRST_PIN; Pin <= LAST_PIN; Pin++) {
    MmioAndThenOr32 (
      Rp1 + PIN_CONTROL (Pin),
      ~(UINT32)(PIN_FUNCTION | PIN_OVERRIDE),
      Pin <= PIN_CS_0 ? PIN_FUNCTION_RIO : PIN_FUNCTION_SPI
      );
    MmioAndThenOr32 (Rp1 + PIN_PAD (Pin), ~(UINT32)PIN_PAD_OUTPUT_OFF, PIN_PAD_INPUT);
  }

  return EFI_SUCCESS;
}

// Reading back waits until the pin has changed: the SPI controller is another part of the RP1
STATIC
VOID
SelectTpm (
  IN UINTN    Rp1,
  IN BOOLEAN  Select
  )
{
  MmioWrite32 (Rp1 + RIO_OUT + (Select ? RIO_CLEAR : RIO_SET), 1 << PIN_CS_1);
  MmioRead32 (Rp1 + RIO_OUT);
}

EFI_STATUS
TisTransfer (
  IN     BOOLEAN  Read,
  IN     UINT16   Register,
  IN OUT UINT8    *Data,
  IN     UINTN    Size
  )
{
  EFI_STATUS  Status;
  UINTN       Rp1;
  UINT8       Header[4];
  UINT8       In;
  UINTN       Index;

  if ((Size == 0) || (Size > TIS_MAX_TRANSFER)) {
    return EFI_INVALID_PARAMETER;
  }

  Status = FindRp1 (&Rp1);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Header[0] = (UINT8)((Read ? BIT7 : 0) | (Size - 1));
  Header[1] = TPM_ADDRESS;
  Header[2] = (UINT8)(Register >> 8);
  Header[3] = (UINT8)Register;

  // Turning it off also removes what an earlier transfer left behind
  MmioWrite32 (Rp1 + SPI_ENABLE, 0);
  MmioWrite32 (Rp1 + SPI_FORMAT, SPI_FORMAT_8_BIT);
  MmioWrite32 (Rp1 + SPI_DIVIDER, CLOCK_DIVIDER);
  MmioWrite32 (Rp1 + SPI_INTERRUPTS, 0);
  MmioWrite32 (Rp1 + SPI_CHIP, SPI_CHIP_1);
  MmioWrite32 (Rp1 + SPI_ENABLE, 1);
  SelectTpm (Rp1, TRUE);

  In = 0;
  for (Index = 0; !EFI_ERROR (Status) && (Index < sizeof (Header)); Index++) {
    Status = Exchange (Rp1, Header[Index], &In);
  }

  // The TPM sends 0 in the last bit until it is ready for the data
  for (Index = 0; !EFI_ERROR (Status) && ((In & BIT0) == 0); Index++) {
    Status = (Index < MAX_WAIT_STATES) ? Exchange (Rp1, 0, &In) : EFI_TIMEOUT;
  }

  for (Index = 0; !EFI_ERROR (Status) && (Index < Size); Index++) {
    Status = Exchange (Rp1, Read ? 0 : Data[Index], &In);
    if (Read) {
      Data[Index] = In;
    }
  }

  SelectTpm (Rp1, FALSE);
  return Status;
}
