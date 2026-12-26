#include "inet.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <random>
#include <thread>

#include "lan.h"
#include "nlohmann/json.hpp"

namespace av::net {

using nlohmann::json;

// ---------------------------------------------------------------------------------------------------------------------
// Utilidades
// ---------------------------------------------------------------------------------------------------------------------
namespace {

constexpr const char* kRoomTopic = "arenavector/v1/room/";

void setNb(int fd) {
  int f = fcntl(fd, F_GETFL, 0);
  if (f >= 0) fcntl(fd, F_SETFL, f | O_NONBLOCK);
}

bool splitHp(const std::string& s, std::string& host, int& port) {
  size_t c = s.rfind(':');
  if (c == std::string::npos || c == 0) return false;
  host = s.substr(0, c);
  port = std::atoi(s.c_str() + c + 1);
  return port > 0 && port < 65536;
}

/// IPv4 en orden de host; 0 si no se resuelve (DNS bloqueante).
uint32_t resolve4(const std::string& host) {
  in_addr a{};
  if (inet_pton(AF_INET, host.c_str(), &a) == 1) return ntohl(a.s_addr);
  addrinfo hints{}, *res = nullptr;
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_DGRAM;
  if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) return 0;
  uint32_t ip = ntohl(reinterpret_cast<sockaddr_in*>(res->ai_addr)->sin_addr.s_addr);
  freeaddrinfo(res);
  return ip;
}

std::string epStr(uint32_t ip, uint16_t port) {
  in_addr a{};
  a.s_addr = htonl(ip);
  char b[32];
  inet_ntop(AF_INET, &a, b, sizeof b);
  return std::string(b) + ":" + std::to_string(port);
}

bool parseEp(const std::string& s, uint32_t& ip, uint16_t& port) {
  std::string h;
  int p = 0;
  if (!splitHp(s, h, p)) return false;
  in_addr a{};
  if (inet_pton(AF_INET, h.c_str(), &a) != 1) return false;
  ip = ntohl(a.s_addr);
  port = static_cast<uint16_t>(p);
  return true;
}

std::mt19937& rng() {
  static std::mt19937 g{std::random_device{}()};
  return g;
}

std::string randHex(int n) {
  static const char* h = "0123456789abcdef";
  std::string s;
  for (int i = 0; i < n; ++i) s += h[rng()() & 15];
  return s;
}

uint32_t rd32(const uint8_t* p) { return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]; }
void be32(std::string& s, uint32_t v) {
  for (int i = 3; i >= 0; --i) s += static_cast<char>((v >> (8 * i)) & 255);
}

int udpSocket() {
  int fd = socket(AF_INET, SOCK_DGRAM, 0);
  if (fd < 0) return -1;
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(INADDR_ANY);
  a.sin_port = 0;
  if (bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) { ::close(fd); return -1; }
  setNb(fd);
  return fd;
}

void sendTo(int fd, uint32_t ip, uint16_t port, const void* d, size_t n) {
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(ip);
  a.sin_port = htons(port);
  sendto(fd, d, n, MSG_NOSIGNAL, reinterpret_cast<sockaddr*>(&a), sizeof a);
}

/// Lee los datagramas pendientes: los de STUN (primer byte < 4) a `st`, el resto al flujo fiable.
void drain(int fd, Stun& st, Rudp& r, double now) {
  uint8_t buf[2048];
  for (int i = 0; i < 64; ++i) {
    sockaddr_in a{};
    socklen_t al = sizeof a;
    ssize_t n = recvfrom(fd, buf, sizeof buf, 0, reinterpret_cast<sockaddr*>(&a), &al);
    if (n <= 0) break;
    if (buf[0] < 4) st.feed(buf, static_cast<size_t>(n));
    else r.feed(buf, static_cast<size_t>(n), ntohl(a.sin_addr.s_addr), ntohs(a.sin_port), now);
  }
}

