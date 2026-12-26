#include "pe/api.hpp"

#include <cstring>
#include <gtest/gtest.h>

TEST(FrameBind, QualifiedNameReadsCurrentInstance) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  frame.main.n = 4;\n"
                      "  halt frame.main.n;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 4);
    pe::arc_close(state);
}

TEST(FrameBind, ShortNameBindsCurrentFrameInstance) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  main.n = 5;\n"
                      "  halt main.n;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    ASSERT_FALSE(pe::ir_atom_none(pe::ir_atom_first(pe::arc_program(state))));
    pe::Bool saw = false;
    for (pe::IrAtomId i = pe::ir_atom_first(pe::arc_program(state)); !pe::ir_atom_none(i); i = pe::ir_next_atom(pe::arc_program(state), i)) {
        if (pe::ir_atom_op(pe::arc_program(state), i) != static_cast<pe::U8>(pe::AtomOp::Slot)) continue;
        EXPECT_FALSE(pe::sym_none(pe::ir_atom_frame(pe::arc_program(state), i)));
        saw = true;
    }
    EXPECT_EQ(saw, true);
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 5);
    pe::arc_close(state);
}

TEST(FrameBind, FreshInstanceKeepsOwnSlot) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  frame.main.n = 3;\n"
                      "  let stream other = alloc stream;\n"
                      "  other.main.n = 9;\n"
                      "  halt frame.main.n;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 3);
    pe::arc_close(state);
}

TEST(FrameBind, OtherInstanceSlotIsIndependent) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  frame.main.n = 3;\n"
                      "  let stream other = alloc stream;\n"
                      "  other.main.n = 9;\n"
                      "  halt other.main.n;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 9);
    pe::arc_close(state);
}

TEST(FrameBind, RejectsNonFrameInstance) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  var int main.v;\n"
                      "  n.main.v = 1;\n"
                      "  halt n;\n"
                      "}\n";
    EXPECT_NE(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::arc_close(state);
}

TEST(FrameBind, RejectsWrongClassInstance) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "class pipe;\n"
                      "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  let pipe other = alloc pipe;\n"
                      "  other.main.n = 1;\n"
                      "  halt 0;\n"
                      "}\n";
    EXPECT_NE(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::arc_close(state);
}

TEST(FrameBind, ResidualPrintsInstanceQualifiedSlot) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  var int main.v;\n"
                      "  frame.main.v = n;\n"
                      "  halt frame.main.v;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "frame.main.v"), nullptr);
    pe::Value args[1] = {{7, 0}};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 7);
    pe::arc_close(state);
}

TEST(FrameBind, RejectsUnknownInstance) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  missing.main.n = 1;\n"
                      "  halt 0;\n"
                      "}\n";
    EXPECT_NE(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::arc_close(state);
}

TEST(FrameBind, DynamicOtherInstanceMatchesResidual) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  var int main.v;\n"
                      "  let stream other = alloc stream;\n"
                      "  other.main.v = n;\n"
                      "  halt other.main.v;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "other.main.v"), nullptr);
    pe::Value args[1] = {{11, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 11);
    EXPECT_EQ(specialized.data, source.data);
    pe::arc_close(state);
}

TEST(FrameBind, ResidualLetKeepsInstanceQualifiedSlot) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  var int main.v;\n"
                      "  frame.main.v = n;\n"
                      "  let int x = frame.main.v;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "frame.main.v"), nullptr);
    pe::Value args[1] = {{6, 0}};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 6);
    pe::arc_close(state);
}

TEST(FrameBind, RejectsForeignSpriteReadAfterTail) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  frame.main.n = 4;\n"
                      "  tail loop(frame, 20);\n"
                      "}\n"
                      "sprite loop(stream frame, int n) {\n"
                      "  var int loop.v;\n"
                      "  halt frame.main.n;\n"
                      "}\n";
    EXPECT_NE(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::arc_close(state);
}

TEST(FrameBind, NamedAccessSurvivesTailCompact) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  tail loop(frame, 40);\n"
                      "}\n"
                      "sprite loop(stream frame, int n) {\n"
                      "  var int loop.v;\n"
                      "  if n = 0 then halt frame.loop.v;\n"
                      "  else {\n"
                      "    frame.loop.v = n;\n"
                      "    let int k = n - 1;\n"
                      "    tail loop(frame, k);\n"
                      "  }\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(state);
}

TEST(FrameBind, CurrentInstanceAfterTailUsesCalleeFrame) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  frame.main.n = 1;\n"
                      "  let stream other = alloc stream;\n"
                      "  tail worker(other);\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  var int worker.v;\n"
                      "  frame.worker.v = 7;\n"
                      "  halt worker.v;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 7);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 7);
    pe::arc_close(state);
}

TEST(FrameBind, SpecializeKeepsOtherInstanceIndependent) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  frame.main.n = 3;\n"
                      "  let stream other = alloc stream;\n"
                      "  other.main.n = 9;\n"
                      "  halt other.main.n;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 9);
    pe::arc_close(state);
}

TEST(FrameBind, TwoFrameParamsCopySlot) {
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
                      "  frame02.copy.b = 7;\n"
                      "  frame01.copy.a = frame02.copy.b;\n"
                      "  halt frame01.copy.a;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 7);
    pe::arc_close(state);
}

TEST(FrameBind, MainTwoFramesAssignAcrossInstances) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame01, stream frame02) {\n"
                      "  var int main.a;\n"
                      "  var int main.b;\n"
                      "  frame02.main.b = 7;\n"
                      "  frame01.main.a = frame02.main.b;\n"
                      "  halt frame01.main.a;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 7);
    pe::arc_close(state);
}

TEST(FrameBind, SpecializeTwoFrameAssign) {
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
                      "  frame02.copy.b = 7;\n"
                      "  frame01.copy.a = frame02.copy.b;\n"
                      "  halt frame01.copy.a;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 7);
    pe::arc_close(state);
}
