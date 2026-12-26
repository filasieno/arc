#include "pe/api.hpp"
#include "pe/sym.hpp"
#include "pe/scope.hpp"

#include <cstring>
#include <gtest/gtest.h>

TEST(Parse, COperatorsEvaluate) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 19);
    pe::arc_close(state);
}

TEST(Parse, MultiplyBindsTighterThanAdd) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int x = 1 + 2 * 3;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 7);
    pe::arc_close(state);
}

TEST(Parse, UnaryMinusAndBitNot) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int a = -3;\n"
                      "  let int b = ~0;\n"
                      "  halt a + b;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, -4);
    pe::arc_close(state);
}

TEST(Parse, CastTruncatesToI8) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let i8 x = (i8) 300;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 44);
    pe::arc_close(state);
}

TEST(Parse, SizeofI32IsFour) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  halt sizeof i32;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 4);
    pe::arc_close(state);
}

TEST(Parse, SizeofExpressionUsesOperandType) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let u16 x = 1;\n"
                      "  halt sizeof x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 2);
    pe::arc_close(state);
}

TEST(Parse, ParenthesizedCommaYieldsRight) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int x = (1, 2);\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 2);
    pe::arc_close(state);
}

TEST(Parse, ElseIfSelectsMiddle) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  if false then halt 1;\n"
                      "  else if true then halt 2;\n"
                      "  else halt 3;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 2);
    pe::arc_close(state);
}

TEST(Parse, NestedUnbracedIf) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  if true then if true then halt 7; else halt 8;\n"
                      "  else halt 9;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 7);
    pe::arc_close(state);
}

TEST(Parse, DivisionFitsI32Local) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let i32 x = 20 / 3;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 6);
    pe::arc_close(state);
}

TEST(Parse, RejectsChainedComparison) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  halt 1 < 2 < 3;\n"
                      "}\n";
    EXPECT_NE(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::arc_close(state);
}

TEST(Parse, RejectsBoolLessThan) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  halt true < false;\n"
                      "}\n";
    EXPECT_NE(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::arc_close(state);
}

TEST(Parse, ShiftXorAndLogicalOr) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int a = 8 >> 1;\n"
                      "  let int b = 5 ^ 1;\n"
                      "  let bool c = false || true;\n"
                      "  halt c ? a + b : 0;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 8);
    pe::arc_close(state);
}

TEST(Parse, ParenthesesOverridePrecedence) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int x = (1 + 2) * 3;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 9);
    pe::arc_close(state);
}

TEST(Parse, MainIsSprite) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n  halt 1;\n}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::IrSpriteId sprite = pe::ir_sprite_first(pe::arc_program(state));
    ASSERT_FALSE(pe::ir_sprite_none(sprite));
    EXPECT_TRUE(pe::ir_sprite_none(pe::ir_next_sprite(pe::arc_program(state), sprite)));
    EXPECT_FALSE(pe::ir_sprite_none(pe::ir_main_sprite(pe::arc_program(state))));
    pe::arc_close(state);
}

TEST(Parse, RejectsRoutineNamedMainWithoutSprite) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "routine int main() {\n  return 1;\n}\n";
    EXPECT_NE(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::arc_close(state);
}

TEST(Parse, RejectsNonTailSpriteCall) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  next(frame);\n"
                      "}\n"
                      "sprite next(stream frame) {\n"
                      "  halt 0;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Parse, RejectsRoutineCallArityMismatch) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "routine int add(int a, int b) {\n"
                      "  return a + b;\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  let int s = add(1);\n"
                      "  halt s;\n"
                      "}\n";
    EXPECT_NE(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::arc_close(state);
}

TEST(Parse, RejectsEmptyIfBranch) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  if 1 = 1 then { }\n"
                      "  else halt 0;\n"
                      "}\n";
    EXPECT_NE(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::arc_close(state);
}

TEST(Parse, AllocAndExplicitFrameArgument) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  let stream f = alloc stream;\n"
                      "  tail worker(f);\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  halt 2;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::arc_close(state);
}

