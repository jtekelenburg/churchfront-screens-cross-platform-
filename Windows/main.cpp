#include <windows.h>
#include <commdlg.h>
#include <objbase.h>
#include <wincodec.h>
#include <d2d1.h>
#include <dwrite.h>
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#include <wrl/client.h>
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "msimg32.lib")
#ifdef CUESCREENS_WINUI
#include <microsoft.ui.xaml.window.h>
#include <robuffer.h>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Microsoft.UI.Dispatching.h>
#include <winrt/Microsoft.UI.Xaml.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Microsoft.UI.Xaml.Input.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.System.h>
#endif

#include <filesystem>
#include <optional>
#include <map>
#include <memory>
#include <fstream>
#include <limits>
#include <sstream>
#include <string_view>
#ifdef CUESCREENS_WINDOW_SMOKE_TEST
#include <iostream>
#endif
#include <vector>

#include "presentation.hpp"

namespace {
constexpr wchar_t operatorClass[] = L"ChurchfrontScreensOperator";
constexpr wchar_t outputClass[] = L"ChurchfrontScreensOutput";
enum Control { openButton = 100, pasteButton, saveButton, slideList, displayPicker, outputButton, previousButton, nextButton, blackoutButton, editButton, cancelEditButton };

struct Display {
    HMONITOR handle;
    RECT bounds;
    std::wstring label;
};

struct Show {
    HINSTANCE instance{};
    HWND operatorWindow{}, outputWindow{}, slides{}, displays{}, outputToggle{}, previous{}, next{}, blackout{}, status{}, preview{};
    HWND editor{}, edit{}, cancelEdit{}, dialogOwner{};
    std::vector<Display> monitors;
    Presentation presentation;
    std::filesystem::path assetDirectory;
    size_t presentationRevision = 0;
    bool canSave = false;
    nlohmann::json savedTextPresentation;
    int liveSlide = -1;
    std::optional<Presentation> detachedLive;
    std::filesystem::path detachedAssets;
    int detachedIndex = -1;
    bool detachedEditable = false;
    bool editing = false;
    int editingSlide = -1;
    bool blackedOut = false;
} show;

#ifdef CUESCREENS_WINUI
void refreshWinUI();
#else
void refreshWinUI() {}
#endif

HWND ownerWindow() {
    return show.dialogOwner ? show.dialogOwner : show.operatorWindow;
}

std::wstring wide(const std::string& text) {
    if (text.empty() || text.size() > static_cast<size_t>(std::numeric_limits<int>::max())) return {};
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (count <= 0) return {};
    std::wstring result(count, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), result.data(), count);
    return result;
}

std::wstring liveText() {
    if (show.blackedOut) return {};
    const auto& p = show.detachedLive ? *show.detachedLive : show.presentation;
    const int i = show.detachedLive ? show.detachedIndex : show.liveSlide;
    return cs_valid_slide(p.slides.size(), i) ? wide(p.slides[i].text) : std::wstring{};
}

void updatePlayback() {
    const auto text = liveText();
    SetWindowTextW(show.preview, text.c_str());
    SendMessageW(show.slides, LB_SETCURSEL, show.liveSlide, 0);
    EnableWindow(show.previous, !show.editing && show.liveSlide > 0);
    EnableWindow(show.slides, !show.editing);
    EnableWindow(GetDlgItem(show.operatorWindow, openButton), !show.editing);
    EnableWindow(GetDlgItem(show.operatorWindow, pasteButton), !show.editing);
    EnableWindow(GetDlgItem(show.operatorWindow, saveButton), !show.editing && show.canSave);
    EnableWindow(show.edit, show.canSave && show.liveSlide >= 0);
    EnableWindow(show.next, !show.editing && show.liveSlide + 1 < static_cast<int>(show.presentation.slides.size()));
    EnableWindow(show.blackout, !show.presentation.slides.empty());
    SetWindowTextW(show.blackout, show.blackedOut ? L"Restore output" : L"Blackout");
    if (show.outputWindow) InvalidateRect(show.outputWindow, nullptr, FALSE);
    refreshWinUI();
}

void cue(int index) {
    if (show.editing) return;
    const auto selected = cs_first_enabled_slide(show.presentation.slides.size(), index, 1, nullptr, nullptr);
    if (selected < 0) return;
    show.detachedLive.reset();
    show.liveSlide = static_cast<int>(selected);
    updatePlayback();
}

void refreshSlideList() {
    SendMessageW(show.slides, LB_RESETCONTENT, 0, 0);
    int position = 1;
    for (const auto& slide : show.presentation.slides) {
        const auto name = slide.label.empty() ? slide.section : slide.label;
        const auto label = std::to_wstring(position++) + L". " + (name.empty() ? L"Slide" : wide(name));
        SendMessageW(show.slides, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
    }
}

void installPresentation(Presentation loaded, bool canSave) {
    show.detachedLive.reset();
    ++show.presentationRevision;
    show.canSave = canSave;
    show.savedTextPresentation = nullptr;
    show.presentation = std::move(loaded);
    show.assetDirectory.clear();
    show.liveSlide = -1;
    show.blackedOut = false;
    refreshSlideList();
    SetWindowTextW(show.status, wide(show.presentation.name + " | Select a slide or press Next.").c_str());
    updatePlayback();
}

void loadPresentation(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Could not read the selected file.");
    if (identifier(path.extension().u8string()) != ".txt") {
        auto document = nlohmann::json::parse(file);
        auto loaded = readPresentation(document);
        const bool editable = isEditableTextExport(document);
        installPresentation(std::move(loaded), editable);
        show.assetDirectory = path.parent_path();
        if (editable) show.savedTextPresentation = std::move(document);
        return;
    }
    auto loaded = readTextPresentation(file, path.stem().u8string());
    for (const auto& slide : loaded.slides) {
        if (slide.text.find('\0') != std::string::npos || wide(slide.text).empty() ||
            (!slide.section.empty() && wide(slide.section).empty())) {
            throw std::runtime_error("Save the text file as UTF-8 and open it again.");
        }
    }
    installPresentation(std::move(loaded), true);
}

// Service navigation preserves the currently projected presentation until the next cue.
void loadServicePresentation(const std::filesystem::path& path) {
    auto snapshot = show.detachedLive;
    auto assets = show.detachedAssets;
    int index = show.detachedIndex;
    bool editable = show.detachedEditable;
    const bool blackout = show.blackedOut;
    if (!snapshot && cs_valid_slide(show.presentation.slides.size(), show.liveSlide)) {
        snapshot = show.presentation;
        assets = show.assetDirectory;
        index = show.liveSlide;
        editable = show.canSave;
    }
    loadPresentation(path);
    show.detachedLive = std::move(snapshot);
    show.detachedAssets = std::move(assets);
    show.detachedIndex = index;
    show.detachedEditable = editable;
    show.blackedOut = blackout;
    updatePlayback();
}

std::string utf8(std::wstring_view words) {
    if (words.empty()) return {};
    if (words.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
        throw std::runtime_error("The text is too large.");
    }
    const auto length = static_cast<int>(words.size());
    const int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, words.data(), length, nullptr, 0, nullptr, nullptr);
    if (bytes <= 0) throw std::runtime_error("The text contains invalid Unicode.");
    std::string text(bytes, '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, words.data(), length, text.data(), bytes, nullptr, nullptr);
    return text;
}

void loadPastedSlides(std::wstring_view words) {
    if (words.empty()) throw std::runtime_error("Copy some text before pasting slides.");
    auto text = utf8(words);
    std::istringstream input(std::move(text));
    installPresentation(readTextPresentation(input, "Pasted slides"), true);
}

std::wstring readClipboardText(HWND owner) {
    if (!OpenClipboard(owner)) throw std::runtime_error("The clipboard is busy. Try pasting again.");
    struct ClipboardCloser { ~ClipboardCloser() { CloseClipboard(); } } clipboardCloser;

    const auto data = GetClipboardData(CF_UNICODETEXT);
    if (!data) throw std::runtime_error("Copy some text before pasting slides.");
    const auto* words = static_cast<const wchar_t*>(GlobalLock(data));
    if (!words) throw std::runtime_error("The clipboard text could not be read.");
    struct ClipboardUnlocker {
        HGLOBAL data;
        ~ClipboardUnlocker() { GlobalUnlock(data); }
    } clipboardUnlocker{data};

    const auto* end = words + GlobalSize(data) / sizeof(wchar_t);
    const auto* terminator = std::find(words, end, L'\0');
    if (terminator == end) throw std::runtime_error("The clipboard text could not be read.");
    return std::wstring(words, terminator);
}

void pasteSlides() {
    try {
        loadPastedSlides(readClipboardText(ownerWindow()));
    } catch (const std::exception& error) {
        SetWindowTextW(show.status, wide(error.what()).c_str());
    }
}

void openPresentation() {
    std::wstring path(32768, L'\0');
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = ownerWindow();
    dialog.lpstrFilter = L"Presentation files (*.json; *.txt)\0*.json;*.txt\0"
                         L"Churchfront presentations (*.json)\0*.json\0"
                         L"Plain-text slides (*.txt)\0*.txt\0";
    dialog.lpstrFile = path.data();
    dialog.nMaxFile = static_cast<DWORD>(path.size());
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&dialog)) return;

    try {
        loadPresentation(std::filesystem::path(path.c_str()));
    } catch (const std::exception& error) {
        MessageBoxW(ownerWindow(), wide(error.what()).c_str(), L"Could not open presentation", MB_OK | MB_ICONWARNING);
    }
}

