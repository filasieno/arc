#include "pe/api.hpp"
#include "pe/sym.hpp"
#include "pe/scope.hpp"

#include <cstring>
#include <gtest/gtest.h>

TEST(Parse, COperatorsEvaluate) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int a = 20 / 3;\n"
                      "  let int b = 20 % 3;\n"
                      "  let int c = 1 << 3;\n"
                      "  let int d = 7 & 3;\n"
                      "  let bool e = 4 >= 4 && 2 != 3;\n"
                      "  let int f = e ? a + b + c + d : 0;\n"
                      "  halt f;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(&session, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 19);
    pe::arc_close(&session);
}

TEST(Parse, MultiplyBindsTighterThanAdd) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int x = 1 + 2 * 3;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(&session, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 7);
    pe::arc_close(&session);
}

TEST(Parse, UnaryMinusAndBitNot) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int a = -3;\n"
                      "  let int b = ~0;\n"
                      "  halt a + b;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(&session, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, -4);
    pe::arc_close(&session);
}

TEST(Parse, CastTruncatesToI8) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let i8 x = (i8) 300;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(&session, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 44);
    pe::arc_close(&session);
}

TEST(Parse, SizeofI32IsFour) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  halt sizeof i32;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(&session, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 4);
    pe::arc_close(&session);
}

TEST(Parse, SizeofExpressionUsesOperandType) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let u16 x = 1;\n"
                      "  halt sizeof x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(&session, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 2);
    pe::arc_close(&session);
}

TEST(Parse, ParenthesizedCommaYieldsRight) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int x = (1, 2);\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(&session, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 2);
    pe::arc_close(&session);
}

TEST(Parse, ElseIfSelectsMiddle) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  if false then halt 1;\n"
                      "  else if true then halt 2;\n"
                      "  else halt 3;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(&session, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 2);
    pe::arc_close(&session);
}

TEST(Parse, NestedUnbracedIf) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  if true then if true then halt 7; else halt 8;\n"
                      "  else halt 9;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(&session, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 7);
    pe::arc_close(&session);
}

TEST(Parse, DivisionFitsI32Local) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let i32 x = 20 / 3;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(&session, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 6);
    pe::arc_close(&session);
}

TEST(Parse, RejectsChainedComparison) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  halt 1 < 2 < 3;\n"
                      "}\n";
    EXPECT_NE(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::arc_close(&session);
}

TEST(Parse, RejectsBoolLessThan) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  halt true < false;\n"
                      "}\n";
    EXPECT_NE(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::arc_close(&session);
}

TEST(Parse, ShiftXorAndLogicalOr) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int a = 8 >> 1;\n"
                      "  let int b = 5 ^ 1;\n"
                      "  let bool c = false || true;\n"
                      "  halt c ? a + b : 0;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(&session, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 8);
    pe::arc_close(&session);
}

TEST(Parse, ParenthesesOverridePrecedence) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int x = (1 + 2) * 3;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(&session, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 9);
    pe::arc_close(&session);
}

TEST(Parse, MainIsSprite) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n  halt 1;\n}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok);
    EXPECT_EQ(session.program.sprite_count, 1u);
    EXPECT_EQ(session.program.main_sprite, 0u);
    pe::arc_close(&session);
}

TEST(Parse, RejectsRoutineNamedMainWithoutSprite) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "routine int main() {\n  return 1;\n}\n";
    EXPECT_NE(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::arc_close(&session);
}

TEST(Parse, RejectsNonTailSpriteCall) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  next(frame);\n"
                      "}\n"
                      "sprite next(stream frame) {\n"
                      "  halt 0;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(&session);
}

TEST(Parse, RejectsRoutineCallArityMismatch) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "routine int add(int a, int b) {\n"
                      "  return a + b;\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  let int s = add(1);\n"
                      "  halt s;\n"
                      "}\n";
    EXPECT_NE(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::arc_close(&session);
}

TEST(Parse, RejectsEmptyIfBranch) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  if 1 = 1 then { }\n"
                      "  else halt 0;\n"
                      "}\n";
    EXPECT_NE(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::arc_close(&session);
}

TEST(Parse, AllocAndExplicitFrameArgument) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  let stream f = alloc stream;\n"
                      "  tail worker(f);\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  halt 2;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::arc_close(&session);
}

