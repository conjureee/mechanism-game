// PhysicsWorld: interfejs mechaniki brył sztywnych.

#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "core/Vec2.h"
#include "sim/Materials.h"

namespace sim {

// Wszystkie bryły są wyciągnięte w głąb ekranu na tę grubość (kulka to prawdziwa sfera).
constexpr float kDepth = 0.02f;

struct BodyRef {
  uint32_t raw = 0xffffffffu;  // JPH::BodyID::GetIndexAndSequenceNumber()
};
// Świat jako druga strona więzi; ta sama wartość co nieważny BodyID Jolta.
inline constexpr BodyRef kWorldBody{0xffffffffu};
struct AxleRef {
  int index = -1;
};
struct SliderRef {
  int index = -1;
};
struct PinRef {
  int index = -1;
};
struct AxleDisc {
  float radius;
  Vec2 offset;
  MaterialId material;
};
struct AxleBox {
  Vec2 halfExtents;
  Vec2 offset;
  float angle;
  MaterialId material;
};
// Oś: jedno ciało ze wszystkimi częściami współosiowymi, na zawiasie w `pivot` do świata
// albo do bryły `carrier`.
struct AxleDesc {
  Vec2 pivot;
  std::vector<AxleDisc> discs;
  std::vector<AxleBox> boxes;
  float extraInertia = 0.f;  // np. wirnik silnika, kg·m²
  BodyRef carrier = kWorldBody;
  int layer = 1;  // warstwa kolizji: 0 tył, 1 środek, 2 przód
};

// Bryła na prowadnicy (sprężyna z płytką, tłok): ruch tylko wzdłuż `axis`, w granicach
// [minOffset, maxOffset] od położenia startowego. stiffness > 0, sprężyna ciągnie do położenia 0.
struct SliderDesc {
  Vec2 start{};             // środek bryły na starcie
  Vec2 halfExtents{0.02f, 0.02f};
  float angle = 0.f;        // obrót bryły w płaszczyźnie
  Vec2 axis{0.f, 1.f};      // kierunek ruchu (jednostkowy)
  float minOffset = 0.f, maxOffset = 0.f;
  float stiffness = 0.f;    // N/m
  float damping = 0.f;      // N·s/m
  MaterialId material = MaterialId::Steel;
  BodyRef carrier = kWorldBody;  // prowadnica przymocowana do tej bryły
  int layer = 1;
};

// Część bryły maszyny. Położenie i kąt w układzie bryły. radius > 0: dysk, inaczej pudełko `half`.
struct BodyShape {
  Vec2 offset;
  Vec2 half;
  float radius = 0;
  float angle = 0;
  float mass;  // kg; dla bryły statycznej może być 0
  MaterialId material;
};
// Części skręcone w jedną bryłę złożoną.
struct MachineBodyDesc {
  Vec2 origin;
  std::vector<BodyShape> shapes;
  bool isStatic = false;
  int layer = 1;  // 0 tył, 1 środek, 2 przód. Dotyczy też bryły zakotwionej: tylko teren (addStaticBox) łapie każdą warstwę.
};

// Mechanika brył: Jolt w trybie Plane2D. Jolt nie wycieka poza ten plik nagłówkowy.
class PhysicsWorld {
public:
  PhysicsWorld();
  ~PhysicsWorld();
  PhysicsWorld(const PhysicsWorld&) = delete;
  PhysicsWorld& operator=(const PhysicsWorld&) = delete;

  BodyRef addStaticBox(Vec2 center, Vec2 halfExtents, float angleRad, MaterialId);
  // Warstwy 0, 1, 2: bryły różnych warstw się nie zderzają, teren zderza się ze wszystkimi. Inna warstwa: invalid_argument.
  BodyRef addBall(Vec2 center, float radius, MaterialId, int layer = 1);
  BodyRef addBox(Vec2 center, Vec2 halfExtents, float angleRad, MaterialId, int layer = 1);  // swobodny klocek (ciężarek)
  SliderRef addSlider(const SliderDesc&);
  float sliderOffset(SliderRef) const;  // przesunięcie wzdłuż osi od startu, względem nośnika
  BodyRef sliderBody(SliderRef) const;
  void applyTorque(BodyRef, float torqueNm);            // działa w najbliższym step(); kWorldBody: nic
  BodyRef addMachineBody(const MachineBodyDesc&);
  // Zawias w `point`. `b` może być kWorldBody. breakForceN <= 0: nie pęka. Spięte bryły się nie zderzają.
  PinRef addPin(BodyRef a, BodyRef b, Vec2 point, float breakForceN);
  float pinForce(PinRef) const;  // średnia z 3 kroków, N; po zerwaniu 0
  Vec2 pinForceDirection(PinRef) const;  // wersor siły więzi w świecie (średnia z 3 kroków); {0,0} bez obciążenia albo po zerwaniu
  float pinLimit(PinRef) const;           // siła zerwania, N (<= 0: nie pęka)
  bool pinBroken(PinRef) const;
  Vec2 pinPoint(PinRef) const;   // bieżące położenie, jedzie z bryłą `a` (przy świecie: z tą drugą)
  void disableCollision(BodyRef a, BodyRef b);
  AxleRef addAxle(const AxleDesc&);
  // Zazębienie: ω_b − Ω = −(ω_a − Ω)·z_a/z_b, gdzie Ω to prędkość kątowa wspólnego nośnika.
  // Zwraca false dla niepoprawnych argumentów, różnych nośników i osi w jednym punkcie.
  bool addGearMesh(AxleRef a, int teethA, AxleRef b, int teethB);
  void applyAxleTorque(AxleRef, float torqueNm);  // działa w najbliższym step()

