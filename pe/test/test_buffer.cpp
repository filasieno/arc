#include "pe/api.hpp"
#include "pe/mix.hpp"
#include "pe/print.hpp"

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

static pe::Status load_status(const char* src, pe::ParseError* error) {
    pe::Session session{};
    EXPECT_EQ(pe::session_open(&session), pe::Status::Ok);
    pe::Status st = pe::session_load(&session, src, pe::cstr_len(src));
    if (error != nullptr) *error = session.error;
    pe::session_close(&session);
    return st;
}

TEST(Buffer, AllocStoreLoad) {
    const char* src = "class stream;\n"
                      "buffer data;\n"
                      "sprite main(stream frame) {\n"
                      "  alloc data, 2;\n"
                      "  store data, 0, 7;\n"
                      "  let int x = load int data, 0;\n"
                      "  halt x;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 7);
}

TEST(Buffer, LazyUseBeforeAllocFails) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "buffer data;\n"
                      "sprite main(stream frame) {\n"
                      "  let int x = load int data, 0;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    EXPECT_EQ(pe::session_run(&session, nullptr, 0, &result), pe::Status::Runtime);
    pe::session_close(&session);
}

TEST(Buffer, ReallocKeepsHandleAndOldCells) {
    const char* src = "class stream;\n"
                      "buffer data;\n"
                      "sprite main(stream frame) {\n"
                      "  alloc data, 1;\n"
                      "  store data, 0, 4;\n"
                      "  realloc data, 3;\n"
                      "  store data, 2, 9;\n"
                      "  let int a = load int data, 0;\n"
                      "  let int b = load int data, 2;\n"
                      "  halt a + b;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 13);
}

TEST(Buffer, FreeThenLoadFails) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "buffer data;\n"
                      "sprite main(stream frame) {\n"
                      "  alloc data, 1;\n"
                      "  store data, 0, 1;\n"
                      "  free data;\n"
                      "  let int x = load int data, 0;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    EXPECT_EQ(pe::session_run(&session, nullptr, 0, &result), pe::Status::Runtime);
    pe::session_close(&session);
}

TEST(Buffer, FreeThenAllocAgain) {
    const char* src = "class stream;\n"
                      "buffer data;\n"
                      "sprite main(stream frame) {\n"
                      "  alloc data, 1;\n"
                      "  store data, 0, 1;\n"
                      "  free data;\n"
                      "  alloc data, 1;\n"
                      "  store data, 0, 8;\n"
                      "  let int x = load int data, 0;\n"
                      "  halt x;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 8);
}

TEST(Buffer, RejectsCapturedHandle) {
    pe::ParseError error{};
    const char* src = "class stream;\n"
                      "buffer data;\n"
                      "sprite main(stream frame) {\n"
                      "  let int x = data;\n"
                      "  halt x;\n"
                      "}\n";
    EXPECT_EQ(load_status(src, &error), pe::Status::Parse);
    EXPECT_STREQ(error.message, "buffer handle cannot be captured");
}

TEST(Buffer, RejectsStoredHandle) {
    pe::ParseError error{};
    const char* src = "class stream;\n"
                      "buffer data;\n"
                      "buffer other;\n"
                      "sprite main(stream frame) {\n"
                      "  alloc data, 1;\n"
                      "  alloc other, 1;\n"
                      "  store other, 0, data;\n"
                      "  halt 0;\n"
                      "}\n";
    EXPECT_EQ(load_status(src, &error), pe::Status::Parse);
    EXPECT_STREQ(error.message, "buffer handle cannot be stored");
}

TEST(Buffer, StaticBufferFoldsToConstant) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "static buffer data;\n"
                      "sprite main(stream frame) {\n"
                      "  alloc data, 1;\n"
                      "  store data, 0, 11;\n"
                      "  let int x = load int data, 0;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&residual, &printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(printer.buf, "halt 11"), nullptr);
    EXPECT_EQ(std::strstr(printer.buf, "load"), nullptr);
    pe::session_close(&session);
}

TEST(Buffer, DynamicBufferResidualMatchesInterpreter) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "dynamic buffer data;\n"
                      "sprite main(stream frame, int x) {\n"
                      "  alloc data, 1;\n"
                      "  store data, 0, x;\n"
                      "  let int y = load int data, 0;\n"
                      "  halt y;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::program_add_atom(&session.program, pe::AtomOp::Local, 0);
    pe::Value args[1] = {{15, 0}};
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(&session, args, 1, nullptr, 0, &dyn, 1, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 15);
    EXPECT_EQ(residual.data, source.data);
    pe::session_close(&session);
}