TEST(Parse, SpriteParamCountIncludesFrame) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame, int x) {\n  halt x;\n}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    EXPECT_EQ(session.program.sprite_param_count[session.program.main_sprite], 2u);
    pe::arc_close(&session);
}

TEST(Parse, RejectsFrameCreationSyntax) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  let int p = frame worker;\n"
                      "  tail worker(p);\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  halt 2;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(&session);
}

TEST(Parse, RejectsSpriteCallWithoutFrame) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  tail worker();\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  halt 2;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(&session);
}

TEST(Parse, RejectsSpriteWithoutFrameParameter) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main() {\n  halt 1;\n}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(&session);
}

TEST(Parse, RejectsSwitchStatement) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  let stream f = alloc stream;\n"
                      "  switch f;\n"
                      "}\n";
    EXPECT_NE(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::arc_close(&session);
}

TEST(Parse, SpriteVariableQualifiedName) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  main.n = 4;\n"
                      "  halt main.n;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok);
    EXPECT_EQ(session.program.slot_count, 1u);
    pe::arc_close(&session);
}

TEST(Parse, ScopeGraphRejectsUnresolvedLocal) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  halt missing;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(&session);
}

TEST(Parse, ScopeGraphResolvesRoutineName) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int inc(int a) {\n"
                      "  return a + 1;\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  let int s = inc(2);\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    ASSERT_NE(session.ast.names, nullptr);
    pe::U32 root = session.ast.names->root;
    pe::U32 name = pe::sym_find(&session.syms, "inc", 3).off;
    pe::U32 decl = pe::scope_resolve(&session.ast, root, name, pe::NameNs::Routine);
    EXPECT_NE(decl, pe::kNone);
    pe::arc_close(&session);
}

TEST(Parse, RejectsForeignSpriteVariable) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  main.n = 4;\n"
                      "  tail next(frame);\n"
                      "}\n"
                      "sprite next(stream frame) {\n"
                      "  halt main.n;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(&session);
}

TEST(Parse, DollarSuffixSpriteKeepsOwnVariable) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  tail loop$1(frame);\n"
                      "}\n"
                      "sprite loop(stream frame) {\n"
                      "  var int loop.v;\n"
                      "  halt loop.v;\n"
                      "}\n"
                      "sprite loop$1(stream frame) {\n"
                      "  var int loop$1.v;\n"
                      "  loop$1.v = 9;\n"
                      "  halt loop$1.v;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(&session, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 9);
    pe::arc_close(&session);
}

TEST(Parse, RejectsDollarSuffixForeignRead) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  tail loop$1(frame);\n"
                      "}\n"
                      "sprite loop(stream frame) {\n"
                      "  var int loop.v;\n"
                      "  halt 0;\n"
                      "}\n"
                      "sprite loop$1(stream frame) {\n"
                      "  halt loop.v;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(&session);
}

TEST(Parse, ClassFieldsComeFromTargetSprites) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "class pipe;\n"
                      "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  halt main.n;\n"
                      "}\n"
                      "sprite producer(pipe frame) {\n"
                      "  var int producer.item;\n"
                      "  halt producer.item;\n"
                      "}\n"
                      "sprite consumer(pipe frame) {\n"
                      "  var int consumer.item;\n"
                      "  halt consumer.item;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    EXPECT_EQ(session.program.class_count, 2u);
    pe::U32 stream = pe::program_find_class(&session.program, pe::sym_find(&session.syms, "stream", 6).off);
    pe::U32 pipe = pe::program_find_class(&session.program, pe::sym_find(&session.syms, "pipe", 4).off);
    ASSERT_NE(stream, pe::kNone);
    ASSERT_NE(pipe, pe::kNone);
    EXPECT_EQ(session.program.class_slot_count[stream], 1u);
    EXPECT_EQ(session.program.class_slot_count[pipe], 2u);
    pe::arc_close(&session);
}

TEST(Parse, RejectsSpriteClassWithoutInstanceArgument) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(int stream) {\n"
                      "  halt 1;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(&session);
}

TEST(Parse, RejectsSpriteWithUndefinedClass) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "sprite main(stream frame) {\n  halt 1;\n}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(&session);
}