/// Puente TCP local <-> flujo fiable. false si el TCP se cerró.
bool bridge(int& tfd, Rudp& r, std::string& tcpOut) {
  if (tfd < 0) return true;
  char b[8192];
  while (r.pending() < 256 * 1024) {
    ssize_t n = recv(tfd, b, sizeof b, 0);
    if (n > 0) r.write(std::string(b, static_cast<size_t>(n)));
    else if (n == 0) return false;
    else { if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) return false; break; }
  }
  tcpOut += r.take();
  while (!tcpOut.empty()) {
    ssize_t n = send(tfd, tcpOut.data(), tcpOut.size(), MSG_NOSIGNAL);
    if (n > 0) tcpOut.erase(0, static_cast<size_t>(n));
    else { if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) return false; break; }
  }
  return true;
}

}  // namespace

void Dns::start(const std::string& host) {
  r_ = std::make_shared<Res>();
  in_addr a{};
  if (inet_pton(AF_INET, host.c_str(), &a) == 1) {  // ya es una dirección
    r_->ip = ntohl(a.s_addr);
    r_->done.store(true, std::memory_order_release);
    return;
  }
  std::thread([r = r_, host] {
    r->ip = resolve4(host);
    r->done.store(true, std::memory_order_release);
  }).detach();
}

std::vector<std::string> inetBrokers() {
  std::vector<std::string> v;
  if (const char* e = std::getenv("AV_MQTT")) {
    std::string s = e, t;
    for (char c : s + ",") {
      if (c == ',') { if (!t.empty()) v.push_back(t); t.clear(); }
      else if (c != ' ') t += c;
    }
    if (!v.empty()) return v;
  }
  return {"broker.emqx.io:1883", "broker.hivemq.com:1883"};
}

std::string inetStunServer() {
  const char* e = std::getenv("AV_STUN");
  return e && *e ? e : "stun.l.google.com:19302";
}

// ---------------------------------------------------------------------------------------------------------------------
// MQTT 3.1.1 mínimo
// ---------------------------------------------------------------------------------------------------------------------
namespace {
void putStr(std::string& s, const std::string& v) {
  s += static_cast<char>(v.size() >> 8);
  s += static_cast<char>(v.size() & 255);
  s += v;
}
std::string pkt(uint8_t head, const std::string& body) {
  std::string s(1, static_cast<char>(head));
  size_t n = body.size();
  do {
    uint8_t d = n & 127;
    n >>= 7;
    if (n) d |= 128;
    s += static_cast<char>(d);
  } while (n);
  return s + body;
}
}  // namespace

bool Mqtt::start(const std::vector<std::string>& brokers, const std::string& clientId) {
  close();
  brokers_ = brokers;
  id_ = clientId;
  bi_ = 0;
  tryBroker(nowSec());
  return st_ != Failed;
}

void Mqtt::close() {
  if (fd_ >= 0) {
    if (st_ == Ready) { std::string d = pkt(0xE0, ""); send(fd_, d.data(), d.size(), MSG_NOSIGNAL); }
    ::close(fd_);
  }
  fd_ = -1;
  st_ = Idle;
  in_.clear();
  out_.clear();
  msgs_.clear();
  subs_.clear();
  dns_.reset();
}

bool Mqtt::reconnect(double now) {
  msgs_.clear();
  bi_ = 0;
  tryBroker(now);
  return st_ != Failed;
}

void Mqtt::tryBroker(double now) {
  if (fd_ >= 0) { ::close(fd_); fd_ = -1; }
  in_.clear();
  out_.clear();
  while (bi_ < brokers_.size()) {
    cur_ = brokers_[bi_++];
    std::string h;
    int p = 0;
    if (!splitHp(cur_, h, p)) continue;
    port_ = p;
    dns_.start(h);
    if (!dns_.done()) { st_ = Resolving; t0_ = now; return; }  // sigue en poll()
    if (connectTo(dns_.ip(), now)) return;
  }
  st_ = Failed;
}

bool Mqtt::connectTo(uint32_t ip, double now) {
  if (!ip) return false;
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return false;
  setNb(fd);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(ip);
  a.sin_port = htons(static_cast<uint16_t>(port_));
  if (connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 && errno != EINPROGRESS) { ::close(fd); return false; }
  fd_ = fd;
  st_ = Connecting;
  t0_ = now;
  return true;
}

void Mqtt::sendSub(const std::string& t) {
  std::string b;
  b += '\0';
  b += '\1';  // identificador de paquete
  putStr(b, t);
  b += '\0';  // QoS 0
  put(pkt(0x82, b));
}

