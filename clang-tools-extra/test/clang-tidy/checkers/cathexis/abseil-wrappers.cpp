// RUN: %check_clang_tidy -std=c++17-or-later %s cathexis-abseil-wrappers %t

namespace std {
using size_t = decltype(sizeof(0));

template <typename C> struct basic_string_view {
  static constexpr size_t npos = -1;
  basic_string_view();
  basic_string_view(const C *);
  basic_string_view(const C *, size_t);
};
using string_view = basic_string_view<char>;

template <typename T> struct vector {
  T *begin();
  T *end();
};
} // namespace std

namespace absl {
using std::string_view;
std::string_view ClippedSubstr(std::string_view s, std::size_t pos);
} // namespace absl

absl::string_view returned();
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: use std::string_view, not absl::string_view [cathexis-abseil-wrappers]
// CHECK-FIXES: std::string_view returned();

void params(absl::string_view a, const absl::string_view &b, ::absl::string_view);
// CHECK-MESSAGES: :[[@LINE-1]]:13: warning: use std::string_view, not absl::string_view
// CHECK-MESSAGES: :[[@LINE-2]]:40: warning: use std::string_view, not absl::string_view
// CHECK-MESSAGES: :[[@LINE-3]]:62: warning: use std::string_view, not absl::string_view
// CHECK-FIXES: void params(std::string_view a, const std::string_view &b, std::string_view);

struct Base {
  virtual void handleLog(unsigned, std::string_view msg);
};

struct Derived : Base {
  void handleLog(unsigned, absl::string_view msg) override;
  // CHECK-MESSAGES: :[[@LINE-1]]:28: warning: use std::string_view, not absl::string_view
  // CHECK-FIXES: void handleLog(unsigned, std::string_view msg) override;

  const absl::string_view d_field;
  // CHECK-MESSAGES: :[[@LINE-1]]:9: warning: use std::string_view, not absl::string_view
  // CHECK-FIXES: const std::string_view d_field;
};

using Alias = absl::string_view;
// CHECK-MESSAGES: :[[@LINE-1]]:15: warning: use std::string_view, not absl::string_view
// CHECK-FIXES: using Alias = std::string_view;

void expressions() {
  auto made = absl::string_view("abc", 2);
  // CHECK-MESSAGES: :[[@LINE-1]]:15: warning: use std::string_view, not absl::string_view
  // CHECK-FIXES: auto made = std::string_view("abc", 2);

  auto npos = absl::string_view::npos;
  // CHECK-MESSAGES: :[[@LINE-1]]:15: warning: use std::string_view, not absl::string_view
  // CHECK-FIXES: auto npos = std::string_view::npos;

  std::vector<absl::string_view> views;
  // CHECK-MESSAGES: :[[@LINE-1]]:15: warning: use std::string_view, not absl::string_view
  // CHECK-FIXES: std::vector<std::string_view> views;

  for (const absl::string_view view : views) {
    // CHECK-MESSAGES: :[[@LINE-1]]:14: warning: use std::string_view, not absl::string_view
    // CHECK-FIXES: for (const std::string_view view : views) {
  }
}

// Captures have the type, but it is not written there.
void captures(absl::string_view a, const absl::string_view b) {
  // CHECK-MESSAGES: :[[@LINE-1]]:15: warning: use std::string_view, not absl::string_view
  // CHECK-MESSAGES: :[[@LINE-2]]:42: warning: use std::string_view, not absl::string_view
  // CHECK-FIXES: void captures(std::string_view a, const std::string_view b) {
  auto byCopy = [a, b] { return a; };
  auto byRef = [&a, &b] { return a; };
  auto byDefault = [=] { return b; };
  auto init = [c = a] { return c; };
}

// Reported once, however many times it is instantiated.
template <typename T> void inTemplate(T) {
  absl::string_view view;
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: use std::string_view, not absl::string_view
  // CHECK-FIXES: std::string_view view;
}
void instantiate() {
  inTemplate(1);
  inTemplate('a');
  inTemplate(returned());
}

namespace using_declaration {
using absl::string_view;
// CHECK-MESSAGES: :[[@LINE-1]]:7: warning: use std::string_view, not absl::string_view
// CHECK-FIXES: using std::string_view;

// Only the using declaration needs to change.
string_view unqualified();
} // namespace using_declaration

// There is no fix when the whole name is not written out.
namespace using_directive {
using namespace absl;
string_view unqualified();
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: use std::string_view, not absl::string_view
// CHECK-FIXES: string_view unqualified();
} // namespace using_directive

#define VIEW absl::string_view
VIEW fromMacro();
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: use std::string_view, not absl::string_view
// CHECK-FIXES: VIEW fromMacro();

#define DECLARE(...) __VA_ARGS__
DECLARE(absl::string_view macroArgument();)
// CHECK-MESSAGES: :[[@LINE-1]]:9: warning: use std::string_view, not absl::string_view
// CHECK-FIXES: DECLARE(std::string_view macroArgument();)

std::string_view stdReturned();
std::basic_string_view<char> basicReturned();
void stdUses(std::string_view a, const std::string_view &b) {
  auto deduced = returned();
  auto clipped = absl::ClippedSubstr(a, 1);
  std::vector<std::string_view> views;
}
