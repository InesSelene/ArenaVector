// Partidas por Internet entre clientes nativos: salas de 6 dígitos con señalización por un broker MQTT público (TCP 1883, con
// reserva de brokers), descubrimiento de la dirección pública con STUN y UDP con perforación de NAT (hole punching).
// Sobre el UDP hay una secuencia fiable mínima (ventana deslizante con reenvío) y un «puente» por 127.0.0.1: el anfitrión conecta cada
// par remoto a su propio `LanHost` y el cliente ofrece un puerto local al que se conecta su `LanClient`. Así el juego habla el mismo
// protocolo de líneas JSON que por Wi-Fi sin cambios. Sin relé: si el NAT es simétrico en ambos lados no hay conexión (no se intenta).
// Todo avanza con poll() desde el bucle del juego (sin hilos), salvo la resolución de nombres (Dns), que espera en un hilo aparte: sin cobertura puede tardar muchos segundos.
// Variables de entorno (pruebas): AV_MQTT="host:puerto[,host:puerto...]" y AV_STUN="host:puerto" sustituyen a los servidores públicos.
#pragma once
#include <atomic>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace av::net {

/// Resolución de nombres sin parar el juego: `getaddrinfo` corre en un hilo suelto que solo comparte el resultado.
class Dns {
 public:
  void start(const std::string& host);
  void reset() { r_.reset(); }
  bool started() const { return r_ != nullptr; }
  bool done() const { return r_ && r_->done.load(std::memory_order_acquire); }
  uint32_t ip() const { return done() ? r_->ip : 0; }  // IPv4 en orden de host; 0 si no se resolvió

 private:
  struct Res { std::atomic<bool> done{false}; uint32_t ip = 0; };
  std::shared_ptr<Res> r_;
};

/// Cliente MQTT 3.1.1 mínimo (QoS 0): conectar, suscribirse, publicar y recibir. No bloqueante, con reserva de brokers.
class Mqtt {
 public:
  ~Mqtt() { close(); }
  bool start(const std::vector<std::string>& brokers, const std::string& clientId);
  void close();
  /// Vuelve a conectar desde el primer broker con las mismas suscripciones (se cayó la conexión con la sala abierta).
  bool reconnect(double now);
  void poll(double now);
  bool ready() const { return st_ == Ready; }
  bool failed() const { return st_ == Failed; }
  void subscribe(const std::string& topic) { subs_.push_back(topic); if (st_ == Ready) sendSub(topic); }
  void publish(const std::string& topic, const std::string& payload);
  bool next(std::string& topic, std::string& payload);
  const std::string& broker() const { return cur_; }

 private:
  enum St { Idle, Resolving, Connecting, WaitAck, Ready, Failed };
  void tryBroker(double now);
  bool connectTo(uint32_t ip, double now);
  void sendSub(const std::string& t);
  void put(const std::string& pkt) { out_ += pkt; }
  void flush();
  std::vector<std::string> brokers_;
  size_t bi_ = 0;
  std::string cur_, id_, in_, out_;
  std::vector<std::string> subs_;
  std::deque<std::pair<std::string, std::string>> msgs_;
  Dns dns_;
  int port_ = 0;
  int fd_ = -1;
  St st_ = Idle;
  double t0_ = 0, lastPing_ = 0;
};

/// Consulta STUN (Binding) sobre un socket UDP ya creado: reintenta cada 0,5 s y deja la dirección pública «ip:puerto».
class Stun {
 public:
  void start(int fd, const std::string& server, double now);
  /// Procesa un datagrama recibido; true si era la respuesta STUN (consumido).
  bool feed(const uint8_t* d, size_t n);
  void poll(double now);
  bool done() const { return done_; }
  bool failed() const { return failed_; }
  const std::string& endpoint() const { return ep_; }

 private:
  int fd_ = -1;
  Dns dns_;
  std::string server_, ep_;
  uint8_t tx_[12] = {0};
  double last_ = 0, t0_ = 0;
  int tries_ = 0;
  bool done_ = false, failed_ = false;
};

/// Flujo de bytes fiable y ordenado sobre UDP entre dos extremos que se perforan el NAT mutuamente.
class Rudp {
 public:
  ~Rudp() { close(); }
  /// Toma posesión del socket `fd`. Empieza a enviar sondas a `ip:port` hasta oír al otro lado.
  void open(int fd, const std::string& ip, int port, double now);
  void close();
  void poll(double now);
  /// Entrega un datagrama que no era de STUN (el llamador lo lee del socket); `ip` y `port` son los del remitente (orden de host).
  void feed(const uint8_t* d, size_t n, uint32_t ip, uint16_t port, double now);
  bool connected() const { return conn_; }
  bool dead() const { return dead_; }
  void write(const std::string& s) { out_ += s; }
  std::string take() { std::string s; s.swap(in_); return s; }
  int fd() const { return fd_; }
  size_t pending() const { return out_.size() + win_.size() * 1000; }

 private:
  struct Seg { uint32_t seq; std::string data; double sent; int tries = 0; bool acked = false; };
  void resend(Seg& s, double now);
  void sendPkt(char type, uint32_t seq, const std::string& payload);
  int fd_ = -1;
  uint32_t rip_ = 0; uint16_t rport_ = 0;
  bool conn_ = false, dead_ = false;
  uint32_t nextSeq_ = 1, expect_ = 1;
  std::string out_, in_;
  std::deque<Seg> win_;
  std::map<uint32_t, std::string> ooo_;   // segmentos que llegaron antes que uno perdido
  double srtt_ = 0, rttvar_ = 0;          // ida y vuelta medida (0 = sin medir)
  double t0_ = 0, lastRx_ = 0, lastTx_ = 0, lastProbe_ = 0;
};

/// Anfitrión: crea la sala (código de 6 dígitos), atiende las peticiones de unión y las puentea a `lanPort` en 127.0.0.1.
class InetHost {
 public:
  enum State { Idle, Working, Ready, Failed };
  InetHost();
  ~InetHost();
  bool start(int lanPort, std::string& err, const std::string& name = "");
  void stop();
  void poll(double now);
  State state() const { return st_; }
  const std::string& code() const { return code_; }
  int peers() const;
  const std::string& status() const { return status_; }

 private:
  struct Peer;
  void onMsg(const std::string& payload, double now);
  State st_ = Idle;
  int lanPort_ = 0;
  double retryT_ = 0;  // próximo intento de volver al servidor de salas
  std::string code_, status_, name_;
  Mqtt mq_;
  std::vector<std::unique_ptr<Peer>> peers_;
};

/// Cliente: busca la sala por su código, perfora el NAT y ofrece un puerto local (`localPort`) al que conectar el `LanClient`.
class InetClient {
 public:
  enum State { Idle, Working, Ready, Failed };
  ~InetClient() { stop(); }
  bool start(const std::string& code, std::string& err);
  void stop();
  void poll(double now);
  State state() const { return st_; }
  int localPort() const { return lport_; }
  const std::string& status() const { return status_; }

 private:
  State st_ = Idle;
  std::string code_, cid_, status_, myEp_;
  Mqtt mq_;
  Stun stun_;
  Rudp r_;
  int ufd_ = -1, lfd_ = -1, tfd_ = -1, lport_ = 0;
  bool joinSent_ = false, punching_ = false;
  double t0_ = 0, lastJoin_ = 0;
  std::string tcpOut_;
};

/// Texto del estado de una operación de Internet y utilidades compartidas con las pruebas.
std::vector<std::string> inetBrokers();  // AV_MQTT o los brokers públicos por orden
std::string inetStunServer();            // AV_STUN o stun.l.google.com:19302

}  // namespace av::net
