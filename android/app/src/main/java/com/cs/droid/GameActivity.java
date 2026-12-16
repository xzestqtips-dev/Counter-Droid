package com.cs.droid;

import android.content.Context;
import android.net.wifi.WifiManager;
import android.os.Build;
import org.libsdl.app.SDLActivity;

public class GameActivity extends SDLActivity {
    private WifiManager.WifiLock wifiLock;
    private WifiManager.MulticastLock multicastLock;

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL3", "main" };
    }

    // While the game is on screen: no Wi-Fi power saving (lag spikes) and LAN broadcasts are delivered (server search).
    @Override
    protected void onResume() {
        super.onResume();
        WifiManager wifi = (WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE);
        if (wifi == null) return;
        if (wifiLock == null) {
            int mode = Build.VERSION.SDK_INT >= 29 ? WifiManager.WIFI_MODE_FULL_LOW_LATENCY : WifiManager.WIFI_MODE_FULL_HIGH_PERF;
            wifiLock = wifi.createWifiLock(mode, "csdroid");
            wifiLock.setReferenceCounted(false);
            multicastLock = wifi.createMulticastLock("csdroid");
            multicastLock.setReferenceCounted(false);
        }
        wifiLock.acquire();
        multicastLock.acquire();
    }

    @Override
    protected void onPause() {
        if (wifiLock != null) { wifiLock.release(); multicastLock.release(); }
        super.onPause();
    }
}
