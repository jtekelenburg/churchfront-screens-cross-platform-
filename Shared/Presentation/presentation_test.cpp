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
    const auto removal = cs_plan_slide_removal(3, 0, 2, false, false);
    check(removal.allowed && removal.live_index == 1 &&
          !cs_plan_slide_removal(3, 2, 2, false, false).allowed &&
          !cs_plan_slide_removal(1, 0, -1, false, false).allowed,
          "Live playback policy should retain the live slide and keep at least one slide.");
    const size_t emptyGroup[] = {0, 2};
    const auto found = cs_group_slide(emptyGroup, 2, 0);
    check(found.group == 1 && found.slide == 0, "Slide positions should skip empty groups.");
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

    check(song.source.at("arrangements").size() == 1 &&
          song.slides[0].source.at("elements")[0].at("kind") == "shape" &&
          song.slides[0].source == song.slides[2].source,
          "Rich elements and repeated slide payloads should survive import.");
    auto rich = song.source;
    rich["futureField"] = {{"version", 42}};
    rich["groups"][1]["slides"][0]["elements"][0]["geometry"] = {{"x", 100}};
    const auto richSong = readPresentation(rich);
    check(richSong.source == rich &&
          richSong.slides[0].source["elements"][0]["geometry"]["x"] == 100,
          "Unknown document fields and element geometry must survive import.");

    const auto element = readElement(nlohmann::json::parse(R"({"kind":"image","imagePath":"Media/photo.png","box":{"x":25,"y":50,"w":640,"h":480},"opacity":0.5,"rotation":15})"));
    check(element.kind == ElementKind::Image && element.imagePath == "Media/photo.png" &&
          element.box.x == 25 && element.box.h == 480 && element.opacity == 0.5 &&
          element.rotation == 15, "Typed image geometry and transforms should survive import.");
    check(song.slides[0].elements.size() == 2 &&
          song.slides[0].elements[0].kind == ElementKind::Shape &&
          song.slides[0].elements[1].kind == ElementKind::Text,
          "Typed elements should preserve stacking order.");
    const auto future = readElement(nlohmann::json{{"kind","future"},{"opacity",2},{"box",nullptr}});
    check(future.kind == ElementKind::Unknown && future.opacity == 1 && future.box.w == 1680,
          "Unknown kinds and missing geometry should be safe.");

    const auto styledElement = readElement(nlohmann::json::parse(R"({"style":{"font":"Arial","size":64,"weight":500,"italic":true,"hAlign":"leading","color":{"r":0.2,"g":0.4,"b":0.6,"a":0.8}},"fill":{"r":0,"g":0,"b":0},"strokeWidth":3,"cornerRadius":12})"));
    check(styledElement.style && styledElement.style->font == "Arial" &&
          styledElement.style->size == 64 && styledElement.style->weight == 500 &&
          styledElement.style->italic && styledElement.style->hAlign == "leading" &&
          styledElement.style->color.a == 0.8 && styledElement.fill &&
          styledElement.fill->a == 1 && styledElement.strokeWidth == 3 &&
          styledElement.cornerRadius == 12,
          "Text style and shape appearance should survive import.");
    check(!element.style && !element.fill, "Missing style and fill should remain inherited or absent.");
    const auto invalidStyle = readTextStyle(nlohmann::json{{"weight",9999},{"size",-1},{"hAlign","bad"}});
    check(invalidStyle.weight == 900 && invalidStyle.size == 1 && invalidStyle.hAlign == "center",
          "Invalid style values should be bounded or defaulted.");

    std::istringstream written(R"({"name":"Song","arrangementID":"absent","groups":[{"slides":[{},{"label":"Last"}]}]})");
    const auto fallback = readPresentation(written);
    check(fallback.slides.size() == 2 && fallback.slides.front().text.empty() && fallback.slides.back().label == "Last",
          "An absent arrangement should use written order and keep blank slides.");

    std::istringstream empty(R"({"name":"Empty","groups":[]})");
    try {
        readPresentation(empty);
        check(false, "An empty presentation should produce an error.");
    } catch (const std::runtime_error&) {
        // Empty presentations are rejected.
    }

    std::istringstream text("\xEF\xBB\xBF[Verse]\r\n First \nSecond\r\n \t\r\nThird\r\n[Chorus]\r\nRefrain");
    const auto lyrics = readTextPresentation(text, "Lyrics");
    check(lyrics.name == "Lyrics" && lyrics.slides.size() == 3, "Text filenames and paragraph breaks should be preserved.");
    check(lyrics.slides[0].section == "Verse" && lyrics.slides[0].text == "First\nSecond",
          "UTF-8 BOMs, mixed LF and CRLF endings, and bracketed sections should be recognized.");
    check(lyrics.slides[1].text == "Third" && lyrics.slides[2].section == "Chorus" && lyrics.slides[2].text == "Refrain",
          "Section changes should end a slide and keep the final line even without a newline.");
    int nextID = 0;
    const auto exported = writeTextPresentation(lyrics, [&] { return std::to_string(++nextID); });
    check(isEditableTextExport(exported), "Windows text exports should reopen for editing.");
    auto styled = exported;
    styled["groups"][0]["slides"][0]["elements"][0]["style"] = {{"size", 50}};
    check(!isEditableTextExport(styled), "Presentations with styled elements should open for playback.");
    const auto& groups = exported.at("groups");
    check(groups.size() == 2 && groups[0].at("slides").size() == 2 && groups[0].at("color").is_object(),
          "Exported groups should contain consecutive slides and the Mac model's required color.");
    std::istringstream saved(exported.dump());
    const auto reopened = readPresentation(saved);
    check(reopened.name == lyrics.name && reopened.slides.size() == 3 && reopened.slides[2].text == "Refrain",
          "Exported slides should reopen in order.");
    auto duplicated = exported;
    insertTextExportSlide(duplicated, 1, lyrics.slides[1], [&] { return std::to_string(++nextID); });
    const auto& copiedGroup = duplicated.at("groups").front().at("slides");
    const auto& original = copiedGroup[1];
    const auto& copy = copiedGroup[2];
    check(copiedGroup.size() == 3 && original.at("id") != copy.at("id") &&
          original.at("elements").front().at("id") != copy.at("elements").front().at("id") &&
          original.at("elements").front().at("text") == copy.at("elements").front().at("text"),
          "A duplicate should stay in its section and receive new slide and element IDs.");
    const auto firstID = copiedGroup.front().at("id");
    removeTextExportSlide(duplicated, 3);
    removeTextExportSlide(duplicated, 1);
    const auto& remainingGroups = duplicated.at("groups");
    check(remainingGroups.size() == 1 && remainingGroups.front().at("slides").size() == 2 &&
          remainingGroups.front().at("slides").front().at("id") == firstID,
          "Removal should drop empty sections and preserve remaining slide IDs.");
    auto reordered = exported;
    const auto verseID = reordered.at("groups").front().at("slides").front().at("id");
    check(canSwapTextExportSlides(reordered, 0, 1) && !canSwapTextExportSlides(reordered, 1, 2),
          "Only slides within the same section should be eligible to swap.");
    swapTextExportSlides(reordered, 0, 1);
    check(reordered.at("groups").front().at("slides")[1].at("id") == verseID &&
          cs_index_after_slide_move(0, 0, 1) == 1 && cs_index_after_slide_move(1, 0, 1) == 0,
          "Moving a slide should preserve its saved ID and shift the live index correctly.");
    std::istringstream emptyText("[Verse]\r\n\r\n");
    try {
        readTextPresentation(emptyText, "Empty");
        check(false, "A text file with only section headings should produce an error.");
    } catch (const std::runtime_error&) {
        // Empty presentations are rejected.
    }
    std::cout << "Presentation tests passed.\n";
}
