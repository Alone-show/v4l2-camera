package org.freedesktop.gstreamer;

import android.content.Context;

/** Java bridge required by libgstreamer_android.so. */
public final class GStreamer {
    private GStreamer() {
    }

    private static native void nativeInit(Context context);

    public static void init(Context context) throws Exception {
        System.loadLibrary("gstreamer_android");
        nativeInit(context);
    }
}