TEST(Parse, RejectsAllocWithoutClass) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int f = alloc;\n"
                      "  halt 1;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(&session);
}

TEST(Parse, RejectsTailArityMismatch) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  tail worker(frame, 1);\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  halt 2;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(&session);
}

TEST(Parse, RejectsNonFrameIndirectTail) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  tail main.n(frame);\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(&session);
}

TEST(Parse, PrintsCopiedFrameClass) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "class pipe;\n"
                      "sprite main(stream frame) {\n"
                      "  let pipe other = alloc pipe;\n"
                      "  let pipe copy = other;\n"
                      "  halt 1;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&session.program, &printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(printer.buf, "let pipe copy = other;"), nullptr);
    pe::arc_close(&session);
}

TEST(Parse, RejectsUntypedArgument) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, x) {\n"
                      "  halt x;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(&session);
}

TEST(Parse, RejectsUntypedVariable) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  var main.n;\n"
                      "  halt 1;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(&session);
}

TEST(Parse, BoolVariable) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  var bool main.flag = true;\n"
                      "  if main.flag then halt 1;\n"
                      "  else halt 0;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(&session, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(&session);
}

TEST(Parse, ParenthesizedComparisonIsNotChained) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let bool ok = (1 < 2) == true;\n"
                      "  if ok then halt 1;\n"
                      "  else halt 0;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(&session, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(&session);
}

TEST(Parse, LocalAfterIfIsVisible) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  if true then halt 0;\n"
                      "  else halt 0;\n"
                      "  let int later = 7;\n"
                      "  halt later;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::arc_close(&session);
}

TEST(Parse, RepeatedBranchesToOneLabel) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  br true, done, done;\n"
                      "  br true, done, done;\n"
                      "  br false, done, done;\n"
                      "  label done;\n"
                      "  halt 1;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(&session, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(&session);
}

TEST(Parse, RejectsLabelFromAnotherUnit) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int other() {\n"
                      "  label shared;\n"
                      "  return 1;\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  jmp shared;\n"
                      "}\n";
    EXPECT_NE(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::arc_close(&session);
}

TEST(Parse, ConditionalSkipsUntakenDivision) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int z = 0;\n"
                      "  let int x = false ? 1 / z : 4;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(&session, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 4);
    pe::arc_close(&session);
}

TEST(Parse, UserDollarTempDoesNotCollide) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int $tm0 = 3;\n"
                      "  let int x = $tm0 + 4;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(&session, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 7);
    pe::arc_close(&session);
}

TEST(Parse, IdentityAddrCastLoads) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, addr a) {\n"
                      "  let addr b = (addr) a;\n"
                      "  halt 1;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::arc_close(&session);
}

TEST(Parse, RejectsForeignSpriteVariableStore) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  tail next(frame);\n"
                      "}\n"
                      "sprite next(stream frame) {\n"
                      "  main.n = 1;\n"
                      "  halt 0;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(&session);
}

TEST(Parse, AcceptsTwoFrameSpriteParams) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let stream other = alloc stream;\n"
                      "  tail copy(frame, other);\n"
                      "}\n"
                      "sprite copy(stream frame01, stream frame02) {\n"
                      "  var int copy.a;\n"
                      "  var int copy.b;\n"
                      "  frame01.copy.a = frame02.copy.b;\n"
                      "  halt frame01.copy.a;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::arc_close(&session);
}

TEST(Parse, RejectsBareSpriteCall) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  worker(frame);\n"
                      "  halt 1;\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  halt 2;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(&session);
}

TEST(Parse, RejectsLetSpriteCall) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int x = worker(frame);\n"
                      "  halt x;\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  halt 2;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(&session);
}

TEST(Parse, RejectsOverflowingIntegerLiteral) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  halt 18446744073709551616;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(&session);
}

TEST(Parse, PhiPredecessorLabelNamedEntry) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int x = 1;\n"
                      "  jmp entry;\n"
                      "  label entry;\n"
                      "  jmp next;\n"
                      "  label next;\n"
                      "  let int y = phi(entry: x);\n"
                      "  halt y;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(&session, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(&session);
}

TEST(Parse, RejectsHaltSpriteCall) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  halt worker(frame);\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  halt 2;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(&session);
}
