#include "pe/sym.hpp"
#include "pe/api.hpp"

#include <cstring>
#include <gtest/gtest.h>

TEST(Peval, StaticProgramResidualHaltsConstant) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "routine int add(int a, int b) {\n"
                      "  return a + b;\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  let int s = add(2, 3);\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 5);
    pe::arc_close(state);
}

TEST(Peval, DynamicMainArgResidualMatchesInterpreter) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "routine int inc(int a) {\n"
                      "  return a + 1;\n"
                      "}\n"
                      "sprite main(stream frame, int x) {\n"
                      "  var int main.n;\n"
                      "  main.n = x;\n"
                      "  let int s = inc(main.n);\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::program_add_local(pe::arc_program(state), pe::sym_intern(pe::program_syms(pe::arc_program(state)), "$dyn", 4));
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value args[1] = {{8, 0}};
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 9);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::arc_close(state);
}

TEST(Peval, StaticLoopUnrollsToConstant) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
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
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(state);
}

TEST(Peval, DynamicLoopResidualMatchesInterpreter) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame, int n) {\n"
                      "  tail loop(frame, n);\n"
                      "}\n"
                      "sprite loop(stream frame, int n) {\n"
                      "  if n = 0 then halt 1;\n"
                      "  else {\n"
                      "    let int k = n - 1;\n"
                      "    tail loop(frame, k);\n"
                      "  }\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::IrAtomId{};
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value args[1] = {{3, 0}};
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 1);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::arc_close(state);
}

TEST(Peval, DynamicRoutineBranchResidualMatchesInterpreter) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "routine int pick(int x) {\n"
                      "  let int y = x + 1;\n"
                      "  if x = 0 then return y;\n"
                      "  else return x;\n"
                      "}\n"
                      "sprite main(stream frame, int x) {\n"
                      "  let int s = pick(x);\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::IrAtomId{};
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value zero[1] = {{0, 0}};
    pe::Value two[1] = {{2, 0}};
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), zero, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, zero, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 1);
    EXPECT_EQ(specialized.data, interpreted.data);
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), two, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, two, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 2);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::arc_close(state);
}

TEST(Peval, ResidualPrintKeepsSpriteVariableOwner) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame, int n) {\n"
                      "  var int main.n;\n"
                      "  main.n = n;\n"
                      "  tail loop(frame, main.n);\n"
                      "}\n"
                      "sprite loop(stream frame, int n) {\n"
                      "  var int loop.v;\n"
                      "  loop.v = 1;\n"
                      "  if n = 0 then halt loop.v;\n"
                      "  else {\n"
                      "    let int k = n - 1;\n"
                      "    tail loop(frame, k);\n"
                      "  }\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    ASSERT_NE(pe::print_buf(printer), nullptr);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "var int main.n;"), nullptr);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "var int loop.v;"), nullptr);
    pe::ArcState* reprinted = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(reprinted), pe::Status::Ok);
    EXPECT_EQ(pe::arc_load(reprinted, pe::print_buf(printer), pe::print_len(printer)), pe::Status::Ok) << pe::arc_error(reprinted)->message;
    pe::arc_close(reprinted);
    pe::arc_close(state);
}

TEST(Peval, ResidualSpriteNamesStayUnique) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame, int n) {\n"
                      "  tail loop(frame, n);\n"
                      "}\n"
                      "sprite loop(stream frame, int n) {\n"
                      "  if n = 0 then tail loop$1(frame);\n"
                      "  else {\n"
                      "    let int k = n - 1;\n"
                      "    tail loop(frame, k);\n"
                      "  }\n"
                      "}\n"
                      "sprite loop$1(stream frame) {\n"
                      "  halt 7;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    for (pe::IrSpriteId i = pe::ir_sprite_first(residual); !pe::ir_sprite_none(i); i = pe::ir_next_sprite(residual, i)) {
        for (pe::IrSpriteId j = pe::ir_sprite_first(residual); j != i; j = pe::ir_next_sprite(residual, j)) {
            EXPECT_NE(pe::ir_sprite_name(residual, i), pe::ir_sprite_name(residual, j));
        }
    }
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    pe::ArcState* reprinted = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(reprinted), pe::Status::Ok);
    EXPECT_EQ(pe::arc_load(reprinted, pe::print_buf(printer), pe::print_len(printer)), pe::Status::Ok) << pe::arc_error(reprinted)->message;
    pe::arc_close(reprinted);
    pe::arc_close(state);
}

