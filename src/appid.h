#pragma once
// The package manifest and all of our processes use this fork's own identity.
// The two legacy mutex names below are deliberately shared with the upstream/CN
// receivers: they must never drive the same car hardware at the same time.
#define APP_NAME "VoCarplay"
#define APP_PREFIX "VoCarplay"
#define APP_ID "0x000000EB"
#define APP_ARBITER_ID L"0x000000eb"
#define APP_WIDE_IMPL(s) L##s
#define APP_WIDE(s) APP_WIDE_IMPL(s)
#define APP_NAME_W APP_WIDE(APP_NAME)
#define APP_PREFIX_W APP_WIDE(APP_PREFIX)
#define APP_ID_W APP_WIDE(APP_ID)
#define APP_VIEW_EXE APP_PREFIX ".exe"
#define APP_RECEIVER_EXE APP_PREFIX "Receiver.exe"
#define APP_RECEIVER_EXE_W APP_PREFIX_W L"Receiver.exe"
#define APP_BLUETOOTH_EXE_W APP_PREFIX_W L"Bluetooth.exe"

namespace appid {
enum : unsigned { ListenFirst=52400, ListenEnd=52500, OutgoingFirst=52580, BluetoothChannel=0x564f4350, PackageByte=0xeb };
static const wchar_t ReceiverMutex[]=APP_PREFIX_W L"ReceiverRun", BluetoothMutex[]=APP_PREFIX_W L"BluetoothRun";
static const wchar_t AudioMutex[]=APP_PREFIX_W L"AudioRun";
static const wchar_t ReceiverGuard[]=L"SensusCarPlayReceiverRun", BluetoothGuard[]=L"SensusCarPlayBluetoothRun";
}
