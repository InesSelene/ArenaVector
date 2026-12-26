// Juego nativo (independiente de la plataforma): carga datos, simula a paso fijo y dibuja.
// N2: armas (WeaponState), disparo hitscan/proyectil contra el mapa y muñecos de prueba, arma en pantalla, recogida de armas, HUD.
#pragma once
#include <list>
#include <map>
#include <string>
#include <vector>

#include "collision.h"
#include "controller.h"
#include "data.h"
#include "ambience.h"
#include "attachments.h"
#include "audio.h"
#include "loadout.h"
#include "bots.h"
#include "model.h"
#include "soldier_rig.h"
#include "entities.h"
#include "fx.h"
#include "gltf_loader.h"
#include "hud.h"
#include "inet.h"
#include "nav.h"
#include "input.h"
#include "renderer.h"
#include "rules.h"
#include "settings.h"
#include "touch_layout.h"
#include "weapon.h"
#include "weather.h"
#include "lan.h"

namespace av {

/// Resultado de un rayo contra mapa + muñecos.
struct RayResult {
  enum Kind { None, World, Dummy, Actor } kind = None;
  float dist = 0;
  Vec3 normal;
  int dummy = -1;
  int actor = -1;   // combatiente alcanzado: 0 = jugador, 1.. = bots
  bool head = false;
  bool metal = false;   // impacto en el mapa: material metálico (sonido 'metal' en vez de 'wall')
};

/// Texto del HUD: mayúsculas sin acentos (menu_net.cpp).
std::string inetPlain(const std::string& s);

class Game {
 public:
  Game() = default;
  Game(const Game&) = delete;
  Game& operator=(const Game&) = delete;
  static constexpr float kBaseFov = 72.0f * kDeg;
  static constexpr int kMaxGrenades = 24, kMaxProjectiles = 12, kMaxDrops = 14, kMaxDummies = 8, kMaxBots = 2 * kTeamSize - 1, kMaxActors = kMaxBots + 1, kPlayerId = 0;

  /// Carga data/weapons.json y el mapa (CPU). No toca GL.
  bool loadData(const std::string& mapId, std::string& err);
  /// Crea los recursos GL (llamar con contexto activo; se puede repetir tras perder el contexto).
  bool initGL(int w, int h);
  void shutdownGL();
  void resize(int w, int h);
  void setQuality(Quality q) { renderer_.setQuality(q); }
  Quality quality() const { return renderer_.quality(); }
  /// Calidad recomendada por la plataforma tras detectar la GPU: se aplica si la calidad está en automático (o si la GPU no admite más).
  void setRecommendedQuality(int q);

  /// Avanza `dt` segundos de reloj (acumula y ejecuta pasos fijos de 1/60 s). Consume el movimiento de la vista y los flancos de `in`.
  void update(float dt, InputState& in);
  void render(const InputState& in);

  void respawn(int index);
  void placeAt(const Vec3& babylonPos, float yawDeg, float pitchDeg);  // para capturas de depuración
  /// Equipa `key` en la ranura actual con munición completa (capturas y pruebas). false si no existe.
  bool giveWeapon(const std::string& key);