TEST(Peval, FrameDoesNotBakeCreationSlots) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame, int x) {\n"
                      "  var int main.n;\n"
                      "  main.n = 1;\n"
                      "  main.n = x;\n"
                      "  tail worker(frame, main.n);\n"
                      "  halt main.n;\n"
                      "}\n"
                      "sprite worker(stream frame, int n) {\n"
                      "  halt n;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value args[1] = {{8, 0}};
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 8);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::arc_close(state);
}

TEST(Peval, FrameDoesNotBakeCreationArguments) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  tail worker(frame, 8);\n"
                      "}\n"
                      "sprite worker(stream frame, int x) {\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), nullptr, 0, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 8);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::arc_close(state);
}

TEST(Peval, StaticBindSurvivesFrameEntry) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  tail worker(frame);\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  var int worker.n;\n"
                      "  halt worker.n;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::IrSlotId slot = pe::program_find_slot(pe::arc_program(state), pe::sym_find(pe::program_syms(pe::arc_program(state)), "worker", 6), pe::sym_find(pe::program_syms(pe::arc_program(state)), "n", 1));
    ASSERT_FALSE(pe::ir_slot_none(slot));
    pe::Bind bind{};
    bind.slot = slot;
    bind.value = 5;
    bind.kind = static_cast<pe::U8>(pe::ValKind::Int);
    bind.is_static = 1;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, &bind, 1, nullptr, 0, residual), pe::Status::Ok);
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run_slots(state, pe::arc_program(state), nullptr, 0, &bind, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 5);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::arc_close(state);
}

TEST(Peval, PrintedResidualSharesSpecializedSlots) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame, int n) {\n"
                      "  tail loop(frame, n);\n"
                      "}\n"
                      "sprite loop(stream frame, int n) {\n"
                      "  var int loop.v;\n"
                      "  loop.v = n;\n"
                      "  if n = 0 then halt loop.v;\n"
                      "  else {\n"
                      "    let int k = n - 1;\n"
                      "    tail loop(frame, k);\n"
                      "  }\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    ASSERT_NE(pe::print_buf(printer), nullptr);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "var int loop.v"), nullptr);
    pe::ArcState* reprinted = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(reprinted), pe::Status::Ok);
    ASSERT_EQ(pe::arc_load(reprinted, pe::print_buf(printer), pe::print_len(printer)), pe::Status::Ok) << pe::arc_error(reprinted)->message;
    pe::Value args[1] = {{2, 0}};
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(reprinted, pe::arc_program(reprinted), args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, specialized.data);
    pe::arc_close(reprinted);
    pe::arc_close(state);
}

TEST(Peval, PrintedResidualKeepsFrameSlotBind) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  tail worker(frame);\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  var int worker.n;\n"
                      "  halt worker.n;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::IrSlotId slot = pe::program_find_slot(pe::arc_program(state), pe::sym_find(pe::program_syms(pe::arc_program(state)), "worker", 6), pe::sym_find(pe::program_syms(pe::arc_program(state)), "n", 1));
    ASSERT_FALSE(pe::ir_slot_none(slot));
    pe::Bind bind{};
    bind.slot = slot;
    bind.value = 5;
    bind.kind = static_cast<pe::U8>(pe::ValKind::Int);
    bind.is_static = 1;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, &bind, 1, nullptr, 0, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    pe::ArcState* reprinted = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(reprinted), pe::Status::Ok);
    ASSERT_EQ(pe::arc_load(reprinted, pe::print_buf(printer), pe::print_len(printer)), pe::Status::Ok) << pe::arc_error(reprinted)->message;
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(reprinted, pe::arc_program(reprinted), nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 5);
    pe::arc_close(reprinted);
    pe::arc_close(state);
}

