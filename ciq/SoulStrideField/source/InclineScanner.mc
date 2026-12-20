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

    // Diagnostics, shown by the field while no incline is known.
    var results as Number = 0;   // scan results delivered to us
    var named as Number = 0;     // ... named SoulStride
    var viaApi as Number = 0;    // ... incline found with getManufacturerSpecificData
    var viaRaw as Number = 0;    // ... incline found by parsing getRawData
    var error as String? = null;
    private var _logged as Number = 0;

    function initialize() {
        BleDelegate.initialize();
    }

    function start() as Void {
        try {
            BluetoothLowEnergy.setDelegate(self);
            BluetoothLowEnergy.setScanState(BluetoothLowEnergy.SCAN_STATE_SCANNING);
            System.println("scan started");
        } catch (e) {
            error = e.getErrorMessage();
            System.println("scan error: " + error);
        }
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

    function onScanStateChange(scanState as BluetoothLowEnergy.ScanState, status as BluetoothLowEnergy.Status) as Void {
        System.println("scan state " + scanState + " status " + status);
        if (status != BluetoothLowEnergy.STATUS_SUCCESS) {
            error = "st" + status;
        }
    }

    function onScanResults(scanResults as BluetoothLowEnergy.Iterator) as Void {
        for (var r = scanResults.next(); r != null; r = scanResults.next()) {
            if (!(r instanceof BluetoothLowEnergy.ScanResult)) {
                continue;
            }
            var sr = r as BluetoothLowEnergy.ScanResult;
            results++;
            var name = sr.getDeviceName();
            var isOurs = name != null && name.equals("SoulStride");
            if (isOurs) {
                named++;
            }

            var raw = fromApi(sr);
            if (raw != null) {
                viaApi++;
            } else {
                raw = fromRawData(sr.getRawData());
                if (raw != null) {
                    viaRaw++;
                }
            }
            if (isOurs && _logged < 5) {
                _logged++;
                System.println("SoulStride adv raw=" + sr.getRawData() + " incline=" + raw);
            }
            if (raw != null) {
                accept(raw);
            }
        }
    }

    private function fromApi(sr as BluetoothLowEnergy.ScanResult) as Number? {
        var data = sr.getManufacturerSpecificData(COMPANY_ID) as ByteArray?;
        if (data == null) {
            return null;
        }
        // Some firmware returns the company id with the payload.
        var off = data.size() >= 4 ? 2 : 0;
        if (data.size() < off + 2) {
            return null;
        }
        return data[off] | (data[off + 1] << 8);
    }

    // Walks the AD structures: [len][type][data...]; type 0xFF = manufacturer.
    private function fromRawData(adv as ByteArray?) as Number? {
        if (adv == null) {
            return null;
        }
        var i = 0;
        while (i + 1 < adv.size()) {
            var len = adv[i];
            if (len == 0 || i + 1 + len > adv.size()) {
                return null;
            }
            if (adv[i + 1] == 0xFF && len >= 5 &&
                    adv[i + 2] == 0xFF && adv[i + 3] == 0xFF) {
                return adv[i + 4] | (adv[i + 5] << 8);
            }
            i += len + 1;
        }
        return null;
    }

    private function accept(raw as Number) as Void {
        _lastSeenMs = System.getTimer();
        if (raw == UNAVAILABLE) {
            _inclinePct = null;
            return;
        }
        if (raw >= 0x8000) {
            raw -= 0x10000;  // sint16
        }
        _inclinePct = raw / 10.0;
    }
}
