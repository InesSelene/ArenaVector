package com.inesselene.arenavector.lan.core;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;

/** Lectura de mensajes delimitados por '\n' con límite de tamaño. */
final class LineIO {
    private LineIO() {}

    static final class TooLongException extends IOException {
        TooLongException() { super("mensaje de más de " + LanLimits.MAX_LINE_BYTES + " bytes"); }
    }

    /** Lee la siguiente línea no vacía; null si el flujo se cierra. */
    static final class Reader {
        private final InputStream in;
        private final byte[] buf = new byte[8192];
        private int pos = 0, len = 0;
        private final ByteArrayOutputStream cur = new ByteArrayOutputStream(512);

        Reader(InputStream in) { this.in = in; }

        String next() throws IOException {
            while (true) {
                if (pos >= len) {
                    len = in.read(buf);
                    pos = 0;
                    if (len < 0) return null;
                }
                while (pos < len) {
                    byte b = buf[pos++];
                    if (b == '\n') {
                        if (cur.size() == 0) continue;
                        String s = new String(cur.toByteArray(), StandardCharsets.UTF_8);
                        cur.reset();
                        return s;
                    }
                    if (b == '\r') continue;
                    cur.write(b);
                    if (cur.size() > LanLimits.MAX_LINE_BYTES) throw new TooLongException();
                }
            }
        }
    }

    /** Valida y codifica un mensaje saliente (con el '\n' final). */
    static byte[] encode(String line) {
        if (line == null || line.isEmpty()) throw new IllegalArgumentException("mensaje vacío");
        if (line.indexOf('\n') >= 0 || line.indexOf('\r') >= 0) throw new IllegalArgumentException("el mensaje no puede contener saltos de línea");
        byte[] raw = line.getBytes(StandardCharsets.UTF_8);
        if (raw.length > LanLimits.MAX_LINE_BYTES) throw new IllegalArgumentException("mensaje demasiado grande (" + raw.length + " bytes, máx. " + LanLimits.MAX_LINE_BYTES + ")");
        byte[] out = new byte[raw.length + 1];
        System.arraycopy(raw, 0, out, 0, raw.length);
        out[raw.length] = '\n';
        return out;
    }
}
