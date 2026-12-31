// RUN: %check_clang_tidy -std=c++20 %s cathexis-use-nodiscard %t

bool loadPlain();
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: function 'loadPlain' should use {{\[\[nodiscard\]\]}} [cathexis-use-nodiscard]
// CHECK-FIXES: {{\[\[nodiscard\]\]}} bool loadPlain();

// The attribute has to precede the decl-specifiers to be valid.
static bool loadStatic();
// CHECK-MESSAGES: :[[@LINE-1]]:8: warning: function 'loadStatic' should use {{\[\[nodiscard\]\]}}
// CHECK-FIXES: {{\[\[nodiscard\]\]}} static bool loadStatic();

inline bool initInline() { return true; }
// CHECK-MESSAGES: :[[@LINE-1]]:8: warning: function 'initInline' should use {{\[\[nodiscard\]\]}}
// CHECK-FIXES: {{\[\[nodiscard\]\]}} inline bool initInline() { return true; }

auto loadTrailing() -> bool;
// CHECK-MESSAGES: :[[@LINE-1]]:24: warning: function 'loadTrailing' should use {{\[\[nodiscard\]\]}}
// CHECK-FIXES: {{\[\[nodiscard\]\]}} auto loadTrailing() -> bool;

template <typename T> bool loadTemplate(T);
// CHECK-MESSAGES: :[[@LINE-1]]:23: warning: function 'loadTemplate' should use {{\[\[nodiscard\]\]}}
// CHECK-FIXES: template <typename T> {{\[\[nodiscard\]\]}} bool loadTemplate(T);

struct S {
  bool load();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: method 'S::load' should use {{\[\[nodiscard\]\]}}
  // CHECK-FIXES: {{\[\[nodiscard\]\]}} bool load();

  virtual bool init();
  // CHECK-MESSAGES: :[[@LINE-1]]:11: warning: method 'S::init' should use {{\[\[nodiscard\]\]}}
  // CHECK-FIXES: {{\[\[nodiscard\]\]}} virtual bool init();

  // Already marked, const, static, or not returning bool.
  [[nodiscard]] bool pushMarked();
  bool seekConst() const;
  static bool popStatic();
  void loadVoid();

private:
  bool loadPrivate();
};

[[nodiscard]] bool loadMarked();
bool unrelated();