void Mqtt::publish(const std::string& topic, const std::string& payload) {
  if (st_ != Ready) return;
  std::string b;
  putStr(b, topic);
  b += payload;
  put(pkt(0x30, b));
  flush();
}

bool Mqtt::next(std::string& topic, std::string& payload) {
  if (msgs_.empty()) return false;
  topic = std::move(msgs_.front().first);
  payload = std::move(msgs_.front().second);
  msgs_.pop_front();
  return true;
}

void Mqtt::flush() {
  while (fd_ >= 0 && !out_.empty()) {
    ssize_t n = send(fd_, out_.data(), out_.size(), MSG_NOSIGNAL);
    if (n > 0) out_.erase(0, static_cast<size_t>(n));
    else break;
  }
}

void Mqtt::poll(double now) {
  if (st_ == Resolving) {
    if (!dns_.done() && now - t0_ < 6) return;
    if (!connectTo(dns_.ip(), now)) tryBroker(now);
    return;
  }
  if (st_ == Idle || st_ == Failed || fd_ < 0) return;
  if (st_ == Connecting) {
    pollfd p{fd_, POLLOUT, 0};
    if (::poll(&p, 1, 0) > 0) {
      int err = 0;
      socklen_t l = sizeof err;
      getsockopt(fd_, SOL_SOCKET, SO_ERROR, &err, &l);
      if (err != 0 || (p.revents & (POLLERR | POLLHUP))) { tryBroker(now); return; }
      std::string b;
      putStr(b, "MQTT");
      b += '\4';
      b += '\2';  // sesión limpia
      b += '\0';
      b += '\x3c';  // keepalive 60 s
      putStr(b, id_);
      put(pkt(0x10, b));
      flush();
      st_ = WaitAck;
      t0_ = now;
    } else if (now - t0_ > 4) {
      tryBroker(now);
    }
    return;
  }
  flush();
  char buf[4096];
  bool closed = false;
  for (;;) {
    ssize_t n = recv(fd_, buf, sizeof buf, 0);
    if (n > 0) in_.append(buf, static_cast<size_t>(n));
    else if (n == 0) { closed = true; break; }
    else break;
  }
  while (in_.size() >= 2) {
    size_t len = 0, mul = 1, i = 1;
    bool ok = false;
    while (i < in_.size() && i <= 4) {
      uint8_t d = static_cast<uint8_t>(in_[i++]);
      len += (d & 127) * mul;
      mul *= 128;
      if (!(d & 128)) { ok = true; break; }
    }
    if (len > kMaxLine || (!ok && i > 4)) { in_.clear(); closed = true; break; }  // nada de lo nuestro es tan largo
    if (!ok || in_.size() < i + len) break;
    uint8_t head = static_cast<uint8_t>(in_[0]);
    std::string body = in_.substr(i, len);
    in_.erase(0, i + len);
    int type = head >> 4;
    if (type == 2 && st_ == WaitAck) {
      if (body.size() >= 2 && body[1] == 0) {
        st_ = Ready;
        lastPing_ = now;
        for (const std::string& t : subs_) sendSub(t);
        flush();
      } else {
        tryBroker(now);
        return;
      }
    } else if (type == 3 && body.size() >= 2) {
      size_t tl = (static_cast<uint8_t>(body[0]) << 8) | static_cast<uint8_t>(body[1]);
      size_t off = 2 + tl;
      if (body.size() < off) continue;
      if ((head >> 1) & 3) off += 2;
      if (body.size() < off) continue;
      msgs_.emplace_back(body.substr(2, tl), body.substr(off));
    }
  }
  if (closed) {
    if (st_ == Ready) { ::close(fd_); fd_ = -1; st_ = Failed; }
    else tryBroker(now);
    return;
  }
  if (st_ == WaitAck && now - t0_ > 5) { tryBroker(now); return; }
  if (st_ == Ready && now - lastPing_ > 30) {
    put(pkt(0xC0, ""));
    flush();
    lastPing_ = now;
  }
}

