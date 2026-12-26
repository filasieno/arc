#include "pe/sym.hpp"
#include "pe/api.hpp"

#include <cstring>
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

TEST(Parse, LabelJumpPhiLoop) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::arc_close(state);
}

TEST(Parse, RejectsUnknownJumpLabel) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  jmp missing;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Parse, RejectsLoadOffsetBool) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int x = load int frame, true;\n"
                      "  halt x;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Parse, AddrLoadStoreTyped) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  store frame, 1, 9;\n"
                      "  let int x = load int frame, 1;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::arc_close(state);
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
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, static int n, int x) {\n"
                      "  let int s = n + 1;\n"
                      "  let int t = s + x;\n"
                      "  halt t;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal args[2]{};
    args[0].op = static_cast<pe::U8>(pe::AbsOp::StaticInt);
    args[0].payload = 4;
    args[1].op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, args, 2, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    EXPECT_EQ(std::strstr(pe::print_buf(printer), "n + 1"), nullptr);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "5 + x"), nullptr);
    pe::arc_close(state);
}

TEST(Bta, StaticConstantFolds) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, static int n) {\n"
                      "  let static int s = n + 2;\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal stat{};
    stat.op = static_cast<pe::U8>(pe::AbsOp::StaticInt);
    stat.payload = 5;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &stat, 1, residual), pe::Status::Ok);
    pe::Value args[1] = {{5, 0}};
    pe::Value result{};
    pe::U32 residual_args = pe::program_sprite_value_argc(residual, pe::ir_main_sprite(residual));
    ASSERT_EQ(pe::cesk_run(state, residual, residual_args == 0 ? nullptr : args, residual_args, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 7);
    pe::arc_close(state);
}

TEST(Bta, RejectsStaticAnnotationOnDynamicValue) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  let static int s = n + 1;\n"
                      "  halt s;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Bta, StaticParamRequiresConstant) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, static int n) {\n"
                      "  halt n;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    EXPECT_NE(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::arc_close(state);
}

TEST(Peval, DynamicAnnotationIsNotFoldedFromAConstant) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, dynamic int n) {\n"
                      "  let int s = n + 1;\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal known{};
    known.op = static_cast<pe::U8>(pe::AbsOp::StaticInt);
    known.payload = 4;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &known, 1, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "n +"), nullptr);
    EXPECT_EQ(std::strstr(pe::print_buf(printer), "halt 5"), nullptr);
    pe::Value args[1] = {{4, 0}};
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 5);
    pe::arc_close(state);
}

TEST(Bta, DynamicDemandKeepsResidualStatement) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let dynamic int s = 4;\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "let"), nullptr);
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 4);
    pe::arc_close(state);
}

TEST(Bta, FlagsRoundTripThroughPrintAndSpecialize) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, static int n, int x) {\n"
                      "  let static int s = n + 1;\n"
                      "  let dynamic int t = x;\n"
                      "  halt t;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Printer* before = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(before, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_division(state, pe::arc_program(state), before), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(before), "DemandStatic"), nullptr);
    EXPECT_NE(std::strstr(pe::print_buf(before), "DemandDynamic"), nullptr);
    EXPECT_NE(std::strstr(pe::print_buf(before), "Live"), nullptr);
    pe::AbsVal args[2]{};
    args[0].op = static_cast<pe::U8>(pe::AbsOp::StaticInt);
    args[0].payload = 3;
    args[1].op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, args, 2, residual), pe::Status::Ok);
    pe::Printer* after = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(after, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_division(state, pe::arc_program(state), after), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(after), "DemandStatic"), nullptr);
    EXPECT_NE(std::strstr(pe::print_buf(after), "Static"), nullptr);
    EXPECT_NE(std::strstr(pe::print_buf(after), "Dynamic"), nullptr);
    pe::arc_close(state);
}

TEST(Bta, DynamicParamStaysResidual) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, dynamic int n) {\n"
                      "  let int s = n + 1;\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::program_add_local(pe::arc_program(state), pe::sym_intern(pe::program_syms(pe::arc_program(state)), "$dyn", 4));
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value args[1] = {{4, 0}};
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 5);
    pe::arc_close(state);
}

TEST(Bta, PhiHidesDynamicFlow) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  jmp start;\n"
                      "  label start;\n"
                      "  let int i = phi(entry: n, start: i);\n"
                      "  halt i;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value args[1] = {{9, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, specialized.data);
    pe::arc_close(state);
}

