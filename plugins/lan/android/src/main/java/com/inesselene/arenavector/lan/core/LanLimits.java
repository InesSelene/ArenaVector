package com.inesselene.arenavector.lan.core;

/** Constantes del protocolo LAN de Arena Vector. */
public final class LanLimits {
    private LanLimits() {}
    public static final int TCP_PORT = 27961;
    public static final int UDP_PORT = 27962;
    public static final int MAX_LINE_BYTES = 64 * 1024;
    public static final int MAX_CLIENTS = 7;
    public static final int BEACON_INTERVAL_MS = 1000;
    public static final int WRITE_QUEUE = 16384;
}