// ---------------------------------------------------------------------------------------------------------------------
// STUN
// ---------------------------------------------------------------------------------------------------------------------
void Stun::start(int fd, const std::string& server, double now) {
  fd_ = fd;
  server_ = server;
  ep_.clear();
  done_ = failed_ = false;
  tries_ = 0;
  t0_ = now;
  last_ = -10;
  std::string h;
  int p = 0;
  if (splitHp(server_, h, p)) dns_.start(h); else failed_ = true;
  for (uint8_t& b : tx_) b = static_cast<uint8_t>(rng()() & 255);
}

void Stun::poll(double now) {
  if (done_ || failed_ || fd_ < 0) return;
  if (now - last_ < 0.5) return;
  if (tries_ >= 8) { failed_ = true; return; }
  if (!dns_.done()) { if (now - t0_ > 8) failed_ = true; return; }
  std::string h;
  int p = 0;
  splitHp(server_, h, p);
  const uint32_t ip = dns_.ip();
  if (!ip) { failed_ = true; return; }
  uint8_t m[20] = {0, 1, 0, 0, 0x21, 0x12, 0xA4, 0x42};
  std::memcpy(m + 8, tx_, 12);
  sendTo(fd_, ip, static_cast<uint16_t>(p), m, sizeof m);
  last_ = now;
  ++tries_;
}

