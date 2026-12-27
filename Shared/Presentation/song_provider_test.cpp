#include "song_provider.hpp"
#include <iostream>
#include <cstdlib>

void require(bool condition, const char* message) {
    if (!condition) { std::cerr << message << '\n'; std::exit(EXIT_FAILURE); }
}
int main() {
    songs::LocalProvider local;
    const songs::Song fixture{{"fixture-1", "Synthetic Test Song", "Example Writer", "Test Publisher", "2030", "12345"}, "[Verse 1]\nTEST LINE A\nTEST LINE B"};
    bool denied = false;
    try { local.add(fixture, false); } catch (const std::invalid_argument&) { denied = true; }
    require(denied && local.search("").empty(), "Unconfirmed imports must be rejected");
    local.add(fixture, true);
    const songs::Provider& provider = local;
    require(provider.search("synthetic").size() == 1, "Case insensitive title search");
    require(provider.search("writer").size() == 1, "Author search");
    require(provider.search("12345").size() == 1, "Exact CCLI number search");
    require(provider.search("123").empty(), "Partial song number must not match");
    require(provider.load("fixture-1").lyrics == fixture.lyrics, "Store preserves supplied lyrics");
    require(provider.load("fixture-1").metadata.publisher == "Test Publisher", "Metadata preserved");
    bool duplicate = false;
    try { local.add(fixture, true); } catch (const std::invalid_argument&) { duplicate = true; }
    require(duplicate && provider.search("").size() == 1, "Duplicate local identifier rejected");
    bool missing = false;
    try { provider.load("missing"); } catch (const std::out_of_range&) { missing = true; }
    require(missing, "Unknown song rejected");
    auto invalid = fixture; invalid.metadata.id = "fixture-2"; invalid.metadata.songNumber = "12x";
    bool invalidNumber = false;
    try { local.add(invalid, true); } catch (const std::invalid_argument&) { invalidNumber = true; }
    require(invalidNumber, "Invalid CCLI number rejected");
    std::cout << "Song provider tests passed\n";
}
