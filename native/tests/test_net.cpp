// Pruebas de red: (1) sockets del protocolo LAN (hello/welcome por TCP, baliza UDP y descubrimiento) y (2) dos partidas completas (anfitrión y cliente,
// dos objetos Game en el mismo proceso por 127.0.0.1): unión, posiciones sincronizadas, bots del anfitrión visibles en el cliente y una baja por
// disparo del cliente validado por el anfitrión.
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>

#include "assets.h"
#include "game.h"
#include "lan.h"

using namespace av;

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { ++g_fail; std::printf("FALLO %s:%d: %s -> ", __FILE__, __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static const float kDt = 1.0f / 60.0f;

/// Entrada de `g` con el id de red `nid` (nullptr si no está).
static const Bot* byNid(const Game& g, const char* nid) {
  for (const Bot& b : g.bots()) if (!b.gone && std::string(b.nid) == nid) return &b;
  return nullptr;
}

/// Avanza ambas partidas hasta que `done()` o `maxSec` segundos simulados.
static bool pump(Game& a, Game& b, const std::function<void()>& each, const std::function<bool()>& done, float maxSec) {
  InputState ia, ib;
  for (float t = 0; t < maxSec; t += kDt) {
    if (done()) return true;
    each();
    a.update(kDt, ia);
    b.update(kDt, ib);
    usleep(300);
  }
  return done();
}

int main(int argc, char** argv) {
  assetSetBaseDir(argc > 1 ? argv[1] : ARENA_DATA_DIR);
  std::string err;
  const int bport = 41000 + (int)(getpid() % 2000);

  // ---------- 1) sockets ----------
  {
    net::LanHost h;
    CHECK(h.start(0, "Sala de prueba", 8, err, bport, true), "%s", err.c_str());
    net::LanDiscovery d;
    CHECK(d.start(bport, err), "%s", err.c_str());
    net::LanClient c;
    CHECK(c.connect("127.0.0.1", h.port(), err), "%s", err.c_str());
    c.send(nlohmann::json{{"t", "hello"}, {"name", "Ana"}});
    int joined = -1;
    bool gotHello = false, gotWelcome = false;
    for (int i = 0; i < 400 && !gotWelcome; ++i) {
      h.poll(net::nowSec());
      c.poll();
      d.poll(net::nowSec());
      net::LanHost::Event e;
      while (h.next(e)) {
        if (e.kind == net::LanHost::Event::Join) joined = e.conn;
        if (e.kind == net::LanHost::Event::Data && e.j.value("t", "") == "hello" && e.j.value("name", "") == "Ana") { gotHello = true; h.send(e.conn, nlohmann::json{{"t", "welcome"}, {"id", "p1"}}); }
      }
      nlohmann::json j;
      while (c.next(j)) if (j.value("t", "") == "welcome" && j.value("id", "") == "p1") gotWelcome = true;
      usleep(2000);
    }
    CHECK(joined >= 0 && gotHello && gotWelcome, "hello/welcome por TCP (join=%d hello=%d welcome=%d)", joined, gotHello, gotWelcome);
    for (int i = 0; i < 100 && d.rooms().empty(); ++i) { h.poll(net::nowSec() + i); d.poll(net::nowSec()); usleep(2000); }  // la baliza sale cada segundo: fuerza el avance del reloj
    CHECK(!d.rooms().empty() && d.rooms()[0].name == "Sala de prueba" && d.rooms()[0].port == h.port() && d.rooms()[0].max == 8, "baliza UDP (%zu salas)", d.rooms().size());
    // línea sobredimensionada: el anfitrión corta la conexión
    net::LanClient big;
    CHECK(big.connect("127.0.0.1", h.port(), err), "%s", err.c_str());
    bool left = false;
    for (int i = 0; i < 100 && !left; ++i) {
      big.poll();
      if (i == 20) big.send(nlohmann::json{{"t", "x"}, {"pad", std::string(70000, 'a')}});
      h.poll(net::nowSec());
      net::LanHost::Event e;
      while (h.next(e)) if (e.kind == net::LanHost::Event::Leave) left = true;
      usleep(2000);
    }
    CHECK(left || big.state() == net::LanClient::Closed, "una línea de más de 64 KB cierra la conexión");
  }

  // ---------- 2) dos partidas ----------
  {
    auto host = std::make_unique<Game>(), cli = std::make_unique<Game>();
    host->setBots(0); cli->setBots(0);
    CHECK(host->loadData("kepler", err), "%s", err.c_str());
    CHECK(cli->loadData("kepler", err), "%s", err.c_str());
    CHECK(host->netHost(1, err, 0, bport, true), "%s", err.c_str());
    CHECK(cli->netJoin("127.0.0.1", host->netPort(), err), "%s", err.c_str());
    const bool joined = pump(*host, *cli, [] {}, [&] { return cli->screen() == Game::Screen::Multi && cli->bots().size() >= 1 && host->bots().size() == 1; }, 5.0f);
    CHECK(joined, "el cliente recibe welcome y el anfitrión lo registra (host %zu, cli %zu)", host->bots().size(), cli->bots().size());
    if (joined) {
      CHECK(host->bots()[0].remote && std::string(host->bots()[0].nid) == "p1", "el cliente es p1");
      CHECK(std::string(cli->bots()[0].nid) == "h" && cli->netRole() == Game::NetRole::Client, "el cliente ve al anfitrión como h");
    }
    CHECK(host->netBegin(), "netBegin");
    const bool play = pump(*host, *cli, [] {}, [&] { return cli->screen() == Game::Screen::Playing && cli->bots().size() == 2 && !cli->vitals().dead && byNid(*host, "p1") && !byNid(*host, "p1")->vit.dead; }, 5.0f);
    // el anfitrión tiene al cliente (p1) y a su bot (bot0)
    CHECK(host->bots().size() == 2, "anfitrión: bot0 + p1 (%zu)", host->bots().size());
    CHECK(play, "empieza la partida y el cliente reaparece (pantalla %d, entradas %zu, muerto %d)", (int)cli->screen(), cli->bots().size(), (int)cli->vitals().dead);

    // el cliente ve al bot del anfitrión
    int bi = -1;
    for (size_t i = 0; i < cli->bots().size(); ++i) if (std::string(cli->bots()[i].nid) == "bot0") bi = (int)i;
    CHECK(bi >= 0, "el cliente ve a bot0");
    // sin bots propios que molesten: los quitamos del anfitrión (muertos y fuera de juego)
    for (Bot& b : host->botsMut()) if (!b.remote) { b.gone = true; b.vit.dead = true; b.ps.pos = {0, -500, 0}; }

    // posiciones: el cliente se teletransporta y el anfitrión lo ve allí
    const auto& sp = host->map().spawns;
    int ia = -1, ib = -1;
    for (size_t i = 0; i < sp.size() && ia < 0; ++i)
      for (size_t j = 0; j < sp.size(); ++j) {
        if (i == j) continue;
        const Vec3 a{sp[i].x, sp[i].y + 1.6f, sp[i].z}, b{sp[j].x, sp[j].y + 1.0f, sp[j].z};
        const float L = length(b - a);
        if (L < 8.0f || L > 22.0f) continue;
        if (host->world().raycast(a, (b - a) * (1.0f / L), L) < 0 && host->world().raycast(b, (a - b) * (1.0f / L), L) < 0) { ia = (int)i; ib = (int)j; break; }
      }
    CHECK(ia >= 0, "hay un par de puntos de aparición con visión directa");
    if (ia >= 0) {
      const Vec3 A = sp[(size_t)ia], B = sp[(size_t)ib];  // anfitrión en A, cliente en B
      host->playerMut().pos = {A.x, A.y + 0.05f, A.z};
      cli->playerMut().pos = {B.x, B.y + 0.05f, B.z};
      const bool sync = pump(*host, *cli, [] {}, [&] {
        const Vec3 p = byNid(*host, "p1")->ps.pos, q = byNid(*cli, "h")->ps.pos;
        return std::hypot(p.x - B.x, p.z - B.z) < 0.3f && std::hypot(q.x - A.x, q.z - A.z) < 0.3f;
      }, 3.0f);
      CHECK(sync, "posiciones sincronizadas en ambos sentidos (host ve al cliente en %.2f,%.2f; objetivo %.2f,%.2f)", (double)byNid(*host, "p1")->ps.pos.x, (double)byNid(*host, "p1")->ps.pos.z, (double)B.x, (double)B.z);
      // el cliente apunta al anfitrión y dispara hasta matarlo: el anfitrión valida el mensaje `shot`
      const bool wasAlive = !host->vitals().dead;
      InputState ifire;
      float t = 0;
      bool killed = false;
      for (; t < 12.0f && !killed; t += kDt) {
        const Vec3 cp = cli->player().pos, hp = host->player().pos;
        const Vec3 d{hp.x - cp.x, (hp.y + 1.0f) - (cp.y + 1.6f), hp.z - cp.z};
        cli->playerMut().yaw = std::atan2(-d.x, -d.z);
        cli->playerMut().pitch = std::atan2(d.y, std::hypot(d.x, d.z));
        cli->playerMut().pos = {B.x, B.y + 0.05f, B.z};
        host->playerMut().pos = {A.x, A.y + 0.05f, A.z};
        InputState a, b;
        b.fire = true; b.firePress = ((int)(t / kDt) % 6) == 0;
        host->update(kDt, a);
        cli->update(kDt, b);
        killed = host->vitals().deaths >= 1;
        usleep(200);
      }
      CHECK(wasAlive && killed, "el disparo del cliente mata al anfitrión (t=%.1f s, hp=%.0f)", (double)t, (double)host->vitals().hp);
      CHECK(byNid(*host, "p1")->vit.kills >= 1, "el anfitrión apunta la baja al cliente (%d)", byNid(*host, "p1")->vit.kills);
      const bool ps = pump(*host, *cli, [] {}, [&] { return cli->vitals().kills >= 1; }, 2.0f);
      CHECK(ps, "el marcador (ps) llega al cliente (bajas %d)", cli->vitals().kills);
      // reaparición con `spawn`
      const bool resp = pump(*host, *cli, [] {}, [&] { return !host->vitals().dead && !byNid(*cli, "h")->vit.dead; }, 6.0f);
      CHECK(resp, "el anfitrión reaparece a los 3,5 s y el cliente lo ve vivo");
    }
    // ---------- armas del suelo, ambiente, recarga y apuntado ----------
    {
      float ap, bp; uint32_t as, bs; float at, bt;
      host->ambience().netState(ap, as, at); cli->ambience().netState(bp, bs, bt);
      CHECK(std::fabs(ap - bp) < 0.01f && as == bs, "el ambiente del anfitrión llega al cliente (fase %.3f/%.3f, semilla %u/%u)", (double)ap, (double)bp, as, bs);
      // el cliente recoge un arma de suelo que no lleva: lo concede el anfitrión (`pick` -> `pk` + `got`)
      int pi = -1;
      for (size_t i = 0; i < host->mapPickCount(); ++i) {
        const WeaponDef* d = cli->picks()[i].def;
        if (d && d->key != cli->weapon().cur().def->key && d->key != cli->weapon().other().def->key && host->picks()[i].on) { pi = (int)i; break; }
      }
      CHECK(pi >= 0, "hay un arma de suelo distinta de las del cliente");
      if (pi >= 0) {
        const std::string want = host->picks()[(size_t)pi].def->key, old = cli->weapon().cur().def->key;
        const Vec3 pp = host->picks()[(size_t)pi].pos;
        host->playerMut().pos = {pp.x + 40, pp.y + 0.05f, pp.z};  // el anfitrión lejos
        for (int f = 0; f < 600 && cli->weapon().cur().def->key != want; ++f) {
          cli->playerMut().pos = {pp.x, pp.y + 0.05f, pp.z};
          InputState a, b;
          b.pickupPress = f % 10 == 0;
          host->update(kDt, a); cli->update(kDt, b);
          usleep(300);
        }
        CHECK(cli->weapon().cur().def->key == want, "el cliente recibe `got` y equipa %s (lleva %s)", want.c_str(), cli->weapon().cur().def->key.c_str());
        const bool gone = pump(*host, *cli, [] {}, [&] { return !host->picks()[(size_t)pi].on && !cli->picks()[(size_t)pi].on; }, 2.0f);
        CHECK(gone, "el arma de suelo desaparece en los dos (`pk`)");
        // y el arma que llevaba se suelta en el suelo y se ve en los dos (`drop`)
        auto dropOf = [&](const Game& g) { for (size_t i = g.mapPickCount(); i < g.picks().size(); ++i) if (g.picks()[i].on && g.picks()[i].def && g.picks()[i].def->key == old) return (int)i; return -1; };
        const bool dropped = pump(*host, *cli, [] {}, [&] { return dropOf(*host) >= 0 && dropOf(*cli) >= 0; }, 2.0f);
        CHECK(dropped, "el arma cambiada aparece soltada en el anfitrión (%d) y en el cliente (%d)", dropOf(*host), dropOf(*cli));
      }
      // recarga y apuntado del cliente se ven en el anfitrión (`reload` / `ads`)
      cli->playerMut().pos = {host->map().spawns[0].x, host->map().spawns[0].y + 0.05f, host->map().spawns[0].z};
      Bot* rb = nullptr; for (Bot& b : host->botsMut()) if (b.remote && !b.gone) rb = &b;
      bool sawAds = false, sawRel = false;
      for (int f = 0; f < 240 && !(sawAds && sawRel); ++f) {
        InputState a, b;
        b.ads = f < 120; b.fire = f >= 20 && f < 24; b.firePress = f == 20; b.reloadPress = f == 40;
        host->update(kDt, a); cli->update(kDt, b);
        if (rb && rb->nAds > 0.5f) sawAds = true;
        if (rb && rb->nrT > 0) sawRel = true;
        usleep(300);
      }
      CHECK(sawAds, "el anfitrión ve apuntar al cliente (`ads`)");
      CHECK(sawRel, "el anfitrión ve recargar al cliente (`reload`)");
    }

    // salida del cliente: el anfitrión libera el hueco
    cli->netLeave();
    const bool left = pump(*host, *cli, [] {}, [&] { return byNid(*host, "p1") == nullptr; }, 3.0f);
    CHECK(left, "el anfitrión detecta que el cliente salió");
  }

  if (g_fail) { std::printf("%d fallos\n", g_fail); return 1; }
  std::printf("pruebas de red correctas\n");
  return 0;
}
