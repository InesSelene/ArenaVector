package com.inesselene.arenavector.lan.core;

import java.io.IOException;
import java.net.InetSocketAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * Servidor TCP del anfitrión: mensajes JSON delimitados por '\n' (máx. 64 KB), TCP_NODELAY,
 * hasta 7 clientes. Núcleo Java puro (sin Android). Los mensajes son texto opaco.
 */
public final class LanHostCore {
    public interface Listener {
        void onPeerJoin(String id);
        void onPeerLeave(String id);
        void onMessage(String from, String line);
        void onError(String message);
    }

    private final int requestedPort;
    private final int maxClients;
    private final Listener listener;
    private final Map<String, Conn> clients = new LinkedHashMap<>();
    private final Map<Conn, String> ids = new java.util.IdentityHashMap<>();
    private ServerSocket server;
    private int nextId = 1;
    private volatile boolean running = false;
    /** Mensaje (sin '\n') que se envía a quien llega con la sala llena. */
    private volatile String fullMessage = "{\"t\":\"full\"}";

    public LanHostCore(int port, int maxClients, Listener l) {
        this.requestedPort = port;
        this.maxClients = Math.max(1, Math.min(LanLimits.MAX_CLIENTS, maxClients));
        this.listener = l;
    }

    public void setFullMessage(String m) { fullMessage = m; }

    public synchronized int start() throws IOException {
        if (running) return server.getLocalPort();
        ServerSocket s = new ServerSocket();
        s.setReuseAddress(true);
        s.bind(new InetSocketAddress(requestedPort));
        server = s;
        running = true;
        Thread t = new Thread(this::acceptLoop, "lan-host-accept");
        t.setDaemon(true);
        t.start();
        return s.getLocalPort();
    }

    public int getPort() { return server == null ? -1 : server.getLocalPort(); }
    public int getMaxClients() { return maxClients; }
    public synchronized int clientCount() { return clients.size(); }
    public synchronized List<String> peerIds() { return new ArrayList<>(clients.keySet()); }

    private void acceptLoop() {
        while (running) {
            Socket sock;
            try { sock = server.accept(); }
            catch (IOException e) { if (running) listener.onError("accept: " + e.getMessage()); return; }
            try { admit(sock); }
            catch (IOException e) { try { sock.close(); } catch (IOException x) { /* nada */ } }
        }
    }

    private void admit(Socket sock) throws IOException {
        String id;
        Conn c;
        boolean full;
        synchronized (this) {
            full = clients.size() >= maxClients;
            id = full ? null : "c" + (nextId++);
            c = new Conn(sock, this::dropped, full ? "lan-full" : "lan-" + id);
            if (!full) { clients.put(id, c); ids.put(c, id); }
        }
        if (full) {
            try { c.enqueue(LineIO.encode(fullMessage)); } catch (RuntimeException e) { /* nada */ }
            c.closeAfterFlush();
            return;
        }
        listener.onPeerJoin(id);
        final String pid = id;
        final Conn cc = c;
        Thread r = new Thread(() -> readLoop(pid, cc, sock), "lan-host-r-" + id);
        r.setDaemon(true);
        r.start();
    }

    private void readLoop(String id, Conn c, Socket sock) {
        try {
            LineIO.Reader rd = new LineIO.Reader(sock.getInputStream());
            String line;
            while ((line = rd.next()) != null) listener.onMessage(id, line);
            c.close("el cliente cerró");
        } catch (IOException e) {
            c.close(e.getMessage());
        }
    }

    private void dropped(Conn c, String reason) {
        String id;
        synchronized (this) {
            id = ids.remove(c);
            if (id != null) clients.remove(id);
        }
        if (id != null && running) listener.onPeerLeave(id);
    }

    /** to == null: a todos. Lanza IllegalArgumentException si el mensaje no es válido (vacío, con '\n' o &gt; 64 KB). */
    public void send(String to, String line) {
        byte[] data = LineIO.encode(line);
        List<Conn> targets = new ArrayList<>();
        synchronized (this) {
            if (to == null) targets.addAll(clients.values());
            else { Conn c = clients.get(to); if (c != null) targets.add(c); }
        }
        for (Conn c : targets) c.enqueue(data);
    }

    /** Envía a una lista de ids (los desconocidos se ignoran). */
    public void sendMany(List<String> to, String line) {
        byte[] data = LineIO.encode(line);
        List<Conn> targets = new ArrayList<>();
        synchronized (this) { for (String id : to) { Conn c = clients.get(id); if (c != null) targets.add(c); } }
        for (Conn c : targets) c.enqueue(data);
    }

    /** Expulsa a un cliente (tras enviar lo pendiente). */
    public void kick(String id) {
        Conn c;
        synchronized (this) { c = clients.get(id); }
        if (c != null) c.closeAfterFlush();
    }

    public void stop() {
        List<Conn> all;
        synchronized (this) {
            running = false;
            all = new ArrayList<>(clients.values());
            try { if (server != null) server.close(); } catch (IOException e) { /* nada */ }
        }
        for (Conn c : all) c.close("anfitrión detenido");
    }
}
