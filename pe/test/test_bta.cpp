#include "pe/api.hpp"

#include <cstring>
#include <gtest/gtest.h>

static pe::Value run_ok(const char* src, const pe::Value* args, pe::U32 argc) {
    pe::Session session{};
    EXPECT_EQ(pe::session_open(&session), pe::Status::Ok);
    EXPECT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    EXPECT_EQ(pe::session_run(&session, args, argc, &result), pe::Status::Ok);
    pe::session_close(&session);
    return result;
}

TEST(Parse, LabelJumpPhiLoop) {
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
    pe::session_close(&session);
}

TEST(Parse, RejectsUnknownJumpLabel) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  jmp missing;\n"
                      "}\n";
    EXPECT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::session_close(&session);
}

TEST(Parse, RejectsLoadOffsetBool) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int x = load int frame, true;\n"
                      "  halt x;\n"
                      "}\n";
    EXPECT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::session_close(&session);
}

TEST(Parse, AddrLoadStoreTyped) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  store frame, 1, 9;\n"
                      "  let int x = load int frame, 1;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::session_close(&session);
}

TEST(Cesk, JumpLoopCountsDown) {
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  jmp start;\n"
                      "  label start;\n"
                      "  let int i = phi(entry: 3, body: k);\n"
                      "  let bool done = i = 0;\n"
                      "  br done, finish, body;\n"
                      "  label body;\n"
                      "  let int k = i - 1;\n"
                      "  jmp start;\n"
                      "  label finish;\n"
                      "  halt i;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 0);
}

TEST(Cesk, LoadStoreOffset) {
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  store frame, 1, 11;\n"
                      "  let int x = load int frame, 1;\n"
                      "  halt x;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 11);
}

TEST(Bta, StaticVariableIsSpecialized) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, static int n, int x) {\n"
                      "  let int s = n + 1;\n"
                      "  let int t = s + x;\n"
                      "  halt t;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal args[2]{};
    args[0].op = static_cast<pe::U8>(pe::AbsOp::StaticInt);
    args[0].payload = 4;
    args[1].op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, args, 2, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&residual, &printer), pe::Status::Ok);
    EXPECT_EQ(std::strstr(printer.buf, "n + 1"), nullptr);
    EXPECT_NE(std::strstr(printer.buf, "5 + x"), nullptr);
    pe::session_close(&session);
}

TEST(Bta, StaticConstantFolds) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, static int n) {\n"
                      "  let static int s = n + 2;\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal stat{};
    stat.op = static_cast<pe::U8>(pe::AbsOp::StaticInt);
    stat.payload = 5;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &stat, 1, &residual), pe::Status::Ok);
    pe::Value args[1] = {{5, 0}};
    pe::Value result{};
    pe::U32 residual_args = residual.sprite_param_count[residual.main_sprite] - 1u;
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, residual_args == 0 ? nullptr : args, residual_args, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 7);
    pe::session_close(&session);
}

TEST(Bta, RejectsStaticAnnotationOnDynamicValue) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  let static int s = n + 1;\n"
                      "  halt s;\n"
                      "}\n";
    EXPECT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::session_close(&session);
}

TEST(Bta, StaticParamRequiresConstant) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, static int n) {\n"
                      "  halt n;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    EXPECT_NE(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::session_close(&session);
}

TEST(Peval, DynamicAnnotationIsNotFoldedFromAConstant) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, dynamic int n) {\n"
                      "  let int s = n + 1;\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal known{};
    known.op = static_cast<pe::U8>(pe::AbsOp::StaticInt);
    known.payload = 4;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &known, 1, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&residual, &printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(printer.buf, "n +"), nullptr);
    EXPECT_EQ(std::strstr(printer.buf, "halt 5"), nullptr);
    pe::Value args[1] = {{4, 0}};
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 5);
    pe::session_close(&session);
}

TEST(Bta, DynamicDemandKeepsResidualStatement) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let dynamic int s = 4;\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&residual, &printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(printer.buf, "let"), nullptr);
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 4);
    pe::session_close(&session);
}

