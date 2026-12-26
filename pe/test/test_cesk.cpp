#include "pe/sym.hpp"
#include "pe/api.hpp"

#include <gtest/gtest.h>

static pe::Value run_ok(const char* src, const pe::Value* args, pe::U32 argc) {
    pe::ArcState* state = pe::arc_alloc();
    EXPECT_EQ(pe::arc_open(state), pe::Status::Ok);
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    EXPECT_EQ(pe::arc_run(state, args, argc, &result), pe::Status::Ok);
    pe::arc_close(state);
    return result;
}

TEST(Cesk, HaltLiteral) {
    const char* src = "class stream;\n" "sprite main(stream frame) {\n  halt 42;\n}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 42);
}

TEST(Cesk, RoutineAdd) {
    const char* src = "class stream;\n" "routine int add(int a, int b) {\n"
                      "  return a + b;\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  let int s = add(2, 3);\n"
                      "  halt s;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 5);
}

TEST(Cesk, SpriteStreamVariable) {
    const char* src = "class stream;\n" "sprite main(stream frame, int x) {\n"
                      "  var int main.n;\n"
                      "  main.n = x;\n"
                      "  halt main.n;\n"
                      "}\n";
    pe::Value args[1] = {{9, 0}};
    pe::Value result = run_ok(src, args, 1);
    EXPECT_EQ(result.data, 9);
}

TEST(Cesk, SpriteTailCallsSprite) {
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  main.n = 7;\n"
                      "  tail next(frame, main.n);\n"
                      "}\n"
                      "sprite next(stream frame, int n) {\n"
                      "  halt n;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 7);
}

TEST(Cesk, SpriteCallsRoutineThenContinues) {
    const char* src = "class stream;\n" "routine int inc(int a) {\n"
                      "  return a + 1;\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  main.n = 4;\n"
                      "  let int s = inc(main.n);\n"
                      "  main.n = s;\n"
                      "  tail done(frame, main.n);\n"
                      "}\n"
                      "sprite done(stream frame, int n) {\n"
                      "  halt n;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 5);
}

TEST(Cesk, SpriteLoop) {
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  tail loop(frame, 3);\n"
                      "}\n"
                      "sprite loop(stream frame, int n) {\n"
                      "  if n = 0 then halt 1;\n"
                      "  else {\n"
                      "    let int k = n - 1;\n"
                      "    tail loop(frame, k);\n"
                      "  }\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 1);
}

TEST(Cesk, WideRoutineCall) {
    const char* src = "class stream;\n" "routine int sum17(int a, int b, int c, int d, int e, int f, int g, int h, int i, int j, int k, int l, int m, int n, int o, int p, int q) {\n"
                      "  return a + q;\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  let int s = sum17(1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4);\n"
                      "  halt s;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 5);
}

TEST(Cesk, LongTailLoopDoesNotExhaustStore) {
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  tail loop(frame, 20000);\n"
                      "}\n"
                      "sprite loop(stream frame, int n) {\n"
                      "  if n = 0 then halt n;\n"
                      "  else {\n"
                      "    let int k = n - 1;\n"
                      "    tail loop(frame, k);\n"
                      "  }\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 0);
}

TEST(Cesk, LargeIntegerLiteral) {
    const char* src = "class stream;\n" "sprite main(stream frame) {\n  halt 5000000000;\n}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 5000000000LL);
}

TEST(Cesk, ProducerConsumerCps) {
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  var int main.prod;\n"
                      "  var int main.cons;\n"
                      "  tail producer(frame, frame);\n"
                      "}\n"
                      "sprite producer(stream frame, stream other) {\n"
                      "  tail consumer(other, 4);\n"
                      "}\n"
                      "sprite consumer(stream frame, int item) {\n"
                      "  let int r = item + 3;\n"
                      "  halt r;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 7);
}

TEST(Cesk, CpsTailReentersProducerFrame) {
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  var int main.prod;\n"
                      "  var int main.cons;\n"
                      "  tail producer(frame, 0, 0);\n"
                      "}\n"
                      "sprite producer(stream frame, int step, int item) {\n"
                      "  if step = 0 then tail consumer(frame, 1);\n"
                      "  else {\n"
                      "    let int r = item + 10;\n"
                      "    halt r;\n"
                      "  }\n"
                      "}\n"
                      "sprite consumer(stream frame, int item) {\n"
                      "  let int n = item + 1;\n"
                      "  tail producer(frame, 1, n);\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 12);
}

TEST(Cesk, FrameLocalsStayInTheirFrame) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  let int t = 3;\n"
                      "  tail worker(frame);\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  halt t;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Cesk, SameVarNameOnTwoSpritesStayPrivate) {
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  main.n = 4;\n"
                      "  tail next(frame, main.n);\n"
                      "}\n"
                      "sprite next(stream frame, int x) {\n"
                      "  var int next.n;\n"
                      "  next.n = x + 1;\n"
                      "  halt next.n;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 5);
}

TEST(Cesk, AllocPassesFreshFrame) {
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  let stream other = alloc stream;\n"
                      "  tail worker(other, 6);\n"
                      "}\n"
                      "sprite worker(stream frame, int n) {\n"
                      "  halt n;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 6);
}

TEST(Cesk, FreshFrameKeepsSlotInitializer) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  let stream other = alloc stream;\n"
                      "  tail worker(other);\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  var int worker.n = 2;\n"
                      "  halt worker.n;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::IrSlotId slot = pe::program_find_slot(pe::arc_program(state), pe::sym_find(pe::program_syms(pe::arc_program(state)), "worker", 6), pe::sym_find(pe::program_syms(pe::arc_program(state)), "n", 1));
    ASSERT_FALSE(pe::ir_slot_none(slot));
    pe::Bind bind{};
    bind.slot = slot;
    bind.value = 8;
    bind.kind = static_cast<pe::U8>(pe::ValKind::Int);
    bind.is_static = 1;
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run_slots(state, pe::arc_program(state), nullptr, 0, &bind, 1, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 2);
    pe::arc_close(state);
}