std::string makeGuid() {
    GUID guid{};
    wchar_t text[39]{};
    if (FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(guid, text, 39)) {
        throw std::runtime_error("Could not create a presentation ID.");
    }
    return std::string(text + 1, text + 37);
}

int insertSlideAfter(int index, Slide slide) {
    auto& slides = show.presentation.slides;
    slides.reserve(slides.size() + 1);
    if (!show.savedTextPresentation.is_null()) {
        insertTextExportSlide(show.savedTextPresentation, index, slide, makeGuid);
    }
    const int inserted = index + 1;
    slides.insert(slides.begin() + inserted, std::move(slide));
    if (show.liveSlide >= inserted) ++show.liveSlide;
    refreshSlideList();
    return inserted;
}

int duplicateSlide(int index) {
    const auto& slides = show.presentation.slides;
    if (!show.canSave || show.editing || !cs_valid_slide(slides.size(), index)) return -1;
    return insertSlideAfter(index, slides[index]);
}

int addBlankSlide(int after) {
    if (show.editing) return -1;
    const auto& slides = show.presentation.slides;
    if (slides.empty()) {
        installPresentation({"Untitled", {}}, true);
        return insertSlideAfter(-1, {"Slides", {}, {}});
    }
    if (!show.canSave) return -1;
    if (!cs_valid_slide(slides.size(), after)) after = static_cast<int>(slides.size()) - 1;
    return insertSlideAfter(after, {slides[after].section, {}, {}});
}

bool canRemoveSlide(int index) {
    return show.canSave && !show.editing &&
        cs_plan_slide_removal(show.presentation.slides.size(), index, show.liveSlide, false, false).allowed;
}

bool removeSlide(int index) {
    if (!canRemoveSlide(index)) return false;
    if (!show.savedTextPresentation.is_null()) removeTextExportSlide(show.savedTextPresentation, index);
    auto& slides = show.presentation.slides;
    slides.erase(slides.begin() + index);
    const auto plan = cs_plan_slide_removal(slides.size() + 1, index, show.liveSlide, false, false);
    show.liveSlide = static_cast<int>(plan.live_index);
    refreshSlideList();
    return true;
}

bool canMoveSlide(int from, int to) {
    const auto& slides = show.presentation.slides;
    return show.canSave && !show.editing && (to == from - 1 || to == from + 1) &&
        cs_valid_slide(slides.size(), from) && cs_valid_slide(slides.size(), to) &&
        slides[from].section == slides[to].section &&
        (show.savedTextPresentation.is_null() || canSwapTextExportSlides(show.savedTextPresentation, from, to));
}

bool moveSlide(int from, int to) {
    if (!canMoveSlide(from, to)) return false;
    if (!show.savedTextPresentation.is_null()) swapTextExportSlides(show.savedTextPresentation, from, to);
    auto& slides = show.presentation.slides;
    std::swap(slides[from], slides[to]);
    show.liveSlide = static_cast<int>(cs_index_after_slide_move(show.liveSlide, from, to));
    refreshSlideList();
    return true;
}

void toggleSlideEditor(bool editing) {
    show.editing = editing;
    if (!editing) show.editingSlide = -1;
    ShowWindow(show.preview, editing ? SW_HIDE : SW_SHOW);
    ShowWindow(show.editor, editing ? SW_SHOW : SW_HIDE);
    ShowWindow(show.cancelEdit, editing ? SW_SHOW : SW_HIDE);
    SetWindowTextW(show.edit, editing ? L"Apply text" : L"Edit slide…");
    if (editing) SetFocus(show.editor);
    else SetFocus(show.edit);
    updatePlayback();
}

void editSlide(int index) {
    if (!show.canSave) return;
    if (!show.editing) {
        if (index < 0 || index >= static_cast<int>(show.presentation.slides.size())) return;
        show.editingSlide = index;
        auto text = wide(show.presentation.slides[index].text);
        for (size_t i = 0; (i = text.find(L'\n', i)) != std::wstring::npos; i += 2) {
            text.insert(i, 1, L'\r');
        }
        SetWindowTextW(show.editor, text.c_str());
        toggleSlideEditor(true);
        return;
    }
    const int length = GetWindowTextLengthW(show.editor);
    std::wstring draft(static_cast<size_t>(length) + 1, L'\0');
    draft.resize(GetWindowTextW(show.editor, draft.data(), length + 1));
    auto text = utf8(draft);
    for (size_t pos = 0; (pos = text.find('\r', pos)) != std::string::npos;) {
        const size_t count = pos + 1 < text.size() && text[pos + 1] == '\n' ? 2 : 1;
        text.replace(pos, count, 1, '\n');
        ++pos;
    }
    show.presentation.slides[show.editingSlide].text = std::move(text);
    toggleSlideEditor(false);
    SetWindowTextW(show.status, L"Slide text applied.");
}

