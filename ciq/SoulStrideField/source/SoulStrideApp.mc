import Toybox.Application;
import Toybox.Lang;
import Toybox.WatchUi;

// Connect IQ data field for SoulStride: shows the treadmill incline and
// records it, with the elevation gain it implies, in the activity FIT file.
class SoulStrideApp extends Application.AppBase {
    private var _field as SoulStrideField?;

    function initialize() {
        AppBase.initialize();
    }

    function getInitialView() as [WatchUi.Views] or [WatchUi.Views, WatchUi.InputDelegates] {
        _field = new SoulStrideField();
        return [_field];
    }

    function onStop(state as Dictionary?) as Void {
        if (_field != null) {
            _field.stop();
        }
    }
}