TEST(Parse, SpriteParamCountIncludesFrame) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame, int x) {\n  halt x;\n}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::IrSpriteId sprite = pe::ir_main_sprite(pe::arc_program(state));
    pe::U32 params = 0;
    for (pe::IrParamId p = pe::ir_sprite_param_first(pe::arc_program(state), sprite); !pe::ir_param_none(p); p = pe::ir_sprite_param_next(pe::arc_program(state), sprite, p)) ++params;
    EXPECT_EQ(params, 2u);
    pe::arc_close(state);
}

TEST(Parse, RejectsFrameCreationSyntax) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  let int p = frame worker;\n"
                      "  tail worker(p);\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  halt 2;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Parse, RejectsSpriteCallWithoutFrame) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  tail worker();\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  halt 2;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Parse, RejectsSpriteWithoutFrameParameter) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main() {\n  halt 1;\n}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Parse, RejectsSwitchStatement) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  let stream f = alloc stream;\n"
                      "  switch f;\n"
                      "}\n";
    EXPECT_NE(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::arc_close(state);
}

TEST(Parse, SpriteVariableQualifiedName) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  main.n = 4;\n"
                      "  halt main.n;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::IrSlotId slot = pe::ir_slot_first(pe::arc_program(state));
    ASSERT_FALSE(pe::ir_slot_none(slot));
    EXPECT_TRUE(pe::ir_slot_none(pe::ir_next_slot(pe::arc_program(state), slot)));
    pe::arc_close(state);
}

TEST(Parse, ScopeGraphRejectsUnresolvedLocal) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  halt missing;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Parse, ScopeGraphResolvesRoutineName) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int inc(int a) {\n"
                      "  return a + 1;\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  let int s = inc(2);\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    ASSERT_NE(pe::ast_names(pe::arc_ast(state)), nullptr);
    pe::ScopeId root = pe::scope_root(pe::ast_names(pe::arc_ast(state)));
    pe::SymId name = pe::sym_find(pe::ast_syms(pe::arc_ast(state)), "inc", 3);
    pe::DefId decl = pe::scope_resolve(state, root, name, pe::NameNs::Routine);
    EXPECT_FALSE(pe::def_none(decl));
    pe::arc_close(state);
}

TEST(Parse, RejectsForeignSpriteVariable) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  main.n = 4;\n"
                      "  tail next(frame);\n"
                      "}\n"
                      "sprite next(stream frame) {\n"
                      "  halt main.n;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Parse, DollarSuffixSpriteKeepsOwnVariable) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 9);
    pe::arc_close(state);
}

TEST(Parse, RejectsDollarSuffixForeignRead) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Parse, ClassFieldsComeFromTargetSprites) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::U32 classes = 0;
    for (pe::IrClassId c = pe::ir_class_first(pe::arc_program(state)); !pe::ir_class_none(c); c = pe::ir_next_class(pe::arc_program(state), c)) ++classes;
    EXPECT_EQ(classes, 2u);
    pe::IrClassId stream = pe::program_find_class(pe::arc_program(state), pe::sym_find(pe::program_syms(pe::arc_program(state)), "stream", 6));
    pe::IrClassId pipe = pe::program_find_class(pe::arc_program(state), pe::sym_find(pe::program_syms(pe::arc_program(state)), "pipe", 4));
    ASSERT_FALSE(pe::ir_class_none(stream));
    ASSERT_FALSE(pe::ir_class_none(pipe));
    pe::U32 stream_slots = 0;
    pe::U32 pipe_slots = 0;
    for (pe::IrSlotId s = pe::ir_slot_first(pe::arc_program(state)); !pe::ir_slot_none(s); s = pe::ir_next_slot(pe::arc_program(state), s)) {
        if (pe::ir_slot_class(pe::arc_program(state), s) == stream) ++stream_slots;
        if (pe::ir_slot_class(pe::arc_program(state), s) == pipe) ++pipe_slots;
    }
    EXPECT_EQ(stream_slots, 1u);
    EXPECT_EQ(pipe_slots, 2u);
    pe::arc_close(state);
}