bool Stun::feed(const uint8_t* d, size_t n) {
  if (n < 20 || d[0] != 0x01 || d[1] != 0x01 || rd32(d + 4) != 0x2112A442 || std::memcmp(d + 8, tx_, 12) != 0) return false;
  size_t len = (size_t(d[2]) << 8) | d[3];
  if (20 + len > n) return false;
  size_t i = 20;
  while (i + 4 <= 20 + len) {
    uint16_t t = static_cast<uint16_t>((d[i] << 8) | d[i + 1]);
    size_t l = (size_t(d[i + 2]) << 8) | d[i + 3];
    if (i + 4 + l > n) break;
    const uint8_t* v = d + i + 4;
    if ((t == 0x0020 || t == 0x0001) && l >= 8 && v[1] == 1) {
      uint16_t port = static_cast<uint16_t>((v[2] << 8) | v[3]);
      uint32_t ip = rd32(v + 4);
      if (t == 0x0020) { port ^= 0x2112; ip ^= 0x2112A442; }
      ep_ = epStr(ip, port);
      done_ = true;
      if (t == 0x0020) return true;
    }
    i += 4 + ((l + 3) & ~size_t(3));
  }
  return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Flujo fiable sobre UDP (ventana deslizante: el receptor guarda lo que llega adelantado y solo se reenvía lo perdido)
// ---------------------------------------------------------------------------------------------------------------------
namespace { constexpr size_t kSeg = 1000, kWin = 64; constexpr uint32_t kAhead = 256; }

void Rudp::open(int fd, const std::string& ip, int port, double now) {
  fd_ = fd;
  uint32_t a = 0;
  uint16_t p = 0;
  if (parseEp(ip + ":" + std::to_string(port), a, p)) { rip_ = a; rport_ = p; }
  else dead_ = true;
  conn_ = false;
  t0_ = lastRx_ = lastTx_ = now;
  lastProbe_ = -10;
}

void Rudp::close() {
  if (fd_ >= 0) {
    if (conn_ && !dead_) { sendPkt('F', 0, ""); sendPkt('F', 0, ""); }
    ::close(fd_);
  }
  fd_ = -1;
  conn_ = false;
  dead_ = true;
  win_.clear();
  out_.clear();
  ooo_.clear();
}

void Rudp::sendPkt(char type, uint32_t seq, const std::string& payload) {
  if (fd_ < 0 || !rip_) return;
  std::string s(1, type);
  be32(s, seq);
  be32(s, expect_);
  s += payload;
  sendTo(fd_, rip_, rport_, s.data(), s.size());
}

void Rudp::feed(const uint8_t* d, size_t n, uint32_t ip, uint16_t port, double now) {
  if (n < 9 || !rip_ || ip != rip_ || dead_) return;
  char t = static_cast<char>(d[0]);
  if (t != 'P' && t != 'D' && t != 'A' && t != 'F') return;
  rport_ = port;  // el NAT puede haber cambiado el puerto de origen
  lastRx_ = now;
  if (t == 'F') { dead_ = true; return; }
  if (!conn_) {
    conn_ = true;
    sendPkt('P', 0, "");
  }
  const uint32_t seq = rd32(d + 1), ack = rd32(d + 5);
  const auto gotIt = [&](Seg& g) {
    if (g.acked) return;
    g.acked = true;
    if (g.tries) return;  // lo reenviado no sirve para medir: no se sabe a qué copia contesta
    const double rtt = now - g.sent;
    if (srtt_ <= 0) { srtt_ = rtt; rttvar_ = rtt * 0.5; }
    else { rttvar_ += (std::fabs(rtt - srtt_) - rttvar_) * 0.25; srtt_ += (rtt - srtt_) * 0.125; }
  };
  if (t == 'A' && n >= 17) {  // además de «hasta aquí», los 64 siguientes que ya tiene: se sabe cuáles faltan sin esperar al plazo
    const uint64_t bits = static_cast<uint64_t>(rd32(d + 9)) << 32 | rd32(d + 13);
    for (Seg& g : win_) if (g.seq > ack && g.seq - ack <= 64 && bits >> (g.seq - ack - 1) & 1u) gotIt(g);
  }
  while (!win_.empty() && win_.front().seq < ack) { gotIt(win_.front()); win_.pop_front(); }
  int later = 0;
  for (auto it = win_.rbegin(); it != win_.rend(); ++it) {  // faltan y han llegado dos posteriores: perdido (se reenvía una vez; si se pierde otra, el plazo)
    if (it->acked) ++later;
    else if (later >= 2 && it->tries == 0) resend(*it, now);
  }
  if (t == 'D') {
    if (seq == expect_) {
      in_.append(reinterpret_cast<const char*>(d + 9), n - 9);
      ++expect_;
      for (auto it = ooo_.begin(); it != ooo_.end() && it->first <= expect_; it = ooo_.erase(it))
        if (it->first == expect_) { in_ += it->second; ++expect_; }
    } else if (seq > expect_ && seq - expect_ < kAhead) {
      ooo_.emplace(seq, std::string(reinterpret_cast<const char*>(d + 9), n - 9));
    }
    uint64_t bits = 0;
    for (const auto& [q, data] : ooo_) if (q > expect_ && q - expect_ <= 64) bits |= uint64_t{1} << (q - expect_ - 1);
    std::string sack;
    be32(sack, static_cast<uint32_t>(bits >> 32));
    be32(sack, static_cast<uint32_t>(bits));
    sendPkt('A', 0, sack);
  }
}

void Rudp::resend(Seg& s, double now) {
  sendPkt('D', s.seq, s.data);
  s.sent = lastTx_ = now;
  ++s.tries;
}

void Rudp::poll(double now) {
  if (fd_ < 0 || dead_) return;
  if (!conn_) {
    if (now - lastProbe_ > 0.2) { sendPkt('P', 0, ""); lastProbe_ = now; lastTx_ = now; }
    if (now - t0_ > 15) dead_ = true;
    return;
  }
  while (win_.size() < kWin && !out_.empty()) {
    Seg s{nextSeq_++, out_.substr(0, kSeg), now};
    out_.erase(0, std::min(kSeg, out_.size()));
    sendPkt('D', s.seq, s.data);
    win_.push_back(std::move(s));
    lastTx_ = now;
  }
  const double rto = srtt_ > 0 ? std::min(0.6, std::max(0.08, srtt_ + 4 * rttvar_)) : 0.25;
  for (Seg& g : win_) if (!g.acked && now - g.sent > std::min(1.0, rto * (1.0 + 0.5 * std::max(0, g.tries - 1)))) resend(g, now);
  if (now - lastTx_ > 1.5) { sendPkt('P', 0, ""); lastTx_ = now; }
  if (now - lastRx_ > 12) dead_ = true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Anfitrión
// ---------------------------------------------------------------------------------------------------------------------
struct InetHost::Peer {
  std::string cid, cep;
  int ufd = -1, tfd = -1;
  Stun stun;
  Rudp r;
  bool okSent = false, opened = false;
  double t0 = 0;
  std::string tcpOut;
  ~Peer() {
    if (tfd >= 0) ::close(tfd);
    if (r.fd() >= 0) r.close();
    else if (ufd >= 0) ::close(ufd);
  }
};

InetHost::InetHost() = default;
InetHost::~InetHost() { stop(); }

bool InetHost::start(int lanPort, std::string& err, const std::string& name) {
  stop();
  lanPort_ = lanPort;
  name_ = name;
  code_.clear();
  for (int i = 0; i < 6; ++i) code_ += static_cast<char>('0' + rng()() % 10);
  if (!mq_.start(inetBrokers(), "avh" + randHex(10))) { err = "No se pudo contactar con el servidor de salas"; st_ = Failed; status_ = err; return false; }
  mq_.subscribe(std::string(kRoomTopic) + code_ + "/in");
  st_ = Working;
  status_ = "Abriendo la sala...";
  return true;
}

void InetHost::stop() {
  peers_.clear();
  mq_.close();
  st_ = Idle;
}

int InetHost::peers() const {
  int n = 0;
  for (const auto& p : peers_) n += p->r.connected();
  return n;
}

void InetHost::onMsg(const std::string& payload, double now) {
  json j = json::parse(payload, nullptr, false);
  if (!j.is_object() || jstr(j, "t") != "join") return;
  std::string cid = jstr(j, "cid"), ep = jstr(j, "ep");
  uint32_t ip = 0;
  uint16_t port = 0;
  if (cid.empty() || cid.size() > 32 || cid.find_first_not_of("0123456789abcdef") != std::string::npos || !parseEp(ep, ip, port)) return;
  for (auto& p : peers_)
    if (p->cid == cid) { p->okSent = false; return; }  // petición repetida: se reenvía el «ok»
  if (peers_.size() >= static_cast<size_t>(kMaxPlayers)) return;
  auto p = std::make_unique<Peer>();
  p->cid = cid;
  p->cep = ep;
  p->t0 = now;
  p->ufd = udpSocket();
  if (p->ufd < 0) return;
  p->stun.start(p->ufd, inetStunServer(), now);
  peers_.push_back(std::move(p));
}

void InetHost::poll(double now) {
  if (st_ == Idle || st_ == Failed) return;
  mq_.poll(now);
  if (mq_.failed()) {
    if (st_ == Working) { st_ = Failed; status_ = "Sin conexión con el servidor de salas"; return; }
    // sala ya abierta: quien juega va directo por UDP y no necesita el servidor; se vuelve a él para que puedan entrar más
    if (now >= retryT_) { retryT_ = now + 5; mq_.reconnect(now); }
  }
  if (st_ == Working && mq_.ready()) { st_ = Ready; status_ = "Sala abierta. Código " + code_; }
  std::string t, m;
  while (mq_.next(t, m)) onMsg(m, now);
  for (size_t i = 0; i < peers_.size();) {
    Peer& p = *peers_[i];
    p.stun.poll(now);
    drain(p.ufd, p.stun, p.r, now);
    if (!p.opened && p.stun.failed()) { peers_.erase(peers_.begin() + static_cast<long>(i)); continue; }
    if (!p.opened) {
      uint32_t ip = 0;
      uint16_t port = 0;
      parseEp(p.cep, ip, port);
      p.r.open(p.ufd, epStr(ip, 0).substr(0, epStr(ip, 0).rfind(':')), port, now);
      p.opened = true;
    }
    if (p.stun.done() && !p.okSent && mq_.ready()) {
      json o{{"t", "ok"}, {"ep", p.stun.endpoint()}, {"name", name_}};
      mq_.publish(std::string(kRoomTopic) + code_ + "/out/" + p.cid, jdump(o));
      p.okSent = true;
    }
    p.r.poll(now);
    bool gone = p.r.dead();
    if (!gone && p.r.connected() && p.tfd < 0) {
      int fd = socket(AF_INET, SOCK_STREAM, 0);
      sockaddr_in a{};
      a.sin_family = AF_INET;
      a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
      a.sin_port = htons(static_cast<uint16_t>(lanPort_));
      if (fd < 0 || connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) { if (fd >= 0) ::close(fd); gone = true; }
      else { setNb(fd); int one = 1; setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one); p.tfd = fd; }
    }
    if (!gone && p.tfd >= 0 && !bridge(p.tfd, p.r, p.tcpOut)) gone = true;
    if (!gone && !p.r.connected() && now - p.t0 > 20) gone = true;
    if (gone) peers_.erase(peers_.begin() + static_cast<long>(i));
    else ++i;
  }
}

// ---------------------------------------------------------------------------------------------------------------------
// Cliente
// ---------------------------------------------------------------------------------------------------------------------
bool InetClient::start(const std::string& code, std::string& err) {
  stop();
  if (code.size() != 6 || code.find_first_not_of("0123456789") != std::string::npos) { err = "El código son 6 dígitos"; return false; }
  code_ = code;
  cid_ = randHex(12);
  ufd_ = udpSocket();
  lfd_ = socket(AF_INET, SOCK_STREAM, 0);
  if (ufd_ < 0 || lfd_ < 0) { err = "No se pudo abrir el socket"; stop(); return false; }
  int one = 1;
  setsockopt(lfd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  a.sin_port = 0;
  socklen_t al = sizeof a;
  if (bind(lfd_, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || listen(lfd_, 1) != 0 || getsockname(lfd_, reinterpret_cast<sockaddr*>(&a), &al) != 0) {
    err = "No se pudo abrir el puerto local";
    stop();
    return false;
  }
  lport_ = ntohs(a.sin_port);
  setNb(lfd_);
  t0_ = nowSec();
  if (!mq_.start(inetBrokers(), "avc" + cid_)) { err = "No se pudo contactar con el servidor de salas"; stop(); return false; }
  mq_.subscribe(std::string(kRoomTopic) + code_ + "/out/" + cid_);
  stun_.start(ufd_, inetStunServer(), t0_);
  st_ = Working;
  status_ = "Buscando la sala...";
  joinSent_ = punching_ = false;
  lastJoin_ = -10;
  return true;
}

void InetClient::stop() {
  if (tfd_ >= 0) ::close(tfd_);
  if (lfd_ >= 0) ::close(lfd_);
  if (r_.fd() >= 0) r_.close();
  else if (ufd_ >= 0) ::close(ufd_);
  tfd_ = lfd_ = ufd_ = -1;
  lport_ = 0;
  tcpOut_.clear();
  mq_.close();
  r_ = Rudp();
  st_ = Idle;
}

void InetClient::poll(double now) {
  if (st_ == Idle || st_ == Failed) return;
  auto fail = [&](const char* m) {
    status_ = m;
    if (tfd_ >= 0) { ::close(tfd_); tfd_ = -1; }
    st_ = Failed;
  };
  mq_.poll(now);
  if (mq_.failed() && !punching_) return fail("Sin conexión con el servidor de salas");
  stun_.poll(now);
  drain(ufd_, stun_, r_, now);
  if (stun_.failed()) return fail("No se pudo averiguar la dirección pública (STUN)");
  std::string t, m;
  while (mq_.next(t, m)) {
    json j = json::parse(m, nullptr, false);
    if (!j.is_object() || jstr(j, "t") != "ok" || punching_) continue;
    std::string ep = jstr(j, "ep");
    uint32_t ip = 0;
    uint16_t port = 0;
    if (!parseEp(ep, ip, port)) continue;
    r_.open(ufd_, epStr(ip, 0).substr(0, epStr(ip, 0).rfind(':')), port, now);
    punching_ = true;
    status_ = "Conectando con el anfitrión...";
  }
  if (!punching_) {
    if (mq_.ready() && stun_.done() && now - lastJoin_ > 2) {
      json o{{"t", "join"}, {"cid", cid_}, {"ep", stun_.endpoint()}};
      mq_.publish(std::string(kRoomTopic) + code_ + "/in", o.dump());
      lastJoin_ = now;
      joinSent_ = true;
    }
    if (now - t0_ > 20) return fail(joinSent_ ? "No se encontró la sala" : "Sin respuesta de los servidores");
    return;
  }
  r_.poll(now);
  if (r_.dead()) return fail(st_ == Ready ? "Conexión perdida" : "No se pudo perforar el NAT");
  if (!r_.connected()) return;
  if (st_ == Working) { st_ = Ready; status_ = "Conectado"; }
  if (tfd_ < 0) {
    int fd = accept(lfd_, nullptr, nullptr);
    if (fd >= 0) { setNb(fd); int one = 1; setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one); tfd_ = fd; }
  }
  if (tfd_ >= 0 && !bridge(tfd_, r_, tcpOut_)) fail("Conexión cerrada");
}

}  // namespace av::net
