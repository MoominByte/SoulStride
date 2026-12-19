import Toybox.BluetoothLowEnergy;
import Toybox.Lang;
import Toybox.System;

// Reads the incline that SoulStride broadcasts in its adverts. No connection:
// the watch already bonds SoulStride as a native foot pod.
//
// Manufacturer Specific Data, company id 0xFFFF, payload sint16 LE incline in
// 0.1 % (0x7FFF = unknown). See lib/protocol/src/broadcast.h in the firmware.
class InclineScanner extends BluetoothLowEnergy.BleDelegate {
    const COMPANY_ID = 0xFFFF;
    const UNAVAILABLE = 0x7FFF;

    private var _inclinePct as Float? = null;
    private var _lastSeenMs as Number = 0;

    function initialize() {
        BleDelegate.initialize();
    }

    function start() as Void {
        BluetoothLowEnergy.setDelegate(self);
        BluetoothLowEnergy.setScanState(BluetoothLowEnergy.SCAN_STATE_SCANNING);
    }

    function stop() as Void {
        BluetoothLowEnergy.setScanState(BluetoothLowEnergy.SCAN_STATE_OFF);
    }

    // Incline in %, or null when unknown or not heard for 5 s.
    function inclinePct() as Float? {
        if (_inclinePct == null || System.getTimer() - _lastSeenMs > 5000) {
            return null;
        }
        return _inclinePct;
    }

    function onScanResults(scanResults as BluetoothLowEnergy.Iterator) as Void {
        for (var r = scanResults.next(); r != null; r = scanResults.next()) {
            if (!(r instanceof BluetoothLowEnergy.ScanResult)) {
                continue;
            }
            var data = (r as BluetoothLowEnergy.ScanResult).getManufacturerSpecificData(COMPANY_ID) as ByteArray?;
            if (data == null) {
                continue;
            }
            // Some firmware returns the company id with the payload.
            var off = data.size() >= 4 ? 2 : 0;
            if (data.size() < off + 2) {
                continue;
            }
            var raw = data[off] | (data[off + 1] << 8);
            _lastSeenMs = System.getTimer();
            if (raw == UNAVAILABLE) {
                _inclinePct = null;
            } else {
                if (raw >= 0x8000) {
                    raw -= 0x10000;  // sint16
                }
                _inclinePct = raw / 10.0;
            }
        }
    }
}
