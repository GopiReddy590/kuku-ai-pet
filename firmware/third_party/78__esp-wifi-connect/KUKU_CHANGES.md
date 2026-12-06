# Local copy of 78/esp-wifi-connect 3.3.3 (MIT)

Two Kuku OS changes, so the control panel can switch networks:

- `SsidManager::SetPreferred` makes the station try the owner's chosen network first (`include/ssid_manager.h`,
  `HandleScanResult` in `wifi_station.cc`).
- `WifiStation::Start` clears networks queued by an earlier run, which could hold an outdated password.
