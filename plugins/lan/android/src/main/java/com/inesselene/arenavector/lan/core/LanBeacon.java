package com.inesselene.arenavector.lan.core;

import java.nio.charset.StandardCharsets;
import java.util.Map;

/** Formato de la baliza UDP: {"game":"arenavector","v":1,"name":..,"players":..,"max":..,"port":..} */
public final class LanBeacon {
    public static final String GAME = "arenavector";
    public final String name;
    public final int players, max, port, version;
    public String ip; // se rellena al recibir

    public LanBeacon(String name, int players, int max, int port, int version) {
        this.name = name; this.players = players; this.max = max; this.port = port; this.version = version;
    }

    public byte[] encode() {
        String s = "{\"game\":\"" + GAME + "\",\"v\":1,\"name\":" + MiniJson.quote(name == null ? "" : name)
            + ",\"players\":" + players + ",\"max\":" + max + ",\"port\":" + port + "}";
        return s.getBytes(StandardCharsets.UTF_8);
    }

    /** null si no es una baliza de Arena Vector. */
    public static LanBeacon decode(byte[] data, int len) {
        Map<String, Object> m = MiniJson.parseFlat(new String(data, 0, len, StandardCharsets.UTF_8));
        if (m == null || !GAME.equals(m.get("game"))) return null;
        try {
            String name = m.get("name") instanceof String ? (String) m.get("name") : "Partida";
            if (name.length() > 40) name = name.substring(0, 40);
            int players = ((Number) m.get("players")).intValue();
            int max = ((Number) m.get("max")).intValue();
            int port = m.get("port") instanceof Number ? ((Number) m.get("port")).intValue() : LanLimits.TCP_PORT;
            int v = m.get("v") instanceof Number ? ((Number) m.get("v")).intValue() : 1;
            if (port < 1 || port > 65535 || max < 1 || max > 16 || players < 0) return null;
            return new LanBeacon(name, players, max, port, v);
        } catch (RuntimeException e) { return null; }
    }
}