TEST(Parse, RejectsSpriteClassWithoutInstanceArgument) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(int stream) {\n"
                      "  halt 1;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Parse, RejectsSpriteWithUndefinedClass) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "sprite main(stream frame) {\n  halt 1;\n}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Parse, RejectsAllocWithoutClass) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int f = alloc;\n"
                      "  halt 1;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Parse, RejectsTailArityMismatch) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  tail worker(frame, 1);\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  halt 2;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Parse, RejectsNonFrameIndirectTail) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  tail main.n(frame);\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Parse, PrintsCopiedFrameClass) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "class pipe;\n"
                      "sprite main(stream frame) {\n"
                      "  let pipe other = alloc pipe;\n"
                      "  let pipe copy = other;\n"
                      "  halt 1;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, pe::arc_program(state), printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "let pipe copy = other;"), nullptr);
    pe::arc_close(state);
}

TEST(Parse, RejectsUntypedArgument) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, x) {\n"
                      "  halt x;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Parse, RejectsUntypedVariable) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  var main.n;\n"
                      "  halt 1;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Parse, BoolVariable) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  var bool main.flag = true;\n"
                      "  if main.flag then halt 1;\n"
                      "  else halt 0;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(state);
}

TEST(Parse, ParenthesizedComparisonIsNotChained) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let bool ok = (1 < 2) == true;\n"
                      "  if ok then halt 1;\n"
                      "  else halt 0;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(state);
}

TEST(Parse, LocalAfterIfIsVisible) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  if true then halt 0;\n"
                      "  else halt 0;\n"
                      "  let int later = 7;\n"
                      "  halt later;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::arc_close(state);
}

TEST(Parse, RepeatedBranchesToOneLabel) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  br true, done, done;\n"
                      "  br true, done, done;\n"
                      "  br false, done, done;\n"
                      "  label done;\n"
                      "  halt 1;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(state);
}

TEST(Parse, RejectsLabelFromAnotherUnit) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int other() {\n"
                      "  label shared;\n"
                      "  return 1;\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  jmp shared;\n"
                      "}\n";
    EXPECT_NE(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::arc_close(state);
}

TEST(Parse, ConditionalSkipsUntakenDivision) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int z = 0;\n"
                      "  let int x = false ? 1 / z : 4;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 4);
    pe::arc_close(state);
}

TEST(Parse, UserDollarTempDoesNotCollide) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int $tm0 = 3;\n"
                      "  let int x = $tm0 + 4;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 7);
    pe::arc_close(state);
}

TEST(Parse, IdentityAddrCastLoads) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, addr a) {\n"
                      "  let addr b = (addr) a;\n"
                      "  halt 1;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::arc_close(state);
}

TEST(Parse, RejectsForeignSpriteVariableStore) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  tail next(frame);\n"
                      "}\n"
                      "sprite next(stream frame) {\n"
                      "  main.n = 1;\n"
                      "  halt 0;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Parse, AcceptsTwoFrameSpriteParams) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::arc_close(state);
}

TEST(Parse, RejectsBareSpriteCall) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  worker(frame);\n"
                      "  halt 1;\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  halt 2;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Parse, RejectsLetSpriteCall) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int x = worker(frame);\n"
                      "  halt x;\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  halt 2;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Parse, RejectsOverflowingIntegerLiteral) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  halt 18446744073709551616;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Parse, PhiPredecessorLabelNamedEntry) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(state);
}

TEST(Parse, RejectsHaltSpriteCall) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  halt worker(frame);\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  halt 2;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}
