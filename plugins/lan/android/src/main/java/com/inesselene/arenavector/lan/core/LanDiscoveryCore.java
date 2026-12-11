package com.inesselene.arenavector.lan.core;

import java.io.IOException;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.InetSocketAddress;

/** Escucha balizas UDP de partidas en la red local. Núcleo Java puro. */
public final class LanDiscoveryCore {
    public interface Listener {
        /** beacon.ip contiene la IP del anfitrión (origen del paquete). */
        void onRoom(LanBeacon beacon);
        void onError(String message);
    }

    private final int port;
    private final Listener listener;
    private volatile boolean running;
    private DatagramSocket socket;

    public LanDiscoveryCore(int udpPort, Listener l) { this.port = udpPort; this.listener = l; }
    public LanDiscoveryCore(Listener l) { this(LanLimits.UDP_PORT, l); }

    public synchronized void start() throws IOException {
        if (running) return;
        DatagramSocket s = new DatagramSocket(null);
        s.setReuseAddress(true);
        s.setBroadcast(true);
        s.bind(new InetSocketAddress(port)); // comodín: necesario para recibir difusión
        socket = s;
        running = true;
        Thread t = new Thread(this::loop, "lan-discovery");
        t.setDaemon(true);
        t.start();
    }

    private void loop() {
        byte[] buf = new byte[1024];
        while (running) {
            try {
                DatagramPacket p = new DatagramPacket(buf, buf.length);
                socket.receive(p);
                LanBeacon b = LanBeacon.decode(p.getData(), p.getLength());
                if (b != null) { b.ip = p.getAddress().getHostAddress(); listener.onRoom(b); }
            } catch (IOException e) {
                if (running) listener.onError(e.getMessage());
                return;
            }
        }
    }

    public synchronized void stop() {
        running = false;
        if (socket != null) socket.close();
    }
}
