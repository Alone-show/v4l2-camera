package com.cpmedia.camerapreview;

import org.freedesktop.gstreamer.GStreamer;
import org.qtproject.qt5.android.bindings.QtApplication;

public class CPMediaApplication extends QtApplication {
    @Override
    public void onCreate() {
        super.onCreate();
        try {
            GStreamer.init(this);
        } catch (Exception exception) {
            throw new RuntimeException("Could not initialize GStreamer", exception);
        }
    }
}