TEST(Bta, SlotHidesDynamicFlow) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  var int main.v;\n"
                      "  main.v = n;\n"
                      "  halt main.v;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value args[1] = {{6, 0}};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 6);
    pe::arc_close(state);
}

TEST(Bta, CallHidesDynamicFlow) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int id(int x) {\n"
                      "  return x;\n"
                      "}\n"
                      "sprite main(stream frame, int n) {\n"
                      "  let int s = id(n);\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value args[1] = {{4, 0}};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 4);
    pe::arc_close(state);
}

TEST(Bta, PolyvariantStaticCallStaysFolded) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int id(int x) {\n"
                      "  return x;\n"
                      "}\n"
                      "sprite main(stream frame, int n) {\n"
                      "  let int a = id(1);\n"
                      "  let int b = id(n);\n"
                      "  halt a;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    EXPECT_EQ(std::strstr(pe::print_buf(printer), "id(1)"), nullptr);
    pe::Value args[1] = {{3, 0}};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 1);
    pe::arc_close(state);
}

TEST(Bta, UnboundedStaticPhiIsGeneralized) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_division(state, pe::arc_program(state), printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "Generalize"), nullptr);
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value args[1] = {{3, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, specialized.data);
    pe::arc_close(state);
}

TEST(Bta, BoundedStaticPhiStaysStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_division(state, pe::arc_program(state), printer), pe::Status::Ok);
    EXPECT_EQ(std::strstr(pe::print_buf(printer), "Generalize"), nullptr);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 0);
    pe::arc_close(state);
}

TEST(Bta, UnreachableRoutineIsNotAnalyzedFromMain) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int unused(int x) {\n"
                      "  return x;\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  halt 1;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::IrRoutineId unused = pe::program_find_routine(pe::arc_program(state), pe::sym_find(pe::program_syms(pe::arc_program(state)), "unused", 6));
    ASSERT_FALSE(pe::ir_routine_none(unused));
    pe::IrStmtId entry = pe::ir_routine_entry(pe::arc_program(state), unused);
    EXPECT_TRUE(pe::stmt_has_flag(pe::ir_stmt_flags(pe::arc_program(state), entry), pe::FlagDynamic));
    pe::arc_close(state);
}

TEST(Bta, ReachableStatementsAreStaticOrDynamic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  let int s = n + 1;\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    for (pe::IrStmtId i = pe::ir_stmt_first(pe::arc_program(state)); !pe::ir_stmt_none(i); i = pe::ir_next_stmt(pe::arc_program(state), i)) {
        pe::Bool is_static = pe::ir_stmt_has_flag(pe::arc_program(state), i, pe::FlagStatic);
        pe::Bool is_dynamic = pe::ir_stmt_has_flag(pe::arc_program(state), i, pe::FlagDynamic);
        EXPECT_TRUE(is_static || is_dynamic);
        EXPECT_NE(pe::ir_stmt_bt(pe::arc_program(state), i), static_cast<pe::U8>(pe::BindTime::Infer));
    }
    pe::arc_close(state);
}

TEST(Bta, ChangingStaticNameIsNotAFiniteBound) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    bool generalized = false;
    for (pe::IrStmtId i = pe::ir_stmt_first(pe::arc_program(state)); !pe::ir_stmt_none(i); i = pe::ir_next_stmt(pe::arc_program(state), i)) {
        if (pe::ir_stmt_op(pe::arc_program(state), i) == static_cast<pe::U8>(pe::StmtOp::Phi) && pe::ir_stmt_has_flag(pe::arc_program(state), i, pe::FlagGeneralize)) generalized = true;
    }
    EXPECT_TRUE(generalized);
    pe::arc_close(state);
}

TEST(Bta, MultiplicativeSelfTailIsGeneralized) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    pe::Value source{};
    pe::Value specialized{};
    EXPECT_EQ(pe::cesk_run(state, pe::arc_program(state), nullptr, 0, &source), pe::Status::Limit);
    EXPECT_EQ(pe::cesk_run(state, residual, nullptr, 0, &specialized), pe::Status::Limit);
    pe::arc_close(state);
}

TEST(Bta, InnerBranchDoesNotBoundGrowingPhi) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value args[1] = {{6, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 6);
    EXPECT_EQ(specialized.data, source.data);
    pe::arc_close(state);
}

TEST(Bta, UnrelatedStaticComparisonDoesNotBoundGrowingParam) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value args[1] = {{3, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 3);
    EXPECT_EQ(specialized.data, source.data);
    pe::arc_close(state);
}

TEST(Peval, StaticJumpLoopUnrolls) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(state);
}
