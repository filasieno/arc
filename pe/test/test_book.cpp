#include "pe/api.hpp"
#include "pe/bta.hpp"

#include <cstring>
#include <gtest/gtest.h>

static bool has_op_flag(const pe::Program* program, pe::StmtOp op, pe::U32 bit) {
    for (pe::U32 i = 0; i < program->stmt_count; ++i) {
        if (program->stmt_op[i] == static_cast<pe::U8>(op) && pe::stmt_has_flag(program->stmt_flags[i], bit)) return true;
    }
    return false;
}

static pe::U32 count_text(const char* hay, const char* needle) {
    pe::U32 n = 0;
    const char* p = hay;
    while (p != nullptr && (p = std::strstr(p, needle)) != nullptr) {
        ++n;
        p += std::strlen(needle);
    }
    return n;
}

TEST(Book, OnlineSafetyAgreesWithBta) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int x) {\n"
                      "  let int y = x + 1;\n"
                      "  halt y;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value args[1] = {{4, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 5);
    EXPECT_EQ(specialized.data, source.data);
    pe::session_close(&session);
}

TEST(Book, OnlineSafetyRejectsStaticFlagOnDynamicAdd) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int x) {\n"
                      "  let int y = x + 1;\n"
                      "  halt y;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::U8 main_div[1] = {static_cast<pe::U8>(pe::BindTime::Dynamic)};
    pe::U8* param_div = static_cast<pe::U8*>(pe::arena_alloc(&session.arena, session.program.param_count + 1u, 1));
    pe::U8* slot_div = static_cast<pe::U8*>(pe::arena_alloc(&session.arena, session.program.slot_count + 1u, 1));
    pe::U8* stmt_div = static_cast<pe::U8*>(pe::arena_alloc(&session.arena, session.program.stmt_count + 1u, 1));
    ASSERT_NE(param_div, nullptr);
    ASSERT_NE(slot_div, nullptr);
    ASSERT_NE(stmt_div, nullptr);
    ASSERT_EQ(pe::program_division(&session.program, main_div, 1, param_div, slot_div, stmt_div), pe::Status::Ok);
    pe::U32 add = pe::kNone;
    for (pe::U32 i = 0; i < session.program.stmt_count; ++i) {
        if (session.program.stmt_op[i] == static_cast<pe::U8>(pe::StmtOp::Add)) add = i;
    }
    ASSERT_NE(add, pe::kNone);
    EXPECT_EQ(stmt_div[add], static_cast<pe::U8>(pe::BindTime::Dynamic));
    session.program.stmt_flags[add] |= pe::DemandStatic;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    EXPECT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::BadArg);
    pe::session_close(&session);
}

TEST(Book, UnfoldStaticNonrecursiveCall) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int add(int a, int b) {\n"
                      "  return a + b;\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  let int s = add(2, 3);\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Call, pe::FlagUnfold));
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&residual, &printer), pe::Status::Ok);
    pe::Bool sprite_calls = false;
    for (pe::U32 i = 0; i < residual.stmt_count; ++i) {
        if (residual.stmt_op[i] == static_cast<pe::U8>(pe::StmtOp::Call)) sprite_calls = true;
    }
    EXPECT_EQ(sprite_calls, false);
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 5);
    pe::session_close(&session);
}

TEST(Book, RecursiveCallResidualizes) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int down(int n) {\n"
                      "  if n = 0 then return 1;\n"
                      "  else {\n"
                      "    let int t = down(n - 1);\n"
                      "    return t;\n"
                      "  }\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  let int s = down(3);\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Call, pe::FlagResidualCall));
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&residual, &printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(printer.buf, "down("), nullptr);
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, nullptr, 0, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, nullptr, 0, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 1);
    EXPECT_EQ(specialized.data, source.data);
    pe::session_close(&session);
}

TEST(Book, DynamicBranchDoesNotUnfoldRecursiveCall) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int down(int n) {\n"
                      "  if n = 0 then return 1;\n"
                      "  else {\n"
                      "    let int t = down(n - 1);\n"
                      "    return t;\n"
                      "  }\n"
                      "}\n"
                      "sprite main(stream frame, int x) {\n"
                      "  if x = 0 then {\n"
                      "    let int s = down(3);\n"
                      "    halt s;\n"
                      "  } else halt 0;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value args[1] = {{0, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, specialized.data);
    args[0].data = 2;
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, specialized.data);
    pe::session_close(&session);
}

TEST(Book, GrowingStaticArgIsGeneralized) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  tail loop(frame, 0, n);\n"
                      "}\n"
                      "sprite loop(stream frame, int k, int n) {\n"
                      "  var int loop.v;\n"
                      "  loop.v = k;\n"
                      "  if k = n then halt loop.v;\n"
                      "  else {\n"
                      "    let int t = k + 1;\n"
                      "    tail loop(frame, t, n);\n"
                      "  }\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_division(&session.program, &printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(printer.buf, "Generalize"), nullptr);
    pe::Value args[1] = {{3, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 3);
    EXPECT_EQ(specialized.data, source.data);
    pe::session_close(&session);
}