  const WeaponTable& weapons() const { return weapons_; }
  const MapData& map() const { return map_; }
  Renderer& renderer() { return renderer_; }
  const PlayerState& player() const { return player_; }
  PlayerState& playerMut() { return player_; }  // pruebas
  size_t mapPickCount() const { return mapPickCount_; }
  const WeaponState& weapon() const { return wpn_; }
  const CollisionWorld& world() const { return world_; }
  WeaponState& weaponState() { return wpn_; }
  const std::vector<Dummy>& dummies() const { return dummies_; }
  std::vector<Dummy>& dummiesMut() { return dummies_; }
  const std::vector<PickSpot>& picks() const { return picks_; }
  int kills() const { return pv_.kills; }
  /// Lanza una granada (jugador = 0, bots = 1..). Pública para pruebas.
  void throwGrenade(int owner, const Vec3& o, const Vec3& v);   // con difusión por la red
  void throwGrenadeImpl(int owner, const Vec3& o, const Vec3& v);
  int grenadesLeft() const { return grenades_; }
  int liveGrenades() const { int n = 0; for (const Grenade& g : gren_) n += g.on; return n; }
  // --- partida: 6 contra 6 con bots (dificultad fija alta, sin selector) ---
  /// Equipo de un combatiente (0 = azul, 1 = rojo).
  int teamOf(int id) const { return id == kPlayerId ? pteam_ : bots_[(size_t)(id - 1)].team; }
  /// true si son compañeros (uno mismo no cuenta). Sin equipos (cliente de un anfitrión web) nadie lo es.
  bool friends(int a, int b) const { return teams_ && a != b && a >= 0 && b >= 0 && a < actorCount() && b < actorCount() && teamOf(a) == teamOf(b); }
  bool teamGame() const { return teams_; }
  int teamScore(int team) const { return teamScore_[team & 1]; }
  void setTeamScore(int team, int v) { teamScore_[team & 1] = v; }  // pruebas
  /// Equipo ganador de la última partida (-1 = empate).
  int winnerTeam() const { return resTeam_; }
  /// Jugadores y bots que hay ahora en un equipo.
  int teamCount(int team) const { int n = pteam_ == team; for (const Bot& b : bots_) n += !b.gone && b.team == team; return n; }
  /// Número de bots (0..11; por defecto 11, dos equipos de 6). Llamar antes de loadData.
  void setBots(int n) { botCount_ = n < 0 ? 0 : (n > kMaxBots ? kMaxBots : n); }
  /// Muñecos de prueba inmóviles en lugar de bots (--dummies).
  void setDummies(bool on) { useDummies_ = on; }
  const std::vector<Bot>& bots() const { return bots_; }
  std::vector<Bot>& botsMut() { return bots_; }
  const NavGraph& nav() const { return nav_; }
  const Vitals& vitals() const { return pv_; }
  Vitals& vitalsMut() { return pv_; }
  float gameTime() const { return time_; }
  // --- ritmo de la partida (game/game_match.cpp) ---
  float countdown() const { return freezeT_; }
  bool spawnShielded(int id) const;
  /// Cliente: ida y vuelta con el anfitrión en ms (0 = sin medir) y segundos sin noticias suyas.
  int netPing() const { return nPing_; }
  double netSilence() const { return nPongs_ ? std::max(0.0, net::nowSec() - nLastRx_) : 0.0; }
  /// Daño a un combatiente (0 = jugador). `from`: posición del atacante (indicador de dirección). Reglas de rules.h.
  void damageActor(int victim, float amt, int attacker, bool head, const Vec3& from, const char* weapon);
  Vitals& vitalsOf(int id) { return id == kPlayerId ? pv_ : bots_[(size_t)(id - 1)].vit; }
  Vec3 actorPos(int id) const { return id == kPlayerId ? player_.pos : bots_[(size_t)(id - 1)].ps.pos; }
  bool actorAlive(int id) const { return id == kPlayerId ? !pv_.dead : !bots_[(size_t)(id - 1)].vit.dead; }
  int actorCount() const { return 1 + (int)bots_.size(); }
  const char* actorName(int id) const { return id == kPlayerId ? "TU" : (bots_[(size_t)(id - 1)].nameBuf[0] ? bots_[(size_t)(id - 1)].nameBuf : bots_[(size_t)(id - 1)].name); }
  /// Ciclo día/noche y clima: fase inicial (0 = mediodía, 0.5 = medianoche; negativa = al azar según el reloj) y clima fijo ("" = automático).
  void setAmbience(float phase, const std::string& weather);
  const Ambience& ambience() const { return amb_; }
  float lookSensitivity = 0.0022f;  // rad por píxel
  /// Atuendo del combatiente `id` (0 = jugador).
  const Loadout& loadoutOf(int id) const { return id == kPlayerId ? lo_ : bots_[(size_t)(id - 1)].lo; }

