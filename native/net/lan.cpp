#include "lan.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstring>

namespace av::net {

using nlohmann::json;

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

double nowSec() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

static void nonBlock(int fd) { const int f = fcntl(fd, F_GETFL, 0); fcntl(fd, F_SETFL, f | O_NONBLOCK); }
static void noDelay(int fd) { const int one = 1; setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one); }

/* ---------- línea ---------- */

void Line::close() {
  if (fd >= 0) ::close(fd);
  fd = -1; in.clear(); out.clear();
}

bool Line::pump(std::vector<std::string>& lines) {
  char buf[4096];
  bool open = true, ok = true;
  size_t total = 0;
  const auto split = [&] {  // saca de `in` las líneas completas
    size_t a = 0;
    for (;;) {
      const size_t e = in.find('\n', a);
      if (e == std::string::npos) break;
      if (e - a > kMaxLine) { ok = false; break; }
      size_t b = e;
      if (b > a && in[b - 1] == '\r') --b;
      if (b > a) lines.emplace_back(in, a, b - a);
      a = e + 1;
    }
    in.erase(0, a);
    return ok && in.size() <= kMaxLine;
  };
  // si el otro lado cerró, antes se entregan las líneas que mandó (p. ej. `full` seguido del cierre)
  for (;;) {
    const ssize_t n = ::recv(fd, buf, sizeof buf, 0);
    if (n > 0) {
      in.append(buf, (size_t)n);
      total += (size_t)n;
      if (in.size() > kMaxLine && !split()) return false;  // tras una pausa (carga, app en segundo plano) llega mucho junto: solo se corta si una línea no acaba
      if (total > 64 * kMaxLine) break;                    // lo demás, en el siguiente poll
      continue;
    }
    if (n == 0) { open = false; break; }
    if (errno == EINTR) continue;
    if (errno == EAGAIN || errno == EWOULDBLOCK) break;
    return false;
  }
  return split() && open;
}

bool Line::flush() {
  while (!out.empty()) {
    const ssize_t n = ::send(fd, out.data(), out.size(), MSG_NOSIGNAL);
    if (n > 0) { out.erase(0, (size_t)n); continue; }
    if (n < 0 && errno == EINTR) continue;
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return true;
    return false;
  }
  return true;
}

bool Line::put(const std::string& s) {
  if (s.empty() || s.size() > kMaxLine || out.size() > 256 * 1024) return false;
  out += s;
  out += '\n';
  return true;
}

/* ---------- direcciones ---------- */

static void interfaces(std::vector<unsigned>* bcast, std::string* ips) {
  ifaddrs* ifa = nullptr;
  if (getifaddrs(&ifa) != 0) return;
  for (ifaddrs* p = ifa; p; p = p->ifa_next) {
    if (!p->ifa_addr || p->ifa_addr->sa_family != AF_INET || !(p->ifa_flags & IFF_UP) || (p->ifa_flags & IFF_LOOPBACK)) continue;
    const unsigned ip = ((sockaddr_in*)p->ifa_addr)->sin_addr.s_addr;
    if (bcast && (p->ifa_flags & IFF_BROADCAST) && p->ifa_broadaddr) bcast->push_back(((sockaddr_in*)p->ifa_broadaddr)->sin_addr.s_addr);
    else if (bcast && p->ifa_netmask) bcast->push_back(ip | ~((sockaddr_in*)p->ifa_netmask)->sin_addr.s_addr);
    if (ips) {
      char b[INET_ADDRSTRLEN];
      inet_ntop(AF_INET, &ip, b, sizeof b);
      if (!ips->empty()) *ips += "  ";
      *ips += b;
    }
  }
  freeifaddrs(ifa);
}

std::string localIp() { std::string s; interfaces(nullptr, &s); return s; }

/* ---------- anfitrión ---------- */