TEST(Peval, PrintedResidualKeepsSlotAcrossSpecialization) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame, int n) {\n"
                      "  tail loop(frame, n);\n"
                      "}\n"
                      "sprite loop(stream frame, int n) {\n"
                      "  var int loop.v;\n"
                      "  if n = 0 then halt loop.v;\n"
                      "  else {\n"
                      "    loop.v = n;\n"
                      "    let int k = n - 1;\n"
                      "    tail loop(frame, k);\n"
                      "  }\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    pe::ArcState* reprinted = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(reprinted), pe::Status::Ok);
    ASSERT_EQ(pe::arc_load(reprinted, pe::print_buf(printer), pe::print_len(printer)), pe::Status::Ok) << pe::arc_error(reprinted)->message;
    pe::Value args[1] = {{2, 0}};
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(reprinted, pe::arc_program(reprinted), args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 1);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::arc_close(reprinted);
    pe::arc_close(state);
}

TEST(Peval, SpecializeKeepsVarInitializer) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  var int main.n = 7;\n"
                      "  halt main.n;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), nullptr, 0, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 7);
    EXPECT_EQ(specialized.data, 7);
    pe::arc_close(state);
}

TEST(Peval, FrameReentryKeepsSpriteSlot) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  tail producer(frame, 0);\n"
                      "}\n"
                      "sprite producer(stream frame, int step) {\n"
                      "  var int producer.n;\n"
                      "  if step = 0 then {\n"
                      "    producer.n = 5;\n"
                      "    tail consumer(frame);\n"
                      "  } else halt producer.n;\n"
                      "}\n"
                      "sprite consumer(stream frame) {\n"
                      "  tail producer(frame, 1);\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), nullptr, 0, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 5);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::arc_close(state);
}

TEST(Peval, AllocResidualMatchesInterpreter) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  let stream other = alloc stream;\n"
                      "  tail worker(other, 6);\n"
                      "}\n"
                      "sprite worker(stream frame, int n) {\n"
                      "  halt n;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), nullptr, 0, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 6);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::arc_close(state);
}

TEST(Peval, FreshAllocIgnoresMainFrameBind) {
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
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, &bind, 1, nullptr, 0, residual), pe::Status::Ok);
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run_slots(state, pe::arc_program(state), nullptr, 0, &bind, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 2);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::arc_close(state);
}

TEST(Peval, BranchRestoresFrameClass) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "class pipe;\n"
                      "sprite main(stream frame, int flag) {\n"
                      "  if flag = 0 then {\n"
                      "    let pipe other = alloc pipe;\n"
                      "    tail worker(other);\n"
                      "  } else halt 1;\n"
                      "}\n"
                      "sprite worker(pipe frame) {\n"
                      "  var int worker.n = 4;\n"
                      "  halt worker.n;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value zero[1] = {{0, 0}};
    pe::Value one[1] = {{1, 0}};
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), zero, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, zero, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 4);
    EXPECT_EQ(specialized.data, interpreted.data);
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), one, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, one, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 1);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::arc_close(state);
}

TEST(Peval, SharedCallsDoNotIgnoreBufferWrites) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "buffer data;\n"
                      "routine int get() {\n"
                      "  let int x = load int data, 0;\n"
                      "  return x;\n"
                      "}\n"
                      "sprite main(stream frame, int x) {\n"
                      "  alloc data, 1;\n"
                      "  store data, 0, 1;\n"
                      "  let int a = get();\n"
                      "  store data, 0, x;\n"
                      "  let int b = get();\n"
                      "  halt b;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::program_add_local(pe::arc_program(state), pe::sym_intern(pe::program_syms(pe::arc_program(state)), "$dyn", 4));
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value args[1] = {{9, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 9);
    EXPECT_EQ(specialized.data, source.data);
    pe::arc_close(state);
}

TEST(Peval, ResidualizedUnfoldDoesNotShareRolledBackCall) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int id(int x) {\n"
                      "  return x;\n"
                      "}\n"
                      "routine int wrap(int x) {\n"
                      "  let int y = id(x);\n"
                      "  return y;\n"
                      "}\n"
                      "sprite main(stream frame, int x) {\n"
                      "  let int a = wrap(x);\n"
                      "  let int b = id(x);\n"
                      "  halt b;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::program_add_local(pe::arc_program(state), pe::sym_intern(pe::program_syms(pe::arc_program(state)), "$dyn", 4));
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

TEST(Peval, ResidualMainRemainsSprite) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n  halt 1;\n}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    EXPECT_FALSE(pe::ir_sprite_none(pe::ir_main_sprite(residual)));
    EXPECT_TRUE(pe::ir_sprite_live(residual, pe::ir_main_sprite(residual)));
    pe::arc_close(state);
}
