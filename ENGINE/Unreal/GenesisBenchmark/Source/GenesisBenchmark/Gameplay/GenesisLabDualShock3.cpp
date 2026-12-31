#include "GenesisLabDualShock3.h"

#include "Engine/Engine.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformTime.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <hidsdi.h>
#include <setupapi.h>

namespace
{
bool ReadFeature(HANDLE Device, uint8 ReportId, int32 Size)
{
    uint8 Buffer[32] = {};
    if (Size < 1 || Size > 32)
    {
        return false;
    }
    Buffer[0] = ReportId;
    return HidD_GetFeature(Device, Buffer, static_cast<ULONG>(Size)) == TRUE;
}

bool ArmDualShock3(HANDLE Device, const FString& Path)
{
    const bool bBluetooth = Path.Contains(TEXT("BTHENUM"), ESearchCase::IgnoreCase)
        || Path.Contains(TEXT("BTHLE"), ESearchCase::IgnoreCase);
    if (bBluetooth)
    {
        uint8 Report[] = { 0xF4, 0x42, 0x03, 0x00, 0x00 };
        return HidD_SetFeature(Device, Report, sizeof(Report)) == TRUE;
    }

    // A USB DualShock 3 stays silent until the host reads feature reports 0xF2 and 0xF5.
    // The follow-up interrupt write is omitted because some compatible pads rumble without stopping.
    const bool bIdentity = ReadFeature(Device, 0xF2, 17) || ReadFeature(Device, 0xF2, 18);
    const bool bCompatible = ReadFeature(Device, 0xF5, 8) || ReadFeature(Device, 0xF5, 9);
    return bIdentity || bCompatible;
}

HANDLE OpenHid(const TCHAR* Path)
{
    HANDLE Device = CreateFile(Path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, 0, nullptr);
    if (Device == INVALID_HANDLE_VALUE)
    {
        Device = CreateFile(Path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr, OPEN_EXISTING, 0, nullptr);
    }
    return Device;
}
}

void GenesisLabPollDualShock3()
{
    static double NextPoll = 0.0;
    const double Now = FPlatformTime::Seconds();
    if (Now < NextPoll)
    {
        return;
    }
    NextPoll = Now + 2.0;

    static TSet<FString> Armed;
    static TSet<FString> Reported;

    GUID HidGuid = {};
    HidD_GetHidGuid(&HidGuid);
    const HDEVINFO Info = SetupDiGetClassDevs(&HidGuid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (Info == INVALID_HANDLE_VALUE)
    {
        return;
    }

    TSet<FString> Present;
    for (DWORD Index = 0;; ++Index)
    {
        SP_DEVICE_INTERFACE_DATA InterfaceData;
        InterfaceData.cbSize = sizeof(InterfaceData);
        if (!SetupDiEnumDeviceInterfaces(Info, nullptr, &HidGuid, Index, &InterfaceData))
        {
            break;
        }

        DWORD Required = 0;
        SetupDiGetDeviceInterfaceDetail(Info, &InterfaceData, nullptr, 0, &Required, nullptr);
        if (Required < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA))
        {
            continue;
        }

        uint8* DetailBytes = static_cast<uint8*>(FMemory::Malloc(Required));
        FMemory::Memzero(DetailBytes, Required);
        auto* Detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA*>(DetailBytes);
        Detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA);
        const bool bHavePath = SetupDiGetDeviceInterfaceDetail(Info, &InterfaceData, Detail, Required, nullptr, nullptr) == TRUE;
        FString Path;
        if (bHavePath)
        {
            Path = Detail->DevicePath;
        }
        FMemory::Free(DetailBytes);
        if (!bHavePath || !Path.Contains(TEXT("VID_054C&PID_0268"), ESearchCase::IgnoreCase))
        {
            continue;
        }

        Present.Add(Path);
        if (Armed.Contains(Path))
        {
            continue;
        }

        const HANDLE Device = OpenHid(*Path);
        if (Device == INVALID_HANDLE_VALUE)
        {
            if (!Reported.Contains(Path))
            {
                Reported.Add(Path);
                UE_LOG(LogTemp, Warning, TEXT("CORE004_A DualShock 3 found but could not be opened: %s"), *Path);
            }
            continue;
        }

        HIDD_ATTRIBUTES Attributes = {};
        Attributes.Size = sizeof(Attributes);
        const bool bConfirmed = HidD_GetAttributes(Device, &Attributes) == TRUE
            && Attributes.VendorID == 0x054C && Attributes.ProductID == 0x0268;
        if (bConfirmed && ArmDualShock3(Device, Path))
        {
            Armed.Add(Path);
            UE_LOG(LogTemp, Display, TEXT("CORE004_A DualShock 3 operational: %s"), *Path);
        }
        else if (!Reported.Contains(Path))
        {
            Reported.Add(Path);
            UE_LOG(LogTemp, Warning, TEXT("CORE004_A DualShock 3 operational request failed: %s"), *Path);
        }
        CloseHandle(Device);
    }
    SetupDiDestroyDeviceInfoList(Info);

    TArray<FString> Removed;
    for (const FString& Path : Armed)
    {
        if (!Present.Contains(Path))
        {
            Removed.Add(Path);
        }
    }
    for (const FString& Path : Removed)
    {
        Armed.Remove(Path);
        Reported.Remove(Path);
    }
}

#include "Windows/HideWindowsPlatformTypes.h"
#else

void GenesisLabPollDualShock3()
{
}

#endif
