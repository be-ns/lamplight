// The cable is never plugged in: USB Drive waits for a computer that does not come.
#include <UsbMassStorage.h>

#include "../../../src/platform/UsbSerialJtagHandoff.h"

namespace freeink {
bool UsbMassStorage::begin(FsBlockDeviceInterface*) {
  _state = UsbMassStorageState::WaitingForHost;
  return _active = true;
}
bool UsbMassStorage::end() {
  _state = UsbMassStorageState::Idle;
  _active = false;
  return true;
}
UsbMassStorageState UsbMassStorage::state() const { return _state; }
bool UsbMassStorage::hostConnected() const { return false; }
bool UsbMassStorage::hostSuspended() const { return false; }
bool UsbMassStorage::disconnectHost() const { return true; }
}  // namespace freeink

void handoffUsbOtgToSerialJtag() {}
