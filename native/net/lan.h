// Red Wi-Fi compatible con plugins/lan (web/APK): TCP 27961 con mensajes JSON de una línea ('\n', máx. 64 KB, hasta 11 jugadores más el anfitrión) y baliza UDP 27962
// {"game":"arenavector","v":1,"name":..,"players":..,"max":..,"port":..} cada segundo. Sockets POSIX no bloqueantes: todo se avanza con poll() desde el bucle
// del juego (sin hilos). Sin dependencias de OpenGL ni de SDL: se prueba con sockets reales en 127.0.0.1.
#pragma once
#include <deque>
#include <string>
#include <vector>

#include "nlohmann/json.hpp"

namespace av::net {

constexpr int kTcpPort = 27961, kBeaconPort = 27962, kMaxPlayers = 12, kMaxClients = kMaxPlayers;  // una conexión de sobra: el que no cabe recibe `full`
constexpr size_t kMaxLine = 64 * 1024;

// Lectura segura de lo que llega por la red: un campo que falta, de otro tipo o con un valor absurdo da el valor por defecto, nunca una excepción
// (`json::value()` y `get<>()` las lanzan, y sin capturar cierran el juego).
inline std::string jstr(const nlohmann::json& j, const char* k, const char* d = "") {
  if (!j.is_object()) return d;
  const auto it = j.find(k);
  return it != j.end() && it->is_string() ? it->get<std::string>() : std::string(d);
}
inline double jnum(const nlohmann::json& j, const char* k, double d = 0) {
  if (!j.is_object()) return d;
  const auto it = j.find(k);
  if (it == j.end() || !it->is_number()) return d;
  const double v = it->get<double>();
  return v > -1e15 && v < 1e15 ? v : d;
}
inline int jint(const nlohmann::json& j, const char* k, int d = 0) {
  const double v = jnum(j, k, d);
  return v > 1e9 ? 1000000000 : v < -1e9 ? -1000000000 : (int)v;
}
/// `dump()` que sustituye los bytes que no son UTF-8 en vez de lanzar.
inline std::string jdump(const nlohmann::json& j) { return j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace); }

/// Conexión TCP con búfer de líneas (entrada y salida).
struct Line {
  int fd = -1;
  std::string in, out;
  void close();
  /// Lee todo lo disponible y extrae las líneas completas a `lines`. false si la conexión se cerró o se pasó de tamaño.
  bool pump(std::vector<std::string>& lines);
  /// Envía lo pendiente (sin bloquear). false si hubo un error.
  bool flush();
  /// Encola `s` + '\n'. false si es demasiado grande o el búfer de salida se llenó (cliente lento).
  bool put(const std::string& s);
};

/// Anfitrión: escucha, acepta hasta 11 jugadores, difunde la baliza.
class LanHost {
 public:
  struct Event { enum Kind { Join, Leave, Data } kind = Data; int conn = -1; nlohmann::json j; };
  ~LanHost() { stop(); }
  /// `port` 0 = efímero (pruebas). `beaconPort` = puerto UDP de destino de la baliza. `loopback`: envía también a 127.0.0.1 (pruebas en una máquina).
  bool start(int port, const std::string& name, int max, std::string& err, int beaconPort = kBeaconPort, bool loopback = false);
  void stop();
  bool running() const { return lfd_ >= 0; }
  int port() const { return port_; }
  void setPlayers(int n) { players_ = n; }
  void setName(const std::string& n) { name_ = n; }
  /// Acepta, lee, envía y emite la baliza. Los eventos quedan en la cola (`next`).
  void poll(double now);
  bool next(Event& e);
  void send(int conn, const nlohmann::json& j);
  void sendRaw(int conn, const std::string& line);
  void broadcast(const nlohmann::json& j, int except = -1);
  size_t bytesOut() const { return sent_; }   // bytes encolados desde start() (medición)
  void kick(int conn);
  bool has(int conn) const { return conn >= 0 && conn < kMaxClients && c_[conn].fd >= 0; }
  int clients() const { int n = 0; for (const Line& l : c_) n += l.fd >= 0; return n; }

 private:
  void beacon();
  int lfd_ = -1, ufd_ = -1, port_ = 0, bport_ = kBeaconPort, players_ = 1, max_ = 8;
  bool loop_ = false;
  size_t sent_ = 0;
  double nextBeacon_ = 0;
  std::string name_;
  Line c_[kMaxClients];
  std::deque<Event> ev_;
  std::vector<unsigned> bcast_;  // direcciones de difusión (orden de red)
};

/// Cliente: conexión no bloqueante a un anfitrión.
class LanClient {
 public:
  enum State { Idle, Connecting, Open, Closed };
  ~LanClient() { close(); }
  /// `ip` numérica (IPv4). Devuelve false si la dirección no es válida o el socket falla; la conexión se completa en poll().
  bool connect(const std::string& ip, int port, std::string& err);
  void close();
  void poll();
  bool next(nlohmann::json& j);
  void send(const nlohmann::json& j);
  State state() const { return st_; }
  /// Da la conexión por perdida (el otro lado dejó de contestar).
  void drop() { l_.close(); st_ = Closed; dropped_ = true; }
  bool dropped() const { return dropped_; }

 private:
  bool dropped_ = false;
  Line l_;
  State st_ = Idle;
  double t0_ = 0;
  int tries_ = 0;
  std::deque<nlohmann::json> in_;
};

/// Escucha las balizas y mantiene la lista de partidas vistas en los últimos 3,5 s.
class LanDiscovery {
 public:
  struct Room { std::string ip, name; int players = 0, max = 8, port = kTcpPort; double seen = 0; };
  ~LanDiscovery() { stop(); }
  bool start(int port, std::string& err);
  void stop();
  bool running() const { return fd_ >= 0; }
  void poll(double now);
  const std::vector<Room>& rooms() const { return rooms_; }

 private:
  int fd_ = -1;
  std::vector<Room> rooms_;
};

/// Reloj monótono en segundos.
double nowSec();
/// Texto con las direcciones IPv4 de esta máquina (sin 127.x), para mostrar al anfitrión. Vacío si no hay.
std::string localIp();

}  // namespace av::net
