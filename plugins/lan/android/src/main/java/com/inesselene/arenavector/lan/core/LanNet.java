package com.inesselene.arenavector.lan.core;

import java.net.Inet4Address;
import java.net.InetAddress;
import java.net.InterfaceAddress;
import java.net.NetworkInterface;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

/** Direcciones IPv4 locales y de difusión (Wi-Fi, punto de acceso, etc.). */
public final class LanNet {
    private LanNet() {}

    public static final class Addr {
        public final String iface, ip;
        public final InetAddress broadcast; // puede ser null
        Addr(String iface, String ip, InetAddress b) { this.iface = iface; this.ip = ip; this.broadcast = b; }
        int score() {
            String n = iface.toLowerCase();
            int s = 0;
            if (n.startsWith("wlan") || n.startsWith("wl") || n.startsWith("en") || n.startsWith("eth")) s += 4;
            if (n.startsWith("ap") || n.startsWith("swlan") || n.startsWith("softap")) s += 4;
            if (ip.startsWith("192.168.")) s += 3; else if (ip.startsWith("10.") || ip.startsWith("172.")) s += 2;
            if (n.startsWith("rmnet") || n.startsWith("ccmni") || n.startsWith("dummy") || n.startsWith("tun") || n.startsWith("docker")) s -= 6;
            return s;
        }
    }

    /** Todas las direcciones IPv4 no locales de interfaces activas, la mejor primero. */
    public static List<Addr> addresses() {
        List<Addr> out = new ArrayList<>();
        try {
            for (NetworkInterface ni : Collections.list(NetworkInterface.getNetworkInterfaces())) {
                if (!ni.isUp() || ni.isLoopback()) continue;
                for (InterfaceAddress ia : ni.getInterfaceAddresses()) {
                    InetAddress a = ia.getAddress();
                    if (!(a instanceof Inet4Address) || a.isLoopbackAddress() || a.isLinkLocalAddress()) continue;
                    out.add(new Addr(ni.getName(), a.getHostAddress(), ia.getBroadcast()));
                }
            }
        } catch (Exception e) { /* sin red */ }
        out.sort((x, y) -> y.score() - x.score());
        return out;
    }

    /** Destinos de la baliza: 255.255.255.255 y la difusión de cada interfaz. */
    public static List<InetAddress> broadcastTargets() {
        List<InetAddress> t = new ArrayList<>();
        try { t.add(InetAddress.getByName("255.255.255.255")); } catch (Exception e) { /* nada */ }
        for (Addr a : addresses()) if (a.broadcast != null && !t.contains(a.broadcast)) t.add(a.broadcast);
        return t;
    }
}