TEST(Book, PartialFrameKeepsStaticSlot) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int d) {\n"
                      "  var int main.s;\n"
                      "  var int main.t;\n"
                      "  frame.main.s = 7;\n"
                      "  frame.main.t = d;\n"
                      "  halt frame.main.s + frame.main.t;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value args[1] = {{5, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 12);
    EXPECT_EQ(specialized.data, source.data);
    pe::session_close(&session);
}

TEST(Book, DeadNameIsDynamic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int unused = 1;\n"
                      "  halt 2;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 2);
    pe::session_close(&session);
}

TEST(Book, LetInsertionLiftsStaticOperand) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int x) {\n"
                      "  let int y = x + 1;\n"
                      "  halt y;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&residual, &printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(printer.buf, "$p"), nullptr);
    pe::Value args[1] = {{8, 0}};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 9);
    pe::session_close(&session);
}

TEST(Book, ResidualCallsShare) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int pick(int x) {\n"
                      "  return x;\n"
                      "}\n"
                      "sprite main(stream frame, int x) {\n"
                      "  let int a = pick(x);\n"
                      "  let int b = pick(x);\n"
                      "  halt a;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&residual, &printer), pe::Status::Ok);
    EXPECT_EQ(count_text(printer.buf, "= pick("), 1u);
    pe::Value args[1] = {{6, 0}};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 6);
    pe::session_close(&session);
}

TEST(Book, DynamicRoutineCallReturnsIntoResidual) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int pick(int x) {\n"
                      "  return x;\n"
                      "}\n"
                      "sprite main(stream frame, int x) {\n"
                      "  let int s = pick(x);\n"
                      "  let int t = s + 1;\n"
                      "  halt t;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&residual, &printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(printer.buf, "pick("), nullptr);
    pe::Value args[1] = {{4, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 5);
    EXPECT_EQ(specialized.data, source.data);
    pe::session_close(&session);
}

TEST(Adv, GrowingArgDoesNotExplodePolyvariants) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  tail loop(frame, 0, n);\n"
                      "}\n"
                      "sprite loop(stream frame, int k, int n) {\n"
                      "  var int loop.v;\n"
                      "  loop.v = k;\n"
                      "  if k = n then halt loop.v;\n"
                      "  else {\n"
                      "    let int t = k + 1;\n"
                      "    tail loop(frame, t, n);\n"
                      "  }\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    EXPECT_LT(residual.sprite_count, 8u);
    pe::Value args[1] = {{20, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, specialized.data);
    pe::session_close(&session);
}

TEST(Adv, RecursiveResidualKeepsMixOnZeroAndMany) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int down(int n) {\n"
                      "  if n = 0 then return 1;\n"
                      "  else {\n"
                      "    let int t = down(n - 1);\n"
                      "    return t;\n"
                      "  }\n"
                      "}\n"
                      "sprite main(stream frame, int n) {\n"
                      "  let int s = down(n);\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value zero[1] = {{0, 0}};
    pe::Value many[1] = {{6, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, zero, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, zero, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, specialized.data);
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, many, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, many, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, specialized.data);
    pe::session_close(&session);
}

TEST(Adv, PartialFrameOtherInstanceStaysIndependent) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int d) {\n"
                      "  var int main.s;\n"
                      "  var int main.t;\n"
                      "  let stream other = alloc stream;\n"
                      "  frame.main.s = 7;\n"
                      "  other.main.s = 1;\n"
                      "  frame.main.t = d;\n"
                      "  halt frame.main.s + other.main.s + frame.main.t;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value args[1] = {{4, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 12);
    EXPECT_EQ(specialized.data, source.data);
    pe::session_close(&session);
}

TEST(Adv, PendingBlockAfterRoutineCallKeepsMix) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int pick(int x) {\n"
                      "  if x = 0 then return 1;\n"
                      "  else return 2;\n"
                      "}\n"
                      "sprite main(stream frame, int n) {\n"
                      "  if n = 0 then {\n"
                      "    let int s = pick(n);\n"
                      "    halt s;\n"
                      "  } else halt 9;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value args0[1] = {{0, 0}};
    pe::Value args1[1] = {{1, 0}};
    pe::Value source0{};
    pe::Value specialized0{};
    pe::Value source1{};
    pe::Value specialized1{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args0, 1, &source0), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args0, 1, &specialized0), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args1, 1, &source1), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args1, 1, &specialized1), pe::Status::Ok);
    EXPECT_EQ(source0.data, 1);
    EXPECT_EQ(specialized0.data, source0.data);
    EXPECT_EQ(source1.data, 9);
    EXPECT_EQ(specialized1.data, source1.data);
    pe::session_close(&session);
}

