#include <phalanx/names.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

TEST_CASE("a name of unreserved characters is valid", "[names]") {
    const char* const name =
        GENERATE(as<const char*>{}, "a", "Phalanx", "module-manager", "a.b_c~1", "Z9");
    CAPTURE(name);

    REQUIRE(phalanx::valid_name(name));
}

TEST_CASE("a missing name or one with any other byte is not valid", "[names]") {
    const char* const name = GENERATE(as<const char*>{}, nullptr, "", ":", "a:b", "a b", "a/b",
                                      "a\tb", "a\x7f", "caf\xc3\xa9", "a?b", "a%20");
    CAPTURE(name == nullptr ? "(null)" : name);

    REQUIRE_FALSE(phalanx::valid_name(name));
}

TEST_CASE("valid_name can be checked at compile time", "[names]") {
    STATIC_REQUIRE(phalanx::valid_name("Phalanx"));
    STATIC_REQUIRE_FALSE(phalanx::valid_name("a:b"));
}

TEST_CASE("names that differ only in the case of A to Z are the same name", "[names]") {
    STATIC_REQUIRE(phalanx::same_name("caller", "caller"));
    STATIC_REQUIRE(phalanx::same_name("AZ-Caller.1", "az-cALLER.1"));
    STATIC_REQUIRE_FALSE(phalanx::same_name("caller", "caller2"));
    STATIC_REQUIRE_FALSE(phalanx::same_name("caller", "called"));
    // '_' and 0x7f differ only in the bit that also tells 'A' from 'a'.
    STATIC_REQUIRE_FALSE(phalanx::same_name("_", "\x7f"));
}