TEST(Buffer, StaticMapLookupFoldsToId) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "static buffer keys;\n"
                      "static buffer ids;\n"
                      "sprite main(stream frame) {\n"
                      "  alloc keys, 2;\n"
                      "  alloc ids, 2;\n"
                      "  store keys, 0, 10;\n"
                      "  store ids, 0, 1;\n"
                      "  store keys, 1, 20;\n"
                      "  store ids, 1, 2;\n"
                      "  let int want = 20;\n"
                      "  let int n = 2;\n"
                      "  jmp scan;\n"
                      "  label scan;\n"
                      "  let int i = phi(entry: 0, body: next);\n"
                      "  let bool end = i = n;\n"
                      "  br end, miss, body;\n"
                      "  label body;\n"
                      "  let int k = load int keys, i;\n"
                      "  if k = want then {\n"
                      "    let int id = load int ids, i;\n"
                      "    halt id;\n"
                      "  } else {\n"
                      "    let int next = i + 1;\n"
                      "    jmp scan;\n"
                      "  }\n"
                      "  label miss;\n"
                      "  halt 0;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value source{};
    ASSERT_EQ(pe::session_run(&session, nullptr, 0, &source), pe::Status::Ok);
    EXPECT_EQ(source.data, 2);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&residual, &printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(printer.buf, "halt 2"), nullptr);
    pe::session_close(&session);
}

TEST(Buffer, StaticInterpreterLoopResidualIsResult) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "static buffer code;\n"
                      "sprite main(stream frame) {\n"
                      "  alloc code, 4;\n"
                      "  store code, 0, 1;\n"
                      "  store code, 1, 3;\n"
                      "  store code, 2, 1;\n"
                      "  store code, 3, 9;\n"
                      "  let int n = 4;\n"
                      "  let int acc = 0;\n"
                      "  jmp step;\n"
                      "  label step;\n"
                      "  let int i = phi(entry: 0, body: next);\n"
                      "  let int s = phi(entry: acc, body: sum);\n"
                      "  let bool end = i = n;\n"
                      "  br end, done, body;\n"
                      "  label body;\n"
                      "  let int op = load int code, i;\n"
                      "  let int next = i + 2;\n"
                      "  let int arg_at = i + 1;\n"
                      "  let int arg = load int code, arg_at;\n"
                      "  let int sum = s + arg;\n"
                      "  jmp step;\n"
                      "  label done;\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(&session, nullptr, 0, nullptr, 0, nullptr, 0, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 12);
    EXPECT_EQ(residual.data, source.data);
    pe::session_close(&session);
}

TEST(Buffer, StaticBufferDynamicIndexRejected) {
    pe::ParseError error{};
    const char* src = "class stream;\n"
                      "static buffer data;\n"
                      "sprite main(stream frame, int i) {\n"
                      "  alloc data, 2;\n"
                      "  store data, 0, 1;\n"
                      "  store data, 1, 2;\n"
                      "  let int x = load int data, i;\n"
                      "  halt x;\n"
                      "}\n";
    EXPECT_EQ(load_status(src, &error), pe::Status::Parse);
    EXPECT_STREQ(error.message, "static annotation expects a constant");
}

TEST(Buffer, StaticInterpreterResidualIsResult) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "static buffer code;\n"
                      "sprite main(stream frame) {\n"
                      "  alloc code, 3;\n"
                      "  store code, 0, 1;\n"
                      "  store code, 1, 6;\n"
                      "  store code, 2, 0;\n"
                      "  let int op = load int code, 0;\n"
                      "  let int arg = load int code, 1;\n"
                      "  if op = 1 then {\n"
                      "    halt arg;\n"
                      "  } else {\n"
                      "    halt 0;\n"
                      "  }\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(&session, nullptr, 0, nullptr, 0, nullptr, 0, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 6);
    EXPECT_EQ(residual.data, source.data);
    pe::session_close(&session);
}

TEST(Buffer, StaticReallocResidualMatchesInterpreter) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "static buffer data;\n"
                      "sprite main(stream frame) {\n"
                      "  alloc data, 1;\n"
                      "  store data, 0, 3;\n"
                      "  realloc data, 2;\n"
                      "  store data, 1, 5;\n"
                      "  let int a = load int data, 0;\n"
                      "  let int b = load int data, 1;\n"
                      "  halt a + b;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(&session, nullptr, 0, nullptr, 0, nullptr, 0, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 8);
    EXPECT_EQ(residual.data, source.data);
    pe::session_close(&session);
}

