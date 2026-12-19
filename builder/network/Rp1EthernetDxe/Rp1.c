/** @file
  The RP1 around the Ethernet controller. The bootloader of the Raspberry Pi 5 can leave the clocks and the PHY off.

  Registers: the data sheet of the RP1, and for the clocks (not in there) what the Linux driver clk-rp1 uses.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include <Protocol/Rp1Bus.h>
#include <Protocol/RpiFirmware.h>
#include <Rp1.h>

#include "Gem.h"

// 1 GHz of the PLL / 8 = 125 MHz for the controller, and the 50 MHz of the crystal for its time stamps
#define PLL_STATUS            (RP1_PLL_SYS_BASE + 0x00)
#define   PLL_STATUS_LOCKED   BIT31
#define   PLL_STATUS_DIVIDE_1 1
#define PLL_POWER             (RP1_PLL_SYS_BASE + 0x04)
#define   PLL_POWER_OFF       0x3F
#define   PLL_POWER_INTEGER   BIT2
#define PLL_MULTIPLY          (RP1_PLL_SYS_BASE + 0x08)
#define PLL_FRACTION          (RP1_PLL_SYS_BASE + 0x0C)
#define PLL_SECOND            (RP1_PLL_SYS_BASE + 0x14)
#define   PLL_SECOND_RESET    BIT16
#define   PLL_SECOND_DIVIDE   0x1F00
#define   PLL_SECOND_8        (8 << 8)
#define CLOCK_ETH             (RP1_CLOCKS_MAIN_BASE + 0x64)
#define CLOCK_ETH_TIME        (RP1_CLOCKS_MAIN_BASE + 0x134)
#define   CLOCK_ENABLE        BIT11
#define   CLOCK_SOURCE        0x3E0    // 0 is the right one for both
#define CLOCK_DIVIDE          0x4      // from the address of the clock

// The reset of the PHY is at GPIO 32: pin 4 of bank 1. Low is reset.
#define PHY_RESET_PIN         4
#define PIN_CONTROL           (RP1_IO_BANK1_BASE + 8 * PHY_RESET_PIN + 4)
#define   PIN_FUNCTION        0x1F
#define   PIN_FUNCTION_RIO    5
#define   PIN_OVERRIDE        (0xF << 12)
#define PIN_PAD               (RP1_PADS_BANK1_BASE + 4 + 4 * PHY_RESET_PIN)
#define   PIN_PAD_OUTPUT_OFF  BIT7
#define   PIN_PAD_INPUT       BIT6
#define RIO_SET               0x2000
#define RIO_CLEAR             0x3000
#define RIO_OUT               (RP1_SYS_RIO1_BASE + 0x0)
#define RIO_OUT_ENABLE        (RP1_SYS_RIO1_BASE + 0x4)

#define PLL_TIMEOUT      100000   // microseconds
#define PHY_RESET_TIME   5000
#define PHY_START_TIME   50000

// At most 8 reads and writes at a time, as Linux does
#define AXI_PIPELINE     0x00010808

EFI_GUID  *gGemParentProtocol = &gRp1BusProtocolGuid;

EFI_STATUS
GemPlatformEntry (
  VOID
  )
{
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
StartPll (
  IN UINTN  Rp1
  )
{
  UINTN   Time;
  UINT32  Second;

  if ((MmioRead32 (Rp1 + PLL_STATUS) & PLL_STATUS_LOCKED) == 0) {
    MmioWrite32 (Rp1 + PLL_POWER, PLL_POWER_OFF);
    MmioWrite32 (Rp1 + PLL_MULTIPLY, 20);
    MmioWrite32 (Rp1 + PLL_FRACTION, 0);
    MmioWrite32 (Rp1 + PLL_STATUS, PLL_STATUS_DIVIDE_1);
    MmioWrite32 (Rp1 + PLL_POWER, PLL_POWER_INTEGER);
    for (Time = 0; (MmioRead32 (Rp1 + PLL_STATUS) & PLL_STATUS_LOCKED) == 0; Time += 10) {
      if (Time >= PLL_TIMEOUT) {
        DEBUG ((DEBUG_ERROR, "Rp1Ethernet: the PLL does not start\n"));
        return EFI_TIMEOUT;
      }

      gBS->Stall (10);
    }
  }

  Second = MmioRead32 (Rp1 + PLL_SECOND);
  if ((Second & (PLL_SECOND_RESET | PLL_SECOND_DIVIDE)) != PLL_SECOND_8) {
    // It can only change while it is in reset
    Second = (Second & ~(UINT32)PLL_SECOND_DIVIDE) | PLL_SECOND_8 | PLL_SECOND_RESET;
    MmioWrite32 (Rp1 + PLL_SECOND, Second);
    gBS->Stall (1);
    MmioWrite32 (Rp1 + PLL_SECOND, Second & ~(UINT32)PLL_SECOND_RESET);
  }

  return EFI_SUCCESS;
}

STATIC
VOID
StartClock (
  IN UINTN  Clock
  )
{
  UINT32  Control;

  Control = MmioRead32 (Clock);
  if (((Control & (CLOCK_ENABLE | CLOCK_SOURCE)) == CLOCK_ENABLE) && (MmioRead32 (Clock + CLOCK_DIVIDE) == 1)) {
    return;
  }

  Control &= ~(UINT32)(CLOCK_ENABLE | CLOCK_SOURCE);
  MmioWrite32 (Clock, Control);
  gBS->Stall (10);
  MmioWrite32 (Clock + CLOCK_DIVIDE, 1);
  MmioWrite32 (Clock, Control | CLOCK_ENABLE);
}

STATIC
VOID
ResetPhy (
  IN UINTN  Rp1
  )
{
  MmioWrite32 (Rp1 + RIO_OUT + RIO_CLEAR, 1 << PHY_RESET_PIN);
  MmioWrite32 (Rp1 + RIO_OUT_ENABLE + RIO_SET, 1 << PHY_RESET_PIN);
  MmioAndThenOr32 (Rp1 + PIN_CONTROL, ~(UINT32)(PIN_FUNCTION | PIN_OVERRIDE), PIN_FUNCTION_RIO);
  MmioAndThenOr32 (Rp1 + PIN_PAD, ~(UINT32)PIN_PAD_OUTPUT_OFF, PIN_PAD_INPUT);
  MmioRead32 (Rp1 + PIN_PAD);   // wait until the writes have arrived
  gBS->Stall (PHY_RESET_TIME);
  MmioWrite32 (Rp1 + RIO_OUT + RIO_SET, 1 << PHY_RESET_PIN);
  MmioRead32 (Rp1 + PIN_PAD);
  gBS->Stall (PHY_START_TIME);
}

STATIC
EFI_STATUS
FindMacAddress (
  OUT EFI_MAC_ADDRESS  *Mac
  )
{
  EFI_STATUS                      Status;
  RASPBERRY_PI_FIRMWARE_PROTOCOL  *Firmware;

  ZeroMem (Mac, sizeof (*Mac));
  Status = gBS->LocateProtocol (&gRaspberryPiFirmwareProtocolGuid, NULL, (VOID **)&Firmware);
  if (!EFI_ERROR (Status)) {
    Status = Firmware->GetMacAddress (Mac->Addr);
  }

  if (!EFI_ERROR (Status) && (((Mac->Addr[0] & BIT0) != 0) || IsZeroBuffer (Mac->Addr, 6))) {
    Status = EFI_NOT_FOUND;
  }

  return Status;
}

EFI_STATUS
GemPlatformStart (
  IN  EFI_HANDLE    Controller,
  IN  VOID          *Parent,
  OUT GEM_PLATFORM  *Platform
  )
{
  EFI_STATUS  Status;
  UINTN       Rp1;
  UINTN       Size;

  Rp1                     = (UINTN)((RP1_BUS_PROTOCOL *)Parent)->GetPeripheralBase (Parent);
  Platform->Base          = Rp1 + RP1_ETH_BASE;
  Platform->AxiPipeline   = AXI_PIPELINE;
  Platform->PhyClockDelay = TRUE;

  Status = FindMacAddress (&Platform->Mac);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Rp1Ethernet: no MAC address: %r\n", Status));
    return Status;
  }

  Status = StartPll (Rp1);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  StartClock (Rp1 + CLOCK_ETH);
  StartClock (Rp1 + CLOCK_ETH_TIME);
  ResetPhy (Rp1);

  Status = gBS->HandleProtocol (Controller, &gEfiPciIoProtocolGuid, (VOID **)&Platform->PciIo);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = Platform->PciIo->AllocateBuffer (
                              Platform->PciIo,
                              AllocateAnyPages,
                              EfiBootServicesData,
                              EFI_SIZE_TO_PAGES (sizeof (GEM_MEMORY)),
                              (VOID **)&Platform->Memory,
                              0
                              );
  if (EFI_ERROR (Status)) {
    Platform->Memory = NULL;
    return Status;
  }

  Size   = sizeof (GEM_MEMORY);
  Status = Platform->PciIo->Map (
                              Platform->PciIo,
                              EfiPciIoOperationBusMasterCommonBuffer,
                              Platform->Memory,
                              &Size,
                              &Platform->DeviceAddress,
                              &Platform->Mapping
                              );
  if (!EFI_ERROR (Status) && (Size < sizeof (GEM_MEMORY))) {
    Platform->PciIo->Unmap (Platform->PciIo, Platform->Mapping);
    Status = EFI_OUT_OF_RESOURCES;
  }

  if (EFI_ERROR (Status)) {
    Platform->PciIo->FreeBuffer (Platform->PciIo, EFI_SIZE_TO_PAGES (sizeof (GEM_MEMORY)), Platform->Memory);
    Platform->Memory = NULL;
    return Status;
  }

  ZeroMem (Platform->Memory, sizeof (GEM_MEMORY));
  return EFI_SUCCESS;
}

VOID
GemPlatformStop (
  IN GEM_PLATFORM  *Platform
  )
{
  Platform->PciIo->Unmap (Platform->PciIo, Platform->Mapping);
  Platform->PciIo->FreeBuffer (Platform->PciIo, EFI_SIZE_TO_PAGES (sizeof (GEM_MEMORY)), Platform->Memory);
}
