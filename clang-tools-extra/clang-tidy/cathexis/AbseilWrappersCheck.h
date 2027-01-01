//===--- AbseilWrappersCheck.h - clang-tidy -------------------*- C++ -*-===//
//
//                     The LLVM Compiler Infrastructure
//
// This file is distributed under the University of Illinois Open Source
// License. See LICENSE.TXT for details.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_CATHEXIS_ABSEILWRAPPERSCHECK_H
#define LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_CATHEXIS_ABSEILWRAPPERSCHECK_H

#include "../ClangTidyCheck.h"

namespace clang {
namespace tidy {
namespace cathexis {

/// Flags Abseil names that have a replacement which should be used instead,
/// eg. absl::string_view, which is now std::string_view.
class AbseilWrappersCheck : public ClangTidyCheck {
public:
  AbseilWrappersCheck(StringRef Name, ClangTidyContext *Context)
      : ClangTidyCheck(Name, Context) {}
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
};

} // namespace cathexis
} // namespace tidy
} // namespace clang

#endif // LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_CATHEXIS_ABSEILWRAPPERSCHECK_H
