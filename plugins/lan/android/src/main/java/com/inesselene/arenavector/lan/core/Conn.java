package com.inesselene.arenavector.lan.core;

import java.io.IOException;
import java.io.OutputStream;
import java.net.Socket;
import java.util.concurrent.BlockingQueue;
import java.util.concurrent.LinkedBlockingQueue;

/** Conexión TCP con cola de escritura propia: un cliente lento no bloquea a los demás. */
final class Conn {
    interface Sink { void onClosed(Conn c, String reason); }

    final Socket socket;
    private final BlockingQueue<byte[]> q = new LinkedBlockingQueue<>(LanLimits.WRITE_QUEUE);
    private final Sink sink;
    private volatile boolean closed = false;
    private static final byte[] POISON = new byte[0];

    Conn(Socket s, Sink sink, String name) throws IOException {
        this.socket = s;
        this.sink = sink;
        s.setTcpNoDelay(true);
        s.setKeepAlive(true);
        Thread w = new Thread(this::writeLoop, name + "-w");
        w.setDaemon(true);
        w.start();
    }

    boolean isClosed() { return closed; }

    /** Encola un mensaje ya codificado. Si la cola se desborda, la conexión se da por perdida. */
    void enqueue(byte[] data) {
        if (closed) return;
        if (!q.offer(data)) close("cola de envío llena");
    }

    private void writeLoop() {
        try {
            OutputStream out = socket.getOutputStream();
            while (true) {
                byte[] m = q.take();
                if (m == POISON) { out.flush(); break; }
                out.write(m);
                if (q.isEmpty()) out.flush();
            }
        } catch (IOException | InterruptedException e) {
            close("error de escritura");
            return;
        }
        close("cerrada");
    }

    /** Cierra tras enviar lo pendiente (p. ej. el aviso "sala llena"). */
    void closeAfterFlush() {
        if (!closed) q.offer(POISON);
    }

    void close(String reason) {
        if (closed) return;
        closed = true;
        try { socket.close(); } catch (IOException e) { /* nada */ }
        q.clear();
        q.offer(POISON);
        sink.onClosed(this, reason);
    }
}
