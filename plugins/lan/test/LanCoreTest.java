import com.inesselene.arenavector.lan.core.*;

import java.io.OutputStream;
import java.net.InetAddress;
import java.net.Socket;
import java.util.*;
import java.util.concurrent.*;
import java.util.concurrent.atomic.AtomicInteger;

/** Prueba del núcleo LAN (sin JUnit): anfitrión + 2 clientes en 127.0.0.1 y baliza UDP en loopback. */
public class LanCoreTest {
    static int fails = 0, total = 0;
    static void check(String name, boolean ok, String extra) {
        total++;
        if (!ok) fails++;
        System.out.println((ok ? "OK   " : "FAIL ") + name + (extra.isEmpty() ? "" : " · " + extra));
    }
    static void check(String name, boolean ok) { check(name, ok, ""); }

    static class Q<T> {
        final BlockingQueue<T> q = new LinkedBlockingQueue<>();
        T next(long ms) throws InterruptedException { return q.poll(ms, TimeUnit.MILLISECONDS); }
    }

    static class HostL implements LanHostCore.Listener {
        final Q<String> joins = new Q<>(), leaves = new Q<>(), msgs = new Q<>();
        public void onPeerJoin(String id) { joins.q.add(id); }
        public void onPeerLeave(String id) { leaves.q.add(id); }
        public void onMessage(String from, String line) { msgs.q.add(from + "|" + line); }
        public void onError(String m) { System.out.println("host error: " + m); }
    }
    static class ClientL implements LanClientCore.Listener {
        final Q<String> msgs = new Q<>(), closed = new Q<>();
        public void onMessage(String line) { msgs.q.add(line); }
        public void onClosed(String r) { closed.q.add(r); }
    }