  // --- menús y partida (game/menu.cpp) ---
  enum class Screen { Playing, Menu, Maps, Settings, Paused, Results, Customize, Armory, Multi, HudEdit };
  static constexpr int kKillLimit = 15;  // límite de bajas de la web (rules.js)
  Screen screen() const { return screen_; }
  void setScreen(Screen s) { screen_ = s; }
  /// Lee los ajustes guardados en `prefFile` (sobre `defaults`) y los aplica. Si prefFile está vacío no se guarda nada.
  void initSettings(const std::string& prefFile, const Settings& defaults);
  const Settings& settings() const { return set_; }
  /// Botón atrás / Esc: true si el juego lo consumió (pausa, vuelve de un submenú...). false = salir de la aplicación.
  bool handleBack();
  /// Empieza una partida nueva con el mapa elegido (puede recargar el mapa).
  bool startMatch();
  /// Termina la partida ya (capturas y pruebas): gana `winner` (0 = jugador).
  void endMatch(int winner);
  /// Reparte bajas de prueba para la captura de resultados.
  void debugScores();
  void debugMoment(const char* kind);   // capturas: cuenta | baja | muerte | protegido
  void drawTeamResults(float k);
  /// Editor de los controles táctiles (game/menu_touch.cpp): se abre desde Ajustes y desde la pausa.
  void openHudEdit(int selected = -1);
  void setTouchConfig(const std::string& text);   // capturas y pruebas
  const TouchConfig& touchConfig() const { return touchCfg_; }
  /// true cuando se pidió salir (atrás en el menú principal).
  bool wantsQuit() const { return quit_; }
  const std::string& mapId() const { return map_.id; }
  // --- personalización y armero (game/menu_custom.cpp) ---
  const CustomizeData& custom() const { return cdata_; }
  const AttachData& attach() const { return adata_; }
  const Loadout& loadout() const { return lo_; }
  /// Cambia el aspecto del jugador y lo guarda en los ajustes.
  void setLoadout(const Loadout& l);
  AttachCfg armoryCfg(const std::string& weapon) const;
  /// Cambia los accesorios de un arma: recalcula sus estadísticas, las guarda en los ajustes y la red lo difunde.
  void setArmoryCfg(const std::string& weapon, const AttachCfg& c);
  /// Armas del jugador (con accesorios aplicados); las de `weapons()` son las de fábrica que usan los bots.
  const WeaponTable& playerWeapons() const { return pw_; }
  /// Elige una pantalla de menú (capturas): categoría/arma/ranura iniciales opcionales.
  void openCustomize(int cat) { custCat_ = cat; screen_ = Screen::Customize; }
  void openArmory(const std::string& weapon, int slot);
  const std::string& playerName() const { return set_.name; }

  // --- red Wi-Fi (game/game_net.cpp; protocolo de plugins/lan) ---
  enum class NetRole { Off, Host, Client };
  struct NetRoom { std::string ip, name; int players = 0, max = 8, port = net::kTcpPort; };
  NetRole netRole() const { return nrole_; }
  bool netActive() const { return nrole_ != NetRole::Off; }
  /// CREAR PARTIDA: abre la sala (puerto TCP + baliza) con `bots` bots propios y pasa a la sala de espera. `port` 0 = efímero (pruebas).
  bool netHost(int bots, std::string& err, int port = net::kTcpPort, int beaconPort = net::kBeaconPort, bool loopback = false);
  /// Conecta con un anfitrión (IPv4 numérica). La unión se completa en update(): al llegar `welcome` se carga el mapa y se pasa a la sala de espera.
  bool netJoin(const std::string& ip, int port, std::string& err);
  /// Cierra la red y vuelve a una partida local.
  void netLeave();
  /// Anfitrión: empieza la partida con los jugadores conectados.
  bool netBegin();
  int netPort() const { return nhost_.port(); }
  bool netStarted() const { return nStarted_; }
  int netPlayers() const;   // personas en la sala (los bots no cuentan)
  /// Bots que pone el anfitrión ahora mismo: los elegidos en la sala sin pasar de 12 combatientes.
  int netBotTarget() const { return std::max(0, std::min(nHostBots_, 2 * kTeamSize - netPlayers())); }
  /// Sala de espera: cambia de equipo si hay sitio en el otro.
  void netSwitchTeam();
  size_t netBytesOut() const { return nhost_.bytesOut(); }
  const std::string& netError() const { return nErr_; }
  /// Búsqueda de salas en el Wi-Fi (baliza UDP). `on` false la detiene.
  bool netSearch(bool on, int port = net::kBeaconPort);
  int netRoomCount() const { return (int)ndisc_.rooms().size(); }
  NetRoom netRoom(int i) const;
  /// Gancho de la plataforma (Android): activar/desactivar el bloqueo multicast del Wi-Fi mientras se busca partidas.
  void setMulticastHook(void (*fn)(bool)) { mcHook_ = fn; }
  float roundTime() const { return roundT_; }
  /// Abre la pantalla Multijugador en una página (0 principal, 1 sala del anfitrión, 3 búsqueda, 4 IP); capturas y pruebas.
  void openMulti(int page, const std::string& ip = "");
  void setPlayerName(const std::string& n) { set_.name = n; }

