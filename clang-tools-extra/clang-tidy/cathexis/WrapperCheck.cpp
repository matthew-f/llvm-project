//===--- WrapperCheck.cpp - clang-tidy-------------------------------------===//
//
//                     The LLVM Compiler Infrastructure
//
// This file is distributed under the University of Illinois Open Source
// License. See LICENSE.TXT for details.
//
//===----------------------------------------------------------------------===//

#include "WrapperCheck.h"
#include "clang/AST/ASTContext.h"
#include "clang/ASTMatchers/ASTMatchFinder.h"
#include "llvm/ADT/StringSwitch.h"

using namespace clang::ast_matchers;

namespace clang {
namespace tidy {
namespace cathexis {

void WrapperCheck::registerMatchers(MatchFinder *Finder) {
  Finder->addMatcher(
      callExpr(callee(functionDecl(hasAnyName("::open", "::stat", "::fopen",
                                              "::unlink", "::rename", "::rmdir",
                                              "::chmod"))
                          .bind("func")))
          .bind("expr"),
      this);
}

void WrapperCheck::check(const MatchFinder::MatchResult &Result) {
  const auto *Call = Result.Nodes.getNodeAs<CallExpr>("expr");
  const auto *Func = Result.Nodes.getNodeAs<FunctionDecl>("func");

  if (!Call || !Func)
    return;

  const llvm::StringRef Wrapper =
      llvm::StringSwitch<llvm::StringRef>(Func->getName())
          .Case("open", "core::Fd")
          .Case("fopen", "core::StdioFile")
          .Case("stat", "core::filesystem::FileStat")
          .Case("rename", "core::filesystem::RenameFile")
          .Case("chmod", "core::filesystem::SetPermissions")
          .Default("core::filesystem::Remove"); // unlink and rmdir

  diag(Call->getExprLoc(), "use %0, not %1") << Wrapper << Func;
}

} // namespace cathexis
} // namespace tidy
} // namespace clang
