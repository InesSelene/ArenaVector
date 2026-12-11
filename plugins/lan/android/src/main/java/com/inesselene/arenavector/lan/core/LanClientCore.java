package com.inesselene.arenavector.lan.core;

import java.io.IOException;
import java.net.InetSocketAddress;
import java.net.Socket;

/** Cliente TCP hacia el anfitrión. Núcleo Java puro. */
public final class LanClientCore {
    public interface Listener {
        void onMessage(String line);
        void onClosed(String reason);
    }

    private final Listener listener;
    private volatile Conn conn;
    private volatile boolean notified = false;

    public LanClientCore(Listener l) { this.listener = l; }

    /** Bloquea hasta conectar (llamar desde un hilo de fondo). */
    public synchronized void connect(String host, int port, int timeoutMs) throws IOException {
        if (conn != null && !conn.isClosed()) throw new IOException("ya conectado");
        Socket s = new Socket();
        try {
            s.setTcpNoDelay(true);
            s.connect(new InetSocketAddress(host, port), timeoutMs);
        } catch (IOException e) { try { s.close(); } catch (IOException x) { /* nada */ } throw e; }
        notified = false;
        final Conn c = new Conn(s, (cn, reason) -> {
            if (!notified) { notified = true; listener.onClosed(reason); }
        }, "lan-client");
        conn = c;
        Thread r = new Thread(() -> {
            try {
                LineIO.Reader rd = new LineIO.Reader(s.getInputStream());
                String line;
                while ((line = rd.next()) != null) listener.onMessage(line);
                c.close("el anfitrión cerró la conexión");
            } catch (IOException e) { c.close(e.getMessage()); }
        }, "lan-client-r");
        r.setDaemon(true);
        r.start();
    }

    public boolean isConnected() { Conn c = conn; return c != null && !c.isClosed(); }

    public void send(String line) {
        byte[] data = LineIO.encode(line);
        Conn c = conn;
        if (c == null || c.isClosed()) throw new IllegalStateException("sin conexión");
        c.enqueue(data);
    }

    public void disconnect() {
        Conn c = conn;
        if (c != null) { notified = true; c.close("desconectado"); }
    }
}
