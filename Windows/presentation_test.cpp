#include "presentation.hpp"

#include <cstdlib>
#include <iostream>
#include <sstream>

void check(bool condition, const char* description) {
    if (condition) return;
    std::cerr << description << '\n';
    std::exit(EXIT_FAILURE);
}

int main() {
    std::istringstream arranged(R"({
        "name":"Song","arrangementID":"ACTIVE",
        "arrangements":[{"id":"active","groupIDs":["chorus","missing","verse","CHORUS"]}],
        "groups":[
          {"id":"Verse","name":"Verse","slides":[{"elements":[{"kind":"text","text":"First"},{"text":"line"}]}]},
          {"id":"Chorus","name":"Chorus","slides":[{"label":"Refrain","elements":[{"kind":"shape"},{"kind":"text","text":"Sing"}]},{"enabled":false}]}
        ]
    })");
    const auto song = readPresentation(arranged);
    check(song.slides.size() == 3, "Repeated sections should play again and disabled slides should be skipped.");
    check(song.slides[0].label == "Refrain" && song.slides[0].text == "Sing", "The arrangement should start with the chorus.");
    check(song.slides[1].text == "First\nline" && song.slides[2].section == "Chorus", "Text elements and section order should survive import.");

    std::istringstream written(R"({"name":"Song","arrangementID":"absent","groups":[{"slides":[{},{"label":"Last"}]}]})");
    const auto fallback = readPresentation(written);
    check(fallback.slides.size() == 2 && fallback.slides.front().text.empty() && fallback.slides.back().label == "Last",
          "An absent arrangement should use written order and keep blank slides.");

    std::istringstream empty(R"({"name":"Empty","groups":[]})");
    try {
        readPresentation(empty);
        check(false, "An empty presentation should produce an error.");
    } catch (const std::runtime_error&) {
        std::cout << "Presentation tests passed.\n";
    }
}
