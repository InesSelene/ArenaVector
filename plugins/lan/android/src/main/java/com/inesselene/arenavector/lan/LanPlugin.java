package com.inesselene.arenavector.lan;

import android.content.Context;
import android.net.wifi.WifiManager;

import com.getcapacitor.JSArray;
import com.getcapacitor.JSObject;
import com.getcapacitor.Plugin;
import com.getcapacitor.PluginCall;
import com.getcapacitor.PluginMethod;
import com.getcapacitor.annotation.CapacitorPlugin;
import com.inesselene.arenavector.lan.core.LanBeacon;
import com.inesselene.arenavector.lan.core.LanBeaconSender;
import com.inesselene.arenavector.lan.core.LanClientCore;
import com.inesselene.arenavector.lan.core.LanDiscoveryCore;
import com.inesselene.arenavector.lan.core.LanHostCore;
import com.inesselene.arenavector.lan.core.LanLimits;
import com.inesselene.arenavector.lan.core.LanNet;

import org.json.JSONException;

import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Envoltorio fino de Capacitor sobre el núcleo Java puro (paquete core).
 * Toda la red corre en hilos de fondo; aquí solo se traducen llamadas y eventos.
 *
 * Eventos: message {from,data}, peerJoin {id}, peerLeave {id}, room {ip,name,players,max,port}, status {state,...}
 */
@CapacitorPlugin(name = "Lan")
public class LanPlugin extends Plugin {
    private final ExecutorService control = Executors.newSingleThreadExecutor(r -> {
        Thread t = new Thread(r, "lan-control");
        t.setDaemon(true);
        return t;
    });

    private LanHostCore host;
    private LanBeaconSender beacon;
    private LanClientCore client;
    private LanDiscoveryCore discovery;
    private WifiManager.MulticastLock multicastLock;
    private String hostName = "Partida";
    private int hostMax = 8;

    /* ---------- anfitrión ---------- */

    @PluginMethod
    public void startHost(final PluginCall call) {
        final String name = call.getString("name", "Partida");
        final int max = clamp(call.getInt("max", 8), 2, 8);
        final int port = call.getInt("port", LanLimits.TCP_PORT);
        control.execute(() -> {
            try {
                stopHostInternal();
                hostName = name;
                hostMax = max;
                host = new LanHostCore(port, max - 1, new LanHostCore.Listener() {
                    @Override public void onPeerJoin(String id) {
                        notifyListeners("peerJoin", new JSObject().put("id", id));
                        refreshBeacon();
                    }
                    @Override public void onPeerLeave(String id) {
                        notifyListeners("peerLeave", new JSObject().put("id", id));
                        refreshBeacon();
                    }
                    @Override public void onMessage(String from, String line) {
                        try {
                            notifyListeners("message", new JSObject().put("from", from).put("data", new JSObject(line)));
                        } catch (JSONException e) { /* mensaje no JSON: se descarta */ }
                    }
                    @Override public void onError(String m) {
                        notifyListeners("status", new JSObject().put("state", "error").put("message", m));
                    }
                });
                int bound = host.start();
                beacon = new LanBeaconSender(new LanBeacon(name, 1, max, bound, 1));
                beacon.start();
                List<LanNet.Addr> addrs = LanNet.addresses();
                JSArray ips = new JSArray();
                for (LanNet.Addr a : addrs) ips.put(a.ip);
                JSObject r = new JSObject();
                r.put("port", bound);
                r.put("ip", addrs.isEmpty() ? "" : addrs.get(0).ip);
                r.put("ips", ips);
                call.resolve(r);
            } catch (Exception e) {
                stopHostInternal();
                call.reject("No se pudo abrir la partida: " + e.getMessage(), e);
            }
        });
    }

    private void refreshBeacon() {
        LanHostCore h = host;
        LanBeaconSender b = beacon;
        if (h != null && b != null) b.update(new LanBeacon(hostName, 1 + h.clientCount(), hostMax, h.getPort(), 1));
    }

    @PluginMethod
    public void stopHost(PluginCall call) {
        control.execute(() -> { stopHostInternal(); call.resolve(); });
    }

    private void stopHostInternal() {
        if (beacon != null) { beacon.stop(); beacon = null; }
        if (host != null) { host.stop(); host = null; }
    }

    /** Expulsa a un cliente (el anfitrión). */
    @PluginMethod
    public void kick(PluginCall call) {
        String id = call.getString("id");
        LanHostCore h = host;
        if (h != null && id != null) h.kick(id);
        call.resolve();
    }

    /* ---------- descubrimiento ---------- */

