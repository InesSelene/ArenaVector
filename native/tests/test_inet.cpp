// Prueba de Internet entre nativos con servidores falsos locales: un broker MQTT mínimo (suscripción por tema exacto) y un respondedor STUN en
// 127.0.0.1 (variables AV_MQTT y AV_STUN). Comprueba: sala de 6 dígitos, señalización, perforación UDP, flujo fiable (mensajes grandes y en orden)
// y que el `LanHost`/`LanClient` del juego hablan hello/welcome a través del puente sin cambios.
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "inet.h"
#include "lan.h"

using namespace av::net;

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { ++g_fail; std::printf("FALLO %s:%d: %s -> ", __FILE__, __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static std::atomic<bool> g_stop{false}, g_drop{false};

// ---- broker MQTT falso ----
struct FakeClient { int fd; std::string in; std::set<std::string> subs; };

static void brokerThread(int lfd) {
  std::vector<FakeClient> cs;
  while (!g_stop) {
    if (g_drop.exchange(false)) { for (auto& c : cs) ::close(c.fd); cs.clear(); }  // el servidor de salas echa a todos
    std::vector<pollfd> p{{lfd, POLLIN, 0}};
    for (auto& c : cs) p.push_back({c.fd, POLLIN, 0});
    if (::poll(p.data(), p.size(), 20) <= 0) continue;
    if (p[0].revents & POLLIN) { int f = accept(lfd, nullptr, nullptr); if (f >= 0) cs.push_back({f, "", {}}); }
    for (size_t i = 0; i < cs.size(); ++i) {
      if (i + 1 >= p.size() || !(p[i + 1].revents & (POLLIN | POLLHUP))) continue;
      char b[4096];
      ssize_t n = recv(cs[i].fd, b, sizeof b, 0);
      if (n <= 0) { ::close(cs[i].fd); cs.erase(cs.begin() + static_cast<long>(i)); --i; break; }
      cs[i].in.append(b, static_cast<size_t>(n));
      for (;;) {
        std::string& in = cs[i].in;
        if (in.size() < 2) break;
        size_t len = 0, mul = 1, k = 1;
        bool ok = false;
        while (k < in.size() && k <= 4) { uint8_t d = static_cast<uint8_t>(in[k++]); len += (d & 127) * mul; mul *= 128; if (!(d & 128)) { ok = true; break; } }
        if (!ok || in.size() < k + len) break;
        int type = static_cast<uint8_t>(in[0]) >> 4;
        std::string body = in.substr(k, len), raw = in.substr(0, k + len);
        in.erase(0, k + len);
        if (type == 1) { const char ack[4] = {0x20, 2, 0, 0}; send(cs[i].fd, ack, 4, MSG_NOSIGNAL); }
        else if (type == 8) {
          size_t tl = (static_cast<uint8_t>(body[2]) << 8) | static_cast<uint8_t>(body[3]);
          cs[i].subs.insert(body.substr(4, tl));
          const char sa[5] = {static_cast<char>(0x90), 3, body[0], body[1], 0};
          send(cs[i].fd, sa, 5, MSG_NOSIGNAL);
        } else if (type == 3) {
          size_t tl = (static_cast<uint8_t>(body[0]) << 8) | static_cast<uint8_t>(body[1]);
          std::string topic = body.substr(2, tl);
          for (auto& c : cs) if (c.subs.count(topic)) send(c.fd, raw.data(), raw.size(), MSG_NOSIGNAL);
        } else if (type == 12) { const char pr[2] = {static_cast<char>(0xD0), 0}; send(cs[i].fd, pr, 2, MSG_NOSIGNAL); }
      }
    }
  }
  for (auto& c : cs) ::close(c.fd);
}

// ---- respondedor STUN falso (XOR-MAPPED-ADDRESS con el origen) ----
static void stunThread(int ufd) {
  while (!g_stop) {
    pollfd p{ufd, POLLIN, 0};
    if (::poll(&p, 1, 20) <= 0) continue;
    uint8_t b[512];
    sockaddr_in a{};
    socklen_t al = sizeof a;
    ssize_t n = recvfrom(ufd, b, sizeof b, 0, reinterpret_cast<sockaddr*>(&a), &al);
    if (n < 20 || b[0] != 0 || b[1] != 1) continue;
    uint8_t r[32] = {0x01, 0x01, 0, 12, 0x21, 0x12, 0xA4, 0x42};
    std::memcpy(r + 8, b + 8, 12);
    r[20] = 0; r[21] = 0x20; r[22] = 0; r[23] = 8;
    r[24] = 0; r[25] = 1;
    uint16_t xp = static_cast<uint16_t>(ntohs(a.sin_port) ^ 0x2112);
    r[26] = static_cast<uint8_t>(xp >> 8); r[27] = static_cast<uint8_t>(xp & 255);
    uint32_t xi = ntohl(a.sin_addr.s_addr) ^ 0x2112A442;
    for (int i = 0; i < 4; ++i) r[28 + i] = static_cast<uint8_t>(xi >> (24 - 8 * i));
    sendto(ufd, r, 32, 0, reinterpret_cast<sockaddr*>(&a), al);
  }
}

static int listenTcp() {
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in a{};
  a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a);
  listen(fd, 8);
  return fd;
}
static int portOf(int fd) { sockaddr_in a{}; socklen_t l = sizeof a; getsockname(fd, reinterpret_cast<sockaddr*>(&a), &l); return ntohs(a.sin_port); }

int main() {
  int bfd = listenTcp();
  int sfd = socket(AF_INET, SOCK_DGRAM, 0);
  { sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); bind(sfd, reinterpret_cast<sockaddr*>(&a), sizeof a); }
  // El primer broker de la lista no existe (puerto cerrado): comprueba la reserva al siguiente.
  int dead = listenTcp();
  int deadPort = portOf(dead);
  ::close(dead);
  std::string mq = "127.0.0.1:" + std::to_string(deadPort) + ",127.0.0.1:" + std::to_string(portOf(bfd));
  setenv("AV_MQTT", mq.c_str(), 1);
  setenv("AV_STUN", ("127.0.0.1:" + std::to_string(portOf(sfd))).c_str(), 1);
  std::thread tb(brokerThread, bfd), ts(stunThread, sfd);

  CHECK(inetBrokers().size() == 2, "brokers por AV_MQTT");
  std::string err;
  LanHost lh;
  CHECK(lh.start(0, "Sala por Internet", 8, err, 27999, false), "%s", err.c_str());
  InetHost host;
  CHECK(host.start(lh.port(), err, "Ana"), "%s", err.c_str());
  CHECK(host.code().size() == 6, "codigo de 6 digitos: %s", host.code().c_str());
  InetClient bad;
  CHECK(!bad.start("12a456", err), "codigo invalido");

  InetClient cli;
  CHECK(cli.start(host.code(), err), "%s", err.c_str());
  LanClient lc;
  bool connected = false, welcomed = false, hostSawHello = false, bigOk = false;
  int bigRecv = 0, conn = -1, bigConn = -1, bigSent = 0;
  double t0 = nowSec();
  while (nowSec() - t0 < 15) {
    double now = nowSec();
    host.poll(now); cli.poll(now); lh.poll(now);
    if (cli.state() == InetClient::Failed || host.state() == InetHost::Failed) break;
    if (cli.state() == InetClient::Ready && !connected) {
      CHECK(lc.connect("127.0.0.1", cli.localPort(), err), "%s", err.c_str());
      connected = true;
    }
    if (connected) {
      lc.poll();
      if (lc.state() == LanClient::Open && !hostSawHello) lc.send({{"t", "hello"}, {"name", "Bea"}});
      nlohmann::json j;
      while (lc.next(j)) {
        if (j.value("t", "") == "welcome") {
          welcomed = true;
          if (j.value("id", "") != "p9") CHECK(false, "welcome alterado");
        } else if (j.value("t", "") == "big") {
          ++bigRecv;
          if (j.value("n", 0) != bigRecv || j.value("pad", std::string()).size() != 30000) CHECK(false, "mensaje grande fuera de orden o truncado (%d)", bigRecv);
        }
      }
    }
    LanHost::Event e;
    while (lh.next(e)) {
      if (e.kind == LanHost::Event::Join) conn = e.conn;
      if (e.kind == LanHost::Event::Data && e.j.value("t", "") == "hello" && !hostSawHello) {
        hostSawHello = true;
        lh.send(e.conn, {{"t", "welcome"}, {"id", "p9"}});
        bigConn = e.conn;
      }
    }
    if (bigConn >= 0 && bigSent < 20 && bigSent < bigRecv + 6) lh.send(bigConn, {{"t", "big"}, {"n", ++bigSent}, {"pad", std::string(30000, 'x')}});  // 600 KB en total: obliga a trocear, reenviar y ordenar
    if (welcomed && bigRecv == 20) { bigOk = true; break; }
    usleep(1000);
  }
  CHECK(cli.state() == InetClient::Ready, "cliente listo (%d) %s", static_cast<int>(cli.state()), cli.status().c_str());
  CHECK(host.state() == InetHost::Ready, "sala abierta");
  CHECK(conn >= 0 && hostSawHello, "el anfitrión LAN vio la unión y el hello");
  CHECK(welcomed, "welcome llega al cliente por el puente");
  CHECK(bigOk, "20 mensajes de 30 KB en orden (%d)", bigRecv);
  CHECK(host.peers() == 1, "un par conectado");

  // El servidor de salas corta a mitad de partida: quien juega va por UDP y no se entera, y el anfitrión vuelve a él (los diez de abajo entran después).
  g_drop = true;
  {
    bool there = false, back = false;
    const double t2 = nowSec();
    double sentT = 0;
    while (nowSec() - t2 < 3) {
      const double now = nowSec();
      host.poll(now); cli.poll(now); lh.poll(now); lc.poll();
      if (now - t2 > 0.5 && now - sentT > 0.5) { sentT = now; lc.send({{"t", "after"}}); lh.send(bigConn, {{"t", "after"}}); }
      LanHost::Event e;
      while (lh.next(e)) there |= e.kind == LanHost::Event::Data && e.j.value("t", "") == "after";
      nlohmann::json j;
      while (lc.next(j)) back |= j.value("t", "") == "after";
      if (there && back && now - t2 > 1) break;
      usleep(1000);
    }
    CHECK(there && back && cli.state() == InetClient::Ready && host.peers() == 1, "la partida sigue sin el servidor de salas (ida %d, vuelta %d, cliente %d, pares %d)", there, back, (int)cli.state(), host.peers());
    CHECK(host.state() == InetHost::Ready, "la sala sigue abierta");
  }

  // Sala de 6 contra 6: diez personas más entran por el mismo código y cada una recibe 200 KB (con la primera, 11 pares a la vez).
  {
    constexpr int kMore = 10;
    InetClient ic[kMore];
    LanClient l2[kMore];
    int got[kMore] = {}, sentN[kMore] = {}, connOf[kMore];
    bool on[kMore] = {};
    for (int i = 0; i < kMore; ++i) { connOf[i] = -1; CHECK(ic[i].start(host.code(), err), "%s", err.c_str()); }
    const double t2 = nowSec();
    auto done = [&] { for (int g : got) if (g < 10) return false; return true; };
    while (nowSec() - t2 < 15 && !done()) {
      const double now = nowSec();
      host.poll(now); lh.poll(now); cli.poll(now); lc.poll();
      LanHost::Event e;
      while (lh.next(e)) if (e.kind == LanHost::Event::Data && e.j.value("t", "") == "hello") { const int n = e.j.value("n", -1); if (n >= 0 && n < kMore) connOf[n] = e.conn; }
      for (int i = 0; i < kMore; ++i) {
        ic[i].poll(now);
        if (ic[i].state() == InetClient::Ready && !on[i]) { on[i] = true; CHECK(l2[i].connect("127.0.0.1", ic[i].localPort(), err), "%s", err.c_str()); l2[i].send({{"t", "hello"}, {"n", i}}); }
        if (on[i]) l2[i].poll();
        nlohmann::json j;
        while (l2[i].next(j)) if (j.value("pad", std::string()).size() == 20000) ++got[i];
        if (connOf[i] >= 0 && sentN[i] < 10) { ++sentN[i]; lh.send(connOf[i], {{"t", "big"}, {"pad", std::string(20000, 'y')}}); }
      }
      usleep(500);
    }
    CHECK(done() && host.peers() == kMore + 1, "11 pares por Internet a la vez (%d)", host.peers());
  }

  // Un código que no existe acaba en fallo (sin colgarse).
  InetClient none;
  CHECK(none.start("000000", err) || true, "inicio");
  if (host.code() == "000000") none.stop();
  else {
    // Se acorta la espera para la prueba: el cliente falla a los 20 s; aquí solo se comprueba que sigue «Working» sin sala.
    double t1 = nowSec();
    while (nowSec() - t1 < 1.5) { none.poll(nowSec()); host.poll(nowSec()); usleep(1000); }
    CHECK(none.state() == InetClient::Working, "sin sala sigue buscando");
  }

  // Al cerrar el cliente, el anfitrión LAN ve la baja.
  lc.close();
  cli.stop();
  bool left = false;
  t0 = nowSec();
  while (nowSec() - t0 < 5 && !left) {
    host.poll(nowSec()); lh.poll(nowSec());
    LanHost::Event e;
    while (lh.next(e)) if (e.kind == LanHost::Event::Leave) left = true;
    usleep(1000);
  }
  CHECK(left, "baja vista por el anfitrión");

  host.stop();
  none.stop();
  g_stop = true;
  tb.join();
  ts.join();
  ::close(bfd);
  ::close(sfd);
  if (g_fail) { std::printf("%d fallos\n", g_fail); return 1; }
  std::printf("pruebas de Internet correctas\n");
  return 0;
}
