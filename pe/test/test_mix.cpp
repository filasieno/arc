#include "pe/api.hpp"
#include "pe/mix.hpp"

#include <cstring>
#include <gtest/gtest.h>

TEST(Mix, StaticConstantMatchesResidual) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  halt 7;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(&session, nullptr, 0, nullptr, 0, nullptr, 0, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 7);
    EXPECT_EQ(residual.data, source.data);
    pe::session_close(&session);
}

TEST(Mix, DynamicArgumentMatchesResidual) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int x) {\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::program_add_atom(&session.program, pe::AtomOp::Local, 0);
    pe::Value args[1] = {{11, 0}};
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(&session, args, 1, nullptr, 0, &dyn, 1, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 11);
    EXPECT_EQ(residual.data, source.data);
    pe::session_close(&session);
}

TEST(Mix, ShortCircuitConditionalMatchesResidual) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int z = 0;\n"
                      "  let int x = false ? 1 / z : 4;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(&session, nullptr, 0, nullptr, 0, nullptr, 0, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 4);
    EXPECT_EQ(residual.data, source.data);
    pe::session_close(&session);
}

TEST(Mix, StaticLoopMatchesResidual) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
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
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(&session, nullptr, 0, nullptr, 0, nullptr, 0, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 1);
    EXPECT_EQ(residual.data, source.data);
    pe::session_close(&session);
}

TEST(Print, DivisionDumpShowsBindingTimes) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int x) {\n"
                      "  let static int n = 2;\n"
                      "  let int y = x + n;\n"
                      "  halt y;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_division(&session.program, &printer), pe::Status::Ok);
    ASSERT_NE(printer.buf, nullptr);
    EXPECT_NE(std::strstr(printer.buf, "division"), nullptr);
    EXPECT_NE(std::strstr(printer.buf, "demand=Static"), nullptr);
    EXPECT_NE(std::strstr(printer.buf, "time=Static"), nullptr);
    EXPECT_NE(std::strstr(printer.buf, "time=Dynamic"), nullptr);
    pe::session_close(&session);
}

TEST(Print, ResidualDumpShowsStatementFlags) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int x) {\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::program_add_atom(&session.program, pe::AtomOp::Local, 0);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_residual(&residual, &printer), pe::Status::Ok);
    ASSERT_NE(printer.buf, nullptr);
    EXPECT_NE(std::strstr(printer.buf, "halt"), nullptr);
    EXPECT_NE(std::strstr(printer.buf, "flags:"), nullptr);
    EXPECT_NE(std::strstr(printer.buf, "time="), nullptr);
    pe::session_close(&session);
}

TEST(Mix, TwoFrameAssignMatchesResidual) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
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
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(&session, nullptr, 0, nullptr, 0, nullptr, 0, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 7);
    EXPECT_EQ(residual.data, source.data);
    pe::session_close(&session);
}

TEST(Mix, TwoFrameDynamicMatchesResidual) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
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
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::program_add_atom(&session.program, pe::AtomOp::Local, 0);
    pe::Value args[1] = {{11, 0}};
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(&session, args, 1, nullptr, 0, &dyn, 1, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 11);
    EXPECT_EQ(residual.data, source.data);
    pe::session_close(&session);
}
