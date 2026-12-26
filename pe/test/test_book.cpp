#include "pe/api.hpp"
#include "pe/bta.hpp"

#include <cstring>
#include <gtest/gtest.h>

static bool has_op_flag(const pe::Program* program, pe::StmtOp op, pe::U32 bit) {
    for (pe::IrStmtId i = pe::ir_stmt_first(program); !pe::ir_stmt_none(i); i = pe::ir_next_stmt(program, i)) {
        if (pe::ir_stmt_op(program, i) == static_cast<pe::U8>(op) && pe::ir_stmt_has_flag(program, i, bit)) return true;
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
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int x) {\n"
                      "  let int y = x + 1;\n"
                      "  halt y;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value args[1] = {{4, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 5);
    EXPECT_EQ(specialized.data, source.data);
    pe::arc_close(state);
}

TEST(Book, OnlineSafetyRejectsStaticFlagOnDynamicAdd) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int x) {\n"
                      "  let int y = x + 1;\n"
                      "  halt y;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::U8 main_div[1] = {static_cast<pe::U8>(pe::BindTime::Dynamic)};
    pe::IdMap* param_div = pe::id_map_alloc(pe::arc_arena(state));
    pe::IdMap* slot_div = pe::id_map_alloc(pe::arc_arena(state));
    pe::IdMap* stmt_div = pe::id_map_alloc(pe::arc_arena(state));
    ASSERT_NE(param_div, nullptr);
    ASSERT_NE(slot_div, nullptr);
    ASSERT_NE(stmt_div, nullptr);
    ASSERT_EQ(pe::ir_param_map_init(param_div, pe::arc_program(state), 1), pe::Status::Ok);
    ASSERT_EQ(pe::ir_slot_map_init(slot_div, pe::arc_program(state), 1), pe::Status::Ok);
    ASSERT_EQ(pe::ir_stmt_map_init(stmt_div, pe::arc_program(state), 1), pe::Status::Ok);
    ASSERT_EQ(pe::program_division(state, main_div, 1, param_div, slot_div, stmt_div), pe::Status::Ok);
    pe::IrStmtId add{};
    for (pe::IrStmtId i = pe::ir_stmt_first(pe::arc_program(state)); !pe::ir_stmt_none(i); i = pe::ir_next_stmt(pe::arc_program(state), i)) {
        if (pe::ir_stmt_op(pe::arc_program(state), i) == static_cast<pe::U8>(pe::StmtOp::Add)) add = i;
    }
    ASSERT_FALSE(pe::ir_stmt_none(add));
        pe::U8 add_bt = 0;
    pe::ir_stmt_map_get(stmt_div, add, &add_bt);
    EXPECT_EQ(add_bt, static_cast<pe::U8>(pe::BindTime::Dynamic));
    pe::ir_or_stmt_flags(pe::arc_program(state), add, pe::DemandStatic);
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    EXPECT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::BadArg);
    pe::arc_close(state);
}

TEST(Book, UnfoldStaticNonrecursiveCall) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int add(int a, int b) {\n"
                      "  return a + b;\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  let int s = add(2, 3);\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Call, pe::FlagUnfold));
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    pe::Bool sprite_calls = false;
    for (pe::IrStmtId i = pe::ir_stmt_first(residual); !pe::ir_stmt_none(i); i = pe::ir_next_stmt(residual, i)) {
        if (pe::ir_stmt_op(residual, i) == static_cast<pe::U8>(pe::StmtOp::Call)) sprite_calls = true;
    }
    EXPECT_EQ(sprite_calls, false);
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 5);
    pe::arc_close(state);
}

TEST(Book, RecursiveCallResidualizes) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Call, pe::FlagResidualCall));
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "down("), nullptr);
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), nullptr, 0, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 1);
    EXPECT_EQ(specialized.data, source.data);
    pe::arc_close(state);
}

TEST(Book, DynamicBranchDoesNotUnfoldRecursiveCall) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value args[1] = {{0, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, specialized.data);
    args[0].data = 2;
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, specialized.data);
    pe::arc_close(state);
}

TEST(Book, GrowingStaticArgIsGeneralized) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_division(state, pe::arc_program(state), printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "Generalize"), nullptr);
    pe::Value args[1] = {{3, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 3);
    EXPECT_EQ(specialized.data, source.data);
    pe::arc_close(state);
}

TEST(Book, PartialFrameKeepsStaticSlot) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int d) {\n"
                      "  var int main.s;\n"
                      "  var int main.t;\n"
                      "  frame.main.s = 7;\n"
                      "  frame.main.t = d;\n"
                      "  halt frame.main.s + frame.main.t;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value args[1] = {{5, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 12);
    EXPECT_EQ(specialized.data, source.data);
    pe::arc_close(state);
}

TEST(Book, DeadNameIsDynamic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int unused = 1;\n"
                      "  halt 2;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 2);
    pe::arc_close(state);
}

TEST(Book, LetInsertionLiftsStaticOperand) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int x) {\n"
                      "  let int y = x + 1;\n"
                      "  halt y;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "$p"), nullptr);
    pe::Value args[1] = {{8, 0}};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 9);
    pe::arc_close(state);
}