TEST(Mix, StaticBufferMatchesResidual) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "static buffer data;\n"
                      "sprite main(stream frame) {\n"
                      "  alloc data, 1;\n"
                      "  store data, 0, 19;\n"
                      "  let int x = load int data, 0;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(&session, nullptr, 0, nullptr, 0, nullptr, 0, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 19);
    EXPECT_EQ(residual.data, source.data);
    pe::session_close(&session);
}

TEST(Mix, DynamicBufferMatchesResidual) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "dynamic buffer data;\n"
                      "sprite main(stream frame, int x) {\n"
                      "  alloc data, 1;\n"
                      "  store data, 0, x;\n"
                      "  let int y = load int data, 0;\n"
                      "  halt y;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::program_add_atom(&session.program, pe::AtomOp::Local, 0);
    pe::Value args[1] = {{21, 0}};
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(&session, args, 1, nullptr, 0, &dyn, 1, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 21);
    EXPECT_EQ(residual.data, source.data);
    pe::session_close(&session);
}

TEST(Parse, AcceptsStaticAndDynamicBuffers) {
    const char* src = "class stream;\n"
                      "static buffer names;\n"
                      "dynamic buffer data;\n"
                      "sprite main(stream frame) {\n"
                      "  halt 0;\n"
                      "}\n";
    EXPECT_EQ(load_status(src, nullptr), pe::Status::Ok);
}

TEST(Parse, RejectsUnknownBufferAlloc) {
    pe::ParseError error{};
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  alloc missing, 1;\n"
                      "  halt 0;\n"
                      "}\n";
    EXPECT_EQ(load_status(src, &error), pe::Status::Parse);
}

TEST(Buffer, LazyFirstLoadInitializes) {
    const char* src = "class stream;\n"
                      "lazy buffer data, 2;\n"
                      "sprite main(stream frame) {\n"
                      "  store data, 0, 7;\n"
                      "  let int x = load int data, 0;\n"
                      "  halt x;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 7);
}

TEST(Buffer, LazySecondAccessUsesCachedCells) {
    const char* src = "class stream;\n"
                      "lazy buffer data, 1;\n"
                      "sprite main(stream frame) {\n"
                      "  store data, 0, 4;\n"
                      "  let int a = load int data, 0;\n"
                      "  let int b = load int data, 0;\n"
                      "  halt a + b;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 8);
}

TEST(Buffer, LazyFreeThenLoadFails) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "lazy buffer data, 1;\n"
                      "sprite main(stream frame) {\n"
                      "  store data, 0, 1;\n"
                      "  free data;\n"
                      "  let int x = load int data, 0;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value result{};
    EXPECT_EQ(pe::session_run(&session, nullptr, 0, &result), pe::Status::Runtime);
    pe::session_close(&session);
}

TEST(Buffer, FixedAllocatedAtStart) {
    const char* src = "class stream;\n"
                      "fixed buffer data, 2;\n"
                      "sprite main(stream frame) {\n"
                      "  store data, 1, 9;\n"
                      "  let int x = load int data, 1;\n"
                      "  halt x;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 9);
}

TEST(Buffer, FixedStartsZeroed) {
    const char* src = "class stream;\n"
                      "fixed buffer data, 1;\n"
                      "sprite main(stream frame) {\n"
                      "  let int x = load int data, 0;\n"
                      "  halt x;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 0);
}

TEST(Buffer, StaticLazyFoldsToConstant) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "static lazy buffer data, 1;\n"
                      "sprite main(stream frame) {\n"
                      "  store data, 0, 11;\n"
                      "  let int x = load int data, 0;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&residual, &printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(printer.buf, "halt 11"), nullptr);
    EXPECT_EQ(std::strstr(printer.buf, "load"), nullptr);
    pe::session_close(&session);
}

TEST(Buffer, DynamicLazyResidualMatchesInterpreter) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "dynamic lazy buffer data, 1;\n"
                      "sprite main(stream frame, int x) {\n"
                      "  store data, 0, x;\n"
                      "  let int y = load int data, 0;\n"
                      "  halt y;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::program_add_atom(&session.program, pe::AtomOp::Local, 0);
    pe::Value args[1] = {{15, 0}};
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(&session, args, 1, nullptr, 0, &dyn, 1, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 15);
    EXPECT_EQ(residual.data, source.data);
    pe::session_close(&session);
}

