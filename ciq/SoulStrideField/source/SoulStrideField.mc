import Toybox.Activity;
import Toybox.FitContributor;
import Toybox.Lang;
import Toybox.Time;
import Toybox.WatchUi;

class SoulStrideField extends WatchUi.SimpleDataField {
    private var _scanner as InclineScanner;
    private var _inclineField as FitContributor.Field;
    private var _sessionGainField as FitContributor.Field;
    private var _lapGainField as FitContributor.Field;

    private var _lastDistanceM as Float? = null;
    private var _sessionGainM as Float = 0.0;
    private var _lapGainM as Float = 0.0;

    function initialize() {
        SimpleDataField.initialize();
        label = WatchUi.loadResource(Rez.Strings.Label) as String;

        _inclineField = createField("incline", 0, FitContributor.DATA_TYPE_FLOAT,
            {:mesgType => FitContributor.MESG_TYPE_RECORD, :units => "%"});
        _sessionGainField = createField("treadmill_gain", 1, FitContributor.DATA_TYPE_FLOAT,
            {:mesgType => FitContributor.MESG_TYPE_SESSION, :units => "m"});
        _lapGainField = createField("treadmill_lap_gain", 2, FitContributor.DATA_TYPE_FLOAT,
            {:mesgType => FitContributor.MESG_TYPE_LAP, :units => "m"});
        _sessionGainField.setData(0.0);
        _lapGainField.setData(0.0);

        _scanner = new InclineScanner();
        _scanner.start();
    }

    function stop() as Void {
        _scanner.stop();
    }

    function onTimerLap() as Void {
        _lapGainM = 0.0;
        _lapGainField.setData(0.0);
    }

    function onTimerReset() as Void {
        _sessionGainM = 0.0;
        _lapGainM = 0.0;
        _lastDistanceM = null;
    }

    // Called once a second.
    function compute(info as Activity.Info) as Numeric or Time.Duration or String or Null {
        var incline = _scanner.inclinePct();
        var distance = info.elapsedDistance;

        // Elevation gain: distance covered since the last second (from the
        // foot pod) times the incline. Only while the timer runs.
        var timerRunning = info.timerState == Activity.TIMER_STATE_ON;
        if (distance != null && _lastDistanceM != null && timerRunning &&
                incline != null && incline > 0.0) {
            var step = distance - _lastDistanceM;
            if (step > 0.0 && step < 20.0) {  // ignore jumps (sensor reconnect)
                var gain = step * incline / 100.0;
                _sessionGainM += gain;
                _lapGainM += gain;
            }
        }
        _lastDistanceM = distance != null ? distance.toFloat() : null;

        if (incline != null) {
            _inclineField.setData(incline);
        }
        _sessionGainField.setData(_sessionGainM);
        _lapGainField.setData(_lapGainM);

        if (incline == null) {
            // Diagnostics until the first incline: error, or
            // results/named SoulStride/found via API/found via raw data.
            var s = _scanner;
            if (s.error != null) {
                return "E " + s.error;
            }
            return s.results + "/" + s.named + "/" + s.viaApi + "/" + s.viaRaw;
        }
        return incline.format("%.1f") + " %";
    }
}