TEST(Book, ResidualCallsShare) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int pick(int x) {\n"
                      "  return x;\n"
                      "}\n"
                      "sprite main(stream frame, int x) {\n"
                      "  let int a = pick(x);\n"
                      "  let int b = pick(x);\n"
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
    EXPECT_EQ(count_text(pe::print_buf(printer), "= pick("), 1u);
    pe::Value args[1] = {{6, 0}};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 6);
    pe::arc_close(state);
}

TEST(Book, DynamicRoutineCallReturnsIntoResidual) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int pick(int x) {\n"
                      "  return x;\n"
                      "}\n"
                      "sprite main(stream frame, int x) {\n"
                      "  let int s = pick(x);\n"
                      "  let int t = s + 1;\n"
                      "  halt t;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "pick("), nullptr);
    pe::Value args[1] = {{4, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 5);
    EXPECT_EQ(specialized.data, source.data);
    pe::arc_close(state);
}

TEST(Adv, GrowingArgDoesNotExplodePolyvariants) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::U32 sprites = 0;
    for (pe::IrSpriteId i = pe::ir_sprite_first(residual); !pe::ir_sprite_none(i); i = pe::ir_next_sprite(residual, i)) ++sprites;
    EXPECT_LT(sprites, 8u);
    pe::Value args[1] = {{20, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, specialized.data);
    pe::arc_close(state);
}

TEST(Adv, RecursiveResidualKeepsMixOnZeroAndMany) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value zero[1] = {{0, 0}};
    pe::Value many[1] = {{6, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), zero, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, zero, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, specialized.data);
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), many, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, many, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, specialized.data);
    pe::arc_close(state);
}

TEST(Adv, PartialFrameOtherInstanceStaysIndependent) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value args[1] = {{4, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 12);
    EXPECT_EQ(specialized.data, source.data);
    pe::arc_close(state);
}

TEST(Adv, PendingBlockAfterRoutineCallKeepsMix) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value args0[1] = {{0, 0}};
    pe::Value args1[1] = {{1, 0}};
    pe::Value source0{};
    pe::Value specialized0{};
    pe::Value source1{};
    pe::Value specialized1{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args0, 1, &source0), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args0, 1, &specialized0), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args1, 1, &source1), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args1, 1, &specialized1), pe::Status::Ok);
    EXPECT_EQ(source0.data, 1);
    EXPECT_EQ(specialized0.data, source0.data);
    EXPECT_EQ(source1.data, 9);
    EXPECT_EQ(specialized1.data, source1.data);
    pe::arc_close(state);
}

TEST(Adv, PolyvariantRecheckKeepsLaterDynamicCall) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int id(int x) {\n"
                      "  return x;\n"
                      "}\n"
                      "sprite main(stream frame, int n) {\n"
                      "  let int a = id(1);\n"
                      "  let int b = id(n);\n"
                      "  halt a + b;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    EXPECT_EQ(std::strstr(pe::print_buf(printer), "halt 1"), nullptr);
    pe::Value args[1] = {{4, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 5);
    EXPECT_EQ(specialized.data, source.data);
    pe::arc_close(state);
}

TEST(Adv, CongruenceLiftsStoredSlot) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value args[1] = {{0, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 0);
    EXPECT_EQ(specialized.data, source.data);
    pe::arc_close(state);
}

TEST(Adv, CongruenceLiftsCallFromDynamicReturn) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int wrap(int x) {\n"
                      "  return x;\n"
                      "}\n"
                      "sprite main(stream frame, int n) {\n"
                      "  let int s = wrap(n);\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value args[1] = {{8, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 8);
    EXPECT_EQ(specialized.data, source.data);
    pe::arc_close(state);
}

TEST(Adv, TwoPhisPatchIndependently) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    EXPECT_EQ(source.data, 6);
    EXPECT_EQ(specialized.data, source.data);
    pe::arc_close(state);
}

TEST(Adv, StaticTailToOtherSpriteKeepsResidualUnit) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  tail worker(frame, 8);\n"
                      "}\n"
                      "sprite worker(stream frame, int x) {\n"
                      "  var int worker.v;\n"
                      "  worker.v = x + 1;\n"
                      "  halt worker.v;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "tail "), nullptr);
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), nullptr, 0, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 9);
    EXPECT_EQ(specialized.data, source.data);
    pe::arc_close(state);
}

TEST(Adv, CompressedDynamicLoopStillMatchesInterpreter) {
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
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value args[1] = {{4, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 0);
    EXPECT_EQ(specialized.data, source.data);
    pe::arc_close(state);
}

TEST(Adv, StaticTailUnfoldKeepsResidualNamesInCaller) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value args[1] = {{8, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 8);
    EXPECT_EQ(specialized.data, source.data);
    pe::arc_close(state);
}

TEST(Adv, StaticTailToSlotlessOtherSpriteKeepsResidualUnit) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  tail worker(frame, 8);\n"
                      "}\n"
                      "sprite worker(stream frame, int x) {\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), nullptr, 0, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 8);
    EXPECT_EQ(specialized.data, source.data);
    pe::arc_close(state);
}

TEST(Adv, DynamicArgTailToOtherSpriteKeepsResidualUnit) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int x) {\n"
                      "  tail worker(frame, x);\n"
                      "}\n"
                      "sprite worker(stream frame, int n) {\n"
                      "  halt n;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "tail "), nullptr);
    pe::Value args[1] = {{6, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 6);
    EXPECT_EQ(specialized.data, source.data);
    pe::arc_close(state);
}

