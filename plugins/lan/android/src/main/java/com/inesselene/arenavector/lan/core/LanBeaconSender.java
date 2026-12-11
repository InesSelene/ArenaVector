package com.inesselene.arenavector.lan.core;

import java.io.IOException;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.InetAddress;
import java.util.List;

/** Emite la baliza UDP del anfitrión cada segundo. */
public final class LanBeaconSender {
    public interface Targets { List<InetAddress> get(); }

    private final int port, intervalMs;
    private final Targets targets;
    private volatile LanBeacon beacon;
    private volatile boolean running;
    private DatagramSocket socket;

    public LanBeaconSender(int udpPort, int intervalMs, Targets targets, LanBeacon initial) {
        this.port = udpPort; this.intervalMs = intervalMs; this.targets = targets; this.beacon = initial;
    }

    public LanBeaconSender(LanBeacon initial) { this(LanLimits.UDP_PORT, LanLimits.BEACON_INTERVAL_MS, LanNet::broadcastTargets, initial); }

    public void update(LanBeacon b) { beacon = b; }

    public synchronized void start() throws IOException {
        if (running) return;
        socket = new DatagramSocket();
        socket.setBroadcast(true);
        running = true;
        Thread t = new Thread(this::loop, "lan-beacon");
        t.setDaemon(true);
        t.start();
    }

    private void loop() {
        while (running) {
            try {
                byte[] d = beacon.encode();
                for (InetAddress a : targets.get()) {
                    try { socket.send(new DatagramPacket(d, d.length, a, port)); } catch (IOException e) { /* una interfaz puede fallar */ }
                }
                Thread.sleep(intervalMs);
            } catch (InterruptedException e) { return; }
            catch (RuntimeException e) { /* seguir */ }
        }
    }

    public synchronized void stop() {
        running = false;
        if (socket != null) socket.close();
    }
}