void saveTextPresentation(const std::filesystem::path& destination) {
    if (!show.canSave) return;
    if (identifier(destination.extension().u8string()) != ".json") {
        throw std::runtime_error("Use the .json extension for a Churchfront presentation.");
    }
    if (show.savedTextPresentation.is_null()) {
        show.savedTextPresentation = writeTextPresentation(show.presentation, makeGuid);
    }
    size_t index = 0;
    for (auto& group : show.savedTextPresentation.at("groups")) {
        for (auto& slide : group.at("slides")) {
            slide.at("elements").front()["text"] = show.presentation.slides[index++].text;
        }
    }
    show.savedTextPresentation["name"] = destination.stem().u8string();
    const auto contents = show.savedTextPresentation.dump(2);
    const auto temporary = destination.parent_path() / (L".churchfront-" + wide(makeGuid()) + L".tmp");
    try {
        std::ofstream file(temporary, std::ios::binary);
        file << contents << '\n';
        file.close();
        if (!file || !MoveFileExW(temporary.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            throw std::runtime_error("Could not save the presentation to the selected location.");
        }
    } catch (...) {
        DeleteFileW(temporary.c_str());
        throw;
    }
}

void savePresentation() {
    if (!show.canSave) return;
    std::wstring path(32768, L'\0');
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = ownerWindow();
    dialog.lpstrFilter = L"Churchfront presentations (*.json)\0*.json\0";
    dialog.lpstrFile = path.data();
    dialog.nMaxFile = static_cast<DWORD>(path.size());
    dialog.lpstrDefExt = L"json";
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&dialog)) return;
    try {
        saveTextPresentation(std::filesystem::path(path.c_str()));
        SetWindowTextW(show.status, L"Presentation saved.");
    } catch (const std::exception& error) {
        SetWindowTextW(show.status, wide(error.what()).c_str());
    }
}

BOOL CALLBACK collectDisplay(HMONITOR monitor, HDC, LPRECT, LPARAM data) {
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info)) return TRUE;
    const auto& rect = info.rcMonitor;
    auto label = std::wstring(info.szDevice) + L"  " + std::to_wstring(rect.right - rect.left) +
                 L" × " + std::to_wstring(rect.bottom - rect.top);
    if (info.dwFlags & MONITORINFOF_PRIMARY) label += L" (primary)";
    reinterpret_cast<std::vector<Display>*>(data)->push_back({monitor, rect, std::move(label)});
    return TRUE;
}

void refreshDisplays() {
    const auto selected = SendMessageW(show.displays, CB_GETCURSEL, 0, 0);
    const HMONITOR previousMonitor = selected >= 0 ? show.monitors[selected].handle : nullptr;
    show.monitors.clear();
    EnumDisplayMonitors(nullptr, nullptr, collectDisplay, reinterpret_cast<LPARAM>(&show.monitors));
    SendMessageW(show.displays, CB_RESETCONTENT, 0, 0);
    for (const auto& display : show.monitors) {
        SendMessageW(show.displays, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(display.label.c_str()));
    }
    const auto found = std::find_if(show.monitors.begin(), show.monitors.end(), [&](const Display& display) {
        return display.handle == previousMonitor;
    });
    if (found != show.monitors.end()) {
        SendMessageW(show.displays, CB_SETCURSEL, found - show.monitors.begin(), 0);
    } else if (!previousMonitor && !show.monitors.empty()) {
        const auto operatorMonitor = MonitorFromWindow(ownerWindow(), MONITOR_DEFAULTTONEAREST);
        const auto external = std::find_if(show.monitors.begin(), show.monitors.end(), [&](const Display& display) {
            return display.handle != operatorMonitor;
        });
        SendMessageW(show.displays, CB_SETCURSEL, external == show.monitors.end() ? 0 : external - show.monitors.begin(), 0);
    }
}

void toggleOutput() {
    if (show.outputWindow) {
        DestroyWindow(show.outputWindow);
        return;
    }
    const auto selected = SendMessageW(show.displays, CB_GETCURSEL, 0, 0);
    if (selected < 0) {
        SetWindowTextW(show.status, L"Choose a display for output.");
        return;
    }
    const auto& display = show.monitors[selected];
    const RECT rect = display.bounds;
    show.outputWindow = CreateWindowExW(WS_EX_TOPMOST, outputClass, L"Churchfront Screens Output", WS_POPUP,
        rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top,
        nullptr, nullptr, show.instance, nullptr);
    if (!show.outputWindow) {
        SetWindowTextW(show.status, L"Could not open the output window.");
        return;
    }
    const bool sameDisplay = display.handle == MonitorFromWindow(ownerWindow(), MONITOR_DEFAULTTONEAREST);
    ShowWindow(show.outputWindow, sameDisplay ? SW_SHOW : SW_SHOWNOACTIVATE);
    SetWindowTextW(show.outputToggle, L"Stop output");
    EnableWindow(show.displays, FALSE);
}

// Initial positioned rendering pass. Keep the legacy text path for editable
// lyric exports, whose flattened text can change independently of imported objects.
HBITMAP decodeSlideImage(const std::filesystem::path& path) {
    using Microsoft::WRL::ComPtr;
    const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(initialized) && initialized != RPC_E_CHANGED_MODE) return nullptr;
    struct Apartment { HRESULT hr; ~Apartment() { if (SUCCEEDED(hr)) CoUninitialize(); } } apartment{initialized};
    ComPtr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(factory.GetAddressOf())))) return nullptr;
    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(factory->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,decoder.GetAddressOf()))) return nullptr;
    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0,frame.GetAddressOf()))) return nullptr;
    UINT w=0,h=0;
    if (FAILED(frame->GetSize(&w,&h)) || !w || !h || w>8192 || h>8192 ||
        static_cast<unsigned long long>(w)*h>16777216ULL) return nullptr;
    ComPtr<IWICFormatConverter> converter;
    if (FAILED(factory->CreateFormatConverter(converter.GetAddressOf())) ||
        FAILED(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom))) return nullptr;
    BITMAPINFO info{};
    info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=static_cast<LONG>(w);
    info.bmiHeader.biHeight=-static_cast<LONG>(h);
    info.bmiHeader.biPlanes=1;
    info.bmiHeader.biBitCount=32;
    info.bmiHeader.biCompression=BI_RGB;
    void* pixels=nullptr;
    HBITMAP bitmap=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
    if (!bitmap || !pixels) { if(bitmap) DeleteObject(bitmap); return nullptr; }
    if (FAILED(converter->CopyPixels(nullptr,w*4,w*h*4,static_cast<BYTE*>(pixels)))) {
        DeleteObject(bitmap); return nullptr;
    }
    return bitmap;
}

// UI-thread cache: bounded decoded memory, invalidated by file metadata.
struct CachedSlideBitmap {
    HBITMAP bitmap = nullptr;
    std::filesystem::file_time_type modified;
    uintmax_t bytes = 0;
    size_t decodedBytes = 0;
    unsigned long long used = 0;
    ~CachedSlideBitmap() { if (bitmap) DeleteObject(bitmap); }
};

HBITMAP cachedSlideImage(const std::filesystem::path& path) {
    static std::map<std::filesystem::path,std::unique_ptr<CachedSlideBitmap>> cache;
    static unsigned long long clock = 0;
    constexpr size_t budget = 128ULL*1024*1024;
    const auto modified = std::filesystem::last_write_time(path);
    const auto bytes = std::filesystem::file_size(path);
    auto found = cache.find(path);
    if (found != cache.end()) {
        if (found->second->modified == modified && found->second->bytes == bytes) {
            found->second->used = ++clock;
            return found->second->bitmap;
        }
        cache.erase(found);
    }
    auto entry = std::make_unique<CachedSlideBitmap>();
    entry->bitmap = decodeSlideImage(path);
    if (!entry->bitmap) return nullptr;
    BITMAP info{};
    if (!GetObjectW(entry->bitmap,sizeof(info),&info) || info.bmWidth <= 0 || info.bmHeight <= 0) return nullptr;
    entry->decodedBytes = static_cast<size_t>(info.bmWidth)*info.bmHeight*4;
    entry->modified = modified;
    entry->bytes = bytes;
    entry->used = ++clock;
    size_t total = entry->decodedBytes;
    for (const auto& item : cache) total += item.second->decodedBytes;
    while (!cache.empty() && (total > budget || cache.size() >= 64)) {
        auto oldest = std::min_element(cache.begin(),cache.end(),[](const auto& a,const auto& b) {
            return a.second->used < b.second->used;
        });
        total -= oldest->second->decodedBytes;
        cache.erase(oldest);
    }
    auto bitmap = entry->bitmap;
    cache.emplace(path,std::move(entry));
    return bitmap;
}

