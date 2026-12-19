/** @file
  The Ethernet port of the Raspberry Pi 3B (LAN9514) and 3B+ (LAN7515). Both are USB devices of Microchip (SMSC) behind the
  USB hub on the board. This driver only moves packets: the driver NetworkCommon of EDK2 makes a network interface of it.

  The LAN7515 is a LAN7800 with a hub. Registers: the data sheets, and the FreeBSD drivers smsc(4) and muge(4).

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Library/UefiUsbLib.h>
#include <Protocol/RpiFirmware.h>
#include <Protocol/UsbEthernetProtocol.h>
#include <Protocol/UsbIo.h>

#define VENDOR_MICROCHIP  0x0424
#define PRODUCT_LAN9514   0xEC00
#define PRODUCT_LAN7515   0x7800

#define REQUEST_WRITE  0xA0
#define REQUEST_READ   0xA1

// LAN9514
#define L95_INT_STS                0x008
#define L95_TX_CFG                 0x010
#define   L95_TX_CFG_ON            BIT2
#define L95_HW_CFG                 0x014
#define   L95_HW_CFG_NAK_IF_EMPTY  BIT12
#define   L95_HW_CFG_RX_OFFSET     (BIT9 | BIT10)
#define   L95_HW_CFG_MULTI_FRAME   BIT5
#define   L95_HW_CFG_RESET         BIT3
#define   L95_HW_CFG_BURST         BIT1
#define L95_PM_CTRL                0x020
#define   L95_PM_CTRL_PHY_RESET    BIT4
#define L95_LED_CFG                0x024
#define   L95_LED_CFG_ALL          (BIT24 | BIT20 | BIT16)
#define L95_AFC_CFG                0x02C
#define   L95_AFC_CFG_DEFAULT      0x00F830A0
#define   L95_AFC_CFG_PAUSE        0x0F
#define L95_MAC_CR                 0x100
#define   L95_MAC_CR_NO_OWN_RX     BIT23
#define   L95_MAC_CR_FULL_DUPLEX   BIT20
#define   L95_MAC_CR_MULTICAST     BIT19
#define   L95_MAC_CR_PROMISCUOUS   BIT18
#define   L95_MAC_CR_TX            BIT3
#define   L95_MAC_CR_RX            BIT2
#define L95_ADDRH                  0x104
#define L95_ADDRL                  0x108
#define L95_MII_ADDR               0x114
#define L95_MII_DATA               0x118
#define L95_FLOW                   0x11C
#define   L95_FLOW_PAUSE           0xFFFF0002

#define L95_TX_A_ONE_SEGMENT  (BIT13 | BIT12)
#define L95_RX_ERROR          BIT15
#define L95_RX_LENGTH(x)      (((x) >> 16) & 0x3FFF)
#define L95_RX_HEADER         4

// LAN7515
#define L78_INT_STS                0x00C
#define L78_HW_CFG                 0x010
#define   L78_HW_CFG_LEDS          (BIT20 | BIT21)
#define   L78_HW_CFG_MULTI_FRAME   BIT4
#define   L78_HW_CFG_RESET         BIT1
#define L78_PMT_CTL                0x014
#define   L78_PMT_CTL_PHY_RESET    BIT4
#define L78_USB_CFG                0x080
#define   L78_USB_CFG_NAK_IF_EMPTY BIT6
#define   L78_USB_CFG_BURST        BIT5
#define L78_RFE_CTL                0x0B0
#define   L78_RFE_CTL_BROADCAST    BIT10
#define   L78_RFE_CTL_MULTICAST    BIT9
#define   L78_RFE_CTL_UNICAST      BIT8
#define   L78_RFE_CTL_OWN_ADDRESS  BIT1
#define L78_FCT_RX_CTL             0x0C0
#define L78_FCT_TX_CTL             0x0C4
#define   L78_FCT_ENABLE           BIT31
#define L78_FCT_FLOW               0x0D0
#define   L78_FCT_FLOW_HIGH_SPEED  0x211
#define L78_MAC_CR                 0x100
#define   L78_MAC_CR_AUTO          (BIT12 | BIT11)
#define L78_MAC_RX                 0x104
#define   L78_MAC_RX_MAX_SIZE      (0x3FFF << 16)
#define   L78_MAC_RX_ENABLE        BIT0
#define L78_MAC_TX                 0x108
#define   L78_MAC_TX_ENABLE        BIT0
#define L78_FLOW                   0x10C
#define   L78_FLOW_PAUSE           (BIT30 | BIT29 | 0xFFFF)
#define L78_ADDRH                  0x118
#define L78_ADDRL                  0x11C
#define L78_MII_ADDR               0x120
#define L78_MII_DATA               0x124
#define L78_FILTER_H               0x400
#define   L78_FILTER_H_VALID       BIT31
#define L78_FILTER_L               0x404

#define L78_TX_A_FCS       BIT22
#define L78_RX_ERROR       BIT22
#define L78_RX_LENGTH(x)   ((x) & 0x3FFF)
#define L78_RX_HEADER      10

// The PHY is at address 1 in both
#define MII_ACCESS(Reg)  ((1 << 11) | ((Reg) << 6) | MII_BUSY)
#define MII_WRITE        BIT1
#define MII_BUSY         BIT0

#define PHY_CONTROL                0
#define   PHY_CONTROL_RESET        BIT15
#define   PHY_CONTROL_NEGOTIATE    (BIT12 | BIT9)
#define PHY_STATUS                 1
#define   PHY_STATUS_NEGOTIATED    BIT5
#define   PHY_STATUS_LINK          BIT2
#define PHY_ADVERTISE              4
#define   PHY_ADVERTISE_ALL        (BIT11 | BIT10 | BIT8 | BIT7 | BIT6 | BIT5 | BIT0)
#define PHY_PARTNER                5
#define   PHY_PAUSE                BIT10
#define   PHY_100_FULL             BIT8
#define   PHY_100_HALF             BIT7
#define   PHY_10_FULL              BIT6

#define TX_HEADER       8
#define FCS_SIZE        4
#define MIN_FRAME       60
#define MAX_FRAME       1514
#define BUFFER_SIZE     2048   // a multiple of the size of a USB packet
#define CONTROL_TIMEOUT 500    // milliseconds
#define BULK_TIMEOUT    50     // a packet that comes later is lost. The chip always answers, so this does not slow down polling
#define RESET_TIMEOUT   1000
#define LINK_INTERVAL   EFI_TIMER_PERIOD_MILLISECONDS (500)

// What NetworkCommon expects from a USB network adapter when the cable is connected or not
#define NOTIFY_TYPE        0xA1
#define NOTIFY_CONNECTION  0x00

typedef struct {
  UINT32                         Signature;
  EDKII_USB_ETHERNET_PROTOCOL    UsbEth;
  EFI_USB_IO_PROTOCOL            *UsbIo;
  EFI_STATUS                     Status;       // the first error of a series of register accesses
  BOOLEAN                        Gigabit;      // LAN7515
  UINT8                          BulkIn;
  UINT8                          BulkOut;
  UINT16                         PacketSize;
  UINT8                          Mac[6];
  BOOLEAN                        Link;
  EFI_EVENT                      Timer;
  EFI_HANDLE                     Handle;
  EFI_USB_DEVICE_REQUEST         *Notification;
  UINT8                          RxBuffer[BUFFER_SIZE];
  UINT8                          TxBuffer[BUFFER_SIZE];
} USB_LAN;

#define USB_LAN_SIGNATURE   SIGNATURE_32 ('u', 'l', 'a', 'n')
#define USB_LAN_FROM(This)  CR (This, USB_LAN, UsbEth, USB_LAN_SIGNATURE)

// After an error, the following accesses do nothing. So a series of them only needs one check, of Lan->Status.
STATIC
VOID
Access (
  IN     USB_LAN  *Lan,
  IN     BOOLEAN  Read,
  IN     UINT16   Register,
  IN OUT UINT32   *Value
  )
{
  EFI_USB_DEVICE_REQUEST  Request;
  UINT32                  UsbStatus;

  if (EFI_ERROR (Lan->Status)) {
    return;
  }

  Request.RequestType = (Read ? USB_ENDPOINT_DIR_IN : 0) | USB_REQ_TYPE_VENDOR | USB_TARGET_DEVICE;
  Request.Request     = Read ? REQUEST_READ : REQUEST_WRITE;
  Request.Value       = 0;
  Request.Index       = Register;
  Request.Length      = sizeof (*Value);
  Lan->Status         = Lan->UsbIo->UsbControlTransfer (
                                      Lan->UsbIo,
                                      &Request,
                                      Read ? EfiUsbDataIn : EfiUsbDataOut,
                                      CONTROL_TIMEOUT,
                                      Value,
                                      sizeof (*Value),
                                      &UsbStatus
                                      );
}

STATIC
UINT32
ReadReg (
  IN USB_LAN  *Lan,
  IN UINT16   Register
  )
{
  UINT32  Value;

  Value = 0;
  Access (Lan, TRUE, Register, &Value);
  return Value;
}

STATIC
VOID
WriteReg (
  IN USB_LAN  *Lan,
  IN UINT16   Register,
  IN UINT32   Value
  )
{
  Access (Lan, FALSE, Register, &Value);
}

STATIC
VOID
ChangeReg (
  IN USB_LAN  *Lan,
  IN UINT16   Register,
  IN UINT32   Clear,
  IN UINT32   Set
  )
{
  WriteReg (Lan, Register, (ReadReg (Lan, Register) & ~Clear) | Set);
}

// Wait until the chip has cleared the bits of Mask
STATIC
VOID
WaitClear (
  IN USB_LAN  *Lan,
  IN UINT16   Register,
  IN UINT32   Mask
  )
{
  UINTN  Time;

  for (Time = 0; ((ReadReg (Lan, Register) & Mask) != 0) && !EFI_ERROR (Lan->Status); Time++) {
    if (Time >= RESET_TIMEOUT) {
      DEBUG ((DEBUG_ERROR, "UsbLan: register 0x%x does not clear 0x%x\n", Register, Mask));
      Lan->Status = EFI_TIMEOUT;
      return;
    }

    gBS->Stall (1000);
  }
}

STATIC
UINT16
ReadPhy (
  IN USB_LAN  *Lan,
  IN UINT8    Register
  )
{
  UINT16  Address;

  Address = Lan->Gigabit ? L78_MII_ADDR : L95_MII_ADDR;
  WaitClear (Lan, Address, MII_BUSY);
  WriteReg (Lan, Address, MII_ACCESS (Register));
  WaitClear (Lan, Address, MII_BUSY);
  return (UINT16)ReadReg (Lan, Lan->Gigabit ? L78_MII_DATA : L95_MII_DATA);
}

STATIC
VOID
WritePhy (
  IN USB_LAN  *Lan,
  IN UINT8    Register,
  IN UINT16   Value
  )
{
  UINT16  Address;

  Address = Lan->Gigabit ? L78_MII_ADDR : L95_MII_ADDR;
  WaitClear (Lan, Address, MII_BUSY);
  WriteReg (Lan, Lan->Gigabit ? L78_MII_DATA : L95_MII_DATA, Value);
  WriteReg (Lan, Address, MII_ACCESS (Register) | MII_WRITE);
  WaitClear (Lan, Address, MII_BUSY);
}

STATIC
VOID
StartPhy (
  IN USB_LAN  *Lan
  )
{
  UINTN  Time;

  WritePhy (Lan, PHY_CONTROL, PHY_CONTROL_RESET);
  for (Time = 0; ((ReadPhy (Lan, PHY_CONTROL) & PHY_CONTROL_RESET) != 0) && !EFI_ERROR (Lan->Status); Time += 10) {
    if (Time >= RESET_TIMEOUT) {
      DEBUG ((DEBUG_ERROR, "UsbLan: the PHY does not reset\n"));
      Lan->Status = EFI_TIMEOUT;
      return;
    }

    gBS->Stall (10000);
  }

  WritePhy (Lan, PHY_ADVERTISE, PHY_ADVERTISE_ALL);
  WritePhy (Lan, PHY_CONTROL, PHY_CONTROL_NEGOTIATE);
}

// With the NAK_IF_EMPTY bits cleared, a chip without a packet answers at once with an empty transfer. Otherwise every poll
// would wait for its timeout. Without MULTI_FRAME and BURST, every transfer has one packet.
STATIC
VOID
StartLan9514 (
  IN USB_LAN  *Lan
  )
{
  WriteReg (Lan, L95_HW_CFG, L95_HW_CFG_RESET);
  WaitClear (Lan, L95_HW_CFG, L95_HW_CFG_RESET);
  WriteReg (Lan, L95_PM_CTRL, L95_PM_CTRL_PHY_RESET);
  WaitClear (Lan, L95_PM_CTRL, L95_PM_CTRL_PHY_RESET);

  WriteReg (Lan, L95_ADDRL, ReadUnaligned32 ((UINT32 *)Lan->Mac));
  WriteReg (Lan, L95_ADDRH, ReadUnaligned16 ((UINT16 *)(Lan->Mac + 4)));
  ChangeReg (Lan, L95_HW_CFG, L95_HW_CFG_NAK_IF_EMPTY | L95_HW_CFG_RX_OFFSET | L95_HW_CFG_MULTI_FRAME | L95_HW_CFG_BURST, 0);
  WriteReg (Lan, L95_INT_STS, MAX_UINT32);
  ChangeReg (Lan, L95_LED_CFG, 0, L95_LED_CFG_ALL);
  WriteReg (Lan, L95_FLOW, 0);
  WriteReg (Lan, L95_AFC_CFG, L95_AFC_CFG_DEFAULT);
  StartPhy (Lan);

  ChangeReg (Lan, L95_MAC_CR, L95_MAC_CR_PROMISCUOUS, L95_MAC_CR_MULTICAST | L95_MAC_CR_TX | L95_MAC_CR_RX);
  WriteReg (Lan, L95_TX_CFG, L95_TX_CFG_ON);
}

STATIC
VOID
StartLan7515 (
  IN USB_LAN  *Lan
  )
{
  UINT32  Low;
  UINT32  High;

  ChangeReg (Lan, L78_HW_CFG, 0, L78_HW_CFG_RESET);
  WaitClear (Lan, L78_HW_CFG, L78_HW_CFG_RESET);

  Low  = ReadUnaligned32 ((UINT32 *)Lan->Mac);
  High = ReadUnaligned16 ((UINT16 *)(Lan->Mac + 4));
  WriteReg (Lan, L78_ADDRL, Low);
  WriteReg (Lan, L78_ADDRH, High);
  WriteReg (Lan, L78_FILTER_L, Low);
  WriteReg (Lan, L78_FILTER_H, High | L78_FILTER_H_VALID);
  ChangeReg (Lan, L78_USB_CFG, L78_USB_CFG_NAK_IF_EMPTY | L78_USB_CFG_BURST, 0);
  ChangeReg (Lan, L78_HW_CFG, L78_HW_CFG_MULTI_FRAME, L78_HW_CFG_LEDS);
  WriteReg (Lan, L78_INT_STS, MAX_UINT32);
  WriteReg (Lan, L78_FLOW, 0);
  WriteReg (Lan, L78_FCT_FLOW, 0);
  ChangeReg (Lan, L78_RFE_CTL, L78_RFE_CTL_UNICAST, L78_RFE_CTL_BROADCAST | L78_RFE_CTL_MULTICAST | L78_RFE_CTL_OWN_ADDRESS);

  WriteReg (Lan, L78_PMT_CTL, L78_PMT_CTL_PHY_RESET);
  WaitClear (Lan, L78_PMT_CTL, L78_PMT_CTL_PHY_RESET);
  // The MAC takes the speed and duplex mode from the PHY
  ChangeReg (Lan, L78_MAC_CR, 0, L78_MAC_CR_AUTO);
  StartPhy (Lan);

  ChangeReg (Lan, L78_MAC_TX, 0, L78_MAC_TX_ENABLE);
  ChangeReg (Lan, L78_FCT_TX_CTL, 0, L78_FCT_ENABLE);
  // Room for a VLAN tag. The size can only change while the receiver is off.
  ChangeReg (Lan, L78_MAC_RX, L78_MAC_RX_MAX_SIZE | L78_MAC_RX_ENABLE, (MAX_FRAME + 4 + FCS_SIZE) << 16);
  ChangeReg (Lan, L78_MAC_RX, 0, L78_MAC_RX_ENABLE);
  ChangeReg (Lan, L78_FCT_RX_CTL, 0, L78_FCT_ENABLE);
}

// NetworkCommon frees the memory of Lan->Notification without a word, after it has closed the protocol of this driver
STATIC
BOOLEAN
HasListener (
  IN USB_LAN  *Lan
  )
{
  EFI_OPEN_PROTOCOL_INFORMATION_ENTRY  *Users;
  UINTN                                Count;
  UINTN                                Index;
  BOOLEAN                              Found;

  if (  (Lan->Notification == NULL)
     || EFI_ERROR (gBS->OpenProtocolInformation (Lan->Handle, &gEdkIIUsbEthProtocolGuid, &Users, &Count)))
  {
    return FALSE;
  }

  Found = FALSE;
  for (Index = 0; Index < Count; Index++) {
    Found = Found || ((Users[Index].Attributes & EFI_OPEN_PROTOCOL_BY_CHILD_CONTROLLER) != 0);
  }

  FreePool (Users);
  return Found;
}

// Use the mode that both ends of the cable agreed on
STATIC
VOID
UseLink (
  IN USB_LAN  *Lan
  )
{
  UINT16   Common;
  BOOLEAN  Pause;

  Common = ReadPhy (Lan, PHY_PARTNER) & PHY_ADVERTISE_ALL;
  Pause  = (Common & PHY_PAUSE) != 0;
  if (Lan->Gigabit) {
    WriteReg (Lan, L78_FCT_FLOW, L78_FCT_FLOW_HIGH_SPEED);
    WriteReg (Lan, L78_FLOW, Pause ? L78_FLOW_PAUSE : 0);
  } else if (((Common & PHY_100_FULL) != 0) || ((Common & (PHY_100_HALF | PHY_10_FULL)) == PHY_10_FULL)) {
    ChangeReg (Lan, L95_MAC_CR, L95_MAC_CR_NO_OWN_RX, L95_MAC_CR_FULL_DUPLEX);
    WriteReg (Lan, L95_FLOW, Pause ? L95_FLOW_PAUSE : 0);
    WriteReg (Lan, L95_AFC_CFG, L95_AFC_CFG_DEFAULT | (Pause ? L95_AFC_CFG_PAUSE : 0));
  } else {
    ChangeReg (Lan, L95_MAC_CR, L95_MAC_CR_FULL_DUPLEX, L95_MAC_CR_NO_OWN_RX);
    WriteReg (Lan, L95_FLOW, 0);
    WriteReg (Lan, L95_AFC_CFG, L95_AFC_CFG_DEFAULT | L95_AFC_CFG_PAUSE);
  }
}

STATIC
VOID
EFIAPI
CheckLink (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  USB_LAN  *Lan;
  UINT16   PhyStatus;
  BOOLEAN  Link;

  Lan         = Context;
  Lan->Status = EFI_SUCCESS;
  // The link bit stays 0 after the link was lost, until it is read
  ReadPhy (Lan, PHY_STATUS);
  PhyStatus = ReadPhy (Lan, PHY_STATUS);
  Link      = (PhyStatus & (PHY_STATUS_LINK | PHY_STATUS_NEGOTIATED)) == (PHY_STATUS_LINK | PHY_STATUS_NEGOTIATED);
  if (Link && !Lan->Link) {
    UseLink (Lan);
  }

  if (EFI_ERROR (Lan->Status)) {
    return;
  }

  if (Link != Lan->Link) {
    DEBUG ((DEBUG_INFO, "UsbLan: link %a\n", Link ? "up" : "down"));
  }

  Lan->Link = Link;
  if ((Event == NULL) || HasListener (Lan)) {
    Lan->Notification->RequestType = NOTIFY_TYPE;
    Lan->Notification->Request     = NOTIFY_CONNECTION;
    Lan->Notification->Value       = Link;
  }
}

STATIC
EFI_STATUS
Bulk (
  IN     USB_LAN  *Lan,
  IN     UINT8    Endpoint,
  IN OUT VOID     *Data,
  IN OUT UINTN    *Size
  )
{
  EFI_STATUS  Status;
  UINT32      UsbStatus;

  Status = Lan->UsbIo->UsbBulkTransfer (Lan->UsbIo, Endpoint, Data, Size, BULK_TIMEOUT, &UsbStatus);
  if (EFI_ERROR (Status) && ((UsbStatus & EFI_USB_ERR_STALL) != 0)) {
    UsbClearEndpointHalt (Lan->UsbIo, Endpoint, &UsbStatus);
  }

  return Status;
}

STATIC
EFI_STATUS
EFIAPI
Receive (
  IN     PXE_CDB                      *Cdb,
  IN     EDKII_USB_ETHERNET_PROTOCOL  *This,
  IN OUT VOID                         *Packet,
  IN OUT UINTN                        *PacketLength
  )
{
  USB_LAN     *Lan;
  EFI_STATUS  Status;
  UINTN       Size;
  UINTN       Header;
  UINTN       Length;
  UINT32      Info;
  BOOLEAN     Error;

  Lan    = USB_LAN_FROM (This);
  Size   = BUFFER_SIZE;
  Status = Bulk (Lan, Lan->BulkIn, Lan->RxBuffer, &Size);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Header = Lan->Gigabit ? L78_RX_HEADER : L95_RX_HEADER;
  if (Size <= Header) {
    return EFI_NOT_READY;
  }

  Info   = ReadUnaligned32 ((UINT32 *)Lan->RxBuffer);
  Length = Lan->Gigabit ? L78_RX_LENGTH (Info) : L95_RX_LENGTH (Info);
  Error  = (Info & (Lan->Gigabit ? L78_RX_ERROR : L95_RX_ERROR)) != 0;
  if (Error || (Length <= FCS_SIZE) || (Length > Size - Header) || (Length - FCS_SIZE > *PacketLength)) {
    DEBUG ((DEBUG_VERBOSE, "UsbLan: bad packet, 0x%x\n", Info));
    return EFI_NOT_READY;
  }

  *PacketLength = Length - FCS_SIZE;
  CopyMem (Packet, Lan->RxBuffer + Header, *PacketLength);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
Transmit (
  IN     PXE_CDB                      *Cdb,
  IN     EDKII_USB_ETHERNET_PROTOCOL  *This,
  IN     VOID                         *Packet,
  IN OUT UINTN                        *PacketLength
  )
{
  USB_LAN  *Lan;
  UINTN    Length;
  UINTN    Size;
  UINT32   Command[2];

  Lan = USB_LAN_FROM (This);
  if (*PacketLength > MAX_FRAME) {
    return EFI_INVALID_PARAMETER;
  }

  if (!Lan->Link) {
    return EFI_NOT_READY;   // the chip would keep the packets until it is full
  }

  Length = MAX (*PacketLength, MIN_FRAME);
  // A transfer ends with a packet that is not full. UEFI cannot send an empty one, so add a byte: it is after the data of
  // the protocol in the frame, like the padding of a short frame.
  if ((Length + TX_HEADER) % Lan->PacketSize == 0) {
    Length++;
  }

  Command[0] = (UINT32)Length | (Lan->Gigabit ? L78_TX_A_FCS : L95_TX_A_ONE_SEGMENT);
  Command[1] = Lan->Gigabit ? 0 : (UINT32)Length;
  CopyMem (Lan->TxBuffer, Command, TX_HEADER);
  CopyMem (Lan->TxBuffer + TX_HEADER, Packet, *PacketLength);
  ZeroMem (Lan->TxBuffer + TX_HEADER + *PacketLength, Length - *PacketLength);
  Size = Length + TX_HEADER;
  return Bulk (Lan, Lan->BulkOut, Lan->TxBuffer, &Size);
}

// NetworkCommon uses this to hear about the cable
STATIC
EFI_STATUS
EFIAPI
Interrupt (
  IN EDKII_USB_ETHERNET_PROTOCOL  *This,
  IN BOOLEAN                      IsNewTransfer,
  IN UINTN                        PollingInterval,
  IN EFI_USB_DEVICE_REQUEST       *Request
  )
{
  USB_LAN  *Lan;
  EFI_TPL  Tpl;

  Lan               = USB_LAN_FROM (This);
  Tpl               = gBS->RaiseTPL (TPL_CALLBACK);
  Lan->Notification = IsNewTransfer ? Request : NULL;
  if (Lan->Notification != NULL) {
    CheckLink (NULL, Lan);
  }

  gBS->RestoreTPL (Tpl);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
GetMacAddress (
  IN  EDKII_USB_ETHERNET_PROTOCOL  *This,
  OUT EFI_MAC_ADDRESS              *MacAddress
  )
{
  USB_LAN  *Lan;

  Lan = USB_LAN_FROM (This);
  CopyMem (MacAddress, Lan->Mac, sizeof (Lan->Mac));
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
GetMaxBulkSize (
  IN  EDKII_USB_ETHERNET_PROTOCOL  *This,
  OUT UINTN                        *BulkSize
  )
{
  *BulkSize = MAX_FRAME;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
GetHeaderDescriptor (
  IN  EDKII_USB_ETHERNET_PROTOCOL  *This,
  OUT USB_HEADER_FUN_DESCRIPTOR    *Descriptor
  )
{
  return EFI_UNSUPPORTED;   // only adapters of the CDC class have it
}

STATIC
EFI_STATUS
EFIAPI
GetUnionDescriptor (
  IN  EDKII_USB_ETHERNET_PROTOCOL  *This,
  OUT USB_UNION_FUN_DESCRIPTOR     *Descriptor
  )
{
  return EFI_UNSUPPORTED;
}

STATIC
EFI_STATUS
EFIAPI
GetEthernetDescriptor (
  IN  EDKII_USB_ETHERNET_PROTOCOL  *This,
  OUT USB_ETHERNET_FUN_DESCRIPTOR  *Descriptor
  )
{
  ZeroMem (Descriptor, sizeof (*Descriptor));   // no list of multicast addresses: it receives all of them
  Descriptor->FunctionLength = sizeof (*Descriptor);
  Descriptor->MaxSegmentSize = MAX_FRAME;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
SetMulticastFilter (
  IN EDKII_USB_ETHERNET_PROTOCOL  *This,
  IN UINT16                       Value,
  IN VOID                         *McastAddr
  )
{
  return EFI_SUCCESS;   // see GetEthernetDescriptor
}

STATIC
EFI_STATUS
EFIAPI
SetPowerFilter (
  IN EDKII_USB_ETHERNET_PROTOCOL  *This,
  IN UINT16                       Value,
  IN UINT16                       Length,
  IN VOID                         *PatternFilter
  )
{
  return EFI_UNSUPPORTED;
}

STATIC
EFI_STATUS
EFIAPI
GetPowerFilter (
  IN  EDKII_USB_ETHERNET_PROTOCOL  *This,
  IN  UINT16                       Value,
  OUT BOOLEAN                      *PatternActive
  )
{
  return EFI_UNSUPPORTED;
}

STATIC
EFI_STATUS
EFIAPI
SetPacketFilter (
  IN EDKII_USB_ETHERNET_PROTOCOL  *This,
  IN UINT16                       Value
  )
{
  USB_LAN  *Lan;
  UINT32   Bit;
  EFI_TPL  Tpl;

  Lan         = USB_LAN_FROM (This);
  Bit         = Lan->Gigabit ? L78_RFE_CTL_UNICAST : L95_MAC_CR_PROMISCUOUS;
  Tpl         = gBS->RaiseTPL (TPL_CALLBACK);   // not at the same time as CheckLink
  Lan->Status = EFI_SUCCESS;
  ChangeReg (
    Lan,
    Lan->Gigabit ? L78_RFE_CTL : L95_MAC_CR,
    Bit,
    (Value & PXE_OPFLAGS_RECEIVE_FILTER_PROMISCUOUS) != 0 ? Bit : 0
    );
  gBS->RestoreTPL (Tpl);
  return Lan->Status;
}

STATIC
EFI_STATUS
EFIAPI
GetStatistic (
  IN  EDKII_USB_ETHERNET_PROTOCOL  *This,
  IN  UINT16                       FeatureSelector,
  OUT VOID                         *Statistic
  )
{
  return EFI_UNSUPPORTED;
}

// The firmware of the Raspberry Pi knows the address: there is no EEPROM next to the chip
STATIC
EFI_STATUS
FindMacAddress (
  IN OUT USB_LAN  *Lan
  )
{
  RASPBERRY_PI_FIRMWARE_PROTOCOL  *Firmware;
  UINT32                          Address[2];

  if (  EFI_ERROR (gBS->LocateProtocol (&gRaspberryPiFirmwareProtocolGuid, NULL, (VOID **)&Firmware))
     || EFI_ERROR (Firmware->GetMacAddress (Lan->Mac)))
  {
    Address[0] = ReadReg (Lan, Lan->Gigabit ? L78_ADDRL : L95_ADDRL);
    Address[1] = ReadReg (Lan, Lan->Gigabit ? L78_ADDRH : L95_ADDRH);
    if (EFI_ERROR (Lan->Status)) {
      return Lan->Status;
    }

    CopyMem (Lan->Mac, Address, sizeof (Lan->Mac));
  }

  if (((Lan->Mac[0] & BIT0) != 0) || IsZeroBuffer (Lan->Mac, sizeof (Lan->Mac))) {
    DEBUG ((DEBUG_ERROR, "UsbLan: there is no MAC address\n"));
    return EFI_NOT_FOUND;
  }

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
FindEndpoints (
  IN OUT USB_LAN  *Lan
  )
{
  EFI_STATUS                    Status;
  EFI_USB_INTERFACE_DESCRIPTOR  Interface;
  EFI_USB_ENDPOINT_DESCRIPTOR   Endpoint;
  UINT8                         Index;

  Status = Lan->UsbIo->UsbGetInterfaceDescriptor (Lan->UsbIo, &Interface);
  for (Index = 0; !EFI_ERROR (Status) && (Index < Interface.NumEndpoints); Index++) {
    Status = Lan->UsbIo->UsbGetEndpointDescriptor (Lan->UsbIo, Index, &Endpoint);
    if (EFI_ERROR (Status) || ((Endpoint.Attributes & (BIT0 | BIT1)) != USB_ENDPOINT_BULK)) {
      continue;
    }

    if ((Endpoint.EndpointAddress & USB_ENDPOINT_DIR_IN) != 0) {
      Lan->BulkIn = Endpoint.EndpointAddress;
    } else {
      Lan->BulkOut    = Endpoint.EndpointAddress;
      Lan->PacketSize = Endpoint.MaxPacketSize;
    }
  }

  if (!EFI_ERROR (Status) && ((Lan->BulkIn == 0) || (Lan->BulkOut == 0) || (Lan->PacketSize == 0))) {
    return EFI_UNSUPPORTED;
  }

  return Status;
}

STATIC
EFI_STATUS
EFIAPI
Supported (
  IN EFI_DRIVER_BINDING_PROTOCOL  *This,
  IN EFI_HANDLE                   Handle,
  IN EFI_DEVICE_PATH_PROTOCOL     *RemainingDevicePath
  )
{
  EFI_STATUS                 Status;
  EFI_USB_IO_PROTOCOL        *UsbIo;
  EFI_USB_DEVICE_DESCRIPTOR  Device;

  Status = gBS->OpenProtocol (
                  Handle,
                  &gEfiUsbIoProtocolGuid,
                  (VOID **)&UsbIo,
                  This->DriverBindingHandle,
                  Handle,
                  EFI_OPEN_PROTOCOL_BY_DRIVER
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = UsbIo->UsbGetDeviceDescriptor (UsbIo, &Device);
  if (  !EFI_ERROR (Status)
     && (  (Device.IdVendor != VENDOR_MICROCHIP)
        || ((Device.IdProduct != PRODUCT_LAN9514) && (Device.IdProduct != PRODUCT_LAN7515))))
  {
    Status = EFI_UNSUPPORTED;
  }

  gBS->CloseProtocol (Handle, &gEfiUsbIoProtocolGuid, This->DriverBindingHandle, Handle);
  return Status;
}

STATIC
EFI_STATUS
EFIAPI
Start (
  IN EFI_DRIVER_BINDING_PROTOCOL  *This,
  IN EFI_HANDLE                   Handle,
  IN EFI_DEVICE_PATH_PROTOCOL     *RemainingDevicePath
  )
{
  EFI_STATUS                 Status;
  USB_LAN                    *Lan;
  EFI_USB_DEVICE_DESCRIPTOR  Device;

  Lan = AllocateZeroPool (sizeof (*Lan));
  if (Lan == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Status = gBS->OpenProtocol (
                  Handle,
                  &gEfiUsbIoProtocolGuid,
                  (VOID **)&Lan->UsbIo,
                  This->DriverBindingHandle,
                  Handle,
                  EFI_OPEN_PROTOCOL_BY_DRIVER
                  );
  if (EFI_ERROR (Status)) {
    FreePool (Lan);
    return Status;
  }

  Lan->Signature                          = USB_LAN_SIGNATURE;
  Lan->Handle                             = Handle;
  Lan->UsbEth.UsbEthReceive               = Receive;
  Lan->UsbEth.UsbEthTransmit              = Transmit;
  Lan->UsbEth.UsbEthInterrupt             = Interrupt;
  Lan->UsbEth.UsbEthMacAddress            = GetMacAddress;
  Lan->UsbEth.UsbEthMaxBulkSize           = GetMaxBulkSize;
  Lan->UsbEth.UsbHeaderFunDescriptor      = GetHeaderDescriptor;
  Lan->UsbEth.UsbUnionFunDescriptor       = GetUnionDescriptor;
  Lan->UsbEth.UsbEthFunDescriptor         = GetEthernetDescriptor;
  Lan->UsbEth.SetUsbEthMcastFilter        = SetMulticastFilter;
  Lan->UsbEth.SetUsbEthPowerPatternFilter = SetPowerFilter;
  Lan->UsbEth.GetUsbEthPowerPatternFilter = GetPowerFilter;
  Lan->UsbEth.SetUsbEthPacketFilter       = SetPacketFilter;
  Lan->UsbEth.GetUsbEthStatistic          = GetStatistic;

  Status = Lan->UsbIo->UsbGetDeviceDescriptor (Lan->UsbIo, &Device);
  if (!EFI_ERROR (Status)) {
    Lan->Gigabit = Device.IdProduct == PRODUCT_LAN7515;
    Status       = FindEndpoints (Lan);
  }

  if (!EFI_ERROR (Status)) {
    Status = FindMacAddress (Lan);
  }

  if (!EFI_ERROR (Status)) {
    if (Lan->Gigabit) {
      StartLan7515 (Lan);
    } else {
      StartLan9514 (Lan);
    }

    Status = Lan->Status;
  }

  if (!EFI_ERROR (Status)) {
    Status = gBS->CreateEvent (EVT_TIMER | EVT_NOTIFY_SIGNAL, TPL_CALLBACK, CheckLink, Lan, &Lan->Timer);
  }

  if (!EFI_ERROR (Status)) {
    Status = gBS->SetTimer (Lan->Timer, TimerPeriodic, LINK_INTERVAL);
  }

  if (!EFI_ERROR (Status)) {
    Status = gBS->InstallProtocolInterface (&Handle, &gEdkIIUsbEthProtocolGuid, EFI_NATIVE_INTERFACE, &Lan->UsbEth);
  }

  DEBUG ((DEBUG_INFO, "UsbLan: %a: %r\n", Lan->Gigabit ? "LAN7515" : "LAN9514", Status));
  if (EFI_ERROR (Status)) {
    if (Lan->Timer != NULL) {
      gBS->CloseEvent (Lan->Timer);
    }

    gBS->CloseProtocol (Handle, &gEfiUsbIoProtocolGuid, This->DriverBindingHandle, Handle);
    FreePool (Lan);
  }

  return Status;
}

STATIC
EFI_STATUS
EFIAPI
Stop (
  IN EFI_DRIVER_BINDING_PROTOCOL  *This,
  IN EFI_HANDLE                   Handle,
  IN UINTN                        NumberOfChildren,
  IN EFI_HANDLE                   *Children
  )
{
  EFI_STATUS                   Status;
  EDKII_USB_ETHERNET_PROTOCOL  *UsbEth;
  USB_LAN                      *Lan;

  Status = gBS->HandleProtocol (Handle, &gEdkIIUsbEthProtocolGuid, (VOID **)&UsbEth);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  // This also stops NetworkCommon
  Status = gBS->UninstallProtocolInterface (Handle, &gEdkIIUsbEthProtocolGuid, UsbEth);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Lan = USB_LAN_FROM (UsbEth);
  gBS->CloseEvent (Lan->Timer);
  Lan->Status = EFI_SUCCESS;
  if (Lan->Gigabit) {
    ChangeReg (Lan, L78_MAC_RX, L78_MAC_RX_ENABLE, 0);
    ChangeReg (Lan, L78_MAC_TX, L78_MAC_TX_ENABLE, 0);
  } else {
    ChangeReg (Lan, L95_MAC_CR, L95_MAC_CR_TX | L95_MAC_CR_RX, 0);
  }

  gBS->CloseProtocol (Handle, &gEfiUsbIoProtocolGuid, This->DriverBindingHandle, Handle);
  FreePool (Lan);
  return EFI_SUCCESS;
}

STATIC EFI_DRIVER_BINDING_PROTOCOL  mDriverBinding = { Supported, Start, Stop, 0x10, NULL, NULL };

EFI_STATUS
EFIAPI
UsbLanEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  return EfiLibInstallDriverBinding (ImageHandle, SystemTable, &mDriverBinding, ImageHandle);
}
