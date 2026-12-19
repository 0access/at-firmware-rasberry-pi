/** @file
  The network interface: a child of the controller with the Simple Network Protocol. Its device path has the MAC address, which
  the boot options of UEFI need.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "Gem.h"

#define LINK_INTERVAL  EFI_TIMER_PERIOD_MILLISECONDS (500)
#define LINK_PATIENCE  12     // intervals: how long a link can take. Gigabit takes 2 to 4 seconds.
#define TYPE_ETHERNET  1

#define FILTERS  (EFI_SIMPLE_NETWORK_RECEIVE_UNICAST | EFI_SIMPLE_NETWORK_RECEIVE_MULTICAST |        \
                  EFI_SIMPLE_NETWORK_RECEIVE_BROADCAST | EFI_SIMPLE_NETWORK_RECEIVE_PROMISCUOUS |    \
                  EFI_SIMPLE_NETWORK_RECEIVE_PROMISCUOUS_MULTICAST)

// The status of a function that needs the interface to be in the state Expected
STATIC
EFI_STATUS
CheckState (
  IN GEM                        *Gem,
  IN EFI_SIMPLE_NETWORK_STATE   Expected
  )
{
  if (Gem->Mode.State == Expected) {
    return EFI_SUCCESS;
  }

  return Gem->Mode.State == EfiSimpleNetworkStopped ? EFI_NOT_STARTED : EFI_DEVICE_ERROR;
}

STATIC
EFI_STATUS
EFIAPI
SnpStart (
  IN EFI_SIMPLE_NETWORK_PROTOCOL  *This
  )
{
  if (This == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (This->Mode->State != EfiSimpleNetworkStopped) {
    return EFI_ALREADY_STARTED;
  }

  This->Mode->State = EfiSimpleNetworkStarted;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
SnpStop (
  IN EFI_SIMPLE_NETWORK_PROTOCOL  *This
  )
{
  EFI_STATUS  Status;

  if (This == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  Status = CheckState (GEM_FROM_SNP (This), EfiSimpleNetworkStarted);
  if (!EFI_ERROR (Status)) {
    This->Mode->State = EfiSimpleNetworkStopped;
  }

  return Status;
}

// The size of the buffers is fixed: 512 KB for received frames
STATIC
EFI_STATUS
EFIAPI
SnpInitialize (
  IN EFI_SIMPLE_NETWORK_PROTOCOL  *This,
  IN UINTN                        ExtraRxBufferSize OPTIONAL,
  IN UINTN                        ExtraTxBufferSize OPTIONAL
  )
{
  GEM         *Gem;
  EFI_STATUS  Status;
  EFI_TPL     Tpl;

  if (This == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  Gem    = GEM_FROM_SNP (This);
  Tpl    = gBS->RaiseTPL (TPL_CALLBACK);
  Status = CheckState (Gem, EfiSimpleNetworkStarted);
  if (!EFI_ERROR (Status)) {
    GemCheckLink (Gem);
    GemSetMac (Gem, &Gem->Mode.CurrentAddress);
    GemSetFilters (Gem, Gem->Mode.ReceiveFilterSetting);
    GemStart (Gem);
    Gem->Mode.State = EfiSimpleNetworkInitialized;
  }

  gBS->RestoreTPL (Tpl);
  return Status;
}

STATIC
EFI_STATUS
EFIAPI
SnpReset (
  IN EFI_SIMPLE_NETWORK_PROTOCOL  *This,
  IN BOOLEAN                      ExtendedVerification
  )
{
  GEM         *Gem;
  EFI_STATUS  Status;
  EFI_TPL     Tpl;

  if (This == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  Gem    = GEM_FROM_SNP (This);
  Tpl    = gBS->RaiseTPL (TPL_CALLBACK);
  Status = CheckState (Gem, EfiSimpleNetworkInitialized);
  if (!EFI_ERROR (Status)) {
    GemStart (Gem);
  }

  gBS->RestoreTPL (Tpl);
  return Status;
}

STATIC
EFI_STATUS
EFIAPI
SnpShutdown (
  IN EFI_SIMPLE_NETWORK_PROTOCOL  *This
  )
{
  GEM         *Gem;
  EFI_STATUS  Status;
  EFI_TPL     Tpl;

  if (This == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  Gem    = GEM_FROM_SNP (This);
  Tpl    = gBS->RaiseTPL (TPL_CALLBACK);
  Status = CheckState (Gem, EfiSimpleNetworkInitialized);
  if (!EFI_ERROR (Status)) {
    GemStop (Gem);
    Gem->Mode.State = EfiSimpleNetworkStarted;
  }

  gBS->RestoreTPL (Tpl);
  return Status;
}

STATIC
EFI_STATUS
EFIAPI
SnpReceiveFilters (
  IN EFI_SIMPLE_NETWORK_PROTOCOL  *This,
  IN UINT32                       Enable,
  IN UINT32                       Disable,
  IN BOOLEAN                      ResetMCastFilter,
  IN UINTN                        MCastFilterCnt     OPTIONAL,
  IN EFI_MAC_ADDRESS              *MCastFilter       OPTIONAL
  )
{
  GEM         *Gem;
  EFI_STATUS  Status;
  EFI_TPL     Tpl;

  if (  (This == NULL)
     || (((Enable | Disable) & ~This->Mode->ReceiveFilterMask) != 0)
     || (  !ResetMCastFilter
        && (  (MCastFilterCnt > This->Mode->MaxMCastFilterCount)
           || ((MCastFilterCnt != 0) && (MCastFilter == NULL)))))
  {
    return EFI_INVALID_PARAMETER;
  }

  Gem    = GEM_FROM_SNP (This);
  Tpl    = gBS->RaiseTPL (TPL_CALLBACK);
  Status = CheckState (Gem, EfiSimpleNetworkInitialized);
  if (!EFI_ERROR (Status)) {
    Gem->Mode.ReceiveFilterSetting = (Gem->Mode.ReceiveFilterSetting | Enable) & ~Disable;
    if (ResetMCastFilter) {
      Gem->Mode.MCastFilterCount = 0;
    } else if (MCastFilterCnt != 0) {
      Gem->Mode.MCastFilterCount = (UINT32)MCastFilterCnt;
      CopyMem (Gem->Mode.MCastFilter, MCastFilter, MCastFilterCnt * sizeof (EFI_MAC_ADDRESS));
    }

    GemSetFilters (Gem, Gem->Mode.ReceiveFilterSetting);
  }

  gBS->RestoreTPL (Tpl);
  return Status;
}

STATIC
EFI_STATUS
EFIAPI
SnpStationAddress (
  IN EFI_SIMPLE_NETWORK_PROTOCOL  *This,
  IN BOOLEAN                      Reset,
  IN EFI_MAC_ADDRESS              *New    OPTIONAL
  )
{
  GEM         *Gem;
  EFI_STATUS  Status;
  EFI_TPL     Tpl;

  if ((This == NULL) || (!Reset && (New == NULL))) {
    return EFI_INVALID_PARAMETER;
  }

  Gem    = GEM_FROM_SNP (This);
  Tpl    = gBS->RaiseTPL (TPL_CALLBACK);
  Status = CheckState (Gem, EfiSimpleNetworkInitialized);
  if (!EFI_ERROR (Status)) {
    CopyMem (&Gem->Mode.CurrentAddress, Reset ? &Gem->Mode.PermanentAddress : New, sizeof (EFI_MAC_ADDRESS));
    GemSetMac (Gem, &Gem->Mode.CurrentAddress);
  }

  gBS->RestoreTPL (Tpl);
  return Status;
}

STATIC
EFI_STATUS
EFIAPI
SnpStatistics (
  IN EFI_SIMPLE_NETWORK_PROTOCOL  *This,
  IN BOOLEAN                      Reset,
  IN OUT UINTN                    *StatisticsSize   OPTIONAL,
  OUT EFI_NETWORK_STATISTICS      *StatisticsTable  OPTIONAL
  )
{
  return EFI_UNSUPPORTED;
}

STATIC
EFI_STATUS
EFIAPI
SnpMCastIpToMac (
  IN EFI_SIMPLE_NETWORK_PROTOCOL  *This,
  IN BOOLEAN                      IPv6,
  IN EFI_IP_ADDRESS               *Ip,
  OUT EFI_MAC_ADDRESS             *Mac
  )
{
  EFI_STATUS  Status;

  if ((This == NULL) || (Ip == NULL) || (Mac == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  Status = CheckState (GEM_FROM_SNP (This), EfiSimpleNetworkInitialized);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  ZeroMem (Mac, sizeof (*Mac));
  if (IPv6) {
    Mac->Addr[0] = 0x33;
    Mac->Addr[1] = 0x33;
    CopyMem (&Mac->Addr[2], &Ip->v6.Addr[12], 4);
  } else {
    Mac->Addr[0] = 0x01;
    Mac->Addr[1] = 0x00;
    Mac->Addr[2] = 0x5E;
    Mac->Addr[3] = Ip->v4.Addr[1] & 0x7F;
    Mac->Addr[4] = Ip->v4.Addr[2];
    Mac->Addr[5] = Ip->v4.Addr[3];
  }

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
SnpNvData (
  IN EFI_SIMPLE_NETWORK_PROTOCOL  *This,
  IN BOOLEAN                      ReadWrite,
  IN UINTN                        Offset,
  IN UINTN                        BufferSize,
  IN OUT VOID                     *Buffer
  )
{
  return EFI_UNSUPPORTED;
}

STATIC
EFI_STATUS
EFIAPI
SnpGetStatus (
  IN EFI_SIMPLE_NETWORK_PROTOCOL  *This,
  OUT UINT32                      *InterruptStatus  OPTIONAL,
  OUT VOID                        **TxBuf           OPTIONAL
  )
{
  GEM         *Gem;
  EFI_STATUS  Status;
  EFI_TPL     Tpl;
  VOID        *Sent;
  UINTN       Size;

  if (This == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  Gem    = GEM_FROM_SNP (This);
  Tpl    = gBS->RaiseTPL (TPL_CALLBACK);
  Status = CheckState (Gem, EfiSimpleNetworkInitialized);
  if (!EFI_ERROR (Status)) {
    Sent = NULL;
    if (TxBuf != NULL) {
      Sent   = GemSent (Gem);
      *TxBuf = Sent;
    }

    if (InterruptStatus != NULL) {
      *InterruptStatus = (GemNextFrame (Gem, &Size) != NULL ? EFI_SIMPLE_NETWORK_RECEIVE_INTERRUPT : 0) |
                         (Sent != NULL ? EFI_SIMPLE_NETWORK_TRANSMIT_INTERRUPT : 0);
    }
  }

  gBS->RestoreTPL (Tpl);
  return Status;
}

STATIC
EFI_STATUS
EFIAPI
SnpTransmit (
  IN EFI_SIMPLE_NETWORK_PROTOCOL  *This,
  IN UINTN                        HeaderSize,
  IN UINTN                        BufferSize,
  IN VOID                         *Buffer,
  IN EFI_MAC_ADDRESS              *SrcAddr   OPTIONAL,
  IN EFI_MAC_ADDRESS              *DestAddr  OPTIONAL,
  IN UINT16                       *Protocol  OPTIONAL
  )
{
  GEM         *Gem;
  EFI_STATUS  Status;
  EFI_TPL     Tpl;
  UINT8       *Frame;

  if (  (This == NULL)
     || (Buffer == NULL)
     || ((HeaderSize != 0) && ((HeaderSize != HEADER_SIZE) || (DestAddr == NULL) || (Protocol == NULL))))
  {
    return EFI_INVALID_PARAMETER;
  }

  if (BufferSize < HEADER_SIZE) {
    return EFI_BUFFER_TOO_SMALL;
  }

  if (BufferSize > MAX_FRAME) {
    return EFI_INVALID_PARAMETER;
  }

  Gem    = GEM_FROM_SNP (This);
  Tpl    = gBS->RaiseTPL (TPL_CALLBACK);
  Status = CheckState (Gem, EfiSimpleNetworkInitialized);
  if (!EFI_ERROR (Status) && !Gem->Mode.MediaPresent) {
    Status = EFI_NOT_READY;
  }

  if (!EFI_ERROR (Status)) {
    if (HeaderSize != 0) {
      Frame = Buffer;
      CopyMem (&Frame[0], DestAddr, 6);
      CopyMem (&Frame[6], SrcAddr != NULL ? SrcAddr : &Gem->Mode.CurrentAddress, 6);
      Frame[12] = (UINT8)(*Protocol >> 8);
      Frame[13] = (UINT8)*Protocol;
    }

    Status = GemSend (Gem, Buffer, BufferSize);
  }

  gBS->RestoreTPL (Tpl);
  return Status;
}

STATIC
EFI_STATUS
EFIAPI
SnpReceive (
  IN EFI_SIMPLE_NETWORK_PROTOCOL  *This,
  OUT UINTN                       *HeaderSize  OPTIONAL,
  IN OUT UINTN                    *BufferSize,
  OUT VOID                        *Buffer,
  OUT EFI_MAC_ADDRESS             *SrcAddr     OPTIONAL,
  OUT EFI_MAC_ADDRESS             *DestAddr    OPTIONAL,
  OUT UINT16                      *Protocol    OPTIONAL
  )
{
  GEM         *Gem;
  EFI_STATUS  Status;
  EFI_TPL     Tpl;
  UINT8       *Frame;
  UINTN       Size;

  if ((This == NULL) || (BufferSize == NULL) || (Buffer == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  Gem    = GEM_FROM_SNP (This);
  Tpl    = gBS->RaiseTPL (TPL_CALLBACK);
  Status = CheckState (Gem, EfiSimpleNetworkInitialized);
  if (!EFI_ERROR (Status)) {
    Frame = GemNextFrame (Gem, &Size);
    if (Frame == NULL) {
      Status = EFI_NOT_READY;
    } else if (*BufferSize < Size) {
      // The caller can try again with a larger buffer
      *BufferSize = Size;
      Status      = EFI_BUFFER_TOO_SMALL;
    } else {
      CopyMem (Buffer, Frame, Size);
      GemReceived (Gem);
      *BufferSize = Size;
      Frame       = Buffer;
      if (HeaderSize != NULL) {
        *HeaderSize = HEADER_SIZE;
      }

      if (DestAddr != NULL) {
        ZeroMem (DestAddr, sizeof (*DestAddr));
        CopyMem (DestAddr, &Frame[0], 6);
      }

      if (SrcAddr != NULL) {
        ZeroMem (SrcAddr, sizeof (*SrcAddr));
        CopyMem (SrcAddr, &Frame[6], 6);
      }

      if (Protocol != NULL) {
        *Protocol = (UINT16)((Frame[12] << 8) | Frame[13]);
      }
    }
  }

  gBS->RestoreTPL (Tpl);
  return Status;
}

STATIC
VOID
EFIAPI
OnWaitForPacket (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  GEM    *Gem;
  UINTN  Size;

  Gem = Context;
  if ((Gem->Mode.State == EfiSimpleNetworkInitialized) && (GemNextFrame (Gem, &Size) != NULL)) {
    gBS->SignalEvent (Event);
  }
}

// PXE and HTTP boot wait for the link when they can see that the PHY is still busy with it
STATIC
EFI_STATUS
EFIAPI
GetInformation (
  IN  EFI_ADAPTER_INFORMATION_PROTOCOL  *This,
  IN  EFI_GUID                          *InformationType,
  OUT VOID                              **InformationBlock,
  OUT UINTN                             *InformationBlockSize
  )
{
  EFI_ADAPTER_INFO_MEDIA_STATE  *Media;
  GEM                           *Gem;

  if ((This == NULL) || (InformationType == NULL) || (InformationBlock == NULL) || (InformationBlockSize == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  if (!CompareGuid (InformationType, &gEfiAdapterInfoMediaStateGuid)) {
    return EFI_UNSUPPORTED;
  }

  Media = AllocatePool (sizeof (*Media));
  if (Media == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Gem = GEM_FROM_INFO (This);
  if (Gem->Mode.MediaPresent) {
    Media->MediaState = EFI_SUCCESS;
  } else {
    Media->MediaState = Gem->LinkChecks < LINK_PATIENCE ? EFI_NOT_READY : EFI_NO_MEDIA;
  }

  *InformationBlock     = Media;
  *InformationBlockSize = sizeof (*Media);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
SetInformation (
  IN EFI_ADAPTER_INFORMATION_PROTOCOL  *This,
  IN EFI_GUID                          *InformationType,
  IN VOID                              *InformationBlock,
  IN UINTN                             InformationBlockSize
  )
{
  if ((This == NULL) || (InformationType == NULL) || (InformationBlock == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  return CompareGuid (InformationType, &gEfiAdapterInfoMediaStateGuid) ? EFI_WRITE_PROTECTED : EFI_UNSUPPORTED;
}

STATIC
EFI_STATUS
EFIAPI
GetSupportedTypes (
  IN  EFI_ADAPTER_INFORMATION_PROTOCOL  *This,
  OUT EFI_GUID                          **InfoTypesBuffer,
  OUT UINTN                             *InfoTypesBufferCount
  )
{
  if ((This == NULL) || (InfoTypesBuffer == NULL) || (InfoTypesBufferCount == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  *InfoTypesBuffer = AllocateCopyPool (sizeof (EFI_GUID), &gEfiAdapterInfoMediaStateGuid);
  if (*InfoTypesBuffer == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  *InfoTypesBufferCount = 1;
  return EFI_SUCCESS;
}

STATIC
VOID
EFIAPI
OnLinkTimer (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  GemCheckLink (Context);
}

// The memory of the rings is not ours anymore after this. The MAC address and the PHY stay as they are for the operating system.
STATIC
VOID
EFIAPI
OnExitBootServices (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  GemStop (Context);
}

STATIC
EFI_STATUS
MakeDevicePath (
  IN GEM         *Gem,
  IN EFI_HANDLE  Controller
  )
{
  EFI_STATUS                Status;
  EFI_DEVICE_PATH_PROTOCOL  *Parent;
  MAC_ADDR_DEVICE_PATH      Node;

  Status = gBS->HandleProtocol (Controller, &gEfiDevicePathProtocolGuid, (VOID **)&Parent);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  ZeroMem (&Node, sizeof (Node));
  Node.Header.Type    = MESSAGING_DEVICE_PATH;
  Node.Header.SubType = MSG_MAC_ADDR_DP;
  Node.IfType         = TYPE_ETHERNET;
  SetDevicePathNodeLength (&Node.Header, sizeof (Node));
  CopyMem (&Node.MacAddress, &Gem->Platform.Mac, sizeof (EFI_MAC_ADDRESS));
  Gem->DevicePath = AppendDevicePathNode (Parent, &Node.Header);
  return Gem->DevicePath != NULL ? EFI_SUCCESS : EFI_OUT_OF_RESOURCES;
}

STATIC
VOID
FillInterface (
  IN GEM  *Gem
  )
{
  Gem->Snp.Revision       = EFI_SIMPLE_NETWORK_PROTOCOL_REVISION;
  Gem->Snp.Start          = SnpStart;
  Gem->Snp.Stop           = SnpStop;
  Gem->Snp.Initialize     = SnpInitialize;
  Gem->Snp.Reset          = SnpReset;
  Gem->Snp.Shutdown       = SnpShutdown;
  Gem->Snp.ReceiveFilters = SnpReceiveFilters;
  Gem->Snp.StationAddress = SnpStationAddress;
  Gem->Snp.Statistics     = SnpStatistics;
  Gem->Snp.MCastIpToMac   = SnpMCastIpToMac;
  Gem->Snp.NvData         = SnpNvData;
  Gem->Snp.GetStatus      = SnpGetStatus;
  Gem->Snp.Transmit       = SnpTransmit;
  Gem->Snp.Receive        = SnpReceive;
  Gem->Snp.Mode           = &Gem->Mode;

  Gem->Mode.State                 = EfiSimpleNetworkStopped;
  Gem->Mode.HwAddressSize         = 6;
  Gem->Mode.MediaHeaderSize       = HEADER_SIZE;
  Gem->Mode.MaxPacketSize         = 1500;
  Gem->Mode.ReceiveFilterMask     = FILTERS;
  Gem->Mode.ReceiveFilterSetting  = EFI_SIMPLE_NETWORK_RECEIVE_UNICAST | EFI_SIMPLE_NETWORK_RECEIVE_BROADCAST;
  Gem->Mode.MaxMCastFilterCount   = MAX_MCAST_FILTER_CNT;
  Gem->Mode.IfType                = TYPE_ETHERNET;
  Gem->Mode.MacAddressChangeable  = TRUE;
  Gem->Mode.MultipleTxSupported   = TRUE;
  Gem->Mode.MediaPresentSupported = TRUE;
  SetMem (&Gem->Mode.BroadcastAddress, 6, 0xFF);
  CopyMem (&Gem->Mode.CurrentAddress, &Gem->Platform.Mac, sizeof (EFI_MAC_ADDRESS));
  CopyMem (&Gem->Mode.PermanentAddress, &Gem->Platform.Mac, sizeof (EFI_MAC_ADDRESS));

  Gem->Information.GetInformation    = GetInformation;
  Gem->Information.SetInformation    = SetInformation;
  Gem->Information.GetSupportedTypes = GetSupportedTypes;
}

STATIC
EFI_STATUS
EFIAPI
Supported (
  IN EFI_DRIVER_BINDING_PROTOCOL  *This,
  IN EFI_HANDLE                   Controller,
  IN EFI_DEVICE_PATH_PROTOCOL     *RemainingDevicePath  OPTIONAL
  )
{
  EFI_STATUS  Status;
  VOID        *Parent;

  Status = gBS->OpenProtocol (
                  Controller,
                  gGemParentProtocol,
                  &Parent,
                  This->DriverBindingHandle,
                  Controller,
                  EFI_OPEN_PROTOCOL_BY_DRIVER
                  );
  if (!EFI_ERROR (Status)) {
    gBS->CloseProtocol (Controller, gGemParentProtocol, This->DriverBindingHandle, Controller);
  }

  return Status;
}

// Undo Start, also when it got only halfway
STATIC
VOID
Release (
  IN GEM                          *Gem,
  IN EFI_DRIVER_BINDING_PROTOCOL  *This,
  IN EFI_HANDLE                   Controller
  )
{
  if (Gem->LinkTimer != NULL) {
    gBS->CloseEvent (Gem->LinkTimer);
  }

  if (Gem->ExitEvent != NULL) {
    gBS->CloseEvent (Gem->ExitEvent);
  }

  if (Gem->Snp.WaitForPacket != NULL) {
    gBS->CloseEvent (Gem->Snp.WaitForPacket);
  }

  if (Gem->DevicePath != NULL) {
    FreePool (Gem->DevicePath);
  }

  if (Gem->Platform.Memory != NULL) {
    GemStop (Gem);
    GemPlatformStop (&Gem->Platform);
  }

  gBS->CloseProtocol (Controller, gGemParentProtocol, This->DriverBindingHandle, Controller);
  FreePool (Gem);
}

STATIC
EFI_STATUS
EFIAPI
Start (
  IN EFI_DRIVER_BINDING_PROTOCOL  *This,
  IN EFI_HANDLE                   Controller,
  IN EFI_DEVICE_PATH_PROTOCOL     *RemainingDevicePath  OPTIONAL
  )
{
  EFI_STATUS  Status;
  VOID        *Parent;
  GEM         *Gem;

  Gem = AllocateZeroPool (sizeof (*Gem));
  if (Gem == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Gem->Signature = GEM_SIGNATURE;
  Status         = gBS->OpenProtocol (
                          Controller,
                          gGemParentProtocol,
                          &Parent,
                          This->DriverBindingHandle,
                          Controller,
                          EFI_OPEN_PROTOCOL_BY_DRIVER
                          );
  if (EFI_ERROR (Status)) {
    FreePool (Gem);
    return Status;
  }

  Status = GemPlatformStart (Controller, Parent, &Gem->Platform);
  if (!EFI_ERROR (Status)) {
    FillInterface (Gem);
    Status = MakeDevicePath (Gem, Controller);
  }

  if (!EFI_ERROR (Status)) {
    GemStop (Gem);
    Status = GemStartPhy (Gem);
  }

  if (!EFI_ERROR (Status)) {
    // Also for an operating system that takes the address from here, when nothing uses the network before that
    GemSetMac (Gem, &Gem->Platform.Mac);
    Status = gBS->CreateEvent (EVT_TIMER | EVT_NOTIFY_SIGNAL, TPL_CALLBACK, OnLinkTimer, Gem, &Gem->LinkTimer);
  }

  if (!EFI_ERROR (Status)) {
    Status = gBS->SetTimer (Gem->LinkTimer, TimerPeriodic, LINK_INTERVAL);
  }

  if (!EFI_ERROR (Status)) {
    Status = gBS->CreateEvent (EVT_NOTIFY_WAIT, TPL_CALLBACK, OnWaitForPacket, Gem, &Gem->Snp.WaitForPacket);
  }

  if (!EFI_ERROR (Status)) {
    Status = gBS->CreateEvent (EVT_SIGNAL_EXIT_BOOT_SERVICES, TPL_CALLBACK, OnExitBootServices, Gem, &Gem->ExitEvent);
  }

  if (!EFI_ERROR (Status)) {
    Status = gBS->InstallMultipleProtocolInterfaces (
                    &Gem->Child,
                    &gEfiDevicePathProtocolGuid,
                    Gem->DevicePath,
                    &gEfiSimpleNetworkProtocolGuid,
                    &Gem->Snp,
                    &gEfiAdapterInformationProtocolGuid,
                    &Gem->Information,
                    NULL
                    );
  }

  DEBUG ((DEBUG_INFO, "Gem: controller at 0x%lx: %r\n", (UINT64)Gem->Platform.Base, Status));
  if (EFI_ERROR (Status)) {
    Release (Gem, This, Controller);
    return Status;
  }

  return gBS->OpenProtocol (
                Controller,
                gGemParentProtocol,
                &Parent,
                This->DriverBindingHandle,
                Gem->Child,
                EFI_OPEN_PROTOCOL_BY_CHILD_CONTROLLER
                );
}

// UEFI calls this first for the child, and then for the controller. Everything is gone after the first.
STATIC
EFI_STATUS
EFIAPI
Stop (
  IN EFI_DRIVER_BINDING_PROTOCOL  *This,
  IN EFI_HANDLE                   Controller,
  IN UINTN                        NumberOfChildren,
  IN EFI_HANDLE                   *Children
  )
{
  EFI_STATUS                   Status;
  EFI_SIMPLE_NETWORK_PROTOCOL  *Snp;
  GEM                          *Gem;
  VOID                         *Parent;

  if (NumberOfChildren == 0) {
    return EFI_SUCCESS;
  }

  Status = gBS->HandleProtocol (Children[0], &gEfiSimpleNetworkProtocolGuid, (VOID **)&Snp);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Gem = GEM_FROM_SNP (Snp);
  gBS->CloseProtocol (Controller, gGemParentProtocol, This->DriverBindingHandle, Gem->Child);
  // This also stops the drivers that use the interface
  Status = gBS->UninstallMultipleProtocolInterfaces (
                  Gem->Child,
                  &gEfiDevicePathProtocolGuid,
                  Gem->DevicePath,
                  &gEfiSimpleNetworkProtocolGuid,
                  &Gem->Snp,
                  &gEfiAdapterInformationProtocolGuid,
                  &Gem->Information,
                  NULL
                  );
  if (EFI_ERROR (Status)) {
    gBS->OpenProtocol (
           Controller,
           gGemParentProtocol,
           &Parent,
           This->DriverBindingHandle,
           Gem->Child,
           EFI_OPEN_PROTOCOL_BY_CHILD_CONTROLLER
           );
    return Status;
  }

  Release (Gem, This, Controller);
  return EFI_SUCCESS;
}

STATIC EFI_DRIVER_BINDING_PROTOCOL  mDriverBinding = { Supported, Start, Stop, 0x10, NULL, NULL };

EFI_STATUS
EFIAPI
GemEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;

  Status = GemPlatformEntry ();
  if (EFI_ERROR (Status)) {
    return Status;
  }

  return EfiLibInstallDriverBinding (ImageHandle, SystemTable, &mDriverBinding, ImageHandle);
}
