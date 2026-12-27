#pragma once
#include "presentation.hpp"
#include <filesystem>
#include <fstream>

namespace service {
struct Entry {
    std::string title;
    std::filesystem::path file;
};
struct Playlist {
    std::string name;
    std::vector<Entry> entries;
    void add(Entry entry) {
        if(entry.file.empty()) throw std::invalid_argument("Empty presentation path");
        entries.push_back(std::move(entry));
    }
    void remove(size_t index) {
        if(index>=entries.size()) throw std::out_of_range("Service entry");
        entries.erase(entries.begin()+index);
    }
    void move(size_t from,size_t to) {
        if(from>=entries.size()||to>=entries.size()) throw std::out_of_range("Service entry");
        if(from<to) std::rotate(entries.begin()+from,entries.begin()+from+1,entries.begin()+to+1);
        else if(to<from) std::rotate(entries.begin()+to,entries.begin()+from,entries.begin()+from+1);
    }
};
inline nlohmann::json encode(const Playlist& p) {
    auto entries=nlohmann::json::array();
    for(const auto& e:p.entries) entries.push_back({{"title",e.title},{"file",e.file.u8string()}});
    return {{"format","churchfront-service"},{"version",1},{"name",p.name},{"entries",entries}};
}
inline Playlist decode(const nlohmann::json& j) {
    if(j.at("format")!="churchfront-service"||j.at("version")!=1||!j.at("entries").is_array()) throw std::invalid_argument("Unsupported service format");
    Playlist p; p.name=j.at("name").get<std::string>();
    for(const auto& e:j.at("entries")) p.add({e.at("title").get<std::string>(),std::filesystem::u8path(e.at("file").get<std::string>())});
    return p;
}
inline Presentation load(const Entry& e,const std::filesystem::path& base) {
    std::ifstream stream(base/e.file);
    if(!stream) throw std::runtime_error("Cannot open service presentation");
    return readPresentation(stream);
}
struct LiveSnapshot {
    std::optional<Slide> slide;
    std::filesystem::path assetRoot;
    void take(const Presentation& p,size_t index,std::filesystem::path root) {
        slide=p.slides.at(index); assetRoot=std::move(root);
    }
    void clear(){slide.reset();assetRoot.clear();}
};
}