// Direct2D/DirectWrite backend: styled text and basic shapes.
// Unsupported content or device failures fall back to the existing renderer.
bool paintDirectText(HDC dc, const RECT& bounds, int index, const Presentation& presentation = show.presentation, const std::filesystem::path& assets = show.assetDirectory, bool editable = show.canSave) {
    using Microsoft::WRL::ComPtr;
    if (editable || !cs_valid_slide(presentation.slides.size(), index)) return false;
    const auto& elements=presentation.slides[index].elements;
    if (elements.empty()) return false;
    for (const auto& e:elements) {
        if (e.box.w<=0 || e.box.h<=0) return false;
        if (e.kind==ElementKind::Text) {
            if (!e.style || e.fill || e.stroke || e.style->tracking!=0) return false;
        } else if (e.kind==ElementKind::Shape) {
            if (e.shape!="rectangle" && e.shape!="ellipse" && e.shape!="line") return false;
        } else if (e.kind==ElementKind::Image) {
            if (e.imagePath.empty() || assets.empty()) return false;
        } else return false;
    }
    const float scale=static_cast<float>(std::min(bounds.right/1920.0,bounds.bottom/1080.0));
    if (scale<=0) return false;
    // Projection painting is serialized on the UI thread.
    static ComPtr<ID2D1Factory> factory;
    static ComPtr<IDWriteFactory> writer;
    static ComPtr<ID2D1DCRenderTarget> target;
    if (!factory && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory.GetAddressOf()))) return false;
    if (!writer && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(writer.GetAddressOf())))) return false;
    auto props=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),96,96);
    if (!target && FAILED(factory->CreateDCRenderTarget(&props,target.GetAddressOf()))) return false;
    if (FAILED(target->BindDC(dc,&bounds))) { target.Reset(); return false; }
    target->SetTransform(D2D1::Matrix3x2F::Identity());
    const float ox=(bounds.right-1920*scale)/2, oy=(bounds.bottom-1080*scale)/2;
    target->BeginDraw();
    target->Clear(D2D1::ColorF(D2D1::ColorF::Black));
    bool ok=true;
    for (const auto& e:elements) {
        if (e.kind==ElementKind::Image) {
            try {
                const auto relative=std::filesystem::u8path(e.imagePath);
                if (relative.has_root_path()) continue;
                const auto root=std::filesystem::canonical(assets);
                const auto file=std::filesystem::canonical(root/relative);
                const auto inside=file.lexically_relative(root);
                if (inside.empty() || inside.has_root_path() || *inside.begin()==L".." ||
                    !std::filesystem::is_regular_file(file) || std::filesystem::file_size(file)>64*1024*1024) continue;
                auto bitmap=cachedSlideImage(file);
                BITMAP info{};
                if (!bitmap || !GetObjectW(bitmap,sizeof(info),&info) || !info.bmBits ||
                    info.bmWidth<=0 || info.bmHeight<=0 || info.bmBitsPixel!=32) continue;
                ComPtr<ID2D1Bitmap> image;
                auto properties=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
                    D2D1_ALPHA_MODE_PREMULTIPLIED),96,96);
                if (FAILED(target->CreateBitmap(D2D1::SizeU(info.bmWidth,info.bmHeight),info.bmBits,
                    info.bmWidthBytes,&properties,image.GetAddressOf()))) {ok=false;break;}
                const float x=ox+static_cast<float>(e.box.x)*scale,y=oy+static_cast<float>(e.box.y)*scale;
                const float w=static_cast<float>(e.box.w)*scale,h=static_cast<float>(e.box.h)*scale;
                const float fit=std::min(w/info.bmWidth,h/info.bmHeight);
                const float iw=info.bmWidth*fit,ih=info.bmHeight*fit;
                target->SetTransform(D2D1::Matrix3x2F::Rotation(static_cast<float>(e.rotation),D2D1::Point2F(x+w/2,y+h/2)));
                target->DrawBitmap(image.Get(),D2D1::RectF(x+(w-iw)/2,y+(h-ih)/2,x+(w+iw)/2,y+(h+ih)/2),
                    static_cast<float>(e.opacity),D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            } catch (const std::exception&) { /* Missing local asset. */ }
            continue;
        }
        if (e.kind==ElementKind::Shape) {
            const float x=ox+static_cast<float>(e.box.x)*scale,y=oy+static_cast<float>(e.box.y)*scale;
            const float w=static_cast<float>(e.box.w)*scale,h=static_cast<float>(e.box.h)*scale;
            const auto rect=D2D1::RectF(x,y,x+w,y+h);
            target->SetTransform(D2D1::Matrix3x2F::Rotation(static_cast<float>(e.rotation),D2D1::Point2F(x+w/2,y+h/2)));
            auto makeBrush=[&](const ElementColor& c, ID2D1SolidColorBrush** out) {
                return target->CreateSolidColorBrush(D2D1::ColorF(static_cast<float>(c.r),static_cast<float>(c.g),
                    static_cast<float>(c.b),static_cast<float>(c.a*e.opacity)),out);
            };
            ComPtr<ID2D1SolidColorBrush> fill,stroke;
            if ((e.fill && FAILED(makeBrush(*e.fill,fill.GetAddressOf()))) ||
                (e.stroke && FAILED(makeBrush(*e.stroke,stroke.GetAddressOf())))) {ok=false;break;}
            const float sw=static_cast<float>(e.strokeWidth)*scale;
            const float radius=std::min(static_cast<float>(e.cornerRadius)*scale,std::min(w,h)/2);
            if (e.shape=="ellipse") {
                auto ellipse=D2D1::Ellipse(D2D1::Point2F(x+w/2,y+h/2),w/2,h/2);
                if (fill) target->FillEllipse(ellipse,fill.Get());
                if (stroke && sw>0) target->DrawEllipse(ellipse,stroke.Get(),sw);
            } else if (e.shape=="line") {
                if (stroke && sw>0) target->DrawLine(D2D1::Point2F(x,y),D2D1::Point2F(x+w,y+h),stroke.Get(),sw);
            } else {
                auto rounded=D2D1::RoundedRect(rect,radius,radius);
                if (fill) target->FillRoundedRectangle(rounded,fill.Get());
                if (stroke && sw>0) target->DrawRoundedRectangle(rounded,stroke.Get(),sw);
            }
            continue;
        }
        const auto& st=*e.style;
        auto words=wide(e.text), font=wide(st.font);
        if (st.uppercase && !words.empty()) CharUpperBuffW(words.data(),static_cast<DWORD>(words.size()));
        const float w=static_cast<float>(e.box.w)*scale,h=static_cast<float>(e.box.h)*scale;
        const float x=ox+static_cast<float>(e.box.x)*scale,y=oy+static_cast<float>(e.box.y)*scale;
        ComPtr<IDWriteTextLayout> layout;
        for (float size=static_cast<float>(std::clamp(st.size*scale,1.0,4096.0));;) {
            ComPtr<IDWriteTextFormat> format;
            if (FAILED(writer->CreateTextFormat(font.c_str(),nullptr,static_cast<DWRITE_FONT_WEIGHT>(st.weight),
                st.italic?DWRITE_FONT_STYLE_ITALIC:DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,
                size,L"en-us",format.GetAddressOf()))) {ok=false;break;}
            format->SetTextAlignment(st.hAlign=="leading"?DWRITE_TEXT_ALIGNMENT_LEADING:
                st.hAlign=="trailing"?DWRITE_TEXT_ALIGNMENT_TRAILING:DWRITE_TEXT_ALIGNMENT_CENTER);
            format->SetParagraphAlignment(st.vAlign=="top"?DWRITE_PARAGRAPH_ALIGNMENT_NEAR:
                st.vAlign=="bottom"?DWRITE_PARAGRAPH_ALIGNMENT_FAR:DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            layout.Reset();
            if (FAILED(writer->CreateTextLayout(words.c_str(),static_cast<UINT32>(words.size()),
                format.Get(),w,h,layout.GetAddressOf()))) {ok=false;break;}
            DWRITE_TEXT_METRICS metrics{};
            if (FAILED(layout->GetMetrics(&metrics))) {ok=false;break;}
            if (!st.shrinkToFit || size<=1 || (metrics.height<=h && metrics.width<=w)) break;
            size=std::max(1.0f,size-4);
        }
        if (!ok) break;
        ComPtr<ID2D1SolidColorBrush> brush;
        if (FAILED(target->CreateSolidColorBrush(D2D1::ColorF(static_cast<float>(st.color.r),
            static_cast<float>(st.color.g),static_cast<float>(st.color.b),
            static_cast<float>(st.color.a*e.opacity)),brush.GetAddressOf()))) {ok=false;break;}
        target->SetTransform(D2D1::Matrix3x2F::Rotation(static_cast<float>(e.rotation),D2D1::Point2F(x+w/2,y+h/2)));
        target->DrawTextLayout(D2D1::Point2F(x,y),layout.Get(),brush.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    const HRESULT result=target->EndDraw();
    if (FAILED(result)) target.Reset();
    return ok && SUCCEEDED(result);
}

bool paintPositionedSlide(HDC dc, const RECT& bounds, int index, const Presentation& presentation = show.presentation, const std::filesystem::path& assets = show.assetDirectory, bool editable = show.canSave) {
    if (editable || !cs_valid_slide(presentation.slides.size(), index)) return false;
    const auto& slide = presentation.slides[index];
    if (slide.elements.empty()) return false;
    // Until media, alpha and transforms are supported, retain the legacy path
    // for slides that require them instead of silently dropping their text.
    for (const auto& e : slide.elements) {
        if (e.rotation != 0 || e.box.w <= 0 || e.box.h <= 0) return false;
        if (e.kind != ElementKind::Image && e.opacity != 1) return false;
        if (e.kind == ElementKind::Text) {
            if (!e.style || e.fill || e.stroke || e.style->color.a != 1) return false;
        } else if (e.kind == ElementKind::Shape) {
            if ((e.fill && e.fill->a != 1) || (e.stroke && e.stroke->a != 1)) return false;
            if (e.shape != "rectangle" && e.shape != "ellipse" && e.shape != "triangle" && e.shape != "line") return false;
        } else if (e.kind == ElementKind::Image) {
            if (e.imagePath.empty() || assets.empty()) return false;
        } else return false;
    }
    const double scale = std::min(bounds.right / 1920.0, bounds.bottom / 1080.0);
    if (scale <= 0) return false;
    const double ox = (bounds.right - 1920 * scale) / 2;
    const double oy = (bounds.bottom - 1080 * scale) / 2;
    auto pixel = [](double v) { return static_cast<LONG>(std::clamp(v,-1000000.0,1000000.0)); };
    SetBkMode(dc, TRANSPARENT);
    for (const auto& e : slide.elements) {
        RECT area{pixel(ox + e.box.x * scale), pixel(oy + e.box.y * scale),
                  pixel(ox + (e.box.x + e.box.w) * scale), pixel(oy + (e.box.y + e.box.h) * scale)};
        if (e.kind == ElementKind::Image) {
            // Only local relative image assets in the presentation directory.
            // Missing or unsupported images leave their box empty.
            try {
                const auto relative = std::filesystem::u8path(e.imagePath);
                if (relative.has_root_path()) continue;
                const auto root = std::filesystem::canonical(assets);
                const auto file = std::filesystem::canonical(root / relative);
                auto inside = file.lexically_relative(root);
                if (inside.empty() || inside.has_root_path() || *inside.begin() == L"..") continue;
                if (!std::filesystem::is_regular_file(file) || std::filesystem::file_size(file) > 64*1024*1024) continue;
                auto bitmap = cachedSlideImage(file);
                if (!bitmap) continue;
                BITMAP info{};
                if (GetObjectW(bitmap,sizeof(info),&info) && info.bmWidth > 0 && info.bmHeight > 0 &&
                    area.right > area.left && area.bottom > area.top) {
                    HDC memory = CreateCompatibleDC(dc);
                    if (memory) {
                        auto old = SelectObject(memory,bitmap);
                        const double fit = std::min((area.right-area.left)/double(info.bmWidth),(area.bottom-area.top)/double(info.bmHeight));
                        const int w = std::max(1,int(info.bmWidth*fit)), h = std::max(1,int(info.bmHeight*fit));
                        SetStretchBltMode(dc,HALFTONE);
                        SetBrushOrgEx(dc,0,0,nullptr);
                        AlphaBlend(dc,area.left+(area.right-area.left-w)/2,area.top+(area.bottom-area.top-h)/2,
                            w,h,memory,0,0,info.bmWidth,info.bmHeight,BLENDFUNCTION{AC_SRC_OVER,0,static_cast<BYTE>(std::clamp(e.opacity,0.0,1.0)*255+0.5),AC_SRC_ALPHA});
                        SelectObject(memory,old);
                        DeleteDC(memory);
                    }
                }
            } catch (const std::exception&) { /* Missing or inaccessible local asset. */ }
            continue;
        }
        if (e.kind == ElementKind::Shape) {
            auto rgb = [](const ElementColor& c) {
                return RGB(static_cast<int>(c.r*255),static_cast<int>(c.g*255),static_cast<int>(c.b*255));
            };
            HBRUSH brush = e.fill ? CreateSolidBrush(rgb(*e.fill)) : nullptr;
            HPEN pen = e.stroke && e.strokeWidth > 0 ?
                CreatePen(PS_SOLID,static_cast<int>(std::clamp(e.strokeWidth*scale,1.0,4096.0)),rgb(*e.stroke)) : nullptr;
            auto oldBrush = SelectObject(dc,brush ? static_cast<HGDIOBJ>(brush) : GetStockObject(NULL_BRUSH));
            auto oldPen = SelectObject(dc,pen ? static_cast<HGDIOBJ>(pen) : GetStockObject(NULL_PEN));
            if (e.shape == "ellipse") Ellipse(dc,area.left,area.top,area.right,area.bottom);
            else if (e.shape == "triangle") {
                POINT points[] = {{(area.left+area.right)/2,area.top},{area.right,area.bottom},{area.left,area.bottom}};
                Polygon(dc,points,3);
            } else if (e.shape == "line") {
                MoveToEx(dc,area.left,area.top,nullptr);
                LineTo(dc,area.right,area.bottom);
            } else if (e.cornerRadius > 0) {
                const auto diameter = pixel(e.cornerRadius*scale*2);
                RoundRect(dc,area.left,area.top,area.right,area.bottom,diameter,diameter);
            } else Rectangle(dc,area.left,area.top,area.right,area.bottom);
            SelectObject(dc,oldPen);
            SelectObject(dc,oldBrush);
            if (pen) DeleteObject(pen);
            if (brush) DeleteObject(brush);
            continue;
        }
        const auto& style = *e.style;
        auto words = wide(e.text);
        if (style.uppercase && !words.empty()) CharUpperBuffW(words.data(), static_cast<DWORD>(words.size()));
        const auto fontName = wide(style.font);
        UINT flags = DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL;
        flags |= style.hAlign == "leading" ? DT_LEFT : style.hAlign == "trailing" ? DT_RIGHT : DT_CENTER;
        SetTextColor(dc, RGB(static_cast<int>(style.color.r * 255),static_cast<int>(style.color.g * 255),
                             static_cast<int>(style.color.b * 255)));
        const int initialSize = static_cast<int>(std::clamp(style.size * scale,1.0,4096.0));
        for (int size = initialSize; ; size = std::max(1,size-4)) {
            HFONT font = CreateFontW(-size,0,0,0,style.weight,style.italic,FALSE,FALSE,
                DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,
                DEFAULT_PITCH | FF_DONTCARE,fontName.c_str());
            if (!font) break;
            auto old = SelectObject(dc,font);
            RECT measured = area;
            DrawTextW(dc,words.c_str(),-1,&measured,flags | DT_CALCRECT);
            const LONG height = measured.bottom - measured.top;
            const bool fits = height <= area.bottom - area.top && measured.right - measured.left <= area.right - area.left;
            const bool draw = fits || !style.shrinkToFit || size == 1;
            if (draw) {
                RECT target = area;
                const LONG spare = std::max(0L,area.bottom-area.top-height);
                if (style.vAlign == "middle") target.top += spare/2;
                else if (style.vAlign == "bottom") target.top += spare;
                DrawTextW(dc,words.c_str(),-1,&target,flags);
            }
            SelectObject(dc,old);
            DeleteObject(font);
            if (draw) break;
        }
    }
    return true;
}

void paintOutput(HWND window) {
    PAINTSTRUCT paint{};
    HDC dc = BeginPaint(window, &paint);
    RECT bounds{};
    GetClientRect(window, &bounds);
    FillRect(dc, &bounds, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    const auto& live = show.detachedLive ? *show.detachedLive : show.presentation;
    const auto& assets = show.detachedLive ? show.detachedAssets : show.assetDirectory;
    const int index = show.detachedLive ? show.detachedIndex : show.liveSlide;
    const bool editable = show.detachedLive ? show.detachedEditable : show.canSave;
    if (!show.blackedOut && paintDirectText(dc, bounds, index, live, assets, editable)) { EndPaint(window, &paint); return; }
    FillRect(dc, &bounds, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    if (!show.blackedOut && paintPositionedSlide(dc, bounds, index, live, assets, editable)) { EndPaint(window, &paint); return; }
    const auto words = liveText();
    if (!words.empty()) {
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        const int margin = bounds.right / 16;
        RECT textArea{margin, 0, bounds.right - margin, bounds.bottom};
        constexpr UINT format = DT_CENTER | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL;
        for (int size = std::max(12, static_cast<int>(bounds.bottom / 13)); ; size = std::max(12, size - 4)) {
            HFONT font = CreateFontW(-size, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
            auto previousFont = SelectObject(dc, font);
            RECT measured = textArea;
            DrawTextW(dc, words.c_str(), -1, &measured, format | DT_CALCRECT);
            const bool fits = measured.bottom <= bounds.bottom * 9 / 10 &&
                measured.right - measured.left <= textArea.right - textArea.left;
            if (fits || size == 12) {
                textArea.top = std::max(0L, (bounds.bottom - measured.bottom) / 2);
                DrawTextW(dc, words.c_str(), -1, &textArea, format);
            }
            SelectObject(dc, previousFont);
            DeleteObject(font);
            if (fits || size == 12) break;
        }
    }
    EndPaint(window, &paint);
}

LRESULT CALLBACK outputProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_PAINT:
        paintOutput(window);
        return 0;
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) { DestroyWindow(window); return 0; }
        if (wParam == VK_LEFT || wParam == VK_RIGHT) {
            cue(show.liveSlide + (wParam == VK_RIGHT ? 1 : -1));
            return 0;
        }
        if (wParam == 'B' && !show.presentation.slides.empty() && !(lParam & (1L << 30))) {
            show.blackedOut = !show.blackedOut;
            updatePlayback();
            return 0;
        }
        break;
    case WM_DESTROY:
        show.outputWindow = nullptr;
        SetWindowTextW(show.outputToggle, L"Start output");
        EnableWindow(show.displays, TRUE);
        refreshWinUI();
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

HWND control(HWND parent, const wchar_t* type, const wchar_t* title, DWORD style, Control id = {}) {
    auto child = CreateWindowExW(0, type, title, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0,
        parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), show.instance, nullptr);
    SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
    return child;
}

void layout(HWND window, int width, int height) {
    const int column = std::max(170, width / 4);
    const int right = column + 32;
    MoveWindow(GetDlgItem(window, openButton), 16, 16, column, 30, TRUE);
    MoveWindow(GetDlgItem(window, pasteButton), 16, 54, column, 30, TRUE);
    MoveWindow(GetDlgItem(window, saveButton), 16, 92, column, 30, TRUE);
    MoveWindow(show.slides, 16, 134, column, height - 150, TRUE);
    MoveWindow(show.displays, right, 16, width - right - 146, 240, TRUE);
    MoveWindow(show.outputToggle, width - 130, 16, 114, 30, TRUE);
    MoveWindow(show.status, right, 56, width - right - 226, 32, TRUE);
    MoveWindow(show.edit, width - 218, 56, 116, 28, TRUE);
    MoveWindow(show.cancelEdit, width - 94, 56, 78, 28, TRUE);
    MoveWindow(show.preview, right, 92, width - right - 16, height - 152, TRUE);
    MoveWindow(show.editor, right, 92, width - right - 16, height - 152, TRUE);
    MoveWindow(show.previous, right, height - 46, 85, 30, TRUE);
    MoveWindow(show.next, right + 94, height - 46, 85, 30, TRUE);
    MoveWindow(show.blackout, right + 188, height - 46, 122, 30, TRUE);
}

LRESULT CALLBACK operatorProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_CREATE:
        show.operatorWindow = window;
        control(window, L"BUTTON", L"Open presentation…", WS_TABSTOP, openButton);
        control(window, L"BUTTON", L"Paste slides", WS_TABSTOP, pasteButton);
        EnableWindow(control(window, L"BUTTON", L"Save presentation…", WS_TABSTOP, saveButton), FALSE);
        show.slides = control(window, L"LISTBOX", L"", WS_BORDER | WS_VSCROLL | WS_TABSTOP | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, slideList);
        show.displays = control(window, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, displayPicker);
        show.outputToggle = control(window, L"BUTTON", L"Start output", WS_TABSTOP, outputButton);
        show.status = control(window, L"STATIC", L"Open a presentation to begin.", SS_LEFT);
        show.preview = control(window, L"STATIC", L"", WS_BORDER | SS_CENTER | SS_NOPREFIX);
        show.editor = control(window, L"EDIT", L"", WS_BORDER | WS_VSCROLL | WS_TABSTOP | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN);
        ShowWindow(show.editor, SW_HIDE);
        SendMessageW(show.editor, EM_SETLIMITTEXT, 0x7ffffffe, 0);
        show.edit = control(window, L"BUTTON", L"Edit slide…", WS_TABSTOP, editButton);
        show.cancelEdit = control(window, L"BUTTON", L"Cancel", WS_TABSTOP, cancelEditButton);
        ShowWindow(show.cancelEdit, SW_HIDE);
        show.previous = control(window, L"BUTTON", L"Previous", WS_TABSTOP, previousButton);
        show.next = control(window, L"BUTTON", L"Next", WS_TABSTOP, nextButton);
        show.blackout = control(window, L"BUTTON", L"Blackout", WS_TABSTOP, blackoutButton);
        refreshDisplays();
        updatePlayback();
        return 0;
    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED) layout(window, LOWORD(lParam), HIWORD(lParam));
        return 0;
    case WM_GETMINMAXINFO: {
        auto& minimum = reinterpret_cast<MINMAXINFO*>(lParam)->ptMinTrackSize;
        minimum = {620, 390};
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case openButton: openPresentation(); break;
        case pasteButton: pasteSlides(); break;
        case saveButton: savePresentation(); break;
        case editButton:
            try { editSlide(show.liveSlide); }
            catch (const std::exception& error) { SetWindowTextW(show.status, wide(error.what()).c_str()); }
            break;
        case cancelEditButton:
            if (show.editing) toggleSlideEditor(false);
            break;
        case slideList:
            if (HIWORD(wParam) == LBN_SELCHANGE) cue(static_cast<int>(SendMessageW(show.slides, LB_GETCURSEL, 0, 0)));
            break;
        case outputButton: toggleOutput(); break;
        case previousButton: cue(show.liveSlide - 1); break;
        case nextButton: cue(show.liveSlide + 1); break;
        case blackoutButton:
            show.blackedOut = !show.blackedOut;
            updatePlayback();
            break;
        }
        return 0;
    case WM_DISPLAYCHANGE:
        if (show.outputWindow) DestroyWindow(show.outputWindow);
        refreshDisplays();
        refreshWinUI();
        return 0;
    case WM_DESTROY:
        if (show.outputWindow) DestroyWindow(show.outputWindow);
#ifndef CUESCREENS_WINUI
        PostQuitMessage(0);
#endif
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

bool registerClass(const wchar_t* name, WNDPROC procedure, HBRUSH background) {
    WNDCLASSW window{};
    window.lpfnWndProc = procedure;
    window.hInstance = show.instance;
    window.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window.hbrBackground = background;
    window.lpszClassName = name;
    return RegisterClassW(&window) != 0;
}
HWND createOperator(HINSTANCE instance) {
    show.instance = instance;
    SetProcessDPIAware();
    if (!registerClass(operatorClass, operatorProcedure, reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1)) ||
        !registerClass(outputClass, outputProcedure, nullptr)) return nullptr;
    return CreateWindowExW(0, operatorClass, L"Churchfront Screens", WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 900, 600, nullptr, nullptr, instance, nullptr);
}
}

