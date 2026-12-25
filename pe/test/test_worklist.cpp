#include "pe/api.hpp"

#include <cstring>
#include <gtest/gtest.h>

TEST(Worklist, MainSeedsPendingSpecialization) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  halt 1;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    EXPECT_EQ(residual.sprite_count, 1u);
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::session_close(&session);
}

TEST(Worklist, MarkedTailReusesResidualUnit) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  tail loop(frame, n);\n"
                      "}\n"
                      "sprite loop(stream frame, int n) {\n"
                      "  if n = 0 then halt 1;\n"
                      "  else {\n"
                      "    let int k = n - 1;\n"
                      "    tail loop(frame, k);\n"
                      "  }\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::U32 loop_units = 0;
    for (pe::U32 i = 0; i < residual.sprite_count; ++i) {
        if (residual.sprite_origin[i] != residual.main_sprite) ++loop_units;
    }
    EXPECT_EQ(loop_units, 1u);
    pe::Value args[1] = {{3, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, specialized.data);
    pe::session_close(&session);
}

TEST(Worklist, PolyvariantStaticArgsMakeDistinctUnits) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  if n = 0 then tail worker(frame, 1);\n"
                      "  else tail worker(frame, 2);\n"
                      "}\n"
                      "sprite worker(stream frame, int k) {\n"
                      "  var int worker.v;\n"
                      "  worker.v = k;\n"
                      "  halt worker.v;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::U32 workers = 0;
    for (pe::U32 i = 0; i < residual.sprite_count; ++i) {
        if (i != residual.main_sprite) ++workers;
    }
    EXPECT_EQ(workers, 2u);
    pe::Value args[1] = {{0, 0}};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 1);
    args[0].data = 4;
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 2);
    pe::session_close(&session);
}

TEST(Worklist, DynamicBranchSpecializesBothSuccessors) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  if n = 0 then halt 1;\n"
                      "  else halt 2;\n"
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
    EXPECT_EQ(source.data, 1);
    EXPECT_EQ(specialized.data, source.data);
    args[0].data = 5;
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 2);
    EXPECT_EQ(specialized.data, source.data);
    pe::session_close(&session);
}

TEST(Worklist, DynamicBranchEnqueuesBothCallees) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  if n = 0 then tail left(frame);\n"
                      "  else tail right(frame);\n"
                      "}\n"
                      "sprite left(stream frame) {\n"
                      "  var int left.v;\n"
                      "  left.v = 1;\n"
                      "  halt left.v;\n"
                      "}\n"
                      "sprite right(stream frame) {\n"
                      "  var int right.v;\n"
                      "  right.v = 2;\n"
                      "  halt right.v;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    EXPECT_EQ(residual.sprite_count, 3u);
    pe::Value args[1] = {{0, 0}};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 1);
    args[0].data = 3;
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 2);
    pe::session_close(&session);
}

TEST(Worklist, UnreachableSpriteIsAbsentFromResidual) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  halt 3;\n"
                      "}\n"
                      "sprite unused(stream frame) {\n"
                      "  halt 9;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    EXPECT_EQ(residual.sprite_count, 1u);
    pe::session_close(&session);
}
