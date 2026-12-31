// RUN: %check_clang_tidy %s cathexis-quality-use-nodiscard %t

bool anyFunction();
// CHECK-MESSAGES: :[[@LINE-1]]:1: warning: check if function 'anyFunction' should use {{\[\[nodiscard\]\]}} [cathexis-quality-use-nodiscard]

struct S {
  bool anyMethod();
  // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: check if method 'S::anyMethod' should use {{\[\[nodiscard\]\]}} [cathexis-quality-use-nodiscard]

  [[nodiscard]] bool marked();
  bool constMethod() const;
};

[[nodiscard]] bool markedFunction();