TEST(Bta, FlagsRoundTripThroughPrintAndSpecialize) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, static int n, int x) {\n"
                      "  let static int s = n + 1;\n"
                      "  let dynamic int t = x;\n"
                      "  halt t;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Printer before{};
    before.arena = &session.arena;
    ASSERT_EQ(pe::print_division(&session.program, &before), pe::Status::Ok);
    EXPECT_NE(std::strstr(before.buf, "DemandStatic"), nullptr);
    EXPECT_NE(std::strstr(before.buf, "DemandDynamic"), nullptr);
    EXPECT_NE(std::strstr(before.buf, "Live"), nullptr);
    pe::AbsVal args[2]{};
    args[0].op = static_cast<pe::U8>(pe::AbsOp::StaticInt);
    args[0].payload = 3;
    args[1].op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, args, 2, &residual), pe::Status::Ok);
    pe::Printer after{};
    after.arena = &session.arena;
    ASSERT_EQ(pe::print_division(&session.program, &after), pe::Status::Ok);
    EXPECT_NE(std::strstr(after.buf, "DemandStatic"), nullptr);
    EXPECT_NE(std::strstr(after.buf, "Static"), nullptr);
    EXPECT_NE(std::strstr(after.buf, "Dynamic"), nullptr);
    pe::session_close(&session);
}

TEST(Bta, DynamicParamStaysResidual) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, dynamic int n) {\n"
                      "  let int s = n + 1;\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::program_add_atom(&session.program, pe::AtomOp::Local, 0);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value args[1] = {{4, 0}};
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 5);
    pe::session_close(&session);
}

TEST(Bta, PhiHidesDynamicFlow) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  jmp start;\n"
                      "  label start;\n"
                      "  let int i = phi(entry: n, start: i);\n"
                      "  halt i;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value args[1] = {{9, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, specialized.data);
    pe::session_close(&session);
}

TEST(Bta, SlotHidesDynamicFlow) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  var int main.v;\n"
                      "  main.v = n;\n"
                      "  halt main.v;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value args[1] = {{6, 0}};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 6);
    pe::session_close(&session);
}

TEST(Bta, CallHidesDynamicFlow) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int id(int x) {\n"
                      "  return x;\n"
                      "}\n"
                      "sprite main(stream frame, int n) {\n"
                      "  let int s = id(n);\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value args[1] = {{4, 0}};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 4);
    pe::session_close(&session);
}

TEST(Bta, PolyvariantStaticCallStaysFolded) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int id(int x) {\n"
                      "  return x;\n"
                      "}\n"
                      "sprite main(stream frame, int n) {\n"
                      "  let int a = id(1);\n"
                      "  let int b = id(n);\n"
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
    EXPECT_EQ(std::strstr(printer.buf, "id(1)"), nullptr);
    pe::Value args[1] = {{3, 0}};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 1);
    pe::session_close(&session);
}

TEST(Bta, UnboundedStaticPhiIsGeneralized) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  jmp start;\n"
                      "  label start;\n"
                      "  let int i = phi(entry: 0, body: k);\n"
                      "  let bool done = i = n;\n"
                      "  br done, finish, body;\n"
                      "  label body;\n"
                      "  let int k = i + 1;\n"
                      "  jmp start;\n"
                      "  label finish;\n"
                      "  halt i;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_division(&session.program, &printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(printer.buf, "Generalize"), nullptr);
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value args[1] = {{3, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, specialized.data);
    pe::session_close(&session);
}

TEST(Bta, BoundedStaticPhiStaysStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  jmp start;\n"
                      "  label start;\n"
                      "  let int i = phi(entry: 3, body: k);\n"
                      "  let bool done = i = 0;\n"
                      "  br done, finish, body;\n"
                      "  label body;\n"
                      "  let int k = i - 1;\n"
                      "  jmp start;\n"
                      "  label finish;\n"
                      "  halt i;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_division(&session.program, &printer), pe::Status::Ok);
    EXPECT_EQ(std::strstr(printer.buf, "Generalize"), nullptr);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 0);
    pe::session_close(&session);
}

TEST(Bta, UnreachableRoutineIsNotAnalyzedFromMain) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int unused(int x) {\n"
                      "  return x;\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  halt 1;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::U32 unused = pe::program_find_routine(&session.program, pe::program_find_name(&session.program, "unused", 6));
    ASSERT_LT(unused, session.program.routine_count);
    pe::U32 entry = session.program.routine_entry[unused];
    EXPECT_TRUE(pe::stmt_has_flag(session.program.stmt_flags[entry], pe::FlagDynamic));
    pe::session_close(&session);
}