bool LanHost::start(int port, const std::string& name, int max, std::string& err, int beaconPort, bool loopback) {
  stop();
  name_ = name; max_ = max < 2 ? 2 : (max > kMaxPlayers ? kMaxPlayers : max); sent_ = 0; bport_ = beaconPort; loop_ = loopback; players_ = 1;
  lfd_ = ::socket(AF_INET, SOCK_STREAM, 0);
  if (lfd_ < 0) { err = "no se pudo crear el socket"; return false; }
  const int one = 1;
  setsockopt(lfd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  sockaddr_in a{};
  a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_ANY); a.sin_port = htons((uint16_t)port);
  if (::bind(lfd_, (sockaddr*)&a, sizeof a) != 0 || ::listen(lfd_, kMaxClients) != 0) {
    err = std::string("no se pudo abrir el puerto: ") + std::strerror(errno);
    ::close(lfd_); lfd_ = -1;
    return false;
  }
  socklen_t L = sizeof a;
  getsockname(lfd_, (sockaddr*)&a, &L);
  port_ = ntohs(a.sin_port);
  nonBlock(lfd_);
  ufd_ = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (ufd_ >= 0) { setsockopt(ufd_, SOL_SOCKET, SO_BROADCAST, &one, sizeof one); nonBlock(ufd_); }  // sin baliza la sala sigue funcionando por IP
  bcast_.clear();
  interfaces(&bcast_, nullptr);
  nextBeacon_ = 0;
  return true;
}

void LanHost::stop() {
  for (Line& l : c_) l.close();
  if (lfd_ >= 0) ::close(lfd_);
  if (ufd_ >= 0) ::close(ufd_);
  lfd_ = ufd_ = -1;
  ev_.clear();
}

void LanHost::beacon() {
  if (ufd_ < 0) return;
  char b[200];
  json nm = name_;
  const int n = std::snprintf(b, sizeof b, "{\"game\":\"arenavector\",\"v\":1,\"name\":%s,\"players\":%d,\"max\":%d,\"port\":%d}", jdump(nm).c_str(), players_, max_, port_);
  if (n <= 0 || n >= (int)sizeof b) return;
  auto to = [&](unsigned addr) {
    sockaddr_in a{};
    a.sin_family = AF_INET; a.sin_addr.s_addr = addr; a.sin_port = htons((uint16_t)bport_);
    (void)::sendto(ufd_, b, (size_t)n, MSG_NOSIGNAL, (sockaddr*)&a, sizeof a);
  };
  to(htonl(INADDR_BROADCAST));
  for (unsigned x : bcast_) to(x);
  if (loop_) to(htonl(INADDR_LOOPBACK));
}

void LanHost::poll(double now) {
  if (lfd_ < 0) return;
  for (;;) {  // nuevos clientes
    const int fd = ::accept(lfd_, nullptr, nullptr);
    if (fd < 0) break;
    int slot = -1;
    for (int i = 0; i < kMaxClients && slot < 0; ++i) if (c_[i].fd < 0) slot = i;
    if (slot < 0) { ::close(fd); continue; }
    nonBlock(fd); noDelay(fd);
    c_[slot].fd = fd;
    ev_.push_back({Event::Join, slot, json()});
  }
  std::vector<std::string> lines;
  for (int i = 0; i < kMaxClients; ++i) {
    Line& l = c_[i];
    if (l.fd < 0) continue;
    lines.clear();
    bool ok = l.pump(lines);
    for (const std::string& s : lines) {
      json j = json::parse(s, nullptr, false);
      if (j.is_object()) ev_.push_back({Event::Data, i, std::move(j)});
    }
    if (ok) ok = l.flush();
    if (!ok) { l.close(); ev_.push_back({Event::Leave, i, json()}); }
  }
  if (now >= nextBeacon_) { nextBeacon_ = now + 1.0; beacon(); }
}

bool LanHost::next(Event& e) {
  if (ev_.empty()) return false;
  e = std::move(ev_.front());
  ev_.pop_front();
  return true;
}

void LanHost::send(int conn, const json& j) { if (has(conn)) sendRaw(conn, jdump(j)); }

void LanHost::sendRaw(int conn, const std::string& s) {
  if (!has(conn)) return;
  sent_ += s.size() + 1;
  if (!c_[conn].put(s)) { c_[conn].close(); ev_.push_back({Event::Leave, conn, json()}); }
}

void LanHost::broadcast(const json& j, int except) {
  const std::string s = jdump(j);
  for (int i = 0; i < kMaxClients; ++i) {
    if (c_[i].fd < 0 || i == except) continue;
    sent_ += s.size() + 1;
    if (!c_[i].put(s)) { c_[i].close(); ev_.push_back({Event::Leave, i, json()}); }
  }
}

void LanHost::kick(int conn) {
  if (!has(conn)) return;
  c_[conn].flush();
  c_[conn].close();
  ev_.push_back({Event::Leave, conn, json()});
}

/* ---------- cliente ---------- */