TEST(Buffer, StaticFixedFoldsToConstant) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "static fixed buffer data, 1;\n"
                      "sprite main(stream frame) {\n"
                      "  store data, 0, 13;\n"
                      "  let int x = load int data, 0;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&residual, &printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(printer.buf, "halt 13"), nullptr);
    EXPECT_EQ(std::strstr(printer.buf, "load"), nullptr);
    pe::session_close(&session);
}

TEST(Buffer, DynamicFixedResidualMatchesInterpreter) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "dynamic fixed buffer data, 1;\n"
                      "sprite main(stream frame, int x) {\n"
                      "  store data, 0, x;\n"
                      "  let int y = load int data, 0;\n"
                      "  halt y;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::program_add_atom(&session.program, pe::AtomOp::Local, 0);
    pe::Value args[1] = {{17, 0}};
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(&session, args, 1, nullptr, 0, &dyn, 1, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 17);
    EXPECT_EQ(residual.data, source.data);
    pe::session_close(&session);
}

TEST(Parse, AcceptsLazyAndFixedBuffers) {
    const char* src = "class stream;\n"
                      "static lazy buffer names, 2;\n"
                      "dynamic lazy buffer scratch, 2;\n"
                      "static fixed buffer table, 4;\n"
                      "dynamic fixed buffer data, 4;\n"
                      "sprite main(stream frame) {\n"
                      "  halt 0;\n"
                      "}\n";
    EXPECT_EQ(load_status(src, nullptr), pe::Status::Ok);
}

TEST(Parse, RejectsLazyWithoutSize) {
    pe::ParseError error{};
    const char* src = "class stream;\n"
                      "lazy buffer data;\n"
                      "sprite main(stream frame) {\n"
                      "  halt 0;\n"
                      "}\n";
    EXPECT_EQ(load_status(src, &error), pe::Status::Parse);
}

TEST(Buffer, InferBufferDynamicIndexResidualMatchesInterpreter) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "buffer data;\n"
                      "sprite main(stream frame, int i) {\n"
                      "  alloc data, 2;\n"
                      "  store data, 0, 4;\n"
                      "  store data, 1, 9;\n"
                      "  let int x = load int data, i;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::program_add_atom(&session.program, pe::AtomOp::Local, 0);
    pe::Value args[1] = {{1, 0}};
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(&session, args, 1, nullptr, 0, &dyn, 1, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 9);
    EXPECT_EQ(residual.data, source.data);
    pe::session_close(&session);
}

TEST(Buffer, ResidualCallDirtiesStaticBuffer) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "buffer data;\n"
                      "routine int put(int x) {\n"
                      "  store data, 0, x;\n"
                      "  return x;\n"
                      "}\n"
                      "sprite main(stream frame, int x) {\n"
                      "  alloc data, 1;\n"
                      "  store data, 0, 1;\n"
                      "  let int y = put(x);\n"
                      "  let int z = load int data, 0;\n"
                      "  halt z;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::program_add_atom(&session.program, pe::AtomOp::Local, 0);
    pe::Value args[1] = {{8, 0}};
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(&session, args, 1, nullptr, 0, &dyn, 1, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 8);
    EXPECT_EQ(residual.data, source.data);
    pe::session_close(&session);
}

TEST(Buffer, FreedLazyStaticLoadKeepsRuntime) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "static lazy buffer data, 1;\n"
                      "sprite main(stream frame) {\n"
                      "  store data, 0, 1;\n"
                      "  free data;\n"
                      "  let int x = load int data, 0;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Value source{};
    EXPECT_EQ(pe::session_run(&session, nullptr, 0, &source), pe::Status::Runtime);
    pe::Program residual{};
    EXPECT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Runtime);
    pe::session_close(&session);
}

TEST(Buffer, EarlierUnitLocalDoesNotShadowBuffer) {
    const char* src = "class stream;\n"
                      "buffer data;\n"
                      "sprite helper(stream frame) {\n"
                      "  let int data = 1;\n"
                      "  halt data;\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  alloc data, 1;\n"
                      "  store data, 0, 4;\n"
                      "  let int x = load int data, 0;\n"
                      "  halt x;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 4);
}