  float axleRelativeOmega(AxleRef) const;  // ω_oś − ω_nośnik; tej prędkości potrzebuje silnik. Bez nośnika równa prędkości względem świata.
  float axleAngle(AxleRef) const;
  // Bezwładność widziana z tej osi przez wszystkie zazębione osie: Σ J_k·(ω_k/ω)².
  // Zakleszczony cykl przekładni (sprzeczne przełożenia) daje nieskończoność.
  float axleEffectiveInertia(AxleRef) const;
  Vec2 axlePivot(AxleRef) const;  // bieżące położenie osi
  BodyRef axleBody(AxleRef) const;
  BodyRef axleCarrier(AxleRef) const;
  // Zatrzymana przez płaszczyznę zatrzymania: stoi w miejscu, siły i momenty z apply* są pomijane.
  bool axleFrozen(AxleRef) const;
  Vec2 bodyPosition(BodyRef) const;
  float bodyAngle(BodyRef) const;

  // Czy w prostokącie jest jakieś ciało ruchome (swobodne albo część na osi), czujnik krańcówki.
  bool overlapsMoving(Vec2 center, Vec2 halfExtents) const;
  // Czujnik zamontowany na bryle, prostokąt obrócony o angleRad. Widzi warstwę bryły i teren, ale nie ją samą ani bryły,
  // z którymi się nie zderza (sworzeń, jej osie i prowadnice). Na ruchomej bryle widzi też ciała nieruchome, bo wózek
  // dojeżdża do ściany. Na zakotwionej: tylko ruchome.
  bool overlapsFromBody(BodyRef carrier, Vec2 center, Vec2 halfExtents, float angleRad) const;
  // Liczba podkroków Jolta na jeden step(); co najmniej 1. Strata energii na zawiasach maleje z dt.
  void setSubsteps(int n);
  // Tarcie lepkie w łożysku każdego sworznia: moment −c·Δω między spiętymi bryłami, c w N·m·s/rad (domyślnie 0).
  // Praca tego momentu trafia do pinFrictionJ(), więc mechanicalEnergy() + pinFrictionJ() jest stałe.
  void setPinDamping(double newtonMeterSecondsPerRad);
  double pinFrictionJ() const;  // energia rozproszona w łożyskach sworzni od startu, J
  void step(float dt);
  // Przyspieszenie ziemskie w dół, m/s²; domyślnie kGravity. Wywołać przed biegiem: dziennik energii bierze stan
  // początkowy z pierwszego kroku, a zmiana g w trakcie zmienia energię potencjalną skokowo.
  void setGravity(double metersPerS2);
  double gravity() const;
  // Płaszczyzna zatrzymania: ruchome bryły, które po kroku leżą poniżej y, zostają zdezaktywowane (prędkość zerowana,
  // pozycja przestaje się zmieniać), a ich wkład w mechanicalEnergy zostaje zamrożony na wartości z tej chwili. Zatrzymana
  // bryła nie zderza się z niczym i nie przyjmuje sił ani momentów, więc nic jej już nie obudzi.
  // Bryła spadająca w przepaść nie obciąża więc fizyki i nie zmienia bilansu. Domyślnie wyłączona.
  void setKillPlane(float y);
  // Σ ciał dynamicznych i osi: ½mv² + ½Iω² + m·g·y (środek masy, g z setGravity) + ½kx² sprężyn.
  double mechanicalEnergy() const;
  // Część kinetyczna tej energii (½mv² + ½Iω² ciał); zatrzymane bryły dają zero. Reszta to potencjalna i sprężysta.
  double kineticEnergy() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace sim