bool LanClient::connect(const std::string& ip, int port, std::string& err) {
  close();
  sockaddr_in a{};
  a.sin_family = AF_INET; a.sin_port = htons((uint16_t)port);
  if (inet_pton(AF_INET, ip.c_str(), &a.sin_addr) != 1) { err = "direccion no valida"; return false; }
  l_.fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (l_.fd < 0) { err = "no se pudo crear el socket"; return false; }
  nonBlock(l_.fd); noDelay(l_.fd);
  const int r = ::connect(l_.fd, (sockaddr*)&a, sizeof a);
  if (r != 0 && errno != EINPROGRESS) { err = std::strerror(errno); l_.close(); return false; }
  st_ = Connecting; t0_ = nowSec();
  return true;
}

void LanClient::close() {
  l_.close();
  st_ = Idle; dropped_ = false;
  in_.clear();
}

void LanClient::poll() {
  if (st_ == Connecting) {
    fd_set w;
    FD_ZERO(&w);
    FD_SET(l_.fd, &w);
    timeval tv{0, 0};
    if (::select(l_.fd + 1, nullptr, &w, nullptr, &tv) > 0) {
      int e = 0;
      socklen_t L = sizeof e;
      getsockopt(l_.fd, SOL_SOCKET, SO_ERROR, &e, &L);
      if (e == 0) st_ = Open; else { l_.close(); st_ = Closed; }
    } else if (nowSec() - t0_ > 6.0) { l_.close(); st_ = Closed; }  // tiempo de espera de conexión
  }
  if (st_ != Open) return;
  std::vector<std::string> lines;
  bool ok = l_.pump(lines);
  for (const std::string& s : lines) {
    json j = json::parse(s, nullptr, false);
    if (j.is_object()) in_.push_back(std::move(j));
  }
  if (ok) ok = l_.flush();
  if (!ok) { l_.close(); st_ = Closed; }
}

bool LanClient::next(json& j) {
  if (in_.empty()) return false;
  j = std::move(in_.front());
  in_.pop_front();
  return true;
}

void LanClient::send(const json& j) {
  if (st_ != Open && st_ != Connecting) return;
  if (!l_.put(jdump(j))) { l_.close(); st_ = Closed; }
}

/* ---------- descubrimiento ---------- */

bool LanDiscovery::start(int port, std::string& err) {
  stop();
  fd_ = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (fd_ < 0) { err = "no se pudo crear el socket"; return false; }
  const int one = 1;
  setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
#ifdef SO_REUSEPORT
  setsockopt(fd_, SOL_SOCKET, SO_REUSEPORT, &one, sizeof one);
#endif
  sockaddr_in a{};
  a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_ANY); a.sin_port = htons((uint16_t)port);
  if (::bind(fd_, (sockaddr*)&a, sizeof a) != 0) { err = std::string("no se pudo escuchar: ") + std::strerror(errno); ::close(fd_); fd_ = -1; return false; }
  nonBlock(fd_);
  rooms_.clear();
  return true;
}

void LanDiscovery::stop() {
  if (fd_ >= 0) ::close(fd_);
  fd_ = -1;
  rooms_.clear();
}

void LanDiscovery::poll(double now) {
  if (fd_ < 0) return;
  char buf[512];
  for (;;) {
    sockaddr_in from{};
    socklen_t L = sizeof from;
    const ssize_t n = ::recvfrom(fd_, buf, sizeof buf - 1, 0, (sockaddr*)&from, &L);
    if (n <= 0) break;
    json j = json::parse(buf, buf + n, nullptr, false);
    if (!j.is_object() || jstr(j, "game") != "arenavector") continue;
    Room r;
    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &from.sin_addr, ip, sizeof ip);
    r.ip = ip;
    r.name = jstr(j, "name", "Partida").substr(0, 40);
    r.players = jint(j, "players"); r.max = jint(j, "max", 8); r.port = jint(j, "port", kTcpPort);
    if (r.port < 1 || r.port > 65535 || r.max < 1 || r.max > 16 || r.players < 0) continue;
    r.seen = now;
    bool found = false;
    for (Room& o : rooms_) if (o.ip == r.ip && o.port == r.port) { o = r; found = true; break; }
    if (!found && rooms_.size() < 16) rooms_.push_back(r);
  }
  for (size_t i = 0; i < rooms_.size();) {
    if (now - rooms_[i].seen > 3.5) rooms_.erase(rooms_.begin() + (long)i); else ++i;
  }
}

}  // namespace av::net
