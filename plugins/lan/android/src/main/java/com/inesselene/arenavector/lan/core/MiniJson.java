package com.inesselene.arenavector.lan.core;

import java.util.HashMap;
import java.util.Map;

/** JSON mínimo (objeto plano) para las balizas UDP: sin dependencias de Android. */
public final class MiniJson {
    private MiniJson() {}

    public static String quote(String s) {
        StringBuilder b = new StringBuilder(s.length() + 2).append('"');
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            switch (c) {
                case '"': b.append("\\\""); break;
                case '\\': b.append("\\\\"); break;
                case '\n': b.append("\\n"); break;
                case '\r': b.append("\\r"); break;
                case '\t': b.append("\\t"); break;
                default:
                    if (c < 0x20) b.append(String.format("\\u%04x", (int) c)); else b.append(c);
            }
        }
        return b.append('"').toString();
    }

    /** Analiza un objeto JSON plano. Valores: String, Double, Boolean o null. Devuelve null si no es válido. */
    public static Map<String, Object> parseFlat(String s) {
        try {
            int[] p = {0};
            skip(s, p);
            if (s.charAt(p[0]++) != '{') return null;
            Map<String, Object> m = new HashMap<>();
            skip(s, p);
            if (s.charAt(p[0]) == '}') return m;
            while (true) {
                skip(s, p);
                String k = str(s, p);
                skip(s, p);
                if (s.charAt(p[0]++) != ':') return null;
                skip(s, p);
                m.put(k, value(s, p));
                skip(s, p);
                char c = s.charAt(p[0]++);
                if (c == '}') return m;
                if (c != ',') return null;
            }
        } catch (RuntimeException e) {
            return null;
        }
    }

    private static void skip(String s, int[] p) { while (p[0] < s.length() && Character.isWhitespace(s.charAt(p[0]))) p[0]++; }

    private static Object value(String s, int[] p) {
        char c = s.charAt(p[0]);
        if (c == '"') return str(s, p);
        if (s.startsWith("true", p[0])) { p[0] += 4; return Boolean.TRUE; }
        if (s.startsWith("false", p[0])) { p[0] += 5; return Boolean.FALSE; }
        if (s.startsWith("null", p[0])) { p[0] += 4; return null; }
        int st = p[0];
        while (p[0] < s.length() && "+-.eE0123456789".indexOf(s.charAt(p[0])) >= 0) p[0]++;
        if (st == p[0]) throw new IllegalArgumentException("valor no soportado");
        return Double.valueOf(s.substring(st, p[0]));
    }

    private static String str(String s, int[] p) {
        if (s.charAt(p[0]++) != '"') throw new IllegalArgumentException("se esperaba cadena");
        StringBuilder b = new StringBuilder();
        while (true) {
            char c = s.charAt(p[0]++);
            if (c == '"') return b.toString();
            if (c == '\\') {
                char e = s.charAt(p[0]++);
                switch (e) {
                    case 'n': b.append('\n'); break;
                    case 'r': b.append('\r'); break;
                    case 't': b.append('\t'); break;
                    case 'b': b.append('\b'); break;
                    case 'f': b.append('\f'); break;
                    case 'u': b.append((char) Integer.parseInt(s.substring(p[0], p[0] + 4), 16)); p[0] += 4; break;
                    default: b.append(e);
                }
            } else b.append(c);
        }
    }
}
