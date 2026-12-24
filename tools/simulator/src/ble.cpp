// A Bluetooth radio that starts and never hears a remote.
#include <BleKeyboardHost.h>

namespace freeink {
BleKeyboardHost& BleKeyboardHost::getInstance() {
  static BleKeyboardHost host;
  return host;
}
bool BleKeyboardHost::begin(const char*) {
  delay(300);
  begun_ = true;
  return true;
}
bool BleKeyboardHost::end(uint32_t) {
  begun_ = false;
  scanning_ = false;
  return true;
}
bool BleKeyboardHost::isStopping() const { return false; }
void BleKeyboardHost::poll() {
  if (scanning_ && static_cast<int32_t>(millis() - heldSince_) >= 0) scanning_ = false;
}
void BleKeyboardHost::startScan(uint32_t ms) {
  scanning_ = true;
  heldSince_ = millis() + ms;
}
void BleKeyboardHost::stopScan() { scanning_ = false; }
const DiscoveredDevice& BleKeyboardHost::device(uint8_t) const { return devices_[0]; }
void BleKeyboardHost::releaseScanResults() {}
bool BleKeyboardHost::connect(const char*) { return false; }
bool BleKeyboardHost::armSelectedPeerReconnect(const char*) { return false; }
bool BleKeyboardHost::armBondedReconnect(PickPolicy, const char*) { return false; }
void BleKeyboardHost::disconnect() {}
bool BleKeyboardHost::takeConnectFailure(char*, size_t) { return false; }
bool BleKeyboardHost::takePairingPasskey(uint32_t&) { return false; }
bool BleKeyboardHost::firstSavedBond(PairedHidDevice&) { return false; }
const PairedHidDevice& BleKeyboardHost::paired(uint8_t) const { return bonds_[0]; }
void BleKeyboardHost::forget(const char*) {}
bool BleKeyboardHost::popKey(KeyEvent&) { return false; }
bool BleKeyboardHost::popRawButton(RawButtonEvent&) { return false; }
}  // namespace freeink