TEST(Cesk, SharedFrameKeepsMainBind) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  tail worker(frame);\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  var int worker.n = 2;\n"
                      "  halt worker.n;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::IrSlotId slot = pe::program_find_slot(pe::arc_program(state), pe::sym_find(pe::program_syms(pe::arc_program(state)), "worker", 6), pe::sym_find(pe::program_syms(pe::arc_program(state)), "n", 1));
    ASSERT_FALSE(pe::ir_slot_none(slot));
    pe::Bind bind{};
    bind.slot = slot;
    bind.value = 8;
    bind.kind = static_cast<pe::U8>(pe::ValKind::Int);
    bind.is_static = 1;
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run_slots(state, pe::arc_program(state), nullptr, 0, &bind, 1, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 8);
    pe::arc_close(state);
}

TEST(Cesk, RejectsNonFrameFirstArgument) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  tail worker(1);\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  halt 2;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Cesk, RejectsFrameOfWrongClass) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "class pipe;\n"
                      "sprite main(stream frame) {\n"
                      "  let pipe other = alloc pipe;\n"
                      "  tail worker(other);\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  halt 2;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    EXPECT_NE(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    pe::arc_close(state);
}

TEST(Cesk, NamedClassKeepsOwnFields) {
    const char* src = "class stream;\n"
                      "class pipe;\n"
                      "sprite main(stream frame) {\n"
                      "  let pipe other = alloc pipe;\n"
                      "  tail worker(other);\n"
                      "}\n"
                      "sprite worker(pipe frame) {\n"
                      "  var int worker.n = 4;\n"
                      "  halt worker.n;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 4);
}

TEST(Cesk, TailFrameUsesAllocInstance) {
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let stream other = alloc stream;\n"
                      "  tail other(other);\n"
                      "}\n"
                      "sprite next(stream frame) {\n"
                      "  halt 9;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 9);
}

TEST(Cesk, TailFrameTwoFramesPicksMatchingSprite) {
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let stream other = alloc stream;\n"
                      "  tail other(frame, other);\n"
                      "}\n"
                      "sprite copy(stream frame01, stream frame02) {\n"
                      "  var int copy.b;\n"
                      "  frame02.copy.b = 7;\n"
                      "  halt frame02.copy.b;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 7);
}

TEST(Cesk, TailFramePicksMatchingExtraFrameClass) {
    const char* src = "class stream;\n"
                      "class other;\n"
                      "sprite main(stream frame) {\n"
                      "  let stream a = alloc stream;\n"
                      "  let other b = alloc other;\n"
                      "  tail a(frame, b);\n"
                      "}\n"
                      "sprite copy(stream frame01, other frame02) {\n"
                      "  halt 4;\n"
                      "}\n"
                      "sprite wrong(stream frame01, stream frame02) {\n"
                      "  halt 1;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 4);
}

TEST(Cesk, TailFrameAcceptsFrameAsAddr) {
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let stream other = alloc stream;\n"
                      "  tail other(other, other);\n"
                      "}\n"
                      "sprite next(stream frame, addr p) {\n"
                      "  halt 5;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 5);
}

TEST(Cesk, TailFrameAcceptsFittingLiteral) {
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let stream other = alloc stream;\n"
                      "  tail other(other, 7);\n"
                      "}\n"
                      "sprite narrow(stream frame, i32 x) {\n"
                      "  halt x;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 7);
}

TEST(Cesk, TailFrameLiteralPrefersExactInt) {
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let stream other = alloc stream;\n"
                      "  tail other(other, 7);\n"
                      "}\n"
                      "sprite wide(stream frame, int x) {\n"
                      "  halt x;\n"
                      "}\n"
                      "sprite narrow(stream frame, i32 x) {\n"
                      "  halt 1;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 7);
}

TEST(Cesk, TailFramePicksMatchingNumericType) {
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let stream other = alloc stream;\n"
                      "  let int x = 7;\n"
                      "  tail other(other, x);\n"
                      "}\n"
                      "sprite wide(stream frame, int x) {\n"
                      "  halt x;\n"
                      "}\n"
                      "sprite narrow(stream frame, i8 x) {\n"
                      "  halt 1;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 7);
}

TEST(Cesk, TailFrameRejectsAmbiguousSprite) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let stream other = alloc stream;\n"
                      "  tail other(other);\n"
                      "}\n"
                      "sprite next(stream frame) {\n"
                      "  halt 9;\n"
                      "}\n"
                      "sprite done(stream frame) {\n"
                      "  halt 3;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    EXPECT_NE(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    pe::arc_close(state);
}

TEST(Cesk, CompactKeepsCallerLocalsAcrossDeepTail) {
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int keep = 5;\n"
                      "  tail loop(frame, 40, keep);\n"
                      "}\n"
                      "sprite loop(stream frame, int n, int keep) {\n"
                      "  if n = 0 then halt keep;\n"
                      "  else {\n"
                      "    let int a = keep + 1;\n"
                      "    let int b = a + 1;\n"
                      "    let int c = b + 1;\n"
                      "    let int d = c + 1;\n"
                      "    let int k = n - 1;\n"
                      "    tail loop(frame, k, keep);\n"
                      "  }\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 5);
}

TEST(Cesk, IfSelectsThenBranch) {
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  if 1 < 2 then halt 10;\n"
                      "  else halt 20;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 10);
}
