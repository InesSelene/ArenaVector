// Calidad de la partida en red con conexiones malas. Partes (argumento 1):
//   suave   reloj e interpolación (interp.h) con estados que llegan a tirones
//   perdida flujo fiable sobre UDP con pérdida, retraso y desorden
//   juego   anfitrión y cliente a través de un proxy TCP con retraso variable: movimiento, ping, reaparición, corte
//   reglas  cuenta atrás, protección al reaparecer, asistencias
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "assets.h"
#include "game.h"
#include "inet.h"
#include "interp.h"
#include "lan.h"

using namespace av;

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { ++g_fail; std::printf("FALLO %s:%d: %s -> ", __FILE__, __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
static const float kDt = 1.0f / 60.0f;

static uint32_t g_rng = 12345;
static double rnd() { g_rng = g_rng * 1664525u + 1013904223u; return (double)(g_rng >> 8) / 16777216.0; }

static sockaddr_in loop(int port) { sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = htons((uint16_t)port); return a; }
static int portOf(int fd) { sockaddr_in a{}; socklen_t l = sizeof a; getsockname(fd, reinterpret_cast<sockaddr*>(&a), &l); return ntohs(a.sin_port); }
static void nonblock(int fd) { fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK); }

static void smooth() {
  // un corredor a 6 m/s mandado a 20 Hz; llega con 40-160 ms de retraso y en orden (TCP): ráfagas
  NetClock clk; SnapBuf buf;
  struct Pkt { double at; SnapBuf::Snap s; };
  std::deque<Pkt> q;
  double last = 0, sentT = 0, worstStep = 0, lag = 0;
  int n = 0, still = 0;
  Vec3 prev{0, 0, 0};
  for (int f = 0; f < 60 * 20; ++f) {
    const double now = f / 60.0;
    while (sentT <= now) {
      last = std::max(last, sentT + 0.04 + 0.12 * rnd());
      SnapBuf::Snap s; s.t = sentT + 1000.0; s.p = {(float)(6.0 * sentT), 0, 0};   // el reloj del emisor va 1000 s por delante
      q.push_back({last, s}); sentT += 0.05;
    }
    while (!q.empty() && q.front().at <= now) { clk.push(q.front().s.t, now); buf.push(q.front().s); q.pop_front(); }
    clk.step(now, kDt);
    SnapBuf::Snap o;
    if (!buf.sample(clk.play(), o)) continue;
    if (now > 3) {
      const double st = o.p.x - prev.x;
      worstStep = std::max(worstStep, st); still += st < 0.03; lag += 6.0 * now - o.p.x; ++n;
    }
    prev = o.p;
  }
  std::printf("suave: paso máximo %.3f m (ideal 0.100), %d de %d fotogramas parado, retraso medio %.0f ms\n", worstStep, still, n, lag / n / 6.0 * 1000);
  CHECK(worstStep < 0.14 && still == 0, "sin saltos ni parones");
  CHECK(lag / n / 6.0 < 0.3, "retraso acotado");
  SnapBuf t;
  t.push({0.0, {0, 0, 0}, 3.1f, 0, false}); t.push({0.05, {50, 0, 0}, -3.1f, 0, false}); t.push({0.10, {50.3f, 0, 0}, -3.0f, 0, false});
  SnapBuf::Snap o;
  CHECK(t.sample(0.025, o) && o.p.x == 50.0f, "un teletransporte no se desliza (%.1f)", o.p.x);
  CHECK(t.sample(5.0, o) && o.p.x < 51.2f, "sin noticias se detiene (%.1f)", o.p.x);
  t.push({0.07, {9, 9, 9}, 0, 0, false});
  CHECK(t.size() == 3, "un estado atrasado se ignora");
}

/// Relé UDP entre dos extremos: cada datagrama se pierde con probabilidad `loss` o sale tras `base`±`jit` s (se desordenan).
struct UdpRelay {
  int fd[2]; int peer[2]; double loss, base, jit;
  struct D { double at; int to; std::string s; };
  std::vector<D> q;
  int seen = 0, lost = 0;
  UdpRelay(int pa, int pb, double l, double b, double j) : peer{pa, pb}, loss(l), base(b), jit(j) {
    for (int& f : fd) { f = socket(AF_INET, SOCK_DGRAM, 0); sockaddr_in a = loop(0); bind(f, reinterpret_cast<sockaddr*>(&a), sizeof a); nonblock(f); }
  }
  ~UdpRelay() { for (int f : fd) ::close(f); }
  void poll(double now) {
    char b[4096];
    for (int i = 0; i < 2; ++i)
      for (ssize_t n; (n = recv(fd[i], b, sizeof b, 0)) > 0;) {
        ++seen;
        if (rnd() < loss) { ++lost; continue; }
        q.push_back({now + base + (rnd() * 2 - 1) * jit, 1 - i, std::string(b, (size_t)n)});
      }
    for (size_t i = 0; i < q.size();) {
      if (q[i].at > now) { ++i; continue; }
      sockaddr_in a = loop(peer[q[i].to]);
      sendto(fd[q[i].to], q[i].s.data(), q[i].s.size(), 0, reinterpret_cast<sockaddr*>(&a), sizeof a);
      q[i] = q.back(); q.pop_back();
    }
  }
};

static void loss() {
  int u[2];
  for (int& f : u) { f = socket(AF_INET, SOCK_DGRAM, 0); sockaddr_in a = loop(0); bind(f, reinterpret_cast<sockaddr*>(&a), sizeof a); nonblock(f); }
  UdpRelay rl(portOf(u[0]), portOf(u[1]), 0.10, 0.06, 0.02);
  net::Rudp r[2];
  double now = 100.0;   // reloj simulado: el resultado no depende de la carga del equipo
  r[0].open(u[0], "127.0.0.1", portOf(rl.fd[0]), now);
  r[1].open(u[1], "127.0.0.1", portOf(rl.fd[1]), now);
  auto feed = [&](int i) {
    uint8_t b[4096]; sockaddr_in a{}; socklen_t al = sizeof a;
    for (ssize_t n; (n = recvfrom(u[i], b, sizeof b, 0, reinterpret_cast<sockaddr*>(&a), &al)) > 0; al = sizeof a) r[i].feed(b, (size_t)n, ntohl(a.sin_addr.s_addr), ntohs(a.sin_port), now);
  };
  std::vector<double> sent, lat;
  std::string in;
  double nextTx = 0;
  bool ordered = true;
  for (int f = 0; f < 5 * 60 * 40; ++f, now += 1.0 / 300.0) {
    rl.poll(now); feed(0); feed(1); r[0].poll(now); r[1].poll(now);
    if (r[0].connected() && r[1].connected() && now >= nextTx && sent.size() < 600) {  // 20 estados por segundo de ~400 bytes
      nextTx = now + 0.05;
      std::string m = std::to_string(sent.size()); m.resize(400, ' '); m += '\n';
      r[0].write(m); sent.push_back(now);
    }
    in += r[1].take();
    for (size_t e; (e = in.find('\n')) != std::string::npos; in.erase(0, e + 1)) {
      const size_t id = (size_t)std::atoi(in.c_str());
      ordered &= id == lat.size() && id < sent.size();
      if (id < sent.size()) lat.push_back(now - sent[id]);
    }
  }
  CHECK(sent.size() == 600 && lat.size() == 600 && ordered, "llega todo y en orden (%zu de %zu)", lat.size(), sent.size());
  if (lat.empty()) return;
  std::sort(lat.begin(), lat.end());
  const double p50 = lat[lat.size() / 2], p95 = lat[lat.size() * 95 / 100], mx = lat.back();
  std::printf("perdida: %d de %d datagramas perdidos; retraso %.0f ms (mediana), %.0f ms (95 %%), %.0f ms (máximo)\n", rl.lost, rl.seen, p50 * 1000, p95 * 1000, mx * 1000);
  CHECK(p95 < 0.40 && mx < 1.2, "una pérdida no congela la partida");
}

/// Proxy TCP de una conexión con retraso variable en cada sentido (mantiene el orden, como una Wi-Fi con interferencias).
struct TcpProxy {
  int lfd, c = -1, h = -1, hostPort; double base, jit;
  bool cut = false;
  struct D { double at; std::string s; };
  std::deque<D> q[2];
  TcpProxy(int hp, double b, double j) : hostPort(hp), base(b), jit(j) {
    lfd = socket(AF_INET, SOCK_STREAM, 0); sockaddr_in a = loop(0); bind(lfd, reinterpret_cast<sockaddr*>(&a), sizeof a); listen(lfd, 2); nonblock(lfd);
  }
  ~TcpProxy() { for (int f : {lfd, c, h}) if (f >= 0) ::close(f); }
  int port() const { return portOf(lfd); }
  void poll(double now) {
    if (c < 0) {
      if ((c = accept(lfd, nullptr, nullptr)) < 0) return;
      h = socket(AF_INET, SOCK_STREAM, 0); sockaddr_in a = loop(hostPort);
      if (connect(h, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) std::printf("proxy: sin anfitrión\n");
      const int one = 1;
      for (int f : {c, h}) { nonblock(f); setsockopt(f, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one); }
    }
    const int from[2] = {c, h}, to[2] = {h, c};
    char b[16384];
    for (int i = 0; i < 2; ++i) {
      for (ssize_t n; (n = recv(from[i], b, sizeof b, 0)) > 0;) {
        if (cut) continue;
        const double at = now + base + (rnd() * 2 - 1) * jit;
        q[i].push_back({q[i].empty() ? at : std::max(at, q[i].back().at), std::string(b, (size_t)n)});
      }
      while (!q[i].empty() && q[i].front().at <= now) { (void)!send(to[i], q[i].front().s.data(), q[i].front().s.size(), MSG_NOSIGNAL); q[i].pop_front(); }
    }
  }
};

static void game() {
  std::string err;
  Game host, cli;
  host.setPlayerName("Ana"); cli.setPlayerName("Bea");
  CHECK(host.loadData("kepler", err) && cli.loadData("kepler", err), "%s", err.c_str());
  CHECK(host.netHost(11, err, 0, 47000 + (int)(getpid() % 2000), true), "%s", err.c_str());
  TcpProxy px(host.netPort(), 0.08, 0.06);
  CHECK(cli.netJoin("127.0.0.1", px.port(), err), "%s", err.c_str());
  double t = net::nowSec();
  auto pump = [&](const std::function<bool()>& done, double maxSec) {  // tiempo real: el ping y los cortes se miden con el reloj
    InputState in;
    const double end = net::nowSec() + maxSec;
    while (net::nowSec() < end) {
      if (done()) return true;
      px.poll(net::nowSec());
      if (net::nowSec() - t < kDt) { usleep(1000); continue; }
      t += kDt;
      if (net::nowSec() - t > 0.2) t = net::nowSec();
      host.vitalsMut().reset();   // Ana no muere: la partida sigue
      host.update(kDt, in); cli.update(kDt, in);
    }
    return done();
  };
  CHECK(pump([&] { return host.netPlayers() == 2; }, 5), "Bea entra a través del proxy");
  CHECK(host.netBegin(), "netBegin");
  CHECK(host.countdown() > 2.5f, "cuenta atrás en el anfitrión (%.1f)", host.countdown());
  CHECK(pump([&] { return cli.screen() == Game::Screen::Playing && cli.countdown() > 0; }, 3), "cuenta atrás en el cliente (%.1f)", cli.countdown());
  CHECK(pump([&] { return host.countdown() <= 0 && cli.countdown() <= 0; }, 6), "empieza la ronda en los dos");
  pump([] { return false; }, 1.5);
  // movimiento de los bots en el cliente: comparación fotograma a fotograma
  struct S { Vec3 p; int n = -1; };
  std::vector<S> prev(12);
  int frames = 0, frozen = 0, jumps = 0;
  double last = t;
  pump([&] {
    if (t == last) return false;
    last = t;
    for (size_t i = 0; i < cli.bots().size() && i < 12; ++i) {
      const Bot& b = cli.bots()[i];
      const Vec3 p = b.ps.pos;
      if (!b.gone && !b.vit.dead && prev[i].n == b.vit.deaths) {
        const float st = std::hypot(p.x - prev[i].p.x, p.z - prev[i].p.z), tgt = std::hypot(b.tp.x - p.x, b.tp.z - p.z);
        ++frames; jumps += st > 0.45f; frozen += st < 0.002f && tgt > 0.6f;
      }
      prev[i] = {p, b.vit.dead ? -1 : b.vit.deaths};
    }
    return false;
  }, 8);
  std::printf("juego (80±60 ms): ping %d ms, %d saltos y %d parones en %d muestras\n", cli.netPing(), jumps, frozen, frames);
  CHECK(frames > 1500 && jumps * 200 < frames && frozen * 50 < frames, "los demás se mueven con fluidez");
  CHECK(cli.netPing() > 100 && cli.netPing() < 350, "ping medido (%d)", cli.netPing());
  // reaparición de Bea en el anfitrión: sin volver al sitio de la muerte por estados viejos
  int bea = -1;
  for (int a = 1; a < host.actorCount(); ++a) if (host.bots()[(size_t)a - 1].remote) bea = a;
  CHECK(bea > 0, "Bea en el anfitrión");
  if (bea > 0) {
    int foe = -1;
    for (int a = 1; a < host.actorCount(); ++a) if (!host.friends(a, bea)) foe = a;
    pump([&] { return host.actorAlive(bea) && !host.spawnShielded(bea); }, 6);
    const Vec3 deathAt = host.actorPos(bea);
    host.damageActor(bea, 9999, foe, false, host.actorPos(foe), "rifle");
    CHECK(!host.actorAlive(bea), "Bea cae");
    CHECK(pump([&] { return host.actorAlive(bea); }, 8), "Bea reaparece");
    const Vec3 at = host.actorPos(bea);
    CHECK(host.spawnShielded(bea), "aparece protegida");
    host.damageActor(bea, 9999, foe, false, host.actorPos(foe), "rifle");
    CHECK(host.actorAlive(bea), "la protección para el daño");
    float back = 0;
    pump([&] { if (host.actorAlive(bea)) back = std::max(back, length(host.actorPos(bea) - at)); return false; }, 0.6);
    CHECK(length(at - deathAt) < 6.0f || back < 3.0f, "no vuelve atrás tras reaparecer (%.1f m)", back);
  }
  // corte: aviso y salida
  px.cut = true;
  CHECK(pump([&] { return cli.netSilence() > 1.5; }, 4), "avisa de la conexión inestable");
  const double c0 = net::nowSec();
  CHECK(pump([&] { return !cli.netActive(); }, 14), "el cliente sale solo si el anfitrión desaparece");
  CHECK(pump([&] { return host.netPlayers() == 1; }, 14), "el anfitrión libera el puesto (%d)", host.netPlayers());
  std::printf("juego: corte detectado en %.1f s\n", net::nowSec() - c0);
}

static void rules() {
  std::string err;
  Game g;
  CHECK(g.loadData("kepler", err), "%s", err.c_str());
  CHECK(g.startMatch(), "startMatch");
  int mate = -1, foe = -1, foe2 = -1;
  auto pick = [&] { mate = foe = foe2 = -1; for (int a = 1; a < g.actorCount(); ++a) { if (g.friends(0, a)) mate = a; else { foe2 = foe; foe = a; } } };
  pick();
  InputState in;
  const Vec3 b0 = g.actorPos(foe);
  g.damageActor(foe, 9999, 0, false, g.player().pos, "rifle");
  CHECK(g.actorAlive(foe), "sin daño en la cuenta atrás");
  in.moveY = 1;
  const Vec3 p0 = g.player().pos;
  for (int i = 0; i < 60 * 2; ++i) g.update(kDt, in);
  CHECK(g.countdown() > 0.5f && std::hypot(g.player().pos.x - p0.x, g.player().pos.z - p0.z) < 0.05f && std::hypot(g.actorPos(foe).x - b0.x, g.actorPos(foe).z - b0.z) < 0.05f, "nadie se mueve en la cuenta atrás");
  for (int i = 0; i < 75; ++i) g.update(kDt, in);
  CHECK(g.countdown() == 0 && std::hypot(g.player().pos.x - p0.x, g.player().pos.z - p0.z) > 0.2f, "después se juega (%.2f)", g.countdown());
  // asistencia: el jugador hiere y el compañero remata
  g.vitalsOf(foe).reset();
  const int as0 = g.vitalsOf(0).assists;
  g.damageActor(foe, 60, 0, false, g.player().pos, "rifle");
  g.damageActor(foe, 9999, mate, false, g.actorPos(mate), "rifle");
  CHECK(!g.actorAlive(foe) && g.vitalsOf(0).assists == as0 + 1, "asistencia (%d)", g.vitalsOf(0).assists);
  g.vitalsOf(foe2).reset();
  g.damageActor(foe2, 10, 0, false, g.player().pos, "rifle");
  g.damageActor(foe2, 9999, mate, false, g.actorPos(mate), "rifle");
  CHECK(g.vitalsOf(0).assists == as0 + 1, "un rasguño no cuenta");
}

int main(int argc, char** argv) {
  assetSetBaseDir(ARENA_DATA_DIR);
  const std::string part = argc > 1 ? argv[1] : "suave";
  if (part == "suave") smooth();
  else if (part == "perdida") loss();
  else if (part == "juego") game();
  else if (part == "reglas") rules();
  if (g_fail) { std::printf("%d fallos\n", g_fail); return 1; }
  std::printf("red (%s): OK\n", part.c_str());
  return 0;
}
