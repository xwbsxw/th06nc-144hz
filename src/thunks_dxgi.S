    .text
    .globl ApplyCompatResolutionQuirking
ApplyCompatResolutionQuirking:
    jmp *p_ApplyCompatResolutionQuirking(%rip)

    .globl CompatString
CompatString:
    jmp *p_CompatString(%rip)

    .globl CompatValue
CompatValue:
    jmp *p_CompatValue(%rip)

    .globl DXGID3D10CreateDevice
DXGID3D10CreateDevice:
    jmp *p_DXGID3D10CreateDevice(%rip)

    .globl DXGID3D10CreateLayeredDevice
DXGID3D10CreateLayeredDevice:
    jmp *p_DXGID3D10CreateLayeredDevice(%rip)

    .globl DXGID3D10GetLayeredDeviceSize
DXGID3D10GetLayeredDeviceSize:
    jmp *p_DXGID3D10GetLayeredDeviceSize(%rip)

    .globl DXGID3D10RegisterLayers
DXGID3D10RegisterLayers:
    jmp *p_DXGID3D10RegisterLayers(%rip)

    .globl DXGIDeclareAdapterRemovalSupport
DXGIDeclareAdapterRemovalSupport:
    jmp *p_DXGIDeclareAdapterRemovalSupport(%rip)

    .globl DXGIDumpJournal
DXGIDumpJournal:
    jmp *p_DXGIDumpJournal(%rip)

    .globl DXGIGetDebugInterface1
DXGIGetDebugInterface1:
    jmp *p_DXGIGetDebugInterface1(%rip)

    .globl DXGIReportAdapterConfiguration
DXGIReportAdapterConfiguration:
    jmp *p_DXGIReportAdapterConfiguration(%rip)

    .globl PIXBeginCapture
PIXBeginCapture:
    jmp *p_PIXBeginCapture(%rip)

    .globl PIXEndCapture
PIXEndCapture:
    jmp *p_PIXEndCapture(%rip)

    .globl PIXGetCaptureState
PIXGetCaptureState:
    jmp *p_PIXGetCaptureState(%rip)

    .globl SetAppCompatStringPointer
SetAppCompatStringPointer:
    jmp *p_SetAppCompatStringPointer(%rip)

    .globl UpdateHMDEmulationStatus
UpdateHMDEmulationStatus:
    jmp *p_UpdateHMDEmulationStatus(%rip)