    @PluginMethod
    public void startDiscovery(final PluginCall call) {
        control.execute(() -> {
            try {
                stopDiscoveryInternal();
                acquireMulticastLock();
                discovery = new LanDiscoveryCore(LanLimits.UDP_PORT, new LanDiscoveryCore.Listener() {
                    @Override public void onRoom(LanBeacon b) {
                        notifyListeners("room", new JSObject()
                            .put("ip", b.ip).put("name", b.name).put("players", b.players)
                            .put("max", b.max).put("port", b.port));
                    }
                    @Override public void onError(String m) {
                        notifyListeners("status", new JSObject().put("state", "discoveryError").put("message", m));
                    }
                });
                discovery.start();
                call.resolve();
            } catch (Exception e) {
                stopDiscoveryInternal();
                call.reject("No se pudo buscar partidas: " + e.getMessage(), e);
            }
        });
    }

    @PluginMethod
    public void stopDiscovery(PluginCall call) {
        control.execute(() -> { stopDiscoveryInternal(); call.resolve(); });
    }

    private void stopDiscoveryInternal() {
        if (discovery != null) { discovery.stop(); discovery = null; }
        releaseMulticastLock();
    }

    private void acquireMulticastLock() {
        try {
            if (multicastLock == null) {
                WifiManager wm = (WifiManager) getContext().getApplicationContext().getSystemService(Context.WIFI_SERVICE);
                if (wm == null) return;
                multicastLock = wm.createMulticastLock("arenavector-lan");
                multicastLock.setReferenceCounted(false);
            }
            if (!multicastLock.isHeld()) multicastLock.acquire();
        } catch (RuntimeException e) { /* sin Wi-Fi: el UDP puede funcionar igualmente (hotspot) */ }
    }

    private void releaseMulticastLock() {
        try { if (multicastLock != null && multicastLock.isHeld()) multicastLock.release(); } catch (RuntimeException e) { /* nada */ }
    }

    /* ---------- cliente ---------- */

    @PluginMethod
    public void connect(final PluginCall call) {
        final String ip = call.getString("host");
        final int port = call.getInt("port", LanLimits.TCP_PORT);
        if (ip == null || ip.trim().isEmpty()) { call.reject("Falta la dirección IP"); return; }
        control.execute(() -> {
            try {
                disconnectInternal();
                LanClientCore c = new LanClientCore(new LanClientCore.Listener() {
                    @Override public void onMessage(String line) {
                        try {
                            notifyListeners("message", new JSObject().put("from", "host").put("data", new JSObject(line)));
                        } catch (JSONException e) { /* se descarta */ }
                    }
                    @Override public void onClosed(String reason) {
                        notifyListeners("status", new JSObject().put("state", "disconnected").put("message", reason));
                    }
                });
                c.connect(ip.trim(), port, 5000);
                client = c;
                notifyListeners("status", new JSObject().put("state", "connected"));
                call.resolve(new JSObject().put("host", ip.trim()).put("port", port));
            } catch (Exception e) {
                call.reject("No se pudo conectar con " + ip + ": " + e.getMessage(), e);
            }
        });
    }

    @PluginMethod
    public void disconnect(PluginCall call) {
        control.execute(() -> { disconnectInternal(); call.resolve(); });
    }

    private void disconnectInternal() {
        if (client != null) { client.disconnect(); client = null; }
    }

    /* ---------- envío ---------- */

    /**
     * send({data}) : cliente -> anfitrión.
     * send({data, to}) : anfitrión -> un cliente (to: id) o varios (to: [ids]); sin "to", a todos.
     */
    @PluginMethod
    public void send(PluginCall call) {
        JSObject data = call.getObject("data");
        if (data == null) { call.reject("Falta data"); return; }
        final String line = data.toString();
        try {
            LanHostCore h = host;
            LanClientCore c = client;
            if (h != null) {
                if (call.getData().has("to")) {
                    Object to = call.getData().opt("to");
                    if (to instanceof org.json.JSONArray) {
                        List<String> ids = new ArrayList<>();
                        org.json.JSONArray arr = (org.json.JSONArray) to;
                        for (int i = 0; i < arr.length(); i++) ids.add(arr.optString(i));
                        h.sendMany(ids, line);
                    } else h.send(String.valueOf(to), line);
                } else h.send(null, line);
            } else if (c != null) c.send(line);
            else { call.reject("No hay partida ni conexión"); return; }
            call.resolve();
        } catch (RuntimeException e) {
            call.reject(e.getMessage(), e);
        }
    }

    /** Direcciones IPv4 locales (la primera es la mejor candidata para mostrar). */
    @PluginMethod
    public void getIps(PluginCall call) {
        JSArray ips = new JSArray();
        for (LanNet.Addr a : LanNet.addresses()) ips.put(a.ip);
        call.resolve(new JSObject().put("ips", ips));
    }

    @Override
    protected void handleOnDestroy() {
        stopDiscoveryInternal();
        disconnectInternal();
        stopHostInternal();
        control.shutdownNow();
    }

    private static int clamp(Integer v, int lo, int hi) {
        int x = v == null ? hi : v;
        return Math.max(lo, Math.min(hi, x));
    }
}