    public static void main(String[] a) throws Exception {
        final int PORT = 29961, UDP = 29962;
        HostL hl = new HostL();
        LanHostCore host = new LanHostCore(PORT, 7, hl);
        int bound = host.start();
        check("el anfitrión escucha en el puerto pedido", bound == PORT, "puerto " + bound);

        ClientL cl1 = new ClientL(), cl2 = new ClientL();
        LanClientCore c1 = new LanClientCore(cl1), c2 = new LanClientCore(cl2);
        c1.connect("127.0.0.1", PORT, 2000);
        String id1 = hl.joins.next(2000);
        c2.connect("127.0.0.1", PORT, 2000);
        String id2 = hl.joins.next(2000);
        check("peerJoin de 2 clientes con ids distintos", id1 != null && id2 != null && !id1.equals(id2), id1 + "," + id2);
        check("clientCount = 2", host.clientCount() == 2);

        // cliente -> anfitrión
        c1.send("{\"t\":\"hello\",\"name\":\"Ana\",\"ñ\":\"áé😀\"}");
        String m = hl.msgs.next(2000);
        check("mensaje cliente -> anfitrión (con UTF-8)", m != null && m.equals(id1 + "|{\"t\":\"hello\",\"name\":\"Ana\",\"ñ\":\"áé😀\"}"), m);

        // difusión del anfitrión
        host.send(null, "{\"t\":\"begin\"}");
        check("difusión llega a los 2 clientes", "{\"t\":\"begin\"}".equals(cl1.msgs.next(2000)) && "{\"t\":\"begin\"}".equals(cl2.msgs.next(2000)));
        // dirigido
        host.send(id2, "{\"t\":\"got\"}");
        check("mensaje dirigido solo llega a su destinatario", "{\"t\":\"got\"}".equals(cl2.msgs.next(2000)) && cl1.msgs.next(300) == null);
        host.sendMany(Arrays.asList(id1, "zzz"), "{\"t\":\"many\"}");
        check("sendMany ignora ids desconocidos", "{\"t\":\"many\"}".equals(cl1.msgs.next(2000)) && cl2.msgs.next(300) == null);

        // orden y volumen: 5000 mensajes seguidos
        for (int i = 0; i < 5000; i++) host.send(id1, "{\"i\":" + i + "}");
        boolean ordered = true;
        long t0 = System.nanoTime();
        for (int i = 0; i < 5000; i++) { String s = cl1.msgs.next(3000); if (s == null || !s.equals("{\"i\":" + i + "}")) { ordered = false; break; } }
        check("5000 mensajes llegan completos y en orden", ordered, ((System.nanoTime() - t0) / 1_000_000) + " ms");

        // mensaje grande
        StringBuilder big = new StringBuilder("{\"d\":\"");
        while (big.length() < 60_000) big.append("abcdefghij");
        big.append("\"}");
        String bigS = big.toString();
        c2.send(bigS);
        String got = hl.msgs.next(3000);
        check("mensaje de ~60 KB cliente -> anfitrión intacto", got != null && got.equals(id2 + "|" + bigS), bigS.length() + " bytes");
        host.send(id1, bigS);
        check("mensaje de ~60 KB anfitrión -> cliente intacto", bigS.equals(cl1.msgs.next(3000)));

        // demasiado grande: rechazado al enviar
        StringBuilder huge = new StringBuilder("{\"d\":\"");
        while (huge.length() < 70_000) huge.append("0123456789");
        huge.append("\"}");
        boolean rejected = false;
        try { c1.send(huge.toString()); } catch (IllegalArgumentException e) { rejected = true; }
        check("enviar > 64 KB se rechaza en el origen", rejected);
        rejected = false;
        try { host.send(null, "con\nsalto"); } catch (IllegalArgumentException e) { rejected = true; }
        check("un mensaje con salto de línea se rechaza", rejected);
        check("tras el rechazo la conexión sigue viva", c1.isConnected() && host.clientCount() == 2);

        // cliente malicioso: línea de 100 KB sin '\n' -> el anfitrión lo expulsa
        Socket evil = new Socket("127.0.0.1", PORT);
        String idE = hl.joins.next(2000);
        OutputStream eo = evil.getOutputStream();
        byte[] junk = new byte[100_000]; Arrays.fill(junk, (byte) 'x');
        try { eo.write(junk); eo.flush(); } catch (Exception e) { /* puede cerrarse antes */ }
        String lv = hl.leaves.next(3000);
        check("línea de 100 KB: el anfitrión expulsa al cliente", idE != null && idE.equals(lv), lv);
        evil.close();
        check("el resto de clientes no se ve afectado", host.clientCount() == 2);

        // salida de un cliente
        c1.disconnect();
        String left = hl.leaves.next(2000);
        check("peerLeave cuando un cliente se va", id1.equals(left), left);
        check("clientCount = 1", host.clientCount() == 1);
        check("disconnect() local no dispara onClosed y deja de estar conectado", cl1.closed.next(300) == null && !c1.isConnected());

        // sala llena: máx. 7 clientes
        HostL hl2 = new HostL();
        LanHostCore h2 = new LanHostCore(PORT + 10, 7, hl2); h2.start();
        List<LanClientCore> many = new ArrayList<>(); List<ClientL> manyL = new ArrayList<>();
        for (int i = 0; i < 7; i++) { ClientL l = new ClientL(); LanClientCore c = new LanClientCore(l); c.connect("127.0.0.1", PORT + 10, 2000); many.add(c); manyL.add(l); }
        for (int i = 0; i < 7; i++) hl2.joins.next(2000);
        ClientL lx = new ClientL(); LanClientCore cx = new LanClientCore(lx); cx.connect("127.0.0.1", PORT + 10, 2000);
        String fullMsg = lx.msgs.next(2000);
        check("el 8.º cliente recibe {\"t\":\"full\"} y se cierra", "{\"t\":\"full\"}".equals(fullMsg) && lx.closed.next(2000) != null, fullMsg);
        check("la sala llena no cuenta al rechazado", h2.clientCount() == 7 && hl2.joins.next(200) == null);

        // el anfitrión se detiene: clientes reciben cierre
        h2.stop();
        boolean allClosed = true;
        for (ClientL l : manyL) if (l.closed.next(2000) == null) allClosed = false;
        check("al parar el anfitrión todos los clientes reciben el cierre", allClosed);

        // baliza UDP en loopback
        Q<LanBeacon> rooms = new Q<>();
        LanDiscoveryCore disc = new LanDiscoveryCore(UDP, new LanDiscoveryCore.Listener() {
            public void onRoom(LanBeacon b) { rooms.q.add(b); }
            public void onError(String msg) { System.out.println("disc error: " + msg); }
        });
        disc.start();
        LanBeaconSender snd = new LanBeaconSender(UDP, 200, () -> Collections.singletonList(loop()), new LanBeacon("Sala de \"Inés\"", 2, 8, PORT, 1));
        snd.start();
        LanBeacon b = rooms.next(2000);
        check("baliza UDP recibida en loopback", b != null && "127.0.0.1".equals(b.ip) && b.players == 2 && b.max == 8 && b.port == PORT, b == null ? "nada" : b.name + " " + b.ip + " " + b.players + "/" + b.max + ":" + b.port);
        check("nombre con comillas y tildes intacto", b != null && "Sala de \"Inés\"".equals(b.name));
        snd.update(new LanBeacon("Sala", 5, 8, PORT, 1));
        LanBeacon b2; int tries = 0;
        do { b2 = rooms.next(1000); } while (b2 != null && b2.players != 5 && ++tries < 10);
        check("la baliza se actualiza (jugadores 5)", b2 != null && b2.players == 5);
        // baliza de otro juego o basura se ignora
        java.net.DatagramSocket ds = new java.net.DatagramSocket();
        byte[] g1 = "{\"game\":\"otro\",\"v\":1,\"name\":\"x\",\"players\":1,\"max\":2,\"port\":1}".getBytes("UTF-8");
        byte[] g2 = "basura {{{".getBytes("UTF-8");
        snd.stop(); rooms.q.clear(); Thread.sleep(300); rooms.q.clear();
        ds.send(new java.net.DatagramPacket(g1, g1.length, loop(), UDP));
        ds.send(new java.net.DatagramPacket(g2, g2.length, loop(), UDP));
        check("balizas de otros juegos y basura se ignoran", rooms.next(500) == null);
        ds.close();
        disc.stop();

        // utilidades de red
        List<LanNet.Addr> addrs = LanNet.addresses();
        System.out.println("   interfaces IPv4 detectadas: " + addrs.size() + (addrs.isEmpty() ? "" : " (mejor " + addrs.get(0).iface + " " + addrs.get(0).ip + ")"));
        check("broadcastTargets incluye 255.255.255.255", LanNet.broadcastTargets().get(0).getHostAddress().equals("255.255.255.255"));
        check("MiniJson: escape y análisis redondos", "a\"\\\n€".equals(MiniJson.parseFlat("{\"k\":" + MiniJson.quote("a\"\\\n€") + "}").get("k")));

        host.stop(); c2.disconnect();
        System.out.println("\nResumen LAN: " + (total - fails) + "/" + total + " OK");
        System.exit(fails == 0 ? 0 : 1);
    }

    static InetAddress loop() { try { return InetAddress.getByName("127.0.0.1"); } catch (Exception e) { throw new RuntimeException(e); } }
}
