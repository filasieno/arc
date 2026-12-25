#include "pe/api.hpp"

#include <gtest/gtest.h>

TEST(Cesk, DeepRoutineRecursionUsesContinuationTable) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int down(int n) {\n"
                      "  if n = 0 then return 0;\n"
                      "  else {\n"
                      "    let int k = n - 1;\n"
                      "    let int r = down(k);\n"
                      "    let int t = r + 1;\n"
                      "    return t;\n"
                      "  }\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  let int r = down(128);\n"
                      "  halt r;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    pe::U32 peak = 0;
    ASSERT_EQ(pe::cesk_run_kont_peak(&session.program, &session.arena, nullptr, 0, &result, &peak), pe::Status::Ok);
    EXPECT_EQ(result.data, 128);
    EXPECT_GE(peak, 128u);
    pe::session_close(&session);
}

TEST(Cesk, InfiniteTailLoopReturnsLimit) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  tail main(frame);\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    EXPECT_EQ(pe::session_run(&session, nullptr, 0, &result), pe::Status::Limit);
    pe::session_close(&session);
}

TEST(Peval, FullyStaticTracesAgree) {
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
    pe::U32 interp[256];
    pe::U32 special[256];
    pe::U32 interp_n = 0;
    pe::U32 special_n = 0;
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run_trace(&session.program, &session.arena, nullptr, 0, &result, interp, 256, &interp_n), pe::Status::Ok);
    EXPECT_EQ(result.data, 5);
    pe::Program residual{};
    ASSERT_EQ(pe::pe_specialize_trace(&session.program, &session.arena, nullptr, 0, nullptr, 0, &residual, special, 256, &special_n), pe::Status::Ok);
    ASSERT_EQ(interp_n, special_n);
    for (pe::U32 i = 0; i < interp_n; ++i) EXPECT_EQ(interp[i], special[i]) << i;
    pe::session_close(&session);
}
