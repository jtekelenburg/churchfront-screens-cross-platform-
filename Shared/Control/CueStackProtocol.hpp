#pragma once
#include <nlohmann/json.hpp>
#include <string>
#include <vector>
#include <optional>
#include <stdexcept>
#include <cmath>
#include <algorithm>

namespace cuestack {
using Json = nlohmann::json;
struct Cue { std::string id, number, name; int depth=0; bool group=false, armed=true; };
struct Run { std::string cue, phase; bool paused=false; std::optional<double> progress, elapsed, length; };
struct State {
    bool open=false, background=false, goFlash=false;
    std::string show, list, rev, nextID, currentID;
    Json lists=Json::array();
    std::vector<Cue> rows;
    std::vector<Run> runs;
};
inline std::string str(const Json& j,const char* k) {
    auto i=j.find(k); return i!=j.end() && i->is_string()?i->get<std::string>():std::string{};
}
inline std::optional<double> number(const Json& j,const char* k) {
    auto i=j.find(k); if(i==j.end()||!i->is_number())return {};
    double v=i->get<double>(); return std::isfinite(v)?std::optional<double>(v):std::nullopt;
}
// Apply revision responses without discarding unchanged rows.
inline State apply(const Json& j, State s={}) {
    if(!j.is_object())throw std::invalid_argument("invalid CueStack state");
    auto oldList=s.list;
    s.open=j.value("open",false); s.background=j.value("background",false);
    s.goFlash=j.value("goFlash",false);
    s.show=str(j,"show"); s.list=str(j,"list"); s.rev=str(j,"rev");
    s.nextID=str(j,"nextID"); s.currentID=str(j,"currentID");
    if(j.contains("lists")&&j["lists"].is_array())s.lists=j["lists"];
    if(oldList!=s.list)s.rows.clear();
    if(j.contains("rows")&&j["rows"].is_array()){
        s.rows.clear();
        for(const auto& r:j["rows"])if(r.is_object()&&!str(r,"id").empty())
            s.rows.push_back({str(r,"id"),str(r,"number"),str(r,"name"),r.value("depth",0),r.value("group",false),r.value("armed",true)});
    }
    s.runs.clear();
    if(j.contains("runs")&&j["runs"].is_array())for(const auto& r:j["runs"])
        if(r.is_object()&&!str(r,"cue").empty())s.runs.push_back({str(r,"cue"),str(r,"phase"),r.value("paused",false),number(r,"progress"),number(r,"elapsed"),number(r,"length")});
    if(!s.open){s.rows.clear();s.runs.clear();}
    return s;
}
enum class Command { Go, Playhead, Start, Stop, StopAll, PauseAll, ResumeAll, ClearCurrent, Reveal, Background };
struct Request { std::string method,path; Json body; };
inline Request command(Command c,const std::string& list={},const std::string& cue={}) {
    const char* path=nullptr; bool needsCue=false;
    switch(c){
    case Command::Go:path="/api/go";break;
    case Command::Playhead:path="/api/playhead";needsCue=true;break;
    case Command::Start:path="/api/start";needsCue=true;break;
    case Command::Stop:path="/api/stop";needsCue=true;break;
    case Command::StopAll:path="/api/stop-all";break;
    case Command::PauseAll:path="/api/pause-all";break;
    case Command::ResumeAll:path="/api/resume-all";break;
    case Command::ClearCurrent:path="/api/clear-current";break;
    case Command::Reveal:path="/api/reveal";break;
    case Command::Background:path="/api/background";break;
    }
    if(!path||(needsCue&&cue.empty()))throw std::invalid_argument("invalid CueStack command");
    Json body=Json::object(); if(!list.empty())body["list"]=list;
    if(needsCue)body["cue"]=cue;
    return {"POST",path,body};
}
}