TEST(Buffer, LabelDoesNotShadowBuffer) {
    const char* src = "class stream;\n"
                      "buffer data;\n"
                      "sprite main(stream frame) {\n"
                      "  alloc data, 1;\n"
                      "  store data, 0, 5;\n"
                      "  jmp data;\n"
                      "  label data;\n"
                      "  let int x = load int data, 0;\n"
                      "  halt x;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 5);
}

TEST(Buffer, LoadLocalShadowsBufferName) {
    const char* src = "class stream;\n"
                      "buffer data;\n"
                      "sprite main(stream frame) {\n"
                      "  alloc data, 1;\n"
                      "  store data, 0, 9;\n"
                      "  let int data = load int data, 0;\n"
                      "  halt data;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 9);
}

TEST(Buffer, PhiLocalShadowsBufferName) {
    const char* src = "class stream;\n"
                      "buffer data;\n"
                      "sprite main(stream frame) {\n"
                      "  let int data = phi(entry: 3);\n"
                      "  halt data;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 3);
}

TEST(Buffer, AllocLocalShadowsBufferName) {
    const char* src = "class stream;\n"
                      "buffer data;\n"
                      "sprite main(stream frame) {\n"
                      "  let stream data = alloc stream;\n"
                      "  tail next(data);\n"
                      "}\n"
                      "sprite next(stream frame) {\n"
                      "  halt 2;\n"
                      "}\n";
    pe::Value result = run_ok(src, nullptr, 0);
    EXPECT_EQ(result.data, 2);
}

TEST(Buffer, ParameterShadowsBufferName) {
    const char* src = "class stream;\n"
                      "buffer data;\n"
                      "sprite main(stream frame, int data) {\n"
                      "  halt data;\n"
                      "}\n";
    pe::Value args[1] = {{6, 0}};
    pe::Value result = run_ok(src, args, 1);
    EXPECT_EQ(result.data, 6);
}

TEST(Buffer, BoundedSiblingWithoutExitControlStillGeneralizes) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  let int acc = 0;\n"
                      "  jmp step;\n"
                      "  label step;\n"
                      "  let int i = phi(entry: 0, body: next);\n"
                      "  let int s = phi(entry: acc, body: sum);\n"
                      "  let bool unused = i = 4;\n"
                      "  let bool end = s = n;\n"
                      "  br end, done, body;\n"
                      "  label body;\n"
                      "  let int next = i + 1;\n"
                      "  let int sum = s + 1;\n"
                      "  jmp step;\n"
                      "  label done;\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    bool generalized = false;
    for (pe::U32 i = 0; i < session.program.stmt_count; ++i) {
        if (session.program.stmt_op[i] == static_cast<pe::U8>(pe::StmtOp::Phi) && pe::stmt_has_flag(session.program.stmt_flags[i], pe::FlagGeneralize)) generalized = true;
    }
    EXPECT_TRUE(generalized);
    pe::session_close(&session);
}

TEST(Buffer, DeadStaticBufferUseIsIgnored) {
    const char* src = "class stream;\n"
                      "static buffer data;\n"
                      "sprite unused(stream frame, int i) {\n"
                      "  let int x = load int data, i;\n"
                      "  halt x;\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  halt 3;\n"
                      "}\n";
    EXPECT_EQ(load_status(src, nullptr), pe::Status::Ok);
}

TEST(Mix, ResidualRoutineKeepsBranchCondition) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int pick(int x) {\n"
                      "  if x = 0 then {\n"
                      "    return 1;\n"
                      "  } else {\n"
                      "    return 2;\n"
                      "  }\n"
                      "}\n"
                      "sprite main(stream frame, int x) {\n"
                      "  let int y = pick(x);\n"
                      "  halt y;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::program_add_atom(&session.program, pe::AtomOp::Local, 0);
    pe::Value args[1] = {{0, 0}};
    pe::Value source{};
    pe::Value residual{};
    ASSERT_EQ(pe::mix_check(&session, args, 1, nullptr, 0, &dyn, 1, &source, &residual), pe::Status::Ok);
    EXPECT_EQ(source.data, 1);
    EXPECT_EQ(residual.data, source.data);
    pe::session_close(&session);
}

TEST(Parse, RejectsFixedWithoutSize) {
    pe::ParseError error{};
    const char* src = "class stream;\n"
                      "fixed buffer data;\n"
                      "sprite main(stream frame) {\n"
                      "  halt 0;\n"
                      "}\n";
    EXPECT_EQ(load_status(src, &error), pe::Status::Parse);
}
