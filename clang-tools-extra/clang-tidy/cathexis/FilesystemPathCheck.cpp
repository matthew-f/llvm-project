//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "FilesystemPathCheck.h"
#include "clang/ASTMatchers/ASTMatchFinder.h"

using namespace clang::ast_matchers;

namespace clang::tidy::cathexis {

namespace {

constexpr llvm::StringLiteral StringObjectMessage =
    "Do not construct std::filesystem::path from a std::string, "
    "std::string_view, or char pointer. Use "
    "core::filesystem::PathFromString or a u8 string literal";

constexpr llvm::StringLiteral AmbiguousLiteralMessage =
    "Do not construct std::filesystem::path from a non-ASCII string "
    "literal, whose bytes depend on the encoding of this source file. "
    "Use core::filesystem::PathFromString or a u8 string literal";

constexpr llvm::StringLiteral ContainerStringObjectMessage =
    "Do not pass a std::string, std::string_view, or char pointer to a "
    "container of std::filesystem::path. Use "
    "core::filesystem::PathFromString or a u8 string literal";

constexpr llvm::StringLiteral ContainerAmbiguousLiteralMessage =
    "Do not pass a non-ASCII string literal to a container of "
    "std::filesystem::path, whose bytes depend on the encoding of this "
    "source file. Use core::filesystem::PathFromString or a u8 string "
    "literal";

// A string literal that converts to a path unambiguously, and so needs no
// diagnostic. Two kinds qualify.
//
// First, `u8"..."`, which is the spelling the diagnostics below recommend
// and so must never itself be diagnosed. It is the only literal kind exempt
// on the strength of its kind alone: `L"..."`, `u"..."` and `U"..."` do
// carry an encoding in their type, but they are not the spelling this code
// base wants, so a non-ASCII one is still reported.
//
// Second, a literal of any kind whose characters are all ASCII, which is
// identical under every source encoding. That leaves exactly one thing
// diagnosed: a non-u8 literal carrying non-ASCII characters.
//
// The literal's contents are known here, at analysis time, so no runtime
// check is involved. This reads them through getCodeUnit() rather than
// containsNonAscii(), whose getString() requires a single-byte encoding and
// would assert on the wide and UTF-16/32 literals now reaching this point.
bool literalHasWellDefinedEncoding(const StringLiteral &Lit) {
  if (Lit.isUTF8())
    return true;
  for (unsigned I = 0, N = Lit.getLength(); I != N; ++I)
    if (Lit.getCodeUnit(I) > 0x7F)
      return false;
  return true;
}

AST_MATCHER(StringLiteral, hasWellDefinedEncoding) {
  return literalHasWellDefinedEncoding(Node);
}

// std::filesystem::path. hasName() looks through inline namespaces, so this
// is also libstdc++'s std::filesystem::__cxx11::path.
auto pathRecord() { return cxxRecordDecl(hasName("std::filesystem::path")); }

// A std::string, std::string_view (char specializations), char pointer, or
// char array (e.g. a string literal): the narrow strings whose encoding a
// path has to guess. The std::string overload is the non-template
// path(const string_type &) constructor; the others are deduced through the
// templated path(const Source &) constructor. Matching on the argument's
// type covers all of them. The type is desugared first, so a `const char *`
// spelled through a typedef, or reaching here as a template argument in an
// instantiation, is still a char pointer.
ast_matchers::internal::Matcher<Expr> hasNarrowStringType() {
  auto isNarrowChar = qualType(anyOf(asString("char"), asString("const char")));
  return hasType(hasUnqualifiedDesugaredType(
      anyOf(recordType(hasDeclaration(classTemplateSpecializationDecl(
                hasAnyName("::std::basic_string", "::std::basic_string_view"),
                hasTemplateArgument(0, refersToType(asString("char")))))),
            pointerType(pointee(isNarrowChar)),
            arrayType(hasElementType(isNarrowChar)))));
}

// What an argument that is about to become a path carries, judged by the
// same rules as the matchers in registerMatchers(): the encoding-dependent
// literal, the narrow string object, or nothing to report.
enum class PathSource { None, AmbiguousLiteral, StringObject };

PathSource classifyPathSource(const Expr &Arg, ASTContext &Ctx) {
  const Expr *E = Arg.IgnoreParenImpCasts();
  if (const auto *Lit = dyn_cast<StringLiteral>(E))
    return literalHasWellDefinedEncoding(*Lit) ? PathSource::None
                                               : PathSource::AmbiguousLiteral;
  if (!match(expr(hasNarrowStringType()), *E, Ctx).empty())
    return PathSource::StringObject;
  return PathSource::None;
}

bool isPathType(QualType T, ASTContext &Ctx) {
  return !T.isNull() &&
         !match(qualType(hasCanonicalType(hasDeclaration(pathRecord()))), T,
                Ctx)
              .empty();
}

// The std::pair specialization T names, if it names one.
const ClassTemplateSpecializationDecl *asStdPair(QualType T) {
  const auto *Spec = dyn_cast_or_null<ClassTemplateSpecializationDecl>(
      T->getAsCXXRecordDecl());
  if (!Spec || !Spec->isInStdNamespace() || Spec->getName() != "pair")
    return nullptr;
  return Spec;
}

// A member type of RD such as `value_type`, looked up through its bases too,
// since some library implementations declare it in a base class.
QualType findMemberType(const CXXRecordDecl *RD, StringRef Name) {
  if (!RD || !RD->hasDefinition())
    return {};
  for (const NamedDecl *D : RD->lookup(&RD->getASTContext().Idents.get(Name)))
    if (const auto *TD = dyn_cast<TypedefNameDecl>(D))
      return TD->getUnderlyingType();
  for (const CXXBaseSpecifier &Base : RD->bases())
    if (const QualType T =
            findMemberType(Base.getType()->getAsCXXRecordDecl(), Name);
        !T.isNull())
      return T;
  return {};
}

} // namespace

void FilesystemPathCheck::registerMatchers(MatchFinder *Finder) {
  // path -> narrow string, through the members that return one.
  Finder->addMatcher(
      cxxMemberCallExpr(
          callee(cxxMethodDecl(hasAnyName("string", "generic_string"),
                               ofClass(pathRecord()))))
          .bind("call"),
      this);

  // Match the reverse direction: an implicit conversion of a
  // std::filesystem::path to a string via path's `operator string_type()`
  // conversion operator, e.g. `std::string s = p;`. This is a distinct member
  // (a CXXConversionDecl) from the `string()` method above. Because the
  // conversion is implicit it is not spelled in source, so this uses the
  // default traversal rather than TK_IgnoreUnlessSpelledInSource.
  Finder->addMatcher(
      cxxMemberCallExpr(callee(cxxConversionDecl(ofClass(pathRecord()))))
          .bind("pathToString"),
      this);

  // path -> narrow string through a stream: `os << p` writes p.string(), so
  // it narrows exactly as string() does, and quotes the result as well.
  // Only a char stream is diagnosed; a wchar_t one is what a path converts
  // to losslessly on Windows. The operator is a hidden friend of path in
  // libstdc++ and a free function in std::filesystem elsewhere; hasName()
  // finds either.
  Finder->addMatcher(
      cxxOperatorCallExpr(
          hasOverloadedOperatorName("<<"),
          callee(functionDecl(
              hasName("std::filesystem::operator<<"),
              hasTemplateArgument(0, refersToType(asString("char"))))))
          .bind("pathStream"),
      this);

  auto isPathStringArg = hasNarrowStringType();

  // Literals with a well-defined encoding are exempt everywhere: `path
  // p("/etc")` and `p /= "subdir"` are idiomatic and carry no hazard, and
  // `dir / u8"sun-*.bin"` is the very thing the diagnostics recommend.
  // Note that an ordinary literal is judged by its value, not its spelling:
  // "\xc3\xa9" is written in ASCII but does not produce ASCII bytes, and is
  // diagnosed.
  auto isExemptLiteral = stringLiteral(hasWellDefinedEncoding());

  // The operators below never construct a path -- they take the literal
  // through a templated Source overload -- so a literal argument to them is
  // only ever seen there: exempt the well-defined ones, diagnose the rest.
  auto isDiagnosedStringArg = expr(isPathStringArg, unless(isExemptLiteral));

  // Constructions from a literal, on the other hand, are all handled by the
  // literal matcher further down, which applies the encoding rules literals
  // need. Excluding every literal here keeps the two from both reporting the
  // same construction.
  auto isDiagnosedStringObject = expr(isPathStringArg, unless(stringLiteral()));

  // Every matcher from here on also looks inside template instantiations.
  // That is what catches a conversion whose source only becomes a string
  // once the template is instantiated -- `template <class T> void f(const T
  // &t) { Func(t); }` called with a std::string -- which the uninstantiated
  // pattern cannot show, because there `Func(t)` is still unresolved.
  //
  // A conversion that does not depend on the template is seen as well, in
  // the pattern and again in every instantiation, but always at the same
  // location and with the same message, and clang-tidy reports identical
  // diagnostics once. A construction inside a standard library template
  // lands in a system header and is not reported at all.

  // Every construction of a path from a string object, however it is
  // spelled. The default traversal is what makes this one matcher enough:
  // `path p(str)`, `path p = str` and `path p{str}` all reduce to the same
  // construction node, as do the conversions the compiler synthesizes and
  // never writes down -- `Func(str)` resolving to a path parameter, `return
  // str;` from a path-returning function, `vector<path> v = {str}`, a member
  // initializer `m(str)`, `p == str`, `dir / str`.
  //
  // Those synthesized conversions are the point. They are the ones most
  // worth catching, because nothing at the call site says a path is being
  // built, and they are fixable exactly where they appear by wrapping the
  // argument in core::filesystem::PathFromString.
  Finder->addMatcher(
      cxxConstructExpr(
          hasDeclaration(cxxConstructorDecl(ofClass(pathRecord()))),
          hasArgument(0, ignoringParenImpCasts(isDiagnosedStringObject)))
          .bind("pathCtor"),
      this);

  // The same constructions from a literal, which are diagnosed only when
  // the literal's bytes depend on the source encoding: an element of a
  // `vector<path>` initializer list, an argument to a path-taking function,
  // a `return` in a path-returning function, a default member initializer.
  // Literals with a well-defined encoding are exempt as everywhere else --
  // which is what keeps the recommended u8"..." fix from tripping the check
  // itself.
  Finder->addMatcher(
      cxxConstructExpr(
          hasDeclaration(cxxConstructorDecl(ofClass(pathRecord()))),
          hasArgument(0, ignoringParenImpCasts(
                             stringLiteral(unless(hasWellDefinedEncoding()))
                                 .bind("pathLiteral")))),
      this);

  // The matchers above see a construction only where the string is an
  // argument to path's own constructor in code the check reports on. That
  // relationship is broken when the string is handed to a perfect-forwarding
  // template instead: in `v.emplace_back(str)`, `std::pair<path, int>(str,
  // 1)` or `std::optional<path> o = str` the path is built deep inside the
  // standard library, from a forwarded parameter, in a system header. The
  // matchers below recognise the forwarding idioms themselves, and report
  // the argument at the call site.
  auto isNonAsciiLiteral = stringLiteral(unless(hasWellDefinedEncoding()));
  auto refersToPath = refersToType(hasDeclaration(pathRecord()));
  auto isForwardedPathSource =
      ignoringParenImpCasts(anyOf(isNonAsciiLiteral.bind("pathLiteral"),
                                  isDiagnosedStringObject.bind("pathSource")));

  // A container's emplace members: emplace_back, emplace(pos, ...),
  // map::emplace, try_emplace and the rest. Which forwarded arguments become
  // a path depends on the container's element type, which a matcher cannot
  // follow, so this only finds the candidates -- an emplace call passed a
  // string of either kind -- and checkEmplace() decides.
  Finder->addMatcher(
      cxxMemberCallExpr(callee(cxxMethodDecl(hasAnyName(
                            "emplace", "emplace_back", "emplace_front",
                            "emplace_hint", "emplace_after", "try_emplace"))),
                        hasAnyArgument(ignoringParenImpCasts(
                            anyOf(isNonAsciiLiteral, isDiagnosedStringObject))))
          .bind("emplace"),
      this);

  // std::pair construction, which covers the brace-initialized forms that
  // reach a path container: `map<path, int> m = {{str, 1}}`, `m.insert({str,
  // 1})`, and a directly declared `pair<path, int>`. A pair's arguments line
  // up positionally with its template arguments, so this matches the string
  // against the element that is actually the path.
  //
  // Where a pair takes `const T1 &` instead of forwarding, the string is
  // converted at the call site and the construction matchers above report
  // it; the argument seen here is then already a path, and is not matched.
  Finder->addMatcher(
      cxxConstructExpr(
          hasType(hasUnqualifiedDesugaredType(recordType(hasDeclaration(
              classTemplateSpecializationDecl(hasName("std::pair")))))),
          anyOf(allOf(hasType(hasUnqualifiedDesugaredType(recordType(
                          hasDeclaration(classTemplateSpecializationDecl(
                              hasTemplateArgument(0, refersToPath)))))),
                      hasArgument(0, isForwardedPathSource)),
                allOf(hasType(hasUnqualifiedDesugaredType(recordType(
                          hasDeclaration(classTemplateSpecializationDecl(
                              hasTemplateArgument(1, refersToPath)))))),
                      hasArgument(1, isForwardedPathSource)))),
      this);

  // std::optional<path>, whose converting constructor, in_place constructor,
  // assignment and value_or() all forward to path. Every argument of those
  // that is a string becomes the path. Its emplace() is one of the emplace
  // members above.
  auto optionalOfPath = classTemplateSpecializationDecl(
      hasName("std::optional"), hasTemplateArgument(0, refersToPath));
  Finder->addMatcher(
      cxxConstructExpr(hasType(hasUnqualifiedDesugaredType(
                           recordType(hasDeclaration(optionalOfPath)))),
                       hasAnyArgument(isForwardedPathSource)),
      this);
  Finder->addMatcher(
      cxxOperatorCallExpr(hasOverloadedOperatorName("="),
                          callee(cxxMethodDecl(ofClass(optionalOfPath))),
                          hasArgument(1, isForwardedPathSource)),
      this);
  Finder->addMatcher(
      cxxMemberCallExpr(
          callee(cxxMethodDecl(hasName("value_or"), ofClass(optionalOfPath))),
          hasArgument(0, isForwardedPathSource)),
      this);

  // std::make_unique<path>(...), std::make_shared<path>(...) and
  // std::make_optional<path>(...), where the explicit template argument
  // makes the target type unambiguous.
  Finder->addMatcher(
      callExpr(callee(functionDecl(hasAnyName("::std::make_unique",
                                              "::std::make_shared",
                                              "::std::make_optional"),
                                   hasTemplateArgument(0, refersToPath))),
               hasAnyArgument(isForwardedPathSource)),
      this);

  // path's mutating operators (`/=`, `+=`, `=`) each have a templated
  // `Source` overload, so `p /= str` binds directly to
  // `operator/=(const std::string &)`. No path is constructed, which means
  // the construction matchers above see nothing at all -- including for a
  // literal argument -- so this matcher owns every argument shape.
  Finder->addMatcher(
      cxxOperatorCallExpr(
          hasAnyOverloadedOperatorName("/=", "+=", "="),
          callee(cxxMethodDecl(ofClass(pathRecord()))),
          hasArgument(1, ignoringParenImpCasts(isDiagnosedStringArg)))
          .bind("pathOp"),
      this);

  // Note that the free `operator/(const path &, const path &)` needs no
  // matcher of its own. It takes a path, so `dir / str` really does convert
  // its right operand, and the two construction matchers above already
  // report that conversion -- the literal one for `dir / "<non-ascii>"`,
  // the string one for `dir / str`. Matching it here as well would report
  // both twice.

  // The named equivalents of the member operators above. Only the ones
  // taking the same templated `Source` argument belong here, for the same
  // reason the free `operator/` is absent: replace_filename() and
  // replace_extension() take a `const path &`, so a string argument to them
  // is converted, and the construction matchers above report it already.
  Finder->addMatcher(
      cxxMemberCallExpr(
          callee(cxxMethodDecl(ofClass(pathRecord()),
                               hasAnyName("append", "concat", "assign"))),
          hasArgument(0, ignoringParenImpCasts(isDiagnosedStringArg)))
          .bind("pathMemberOp"),
      this);
}

void FilesystemPathCheck::check(const MatchFinder::MatchResult &Result) {
  if (const auto *Call = Result.Nodes.getNodeAs<CXXMemberCallExpr>("call")) {
    diag(Call->getBeginLoc(), "Do not use std::filesystem::path::%0()")
        << Call->getMethodDecl()->getName();
    return;
  }

  if (const auto *Conv =
          Result.Nodes.getNodeAs<CXXMemberCallExpr>("pathToString")) {
    diag(Conv->getBeginLoc(),
         "Avoid implicit conversion of std::filesystem::path to std::string. "
         "This will not build on all platforms");
    return;
  }

  if (const auto *Op =
          Result.Nodes.getNodeAs<CXXOperatorCallExpr>("pathStream")) {
    diag(Op->getOperatorLoc(),
         "Do not write std::filesystem::path to a char stream, which quotes "
         "it and, on Windows, converts it to the ANSI code page. Use "
         "core::filesystem::PathToString");
    return;
  }

  if (const auto *Ctor = Result.Nodes.getNodeAs<CXXConstructExpr>("pathCtor")) {
    diag(Ctor->getBeginLoc(), StringObjectMessage);
    return;
  }

  if (const auto *Lit = Result.Nodes.getNodeAs<StringLiteral>("pathLiteral")) {
    diag(Lit->getBeginLoc(), AmbiguousLiteralMessage);
    return;
  }

  if (const auto *Source = Result.Nodes.getNodeAs<Expr>("pathSource")) {
    diag(Source->getBeginLoc(), StringObjectMessage);
    return;
  }

  if (const auto *Call = Result.Nodes.getNodeAs<CXXMemberCallExpr>("emplace")) {
    checkEmplace(*Call, *Result.Context);
    return;
  }

  if (const auto *Op = Result.Nodes.getNodeAs<CXXOperatorCallExpr>("pathOp")) {
    diag(Op->getOperatorLoc(),
         "Do not combine std::filesystem::path with a std::string, "
         "std::string_view, or char pointer via '%0'")
        << getOperatorSpelling(Op->getOperator());
    return;
  }

  if (const auto *Call =
          Result.Nodes.getNodeAs<CXXMemberCallExpr>("pathMemberOp")) {
    diag(Call->getExprLoc(),
         "Do not combine std::filesystem::path with a std::string, "
         "std::string_view, or char pointer via '%0'")
        << Call->getMethodDecl()->getName();
  }
}

// An emplace member builds an element from the arguments matching its
// trailing parameter pack; anything before the pack is a position, a hint
// or, for try_emplace, a key, which is converted at the call site and so
// reported by the construction matchers. The element is the container's
// value_type, except for try_emplace, which builds only the mapped_type.
//
// When the element is a path, every forwarded argument goes to path's
// constructor, so any string among them is reported. When it is a pair --
// every map's value_type, or a vector<pair<path, int>> -- two forwarded
// arguments line up with the pair's members, and a string is reported only
// where its member is a path: `map<path, string>::emplace(p, str)` passes
// str to the string, not the path. Any other shape, such as a
// piecewise_construct emplace, is left alone.
void FilesystemPathCheck::checkEmplace(const CXXMemberCallExpr &Call,
                                       ASTContext &Ctx) {
  const CXXMethodDecl *Method = Call.getMethodDecl();
  const FunctionTemplateDecl *Template =
      Method ? Method->getPrimaryTemplate() : nullptr;
  if (!Template)
    return;
  const ArrayRef<ParmVarDecl *> Params =
      Template->getTemplatedDecl()->parameters();
  if (Params.empty() || !Params.back()->isParameterPack())
    return;
  const unsigned FirstForwarded = Params.size() - 1;
  if (Call.getNumArgs() < FirstForwarded)
    return;
  const SmallVector<const Expr *, 4> Forwarded(
      llvm::drop_begin(Call.arguments(), FirstForwarded));

  const QualType Element = findMemberType(
      Method->getParent(),
      Method->getName() == "try_emplace" ? "mapped_type" : "value_type");
  if (Element.isNull())
    return;

  if (isPathType(Element, Ctx)) {
    for (const Expr *Arg : Forwarded)
      diagnoseContainerArg(*Arg, Ctx);
    return;
  }

  const ClassTemplateSpecializationDecl *Pair = asStdPair(Element);
  if (!Pair || Forwarded.size() != 2)
    return;
  const TemplateArgumentList &Members = Pair->getTemplateArgs();
  for (unsigned I = 0; I != 2; ++I)
    if (isPathType(Members[I].getAsType(), Ctx))
      diagnoseContainerArg(*Forwarded[I], Ctx);
}

void FilesystemPathCheck::diagnoseContainerArg(const Expr &Arg,
                                               ASTContext &Ctx) {
  switch (classifyPathSource(Arg, Ctx)) {
  case PathSource::AmbiguousLiteral:
    diag(Arg.getBeginLoc(), ContainerAmbiguousLiteralMessage);
    break;
  case PathSource::StringObject:
    diag(Arg.getBeginLoc(), ContainerStringObjectMessage);
    break;
  case PathSource::None:
    break;
  }
}

} // namespace clang::tidy::cathexis
