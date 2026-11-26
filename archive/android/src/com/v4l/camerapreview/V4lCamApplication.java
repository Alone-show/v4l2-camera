package com.v4l.camerapreview;

import org.freedesktop.gstreamer.GStreamer;
import org.qtproject.qt5.android.bindings.QtApplication;

public class V4lCamApplication extends QtApplication {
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