#ifdef CUESCREENS_WINDOW_SMOKE_TEST
void captureOperator(HWND window, const std::filesystem::path& destination) {
    RECT rect{};
    GetWindowRect(window, &rect);
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    BITMAPINFO bitmap{};
    bitmap.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmap.bmiHeader.biWidth = width;
    bitmap.bmiHeader.biHeight = -height;
    bitmap.bmiHeader.biPlanes = 1;
    bitmap.bmiHeader.biBitCount = 32;
    HDC screen = GetDC(window);
    HDC canvas = CreateCompatibleDC(screen);
    void* pixels = nullptr;
    HBITMAP image = CreateDIBSection(screen, &bitmap, DIB_RGB_COLORS, &pixels, nullptr, 0);
    ReleaseDC(window, screen);
    HGDIOBJ previous = canvas && image ? SelectObject(canvas, image) : nullptr;
    const bool captured = previous && PrintWindow(window, canvas, 0);
    BITMAPFILEHEADER fileHeader{};
    fileHeader.bfType = 0x4d42;
    fileHeader.bfOffBits = sizeof(fileHeader) + sizeof(bitmap.bmiHeader);
    const auto pixelBytes = static_cast<DWORD>(width * height * 4);
    fileHeader.bfSize = fileHeader.bfOffBits + pixelBytes;
    std::ofstream file;
    if (captured) {
        file.open(destination, std::ios::binary);
        file.write(reinterpret_cast<const char*>(&fileHeader), sizeof(fileHeader));
        file.write(reinterpret_cast<const char*>(&bitmap.bmiHeader), sizeof(bitmap.bmiHeader));
        file.write(static_cast<const char*>(pixels), pixelBytes);
        file.close();
    }
    if (previous) SelectObject(canvas, previous);
    if (image) DeleteObject(image);
    if (canvas) DeleteDC(canvas);
    if (!captured || !file) throw std::runtime_error("Could not capture the Windows operator window.");
}