  /// Rayo contra el mapa y los muñecos vivos.
  RayResult castRay(const Vec3& o, const Vec3& d, float maxDist, int exclude = -1) const;
  Vec3 aimDir() const;  // dirección de la mira (incluye el retroceso de la vista)
  Vec3 eye() const { Vec3 e = player_.eyePos(params_); e.y -= crouchK_ * 0.55f; return e; }  // agachado: la cámara baja 0,55 m (como la web)
  float crouchAmount() const { return crouchK_; }
  bool meleeing() const { return meleeT_ > 0; }

 private:
  void stepFixed(InputState& in, bool firstStep);
  void renderFrame(const InputState& in);
  // --- suavizado: la simulación va a 60 pasos fijos y la pantalla a su ritmo (60, 90, 120...): se dibuja entre los dos últimos pasos ---
  struct Prev { Vec3 player, bot[kMaxBots], proj[kMaxProjectiles], gren[kMaxGrenades]; float crouch = 0, botYaw[kMaxBots] = {}; };
  Prev prev_;                       // posiciones antes del último paso
  void savePrev();
  void swapInterp(bool on);         // on: pone las posiciones intermedias para dibujar; off: devuelve las reales
  Prev real_;
  float realTime_ = 0;
  void fireShot();
  void spawnProjectile(const Vec3& o, const Vec3& dir);
  void spawnProjectileImpl(int owner, const Vec3& o, const Vec3& dir, const WeaponDef* def);
  void updateProjectiles(float dt);
  void explode(const Projectile& p, const Vec3& c);
  // --- sonido (game_sound.cpp): mismos disparadores que la web ---
  float volAt(const Vec3& p) const;                       // volAt() de Game.js: 1 - distancia/70 a la cámara
  void boomFx(const Vec3& c, float radius);               // fx_.boom + audio 'boom' por distancia + zumbido si está cerca
  void shotSound(const WeaponDef& d, float vol, bool supp, bool forceShot = false);
  void reloadSounds(float prev, float cur);               // etapas de la recarga del arma en mano (las del viewmodel de la web)
  void remoteReloadSounds(Bot& b, float prevT);
  void uiSound(int id, int kind, bool sel);
  int shotN_ = 0, shellN_ = -1;
  float prevRl_ = 0;
  bool rlPartial_ = false;
  // --- granadas (game_grenade.cpp) ---
  void updateGrenades(float dt);
  void explodeGrenade(const Grenade& g);
  bool botThrowGrenade(Bot& b, int id, const Vec3& tgt, float td, const Vec3& eye);
  void drawGrenades(const Vec3& eye);
  bool damageDummy(int i, float dmg, bool head);
  void updatePickups(float dt, InputState& in, bool pressPickup);
  void spawnDrop(const WeaponSlot& s);
  void spawnDropAt(const WeaponSlot& s, const Vec3& pos);
  void setupObjects();
  // --- bots (game_bots.cpp) ---
  void setupBots();
  void stepBots(float dt);
  void botThink(Bot& b, int id, float dt);
  void respawnActor(int id);
  int pickSpawnFor(int id);
  Vec3 spawnPosFor(int id, int spawn) const;   // el punto o, si está ocupado, un hueco libre a su lado
  void computeSides();                         // reparte los SPAWNS del mapa entre los dos equipos
  void initOwnBot(Bot& b, int slot, int team);
  int addOwnBot(int team);                     // ocupa un puesto libre en plena partida; devuelve el combatiente o -1
  Vec3 teamColor(int team) const { return team == 0 ? Vec3{0.12f, 0.36f, 0.95f} : Vec3{0.88f, 0.13f, 0.11f}; }
  void killActor(int victim, int attacker, bool head, const char* weapon);
  void botFall(Bot& b, int attacker);              // dirección de caída del soldado al morir (lejos del tirador, sin atravesar paredes)
  void botHitSide(Bot& b, const Vec3& from);         // lado del golpe para la reacción del torso
  bool los(const Vec3& a, const Vec3& b) const;
  void botShoot(Bot& b, int id);
  void botGrant(Bot& b, int pick);
  bool botSetGoal(Bot& b, int gi);
  int botStartNode(const Bot& b);
  bool botFollow(Bot& b, float out[2], bool replanned = false);
  void botChooseGoal(Bot& b, int id);
  int botFindCover(const Bot& b, const Vec3& threat);
  int botFlankNode(const Bot& b, const Vec3& ls);
  void botListen(Bot& b, int id);
  void botReposition(Bot& b);
  void botUnstick(Bot& b, bool hasTgt);
  void botSafe(const Bot& b, float& wx, float& wz, float dist, bool slide = true) const;
  void botAlert(Bot& b, const Vec3& from);
  void drawBot(const Bot& b, int bi);
  static void setSoldierLook(Renderer& r, const Loadout& lo);
  void addFeed(const char* text);
  bool applyPads(PlayerState& s);
  float rnd() { return brng_.uni(); }
  float rr(float a, float b) { return a + (b - a) * brng_.uni(); }
  void setTip(const char* msg);