TEST(Bta, ReachableStatementsAreStaticOrDynamic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  let int s = n + 1;\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    for (pe::U32 i = 0; i < session.program.stmt_count; ++i) {
        pe::Bool is_static = pe::stmt_has_flag(session.program.stmt_flags[i], pe::FlagStatic);
        pe::Bool is_dynamic = pe::stmt_has_flag(session.program.stmt_flags[i], pe::FlagDynamic);
        EXPECT_TRUE(is_static || is_dynamic);
        EXPECT_NE(session.program.stmt_bt[i], static_cast<pe::U8>(pe::BindTime::Infer));
    }
    pe::session_close(&session);
}

TEST(Bta, ChangingStaticNameIsNotAFiniteBound) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  jmp start;\n"
                      "  label start;\n"
                      "  let int i = phi(entry: 0, body: next);\n"
                      "  let int n = phi(entry: 1, body: grown);\n"
                      "  let bool done = i = n;\n"
                      "  br done, finish, body;\n"
                      "  label body;\n"
                      "  let int next = i + 1;\n"
                      "  let int grown = n + 1;\n"
                      "  jmp start;\n"
                      "  label finish;\n"
                      "  halt i;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    bool generalized = false;
    for (pe::U32 i = 0; i < session.program.stmt_count; ++i) {
        if (session.program.stmt_op[i] == static_cast<pe::U8>(pe::StmtOp::Phi) && pe::stmt_has_flag(session.program.stmt_flags[i], pe::FlagGeneralize)) generalized = true;
    }
    EXPECT_TRUE(generalized);
    pe::session_close(&session);
}

TEST(Bta, MultiplicativeSelfTailIsGeneralized) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  tail grow(frame, 1, 7);\n"
                      "}\n"
                      "sprite grow(stream frame, int k, int n) {\n"
                      "  if k = n then halt k;\n"
                      "  else {\n"
                      "    let int next = k * 2;\n"
                      "    tail grow(frame, next, n);\n"
                      "  }\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    pe::Value source{};
    pe::Value specialized{};
    EXPECT_EQ(pe::cesk_run(&session.program, &session.arena, nullptr, 0, &source), pe::Status::Limit);
    EXPECT_EQ(pe::cesk_run(&residual, &session.arena, nullptr, 0, &specialized), pe::Status::Limit);
    pe::session_close(&session);
}

TEST(Bta, InnerBranchDoesNotBoundGrowingPhi) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  jmp start;\n"
                      "  label start;\n"
                      "  let int i = phi(entry: 0, body: next);\n"
                      "  let int s = phi(entry: 0, body: sum);\n"
                      "  let bool inner = i = 4;\n"
                      "  br inner, left, right;\n"
                      "  label left;\n"
                      "  jmp join;\n"
                      "  label right;\n"
                      "  jmp join;\n"
                      "  label join;\n"
                      "  let bool done = i = n;\n"
                      "  br done, finish, body;\n"
                      "  label body;\n"
                      "  let int next = i + 1;\n"
                      "  let int sum = s + 1;\n"
                      "  jmp start;\n"
                      "  label finish;\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value args[1] = {{6, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 6);
    EXPECT_EQ(specialized.data, source.data);
    pe::session_close(&session);
}

TEST(Bta, UnrelatedStaticComparisonDoesNotBoundGrowingParam) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  tail grow(frame, 0, n);\n"
                      "}\n"
                      "sprite grow(stream frame, int k, int n) {\n"
                      "  let bool unused = k = 4;\n"
                      "  if k = n then halt k;\n"
                      "  else {\n"
                      "    let int next = k + 1;\n"
                      "    tail grow(frame, next, n);\n"
                      "  }\n"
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
    EXPECT_EQ(source.data, 3);
    EXPECT_EQ(specialized.data, source.data);
    pe::session_close(&session);
}

TEST(Peval, StaticJumpLoopUnrolls) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  jmp start;\n"
                      "  label start;\n"
                      "  let int i = phi(entry: 3, body: k);\n"
                      "  let bool done = i = 0;\n"
                      "  br done, finish, body;\n"
                      "  label body;\n"
                      "  let int k = i - 1;\n"
                      "  jmp start;\n"
                      "  label finish;\n"
                      "  halt 1;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::session_close(&session);
}
