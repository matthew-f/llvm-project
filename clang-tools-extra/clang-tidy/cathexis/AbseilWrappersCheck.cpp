//===--- AbseilWrappersCheck.cpp - clang-tidy
//----------------------------===//
//
//                     The LLVM Compiler Infrastructure
//
// This file is distributed under the University of Illinois Open Source
// License. See LICENSE.TXT for details.
//
//===----------------------------------------------------------------------===//

#include "AbseilWrappersCheck.h"
#include "clang/AST/ASTContext.h"
#include "clang/ASTMatchers/ASTMatchFinder.h"
#include "clang/Lex/Lexer.h"

using namespace clang::ast_matchers;

namespace clang {
namespace tidy {
namespace cathexis {

void AbseilWrappersCheck::registerMatchers(MatchFinder *Finder) {
  // Abseil now only has "using std::string_view" in namespace absl, so both
  // names are the same type. Match the name that was written, not the type.
  Finder->addMatcher(
      loc(usingType(throughUsingDecl(hasName("::absl::string_view"))))
          .bind("type"),
      this);

  // using absl::string_view;
  Finder->addMatcher(
      usingDecl(hasName("string_view"),
                has(nestedNameSpecifierLoc(loc(nestedNameSpecifier(
                    specifiesNamespace(hasName("::absl")))))))
          .bind("using"),
      this);

  /*
  auto matcher =
  callExpr(callee(functionDecl(hasAnyName("absl::LocalTimeZone",
    "absl::LoadTimeZone"))
                            .bind("func")))
            .bind("expr");
    Finder->addMatcher(matcher, this);
    */
}

void AbseilWrappersCheck::check(const MatchFinder::MatchResult &Result) {
  SourceRange Written;
  if (const auto *Type = Result.Nodes.getNodeAs<TypeLoc>("type")) {
    Written = Type->getSourceRange();
  } else if (const auto *Using = Result.Nodes.getNodeAs<UsingDecl>("using")) {
    Written = {Using->getQualifierLoc().getBeginLoc(),
               Using->getNameInfo().getEndLoc()};
  }

  if (Written.isInvalid())
    return;

  // The type of a lambda capture is located at the captured variable's name.
  // Only report where the type is written.
  const SourceManager &SM = *Result.SourceManager;
  const SourceLocation NameLoc = SM.getSpellingLoc(Written.getEnd());
  if (Lexer::getSourceText(CharSourceRange::getTokenRange(NameLoc, NameLoc), SM,
                           getLangOpts()) != "string_view")
    return;

  auto Diag =
      diag(Written.getBegin(), "use std::string_view, not absl::string_view");

  // Only fix the name where it is spelled out, not where it comes from a macro
  // or a using directive.
  const CharSourceRange Range = Lexer::makeFileCharRange(
      CharSourceRange::getTokenRange(Written), SM, getLangOpts());
  StringRef Text = Lexer::getSourceText(Range, SM, getLangOpts());
  Text.consume_front("::");
  if (Text == "absl::string_view")
    Diag << FixItHint::CreateReplacement(Range, "std::string_view");

  /*
const auto *Call = Result.Nodes.getNodeAs<CallExpr>("expr");
const auto *Func = Result.Nodes.getNodeAs<FunctionDecl>("func");

if (Call == nullptr) {
return;
}

std::string name = Func->getNameInfo().getName().getAsString();

std::map<std::string, std::string> funcs = {
{"LocalTimeZone", "core::LocalTimeZone"},
{"LoadTimeZone", "core::LoadTimeZone"},
};

auto match = funcs.find(name);

if (match == funcs.end()) {
diag(Call->getExprLoc(), "%0 is wrapped (no known alternative for %1)")
  << Func << name;
} else {
diag(Call->getExprLoc(), "%0 is wrapped, use %1") << Func << match->second;
}
  */
}

} // namespace cathexis
} // namespace tidy
} // namespace clang
