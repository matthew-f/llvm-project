//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_CATHEXIS_FILESYSTEMPATHCHECK_H
#define LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_CATHEXIS_FILESYSTEMPATHCHECK_H

#include "../ClangTidyCheck.h"

namespace clang::tidy::cathexis {

/// Finds conversions between std::filesystem::path and narrow strings, whose
/// encoding is implementation-defined: on Windows a narrow string is read and
/// written in the ANSI code page rather than UTF-8. Reports a path built from
/// a std::string, std::string_view, char pointer or encoding-dependent
/// literal -- including where the construction is implicit or happens inside
/// a forwarding template such as emplace_back() -- and a path turned back
/// into a narrow string by string(), generic_string(), its conversion
/// operator or a char stream.
///
/// For the user-facing documentation see:
/// https://clang.llvm.org/extra/clang-tidy/checks/cathexis/filesystem-path.html
class FilesystemPathCheck : public ClangTidyCheck {
public:
  FilesystemPathCheck(StringRef Name, ClangTidyContext *Context)
      : ClangTidyCheck(Name, Context) {}
  void registerMatchers(ast_matchers::MatchFinder *Finder) override;
  void check(const ast_matchers::MatchFinder::MatchResult &Result) override;
  bool isLanguageVersionSupported(const LangOptions &LangOpts) const override {
    return LangOpts.CPlusPlus;
  }

private:
  void checkEmplace(const CXXMemberCallExpr &Call, ASTContext &Ctx);
  void diagnoseContainerArg(const Expr &Arg, ASTContext &Ctx);
};

} // namespace clang::tidy::cathexis

#endif // LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_CATHEXIS_FILESYSTEMPATHCHECK_H
