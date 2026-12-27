#include <cstring>
#include <string>

#include "core/dfu/release_manifest.h"
#include "core/dfu/update.h"
#include "core/util/json.h"
#include "doctest/doctest.h"

using namespace skyblip;

namespace {

const std::string kDigest = "00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff";

std::string entry(const std::string& version, const std::string& sha256 = "\"" + kDigest + "\"") {
    return R"({"tag":"dev-1234","version":")" + version +
           R"(","track":"development","key":"212602F2","committed_at":"2026-12-25T10:00:00Z",)"
           R"("file":"skypost-0.8.11.signed.bin","size":1234567,"sha256":)" +
           sha256 +
           R"(,"url":"https://skyblip.eu/briefing/releases/dev-1234/skypost-0.8.11.signed.bin",)"
           R"("factory_file":"skypost-0.8.11.factory.bin","factory_size":2000000,)"
           R"("factory_sha256":null,"factory_url":"https://skyblip.eu/f"})";
}

std::string manifest(const std::string& production, const std::string& development) {
    return R"({"product":"skypost","latest":{"production":)" + production + R"(,"development":)" +
           development + R"(},"releases":[)" + development + "]}";
}

Status parse(const std::string& text, dfu::ReleaseTrack track, dfu::ReleaseEntry& out) {
    return dfu::parse_release_manifest(text.data(), text.size(), track, out);
}

}

TEST_CASE("release manifest: a development station reads the newest development image" *
          doctest::test_suite("main")) {
    dfu::ReleaseEntry found{};
    const std::string text = manifest("null", entry("0.8.11+4321"));
    REQUIRE(parse(text, dfu::ReleaseTrack::Development, found) == Status::Ok);
    CHECK(found.manifest.version == ports::ImageVersion{0, 8, 11, 4321});
    CHECK(found.build_known);
    CHECK(found.manifest.image_bytes == 1234567);
    CHECK(int(found.manifest.image_sha256[1]) == 0x11);
    CHECK(int(found.manifest.image_sha256[31]) == 0xff);
    CHECK(std::strcmp(found.url,
                      "https://skyblip.eu/briefing/releases/dev-1234/skypost-0.8.11.signed.bin") ==
          0);
    CHECK(parse(text, dfu::ReleaseTrack::Production, found) == Status::NotFound);
}

TEST_CASE("release manifest: a production version comes without its build number") {
    dfu::ReleaseEntry found{};
    const std::string text = manifest(entry("0.8.11"), "null");
    REQUIRE(parse(text, dfu::ReleaseTrack::Production, found) == Status::Ok);
    CHECK(found.manifest.version == ports::ImageVersion{0, 8, 11, 0});
    CHECK_FALSE(found.build_known);
}

TEST_CASE("release manifest: an empty shelf offers nothing") {
    dfu::ReleaseEntry found{};
    const std::string text =
        R"({"product":"skypost","latest":{"production":null,"development":null},"releases":[]})";
    CHECK(parse(text, dfu::ReleaseTrack::Development, found) == Status::NotFound);
    CHECK(parse(text, dfu::ReleaseTrack::Production, found) == Status::NotFound);
}

TEST_CASE("release manifest: the start of a long answer is enough, a cut entry is not" *
          doctest::test_suite("main")) {
    dfu::ReleaseEntry found{};
    const std::string text = manifest("null", entry("0.8.11+4321"));
    const size_t entry_end = text.find("},\"releases\"");
    for (size_t bytes = 0; bytes < entry_end; bytes++) {
        CAPTURE(bytes);
        CHECK(parse(text.substr(0, bytes), dfu::ReleaseTrack::Development, found) ==
              Status::Invalid);
    }
    CHECK(parse(text.substr(0, entry_end), dfu::ReleaseTrack::Development, found) == Status::Ok);
}

TEST_CASE("release manifest: an entry missing what an install needs is refused") {
    dfu::ReleaseEntry found{};
    found.url[0] = 'x';
    for (const std::string& broken :
         {entry("0.8.11+4321", "null"), entry("0.8.11+4321", "\"0011\""),
          entry("0.8.11+4321", "\"" + std::string(64, 'g') + "\""), entry("dev"), entry(""),
          entry(std::string(300, '1')), std::string("{}"), std::string("[1]")}) {
        CAPTURE(broken);
        CHECK(parse(manifest("null", broken), dfu::ReleaseTrack::Development, found) ==
              Status::Invalid);
    }
    std::string no_bytes = manifest("null", entry("0.8.11+4321"));
    no_bytes.replace(no_bytes.find("1234567"), 7, "0");
    CHECK(parse(no_bytes, dfu::ReleaseTrack::Development, found) == Status::Invalid);
    std::string escaped = manifest("null", entry("0.8.11+4321"));
    escaped.replace(escaped.find("/briefing"), 9, "\\/briefin");
    CHECK(parse(escaped, dfu::ReleaseTrack::Development, found) == Status::Invalid);

    std::string dup_url = entry("0.8.11+4321");
    dup_url.insert(dup_url.size() - 1, R"(,"url":"https://skyblip.eu/short")");
    CHECK(parse(manifest("null", dup_url), dfu::ReleaseTrack::Development, found) ==
          Status::Invalid);

    std::string dup_size = entry("0.8.11+4321");
    dup_size.insert(dup_size.size() - 1, R"(,"size":999)");
    CHECK(parse(manifest("null", dup_size), dfu::ReleaseTrack::Development, found) ==
          Status::Invalid);

    std::string dup_version = entry("0.8.11+4321");
    dup_version.insert(dup_version.size() - 1, R"(,"version":"0.8.12+1")");
    CHECK(parse(manifest("null", dup_version), dfu::ReleaseTrack::Development, found) ==
          Status::Invalid);

    std::string dup_sha = entry("0.8.11+4321");
    dup_sha.insert(dup_sha.size() - 1, R"(,"sha256":")" + kDigest + "\"");
    CHECK(parse(manifest("null", dup_sha), dfu::ReleaseTrack::Development, found) ==
          Status::Invalid);

    CHECK(parse(manifest("nullify", entry("0.8.11+4321")), dfu::ReleaseTrack::Production, found) ==
          Status::Invalid);

    std::string mismatched =
        R"({"extra":[1},"latest":{"production":null,"development":)" + entry("0.8.11+4321") + "}}";
    CHECK(parse(mismatched, dfu::ReleaseTrack::Development, found) == Status::Invalid);

    const std::string deep = R"({"extra":)" + std::string(80, '[') + std::string(80, ']') +
                             R"(,"latest":{"production":null,"development":)" +
                             entry("0.8.11+4321") + "}}";
    CHECK(parse(deep, dfu::ReleaseTrack::Development, found) == Status::Invalid);

    const std::string trailing_slash = R"({"extra":"abc\)";
    CHECK(parse(trailing_slash, dfu::ReleaseTrack::Development, found) == Status::Invalid);
    json::Cursor trailing(R"("abc\)");
    std::string_view ignored;
    CHECK_FALSE(trailing.string(ignored));
    CHECK_FALSE(trailing.take_null());
    CHECK(dfu::parse_release_manifest(nullptr, 10, dfu::ReleaseTrack::Development, found) ==
          Status::Invalid);

    CHECK(found.url[0] == 'x');
}
