// Laufzeit-Stuetzen fuer den uebertragenen Cmajor-Code.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include <array>
#include <initializer_list>
#include <type_traits>
#include <algorithm>
namespace njofx {
using i64 = long long;
struct F2 { float v[2] { 0, 0 }; F2() = default; F2 (float a) : v { a, a } {} F2 (float a, float b) : v { a, b } {}
  float& operator[] (int i) { return v[i & 1]; } float operator[] (int i) const { return v[i & 1]; } };
#define NJO_OP(op) inline F2 operator op (F2 a, F2 b) { return { a.v[0] op b.v[0], a.v[1] op b.v[1] }; } \
  inline F2& operator op##= (F2& a, F2 b) { a = a op b; return a; }
NJO_OP(+) NJO_OP(-) NJO_OP(*) NJO_OP(/)
template <class T> struct ArrT { using S = T; };
template <> struct ArrT<bool> { using S = unsigned char; };
template <class T, int N> struct Arr {
  using S = typename ArrT<T>::S;
  std::vector<S> d;
  Arr() = default;   // Speicher erst beim ersten Zugriff
  Arr (std::initializer_list<T> l) : d (l.begin(), l.end()) { d.resize ((size_t) N); }
  S& at (int i) { if (d.empty()) d.resize ((size_t) N); return d[(size_t) wrapI (i)]; }
  S& operator[] (int i) { return at (i); }
  static int wrapI (int i) { if constexpr ((N & (N - 1)) == 0) return i & (N - 1); else { i %= N; return i < 0 ? i + N : i; } }
};
/** Lokales Feld ohne Speicheranforderung. */
template <class T, int N> struct LArr {
  std::array<T, (size_t) N> d {};
  T& at (int i) { i %= N; return d[(size_t) (i < 0 ? i + N : i)]; }
  T& operator[] (int i) { return at (i); }
};
namespace njom {
  template <class A, class B> using C = std::common_type_t<A, B>;
  template <class A, class B> inline C<A,B> min (A a, B b) { return (C<A,B>) a < (C<A,B>) b ? (C<A,B>) a : (C<A,B>) b; }
  template <class A, class B> inline C<A,B> max (A a, B b) { return (C<A,B>) a > (C<A,B>) b ? (C<A,B>) a : (C<A,B>) b; }
  template <class A, class B, class D> inline A clamp (A x, B lo, D hi) { return x < (A) lo ? (A) lo : (x > (A) hi ? (A) hi : x); }
  using std::abs; using std::floor; using std::sin; using std::cos; using std::tan; using std::exp; using std::log; using std::sqrt; using std::tanh;
  template <class A, class B> inline C<A,B> pow (A a, B b) { return std::pow ((C<A,B>) a, (C<A,B>) b); }
  template <class A, class B> inline C<A,B> fmod (A a, B b) { return std::fmod ((C<A,B>) a, (C<A,B>) b); }
  template <class A, class B> inline C<A,B> atan2 (A a, B b) { return std::atan2 ((C<A,B>) a, (C<A,B>) b); }
  inline F2 min (F2 a, F2 b) { return { min (a[0], b[0]), min (a[1], b[1]) }; }
  inline F2 max (F2 a, F2 b) { return { max (a[0], b[0]), max (a[1], b[1]) }; }
}
struct NjoBase {
  double sampleRate = 48000.0, period = 1.0 / 48000.0;
  static constexpr double twoPi = 6.283185307179586, pi = 3.141592653589793;
};
} // namespace njofx