  WeaponTable weapons_;
  MapData map_;
  GltfScene scene_;
  CollisionWorld world_;
  ControllerParams params_;
  PlayerState player_;
  Renderer renderer_;
  WeaponState wpn_;
  WeaponEvents ev_;
  Fx fx_;
  Ambience amb_;
  Weather weather_;
  float ambPhase_ = -1;
  std::string ambWeather_;
  std::vector<Dummy> dummies_;
  std::vector<PickSpot> picks_;
  Projectile proj_[kMaxProjectiles];
  Grenade gren_[kMaxGrenades];
  int grenades_ = 2;      // granadas del jugador
  float crouchK_ = 0;     // 0..1 agachado suavizado
  float meleeT_ = 0;      // >0: golpe de cuchillo en curso (la web: 0,55 s; el golpe cae a 0,3 s)
  bool meleeDone_ = false;
  void doMelee();
  float throwT_ = 0;      // >0: animación de lanzar en curso (la granada sale al llegar a 0)
  float acc_ = 0, time_ = 0, fov_ = kBaseFov, flashT_ = 0, flashRot_ = 0, hitT_ = 0, killT_ = 0, tipT_ = 0, pickCd_ = 0, ammoReq_ = 0, fps_ = 60;
  bool hitHead_ = false, enemyAimed_ = false;
  int nearPick_ = -1, spawnIndex_ = 0;
  NavGraph nav_;
  std::vector<Bot> bots_;
  int botCount_ = kMaxBots;
  bool teams_ = true;
  int pteam_ = 0, teamScore_[2] = {0, 0}, resTeam_ = -1;
  std::vector<int> spawnSide_;   // equipo de cada SPAWN del mapa
  float kickUntil_ = 0;          // hasta este instante todos aparecen en su mitad (comienzo de ronda)
  bool useDummies_ = false;
  Vitals pv_;
  Rng brng_;
  float lastShot_[kMaxActors] = {};   // reloj de partida del último disparo de cada combatiente (los bots oyen)
  struct HitInd { Vec3 from; float t = 0; };
  HitInd hitInd_[4];
  int hitIndN_ = 0;
  float hurtFlash_ = 0, deadT_ = 0;
  struct Feed { char text[48] = ""; float t = 0; bool kill = false, head = false, me = false; char killer[20] = "", victim[20] = "", icon[16] = ""; int kt = -1, vt = -1; };
  // --- ritmo de la partida (game_match.cpp) ---
  struct DmgBy { float amt = 0, t = -99; };
  DmgBy dmgBy_[kMaxActors][kMaxActors];   // [víctima][atacante]: para las asistencias
  float freezeT_ = 0, spawnAt_[kMaxActors] = {}, medalT_ = 0, annT_ = 0, annPrevT_ = 600, lastKillT_ = -99;
  int lastCount_ = 0, streak_ = 0, multi_ = 0, killerId_ = -1, annLead_ = 0, annTone_ = 0, annTop_ = 0;
  char medal_[32] = "", medalSub_[24] = "", ann_[48] = "", killerName_[20] = "", killerWpn_[32] = "";
  void startCountdown(float sec);
  void matchSpawned(int id);
  void noteDamage(int victim, int attacker, float amt);
  unsigned giveAssists(int victim, int attacker);
  void matchKill(int victim, int attacker, bool head, const char* weapon, bool iAssist);
  void medal(const char* title, const char* sub);
  void announce(const char* text, int tone);   // tone: 1 a favor, -1 en contra, 0 neutro
  void stepMatch(float dt);
  Feed feed_[4];
  bool nAmbOk_ = false;                   // cliente: ambiente recibido del anfitrión (se reaplica al recargar el mapa)
  float nAmbP_ = 0, nAmbT_ = 0;
  uint32_t nAmbS_ = 0;
  int dropCtr_ = 0;
  float pickReqT_ = 0;
  bool sentAds_ = false, sentRel_ = false;
  PickSpot* addDrop(const WeaponDef* d, int ammo, int reserve, const Vec3& pos, const char* id);
  void pickConsumed(int idx);                       // anfitrión: difunde `pk`/`dropgone`
  void netGrantPick(int actor, int conn, const nlohmann::json& j);
  void netPickMsg(const std::string& t, const nlohmann::json& j);   // cliente: pk, drop, dropgone, got
  void netBroadcastDrop(const PickSpot& s);
  size_t mapPickCount_ = 0;  // las primeras entradas de picks_ son del mapa; después, hasta kMaxDrops soltadas
  char tip_[64] = "";
  char prompt_[96] = "";
  bool hasPrompt_ = false;
  Vec3 muzzle_;
  bool glReady_ = false;
  // --- menús ---
  Screen screen_ = Screen::Playing, settingsBack_ = Screen::Menu;
  Settings set_;
  std::string prefFile_;
  // --- red (game_net.cpp) ---
  net::LanHost nhost_;
  net::LanClient ncli_;
  net::InetHost ihost_;    // sala por Internet (código de 6 dígitos): puentea a nhost_
  net::InetClient icli_;   // unión por código: ofrece un puerto local para ncli_
  bool keepInet_ = false;
  net::LanDiscovery ndisc_;
  NetRole nrole_ = NetRole::Off;
  char myNid_[12] = "h";
  bool nStarted_ = false, roundOver_ = false;
  std::string nErr_, nRoom_, nMap_;
  float nErrT_ = 0, nSendT_ = 0, nPsT_ = 0, nEndT_ = 0, roundT_ = 600, nFallCd_ = 0, nHelloT_ = 0;
  NetClock hostClock_;                      // cliente: reloj del anfitrión
  int nSpawnN_ = 0, nPing_ = 0;             // cliente: nº de aparición propia y ping
  bool nPongs_ = false;                     // cliente: el anfitrión contesta a `ping`
  double nLastRx_ = 0, nNextPing_ = 0, nLastUpd_ = 0;
  int nHostBots_ = kMaxBots, nMulti_ = 0;   // nMulti_: página de la pantalla Multijugador (menu_net.cpp)
  std::string ipText_;
  void (*mcHook_)(bool) = nullptr;
  InputState idle_;
  Vec3 shotEnd_[8];
  int shotEndN_ = 0;
  void netUpdate(float dt);
  void netHostMsg(int conn, const nlohmann::json& j);
  void netClientMsg(const nlohmann::json& j);
  void netHello(int conn, const nlohmann::json& d);
  void netLoseConn(int conn);
  int netHumans(int team) const;
  void netTeamScore(const nlohmann::json& j);
  void netSetTeam(int actor, int team);
  int netAddRemote(const char* nid, const std::string& name, const Loadout& lo, int conn);
  int netActorOf(const char* nid) const;
  const char* netNidOf(int actor) const { return actor == kPlayerId ? myNid_ : bots_[(size_t)(actor - 1)].nid; }
  void netSendAll(const nlohmann::json& j, int except = -1);   // anfitrión: a todos; cliente: al anfitrión
  void netState();
  void netSendPs();
  void netSendShot(const WeaponDef* d, const float acc[kMaxActors], const bool head[kMaxActors], bool melee);
  void netFx(int actor, const WeaponDef& d, const Vec3& muzzle, const Vec3* ends, int n);
  void netSpawned(int actor);
  void netSendSpawns();
  void netOnKill(int victim, int attacker, bool head, const char* weapon, unsigned assists);
  void netSnap(Bot& b, NetClock& clk, const nlohmann::json& j);
  void netAlive(double now);   // `ping`, silencio y conexiones caídas
  void netEnded(int winner);
  void netNewRound();
  void stepRemote(Bot& b, int id, float dt);
  void simIdle(float dt);
  bool loadMapFor(const std::string& id);
  bool startMatchOn(const std::string& id);
  TouchConfig touchCfg_;            // controles táctiles del jugador (Settings::hud)
  Screen hudBack_ = Screen::Settings;
  Insets insets_;
  TouchHud ed_;                     // disposición que enseña el editor
  int edSel_ = -1;                  // elemento elegido (TouchBtn o kTouchJoy; -1 = todos)
  bool edDrag_ = false, edMoved_ = false;
  float edDX_ = 0, edDY_ = 0, edX0_ = 0, edY0_ = 0;
  void layoutHudEdit();  // menu_touch.cpp
  void drawHudEdit();
  void hudEditInput(const InputState& in);
  bool hudEditAction(int id);
  void saveTouchConfig();
  void layoutMulti();    // menu_net.cpp
  void drawMulti();
  void drawRoomTeams(float k, float y0);
  bool multiAction(int id);
 public:
  enum UiKind { KBtn = 0, KRow, KTab, KChip, KSwatch, KWeapon, KOpt, KText, KGhost, KHit };
  struct UiBtn { float x = 0, y = 0, w = 0, h = 0; const char* label = ""; int id = 0; bool sel = false; bool swatch = false; unsigned rgb = 0; int kind = KBtn; const char* sub = ""; const char* icon = ""; };
 private:
  UiBtn ui_[48];
  int uiN_ = 0;
  float menuT_ = 0;
  Screen lastScr_ = Screen::Playing;      // transiciones de pantalla (fundido del velo y deslizamiento del contenido)
  float scrT0_ = -10, pressT_ = -10;
  int pressId_ = -1, menuSel_ = 0;
  float lastDrawT_ = 0;
  float rowAnim_[8] = {1, 0, 0, 0, 0, 0, 0, 0};   // intensidad (0..1) de la barra de cada fila del menú: se acerca a la elegida en ~0,12 s como el `transition` del CSS
  float camR_ = 4.2f, camFree_ = 100, camY_ = 0.9f, camX_ = 2.2f, camT_ = 0;   // órbita suavizada (radio, altura del objetivo, desplazamiento lateral)
  bool sceneOrbit() const { return menuOrbit() || screen_ == Screen::Customize; }
  bool menuOrbit() const { return screen_ == Screen::Menu || screen_ == Screen::Maps || (screen_ == Screen::Settings && settingsBack_ == Screen::Menu); }
  void menuCamera(CameraView& cam);   // órbita del menú web (ArcRotateCamera alrededor del soldado)
  struct ResultRow { const char* name = ""; int kills = 0, deaths = 0, assists = 0, team = 0; bool me = false; };
  bool iWon() const { return teams_ ? resTeam_ == pteam_ : resWinner_ == kPlayerId; }
  ResultRow res_[kMaxActors];
  int resN_ = 0, resWinner_ = 0, pendingWinner_ = -1;
  bool quit_ = false;
  void layoutUi();
  void layoutCustom();   // menu_custom.cpp: botones de Personalizar / Armero
  void drawCustom();     // menu_custom.cpp: textos, barras y adornos de esas pantallas
  void drawPreview3D(const CameraView& cam);  // soldado / arma que giran en el centro de esas pantallas
  bool customAction(int id);
  void uiAction(int id);
  void drawUi();
  void applySettings(bool save);
  int recQuality_ = -1;  // calidad recomendada para esta GPU (-1 = sin detectar)
  // --- modelos .glb (armas y soldado) ---
  std::vector<WeaponModel> wmods_;
  std::vector<WeaponModel> wlods_;  // data/weapons/lod/*.glb (tercera persona)
  WeaponModel shop_;  // taller del Armero (data/ui/workshop.glb)
  WeaponModel hands_[3];
  int tracerN_ = 0;  // cuenta de balas para las trazadoras (1 de cada 3)  // manos de la vista en primera persona (data/weapons/hands/*.glb)
  SoldierModel soldier_;
  bool soldierOk_ = false;
  SoldierRig rigs_[kMaxBots];
  SoldierOut sout_;
  int botGpu_[kMaxBots] = {};
  int botFarGpu_[kMaxBots] = {};  // el mismo atuendo con pocos triángulos (LOD 0), para soldados lejanos
  int botLod_ = -1;
  const WeaponModel* wmodel(const WeaponDef* d) const;
  /// Versión ligera del arma (tercera persona); `fallback` si no hay.
  const WeaponModel* wmodelLod(const WeaponDef* d, const WeaponModel* fallback) const;
  /// Arma de fábrica con las piezas de los accesorios `c` (caché con desalojo; el puntero vale hasta el siguiente cuadro).
  const WeaponModel* wmodelFor(const WeaponDef* d, const AttachCfg& c);
  const WeaponModel* wmodelPlayer(const WeaponDef* d) { return d ? wmodelFor(d, armoryCfg(d->key)) : nullptr; }
  WeaponAtt att_;
  struct WmCache { std::string key; AttachCfg cfg; WeaponModel wm; long used = 0; };
  std::list<WmCache> wcache_;
  long wcTick_ = 0;
  void uploadModels();
  void rebuildBotModels();
  float botDead_[kMaxBots] = {};
  // --- personalización y armas del jugador ---
  CustomizeData cdata_;
  AttachData adata_;
  Loadout lo_;
  std::map<std::string, AttachCfg> arm_;
  WeaponTable pw_;                  // copia de weapons_ con los accesorios del jugador (los punteros de wpn_ apuntan aquí)
  Loadout botLoBuilt_[kMaxBots + 1];  // atuendo con el que se construyó cada modelo (el último = vista previa)
  bool botLoValid_[kMaxBots + 1] = {};
  int prevGpu_ = -1;
  SoldierRig prevRig_;
  int custCat_ = 0, armWeapon_ = 0, armSlot_ = 0;
  int armView_ = 2, armTarget_ = 0;       // Armero: vista (0 inicio con tarjetas, 1 elegir arma, 2 mesa de trabajo) y ranura que se edita (0 principal, 1 secundaria)
  float tabScroll_ = 0;                   // Personalizar: desplazamiento de la fila de pestañas
  // arrastre de la fila de pestañas con el dedo: franja de las pestañas (la escribe layoutUi), inicio, inercia y si ya se movió
  float tabX0_ = 0, tabY0_ = 0, tabS0_ = 0, tabMax_ = 0, tabVel_ = 0, tabLastX_ = 0;
  float tabStrip_[4] = {0, 0, 0, 0};      // x0, y0, x1, y1
  // Personalizar: el soldado se gira arrastrando el dedo por su lado de la pantalla
  bool spinDrag_ = false, spinMoved_ = false; float spinX0_ = 0, spinY0_ = 0, spin0_ = 0, custSpin_ = 0, spinVel_ = 0, spinLastX_ = 0;
  bool tabDrag_ = false, tabMoved_ = false, tabManual_ = false;
  std::string loadoutKey(int slot) const;  // arma elegida para la ranura 0 (principal) / 1 (secundaria)
  void refreshPlayerWeapons();
  const WeaponDef* pdef(const WeaponDef* base) const { return base ? pw_.find(base->key) : nullptr; }
  void loadPersonalization();
  void saveJson();
  void fillPal(ModelPal pal[8], const Loadout& lo, int team = -1) const;   // team >= 0: armadura primaria del color del equipo
};

}  // namespace av