int main() {
    const auto window = createOperator(GetModuleHandleW(nullptr));
    if (!window) {
        std::cerr << "Could not create the operator window.\n";
        return 1;
    }
    const auto require = [](bool condition, const char* message) {
        if (!condition) throw std::runtime_error(message);
    };
    const auto click = [](Control id) {
        const auto button = GetDlgItem(show.operatorWindow, id);
        SendMessageW(show.operatorWindow, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), reinterpret_cast<LPARAM>(button));
    };
    try {
        loadPresentation(L"smoke-presentation.json");
        require(!show.canSave, "A general Churchfront JSON presentation should open for playback.");
        require(SendMessageW(show.slides, LB_GETCOUNT, 0, 0) == 2 && liveText().empty(),
            "Opening a presentation should populate the list and leave the output blank.");
        click(nextButton);
        require(liveText() == L"First slide", "Next should cue the first slide.");
        const auto selected = SendMessageW(show.displays, CB_GETCURSEL, 0, 0);
        require(selected >= 0, "The operator window should detect a display.");
        const RECT expected = show.monitors[selected].bounds;
        click(outputButton);
        RECT actual{};
        require(show.outputWindow && IsWindowVisible(show.outputWindow) &&
            GetWindowRect(show.outputWindow, &actual) && EqualRect(&expected, &actual),
            "Output should open a visible window that covers the selected display.");
        SendMessageW(show.outputWindow, WM_KEYDOWN, VK_RIGHT, 0);
        require(liveText() == L"Second slide", "The fullscreen window should handle the Right key.");
        SendMessageW(show.outputWindow, WM_KEYDOWN, 'B', 0);
        require(liveText().empty(), "Blackout should clear the output.");
        SendMessageW(show.outputWindow, WM_KEYDOWN, 'B', 0);
        require(liveText() == L"Second slide", "Restoring output should keep the current slide.");
        require(UpdateWindow(show.outputWindow), "The output window should process its pending paint.");
        SendMessageW(show.outputWindow, WM_KEYDOWN, VK_ESCAPE, 0);
        require(!show.outputWindow && IsWindowEnabled(show.displays), "Escape should close output and release display selection.");
        loadPresentation(L"smoke-slides.txt");
        require(SendMessageW(show.slides, LB_GETCOUNT, 0, 0) == 2 && liveText().empty(),
            "Opening a text file should replace the previous presentation and clear its live slide.");
        click(nextButton);
        require(liveText() == L"First line\nSecond line", "Lines in the same stanza should appear on one slide.");
        click(editButton);
        SetWindowTextW(show.editor, L"Unapplied");
        require(liveText() == L"First line\nSecond line", "Editing should preserve the live text until Apply.");
        click(cancelEditButton);
        require(!show.editing && liveText() == L"First line\nSecond line", "Cancel should discard the draft.");
        click(editButton);
        SetWindowTextW(show.editor, L"Revised\r\nText");
        click(editButton);
        require(!show.editing && liveText() == L"Revised\nText", "Apply should update the slide and normalize line endings.");
        loadPastedSlides(L"[Verse]\r\nCaf\u00e9 \U0001f3b5\r\n\r\n[Chorus]\r\nEncore");
        require(SendMessageW(show.slides, LB_GETCOUNT, 0, 0) == 2 && liveText().empty(),
            "Pasting should load slides without taking one live.");
        require(IsWindowEnabled(GetDlgItem(window, saveButton)), "Pasted slides should be eligible to save.");
        const auto saved = std::filesystem::temp_directory_path() / (L"cuescreens-" + wide(makeGuid()) + L".json");
        struct SavedFile {
            std::filesystem::path path;
            ~SavedFile() { DeleteFileW(path.c_str()); }
        } savedFile{saved};
        saveTextPresentation(saved);
        const auto originalID = show.savedTextPresentation.at("id");
        cue(1);
        click(editButton);
        SetWindowTextW(show.editor, L"Encore again");
        wchar_t screenshotPath[32768]{};
        const auto screenshotLength = GetEnvironmentVariableW(L"CUESCREENS_WINDOWS_UI_CAPTURE", screenshotPath, 32768);
        if (screenshotLength > 0) {
            require(screenshotLength < 32768, "The screenshot path is too long.");
            ShowWindow(window, SW_SHOWNORMAL);
            UpdateWindow(window);
            captureOperator(window, screenshotPath);
        }
        click(editButton);
        saveTextPresentation(saved);
        require(show.savedTextPresentation.at("id") == originalID, "Saving edited text should preserve the presentation ID.");
        wchar_t samplePath[32768]{};
        const auto sampleLength = GetEnvironmentVariableW(L"CUESCREENS_WINDOWS_EXPORT_SAMPLE", samplePath, 32768);
        if (sampleLength > 0) {
            require(sampleLength < 32768, "The export sample path is too long.");
            std::filesystem::copy_file(saved, samplePath, std::filesystem::copy_options::overwrite_existing);
        }
        loadPresentation(saved);
        require(show.presentation.name == saved.stem().u8string(), "The export filename should become the presentation title.");
        require(IsWindowEnabled(GetDlgItem(window, saveButton)), "Reopening a Windows text export should allow edits.");
        require(show.savedTextPresentation.at("id") == originalID, "Reopening should retain the saved document IDs.");
        click(nextButton);
        require(liveText() == L"Caf\u00e9 \U0001f3b5", "Pasted slides should preserve Unicode text.");
        click(nextButton);
        require(liveText() == L"Encore again", "The edited slide should survive saving and reopening.");
        click(editButton);
        SetWindowTextW(show.editor, L"Reopened edit");
        click(editButton);
        saveTextPresentation(saved);
        loadPresentation(saved);
        require(show.savedTextPresentation.at("id") == originalID &&
                show.presentation.slides[1].text == "Reopened edit",
            "Editing and saving a reopened presentation should preserve its identity.");
        cue(1);
        require(duplicateSlide(0) == 1 && show.liveSlide == 2 && liveText() == L"Reopened edit",
            "Duplicating a slide before the live slide should keep the same text live.");
        saveTextPresentation(saved);
        loadPresentation(saved);
        const auto& savedSlides = show.savedTextPresentation.at("groups").front().at("slides");
        require(show.presentation.slides.size() == 3 &&
                show.presentation.slides[0].text == show.presentation.slides[1].text &&
                savedSlides[0].at("id") != savedSlides[1].at("id"),
            "The duplicated slide should reopen with its own saved ID.");
        const auto movedID = savedSlides[0].at("id");
        cue(0);
        require(moveSlide(0, 1) && show.liveSlide == 1 && liveText() == L"Caf\u00e9 \U0001f3b5" && !moveSlide(1, 2),
            "Reordering within a section should preserve live output, and crossing sections should be unavailable.");
        saveTextPresentation(saved);
        loadPresentation(saved);
        const auto& reordered = show.savedTextPresentation.at("groups").front().at("slides");
        require(reordered[1].at("id") == movedID, "A moved slide should keep its ID when saved.");
        const auto remainingID = reordered[0].at("id");
        cue(1);
        require(!removeSlide(1) && removeSlide(0) && show.liveSlide == 0 && liveText() == L"Caf\u00e9 \U0001f3b5",
            "Removing an earlier slide should preserve the live slide and its text.");
        saveTextPresentation(saved);
        loadPresentation(saved);
        require(show.presentation.slides.size() == 2 &&
                show.savedTextPresentation.at("groups").front().at("slides").front().at("id") != remainingID,
            "Removing and resaving a slide should retain the other slides.");
        cue(1);
        require(addBlankSlide(0) == 1 && show.liveSlide == 2 && show.presentation.slides[1].text.empty() &&
                liveText() == L"Reopened edit",
            "Adding a blank slide before the live slide should keep the same text live.");
        saveTextPresentation(saved);
        loadPresentation(saved);
        require(show.presentation.slides.size() == 3 && show.presentation.slides[1].text.empty(),
            "A blank slide added to an existing presentation should survive reopening.");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        DestroyWindow(window);
        return 1;
    }
    DestroyWindow(window);
    return 0;
}
#elif defined(CUESCREENS_WINUI)
#include "WinUI/operator.hpp"
#else
int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int command) {
    const auto window = createOperator(instance);
    if (!window) return 1;
    ShowWindow(window, command);

    MSG event{};
    BOOL result;
    while ((result = GetMessageW(&event, nullptr, 0, 0)) > 0) {
        const bool operatorKey = event.message == WM_KEYDOWN &&
            (event.hwnd == window || IsChild(window, event.hwnd));
        if (operatorKey && show.editing && event.wParam == VK_ESCAPE) {
            toggleSlideEditor(false);
            continue;
        }
        if (operatorKey && !show.editing && event.wParam == 'V' && (GetKeyState(VK_CONTROL) & 0x8000)) {
            if (!(event.lParam & (1L << 30))) pasteSlides();
            continue;
        }
        if (operatorKey && !show.editing && event.hwnd != show.displays &&
            (event.wParam == VK_LEFT || event.wParam == VK_RIGHT)) {
            cue(show.liveSlide + (event.wParam == VK_RIGHT ? 1 : -1));
            continue;
        }
        if (!IsDialogMessageW(window, &event)) {
            TranslateMessage(&event);
            DispatchMessageW(&event);
        }
    }
    return result < 0 ? 1 : static_cast<int>(event.wParam);
}
#endif
