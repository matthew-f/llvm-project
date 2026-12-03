// RUN: %check_clang_tidy -std=c++20 %s cathexis-filesystem-path %t

// The cases here depend on how the real standard library forwards its
// arguments, which the shared mock headers do not model: std::pair and
// std::optional build their members from a forwarded `U &&`, path lives in
// an inline namespace, and operator<< is a hidden friend of path, all as in
// libstdc++. So this test declares its own std. It defines nothing, so no
// construction happens inside the library for the check to see.

namespace std {

template <class C> struct char_traits {};

template <class C, class T = char_traits<C>> class basic_string {
public:
  basic_string();
  basic_string(const C *);
};
using string = basic_string<char>;

template <class C, class T = char_traits<C>> class basic_string_view {
public:
  basic_string_view(const C *);
};
using string_view = basic_string_view<char>;

template <class C, class T = char_traits<C>> class basic_ostream {};
using ostream = basic_ostream<char>;
using wostream = basic_ostream<wchar_t>;
extern ostream cout;
extern wostream wcout;

struct in_place_t {
  explicit in_place_t() = default;
};
inline constexpr in_place_t in_place{};

template <class T1, class T2> struct pair {
  T1 first;
  T2 second;
  pair(const T1 &, const T2 &);
  template <class U1, class U2> pair(U1 &&, U2 &&);
};

template <class T> class optional {
public:
  using value_type = T;
  optional();
  template <class... Args> explicit optional(in_place_t, Args &&...);
  template <class U = T> optional(U &&);
  template <class U = T> optional &operator=(U &&);
  template <class... Args> T &emplace(Args &&...);
  template <class U> T value_or(U &&) const &;
};

template <class T, class... Args> optional<T> make_optional(Args &&...);

template <class K, class V> class map {
public:
  using key_type = K;
  using mapped_type = V;
  using value_type = pair<const K, V>;
  void insert(value_type &&);
};

namespace filesystem {
inline namespace __cxx11 {
class path {
public:
  using value_type = char;
  using string_type = basic_string<char>;
  path();
  path(const path &);
  path(path &&);
  template <class Source> path(const Source &);
  path &operator=(const path &);
  path &operator=(path &&);
  string_type string() const;
  string_type generic_string() const;
  template <class C, class T>
  friend basic_ostream<C, T> &operator<<(basic_ostream<C, T> &, const path &);
};
} // namespace __cxx11
} // namespace filesystem

} // namespace std

using std::filesystem::path;

// A pair forwards each argument to the member in the same position, so a
// string is reported only where that member is a path.
void pair_forwarding(std::string s, path p) {
  std::pair<path, int> p1(s, 1);
  // CHECK-MESSAGES: :[[@LINE-1]]:27: warning: Do not construct std::filesystem::path from a std::string, std::string_view, or char pointer. Use core::filesystem::PathFromString or a u8 string literal [cathexis-filesystem-path]
  std::pair<int, path> p2(1, s);
  // CHECK-MESSAGES: :[[@LINE-1]]:30: warning: Do not construct std::filesystem::path from a std::string, std::string_view, or char pointer. Use core::filesystem::PathFromString or a u8 string literal [cathexis-filesystem-path]
  std::pair<path, std::string> p3(p, s);
  std::pair<path, int> p4("abc☀", 1);
  // CHECK-MESSAGES: :[[@LINE-1]]:27: warning: Do not construct std::filesystem::path from a non-ASCII string literal, whose bytes depend on the encoding of this source file. Use core::filesystem::PathFromString or a u8 string literal [cathexis-filesystem-path]
  std::pair<path, int> p5("abc", 1);

  std::map<path, int> m;
  m.insert({s, 1});
  // CHECK-MESSAGES: :[[@LINE-1]]:13: warning: Do not construct std::filesystem::path from a std::string, std::string_view, or char pointer. Use core::filesystem::PathFromString or a u8 string literal [cathexis-filesystem-path]
}

// Everything std::optional<path> forwards ends up in the path.
void optional_forwarding(std::string s, std::string_view sv, path p) {
  std::optional<path> o1 = s;
  // CHECK-MESSAGES: :[[@LINE-1]]:28: warning: Do not construct std::filesystem::path from a std::string, std::string_view, or char pointer. Use core::filesystem::PathFromString or a u8 string literal [cathexis-filesystem-path]
  std::optional<path> o2(std::in_place, sv);
  // CHECK-MESSAGES: :[[@LINE-1]]:41: warning: Do not construct std::filesystem::path from a std::string, std::string_view, or char pointer. Use core::filesystem::PathFromString or a u8 string literal [cathexis-filesystem-path]
  std::optional<path> o3 = p;
  std::optional<std::string> os = s;
  o3 = s;
  // CHECK-MESSAGES: :[[@LINE-1]]:8: warning: Do not construct std::filesystem::path from a std::string, std::string_view, or char pointer. Use core::filesystem::PathFromString or a u8 string literal [cathexis-filesystem-path]
  o3.emplace(sv);
  // CHECK-MESSAGES: :[[@LINE-1]]:14: warning: Do not pass a std::string, std::string_view, or char pointer to a container of std::filesystem::path. Use core::filesystem::PathFromString or a u8 string literal [cathexis-filesystem-path]
  path v = o3.value_or(s);
  // CHECK-MESSAGES: :[[@LINE-1]]:24: warning: Do not construct std::filesystem::path from a std::string, std::string_view, or char pointer. Use core::filesystem::PathFromString or a u8 string literal [cathexis-filesystem-path]
  auto o4 = std::make_optional<path>(s);
  // CHECK-MESSAGES: :[[@LINE-1]]:38: warning: Do not construct std::filesystem::path from a std::string, std::string_view, or char pointer. Use core::filesystem::PathFromString or a u8 string literal [cathexis-filesystem-path]
  std::optional<path> o5 = "abc☀";
  // CHECK-MESSAGES: :[[@LINE-1]]:28: warning: Do not construct std::filesystem::path from a non-ASCII string literal, whose bytes depend on the encoding of this source file. Use core::filesystem::PathFromString or a u8 string literal [cathexis-filesystem-path]
  std::optional<path> o6 = "abc";
}

// path -> narrow string, with path in libstdc++'s inline namespace and
// operator<< as its hidden friend. A wide stream is left alone.
void to_narrow(path p) {
  std::cout << p;
  // CHECK-MESSAGES: :[[@LINE-1]]:13: warning: Do not write std::filesystem::path to a char stream, which quotes it and, on Windows, converts it to the ANSI code page. Use core::filesystem::PathToString [cathexis-filesystem-path]
  std::wcout << p;
  std::string g = p.generic_string();
  // CHECK-MESSAGES: :[[@LINE-1]]:19: warning: Do not use std::filesystem::path::generic_string() [cathexis-filesystem-path]
}
