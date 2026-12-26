#include "pe/api.hpp"
#include "pe/mix.hpp"

#include <cstring>
#include <gtest/gtest.h>

TEST(Mix, StaticConstantMatchesResidual) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  halt 7;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(state, nullptr, 0, nullptr, 0, nullptr, 0, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 7);
    EXPECT_EQ(residual.data, source.data);
    pe::arc_close(state);
}

TEST(Mix, DynamicArgumentMatchesResidual) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int x) {\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::program_add_local(pe::arc_program(state), pe::sym_intern(pe::program_syms(pe::arc_program(state)), "$dyn", 4));
    pe::Value args[1] = {{11, 0}};
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(state, args, 1, nullptr, 0, &dyn, 1, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 11);
    EXPECT_EQ(residual.data, source.data);
    pe::arc_close(state);
}

TEST(Mix, ShortCircuitConditionalMatchesResidual) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int z = 0;\n"
                      "  let int x = false ? 1 / z : 4;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(state, nullptr, 0, nullptr, 0, nullptr, 0, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 4);
    EXPECT_EQ(residual.data, source.data);
    pe::arc_close(state);
}

TEST(Mix, StaticLoopMatchesResidual) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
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
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(state, nullptr, 0, nullptr, 0, nullptr, 0, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 1);
    EXPECT_EQ(residual.data, source.data);
    pe::arc_close(state);
}

TEST(Print, DivisionDumpShowsBindingTimes) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int x) {\n"
                      "  let static int n = 2;\n"
                      "  let int y = x + n;\n"
                      "  halt y;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_division(state, pe::arc_program(state), printer), pe::Status::Ok);
    ASSERT_NE(pe::print_buf(printer), nullptr);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "division"), nullptr);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "demand=Static"), nullptr);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "time=Static"), nullptr);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "time=Dynamic"), nullptr);
    pe::arc_close(state);
}

TEST(Print, ResidualDumpShowsStatementFlags) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int x) {\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::program_add_local(pe::arc_program(state), pe::sym_intern(pe::program_syms(pe::arc_program(state)), "$dyn", 4));
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_residual(state, residual, printer), pe::Status::Ok);
    ASSERT_NE(pe::print_buf(printer), nullptr);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "halt"), nullptr);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "flags:"), nullptr);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "time="), nullptr);
    pe::arc_close(state);
}

TEST(Mix, TwoFrameAssignMatchesResidual) {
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
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(state, nullptr, 0, nullptr, 0, nullptr, 0, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 7);
    EXPECT_EQ(residual.data, source.data);
    pe::arc_close(state);
}

TEST(Mix, TwoFrameDynamicMatchesResidual) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  let stream other = alloc stream;\n"
                      "  tail copy(frame, other, n);\n"
                      "}\n"
                      "sprite copy(stream frame01, stream frame02, int n) {\n"
                      "  var int copy.a;\n"
                      "  var int copy.b;\n"
                      "  frame02.copy.b = n;\n"
                      "  frame01.copy.a = frame02.copy.b;\n"
                      "  halt frame01.copy.a;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::program_add_local(pe::arc_program(state), pe::sym_intern(pe::program_syms(pe::arc_program(state)), "$dyn", 4));
    pe::Value args[1] = {{11, 0}};
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(state, args, 1, nullptr, 0, &dyn, 1, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 11);
    EXPECT_EQ(residual.data, source.data);
    pe::arc_close(state);
}