TEST(Adv, PolyvariantRecheckKeepsLaterDynamicCall) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int id(int x) {\n"
                      "  return x;\n"
                      "}\n"
                      "sprite main(stream frame, int n) {\n"
                      "  let int a = id(1);\n"
                      "  let int b = id(n);\n"
                      "  halt a + b;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&residual, &printer), pe::Status::Ok);
    EXPECT_EQ(std::strstr(printer.buf, "halt 1"), nullptr);
    pe::Value args[1] = {{4, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 5);
    EXPECT_EQ(specialized.data, source.data);
    pe::session_close(&session);
}

TEST(Adv, CongruenceLiftsStoredSlot) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  var int main.v;\n"
                      "  frame.main.v = 1;\n"
                      "  if n = 0 then {\n"
                      "    frame.main.v = n;\n"
                      "    halt frame.main.v;\n"
                      "  } else {\n"
                      "    frame.main.v = 2;\n"
                      "    halt frame.main.v;\n"
                      "  }\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value args[1] = {{0, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 0);
    EXPECT_EQ(specialized.data, source.data);
    pe::session_close(&session);
}

TEST(Adv, CongruenceLiftsCallFromDynamicReturn) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int wrap(int x) {\n"
                      "  return x;\n"
                      "}\n"
                      "sprite main(stream frame, int n) {\n"
                      "  let int s = wrap(n);\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value args[1] = {{8, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 8);
    EXPECT_EQ(specialized.data, source.data);
    pe::session_close(&session);
}

TEST(Adv, TwoPhisPatchIndependently) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  jmp start;\n"
                      "  label start;\n"
                      "  let int i = phi(entry: n, body: k);\n"
                      "  let int s = phi(entry: 0, body: t);\n"
                      "  let bool done = i = 0;\n"
                      "  br done, finish, body;\n"
                      "  label body;\n"
                      "  let int k = i - 1;\n"
                      "  let int t = s + i;\n"
                      "  jmp start;\n"
                      "  label finish;\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value args[1] = {{3, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 6);
    EXPECT_EQ(specialized.data, source.data);
    pe::session_close(&session);
}

TEST(Adv, StaticTailToOtherSpriteKeepsResidualUnit) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  tail worker(frame, 8);\n"
                      "}\n"
                      "sprite worker(stream frame, int x) {\n"
                      "  var int worker.v;\n"
                      "  worker.v = x + 1;\n"
                      "  halt worker.v;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&residual, &printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(printer.buf, "tail "), nullptr);
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, nullptr, 0, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, nullptr, 0, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 9);
    EXPECT_EQ(specialized.data, source.data);
    pe::session_close(&session);
}

TEST(Adv, CompressedDynamicLoopStillMatchesInterpreter) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  jmp start;\n"
                      "  label start;\n"
                      "  let int i = phi(entry: n, body: k);\n"
                      "  let bool done = i = 0;\n"
                      "  br done, finish, body;\n"
                      "  label body;\n"
                      "  let int k = i - 1;\n"
                      "  jmp start;\n"
                      "  label finish;\n"
                      "  halt i;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value args[1] = {{4, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 0);
    EXPECT_EQ(specialized.data, source.data);
    pe::session_close(&session);
}

TEST(Adv, StaticTailUnfoldKeepsResidualNamesInCaller) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "dynamic buffer data;\n"
                      "sprite worker(stream frame) {\n"
                      "  let int y = load int data, 0;\n"
                      "  halt y;\n"
                      "}\n"
                      "sprite main(stream frame, int x) {\n"
                      "  alloc data, 1;\n"
                      "  store data, 0, x;\n"
                      "  tail worker(frame);\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value args[1] = {{8, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 8);
    EXPECT_EQ(specialized.data, source.data);
    pe::session_close(&session);
}

TEST(Adv, StaticTailToSlotlessOtherSpriteKeepsResidualUnit) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  tail worker(frame, 8);\n"
                      "}\n"
                      "sprite worker(stream frame, int x) {\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&residual, &printer), pe::Status::Ok);
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, nullptr, 0, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, nullptr, 0, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 8);
    EXPECT_EQ(specialized.data, source.data);
    pe::session_close(&session);
}

TEST(Adv, DynamicArgTailToOtherSpriteKeepsResidualUnit) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int x) {\n"
                      "  tail worker(frame, x);\n"
                      "}\n"
                      "sprite worker(stream frame, int n) {\n"
                      "  halt n;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&residual, &printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(printer.buf, "tail "), nullptr);
    pe::Value args[1] = {{6, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 6);
    EXPECT_EQ(specialized.data, source.data);
    pe::session_close(&session);
}

