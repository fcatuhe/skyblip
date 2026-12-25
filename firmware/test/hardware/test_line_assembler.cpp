#include <string>
#include <vector>

#include "doctest/doctest.h"
#include "hardware/platform/line_assembler.h"

using namespace skyblip;

namespace {

struct Reader {
    platform::LineAssembler<8> assembler{};
    std::vector<std::string> lines{};
    int refused{0};

    void read(const std::string& text) {
        for (const char letter : text) {
            const Status fed = assembler.feed(letter);
            if (fed == Status::Full) refused++;
            if (fed != Status::Ok) continue;
            char line[8];
            size_t bytes = 0;
            REQUIRE(assembler.take(line, sizeof(line), bytes) == Status::Ok);
            lines.emplace_back(line, bytes);
        }
    }
};

}

TEST_CASE("line assembler: a line cut between two reads comes out whole, without its ending") {
    Reader reader;
    reader.read("# on");
    CHECK(reader.lines.empty());
    reader.read("e\r\ntwo\n\r\n\nthr");
    reader.read("ee\n");
    CHECK(reader.lines == std::vector<std::string>{"# one", "two", "three"});
}

TEST_CASE("line assembler: a line wider than the buffer is refused and the next one is read") {
    Reader reader;
    reader.read("123456789 far too long\n12345678\n");
    CHECK(reader.refused == 1);
    CHECK(reader.lines == std::vector<std::string>{"12345678"});
}

TEST_CASE("line assembler: a line wider than the caller's room is refused") {
    platform::LineAssembler<8> assembler;
    for (const char letter : std::string("12345"))
        CHECK(assembler.feed(letter) == Status::WouldBlock);
    CHECK(assembler.feed('\n') == Status::Ok);
    char line[4];
    size_t bytes = 9;
    CHECK(assembler.take(line, sizeof(line), bytes) == Status::Full);
    CHECK(bytes == 0);
}
