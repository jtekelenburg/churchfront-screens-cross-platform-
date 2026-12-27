#pragma once

#include <cstdio>
#include <cstring>
#include <memory>
#include "service_playlist.hpp"

namespace {
namespace xaml = winrt::Microsoft::UI::Xaml;
namespace controls = xaml::Controls;

bool runningSmokeTest() {
    return GetEnvironmentVariableW(L"CUESCREENS_WINUI_SMOKE", nullptr, 0) != 0;
}

void smokeStage(const char* message) {
    if (runningSmokeTest()) {
        std::fprintf(stderr, "%s\n", message);
        std::fflush(stderr);
    }
}

void reportWinUIError(winrt::hresult_error const& error) {
    if (runningSmokeTest()) {
        std::fprintf(stderr, "WinUI HRESULT 0x%08x: %s\n", static_cast<unsigned>(error.code().value),
            winrt::to_string(error.message()).c_str());
        std::fflush(stderr);
        ExitProcess(1);
    }
    MessageBoxW(nullptr, error.message().c_str(), L"Churchfront Screens", MB_OK | MB_ICONERROR);
}

std::wstring controlText(HWND window) {
    const int length = GetWindowTextLengthW(window);
    std::wstring text(static_cast<size_t>(length) + 1, L'\0');
    text.resize(GetWindowTextW(window, text.data(), length + 1));
    return text;
}

xaml::Media::Imaging::WriteableBitmap renderSlidePreview(int index, int width = 640, int height = 360, const Presentation& presentation = show.presentation, const std::filesystem::path& assets = show.assetDirectory, bool editable = show.canSave) {
    if (editable || !cs_valid_slide(presentation.slides.size(), index) ||
        presentation.slides[index].elements.empty()) return nullptr;

    const RECT bounds{0, 0, width, height};
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* pixels = nullptr;
    const auto bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    const auto dc = CreateCompatibleDC(nullptr);
    xaml::Media::Imaging::WriteableBitmap preview{nullptr};
    if (bitmap && dc) {
        const auto previous = SelectObject(dc, bitmap);
        FillRect(dc, &bounds, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        bool rendered = paintDirectText(dc, bounds, index, presentation, assets, editable);
        if (!rendered) {
            FillRect(dc, &bounds, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
            rendered = paintPositionedSlide(dc, bounds, index, presentation, assets, editable);
        }
        if (rendered) {
            GdiFlush();
            try {
                preview = xaml::Media::Imaging::WriteableBitmap(width, height);
                auto buffer = preview.PixelBuffer();
                uint8_t* destination = nullptr;
                winrt::check_hresult(buffer.as<::Windows::Storage::Streams::IBufferByteAccess>()->Buffer(&destination));
                std::memcpy(destination, pixels, width * height * 4);
                for (size_t alpha = 3; alpha < width * height * 4; alpha += 4) destination[alpha] = 255;
                preview.Invalidate();
            } catch (const winrt::hresult_error&) {
                preview = nullptr;
            }
        }
        SelectObject(dc, previous);
    }
    if (dc) DeleteDC(dc);
    if (bitmap) DeleteObject(bitmap);
    return preview;
}

class OperatorView {
public:
    explicit OperatorView(HINSTANCE instance) {
        smokeStage("Created WinUI window.");
        window.Title(L"Churchfront Screens");
        HWND nativeWindow{};
        winrt::check_hresult(window.as<::IWindowNative>()->get_WindowHandle(&nativeWindow));
        show.dialogOwner = nativeWindow;
        backend = createOperator(instance);
        if (!backend) winrt::throw_last_error();
        smokeStage("Created projection backend.");

        auto root = buildLayout();
        smokeStage("Created operator controls.");

        open.Click([this](auto&&, auto&&) { openPresentation(); refresh(); });
        paste.Click([this](auto&&, auto&&) { pasteSlides(); refresh(); });
        save.Click([this](auto&&, auto&&) { savePresentation(); refresh(); });
        output.Click([this](auto&&, auto&&) { toggleOutput(); refresh(); });
        previous.Click([this](auto&&, auto&&) { takeSlide(show.liveSlide - 1); });
        next.Click([this](auto&&, auto&&) { takeSlide(show.liveSlide + 1); });
        goLive.Click([this](auto&&, auto&&) { takeSlide(pendingSlide); });
        blackout.Click([](auto&&, auto&&) {
            show.blackedOut = !show.blackedOut;
            updatePlayback();
        });
        edit.Click([this](auto&&, auto&&) { editSelected(); });
        add.Click([this](auto&&, auto&&) { addSelected(); });
        duplicate.Click([this](auto&&, auto&&) { duplicateSelected(); });
        remove.Click([this](auto&&, auto&&) { confirmRemoval(previewIndex()); });
        moveUp.Click([this](auto&&, auto&&) { moveSelected(-1); });
        moveDown.Click([this](auto&&, auto&&) { moveSelected(1); });
        cancel.Click([](auto&&, auto&&) { toggleSlideEditor(false); });
        slides.SelectionChanged([this](auto&&, auto&&) {
            if (!refreshing) {
                pendingSlide = slides.SelectedIndex();
                refresh();
            }
        });
        displays.SelectionChanged([this](auto&&, auto&&) {
            if (!refreshing) SendMessageW(show.displays, CB_SETCURSEL, displays.SelectedIndex(), 0);
        });
        root.KeyDown([this](auto&&, xaml::Input::KeyRoutedEventArgs const& key) {
            using winrt::Windows::System::VirtualKey;
            if (show.editing) {
                if (key.Key() == VirtualKey::Escape) {
                    toggleSlideEditor(false);
                    key.Handled(true);
                }
                return;
            }
            if (GetKeyState(VK_CONTROL) & 0x8000) {
                if (key.Key() == VirtualKey::Enter) {
                    takeSlide(pendingSlide); key.Handled(true); return;
                }
                if (key.Key() == VirtualKey::B) {
                    if (blackout.IsEnabled()) {show.blackedOut=!show.blackedOut;updatePlayback();}
                    key.Handled(true); return;
                }
                if (key.Key() == VirtualKey::Right || key.Key() == VirtualKey::Left) {
                    takeSlide(show.liveSlide+(key.Key()==VirtualKey::Right?1:-1));
                    key.Handled(true); return;
                }
            }
            if (key.Key() == VirtualKey::V && (GetKeyState(VK_CONTROL) & 0x8000)) {
                pasteSlides();
                refresh();
                key.Handled(true);
            }
        });
        window.Closed([this](auto&&, auto&&) {
            if (show.outputWindow) DestroyWindow(show.outputWindow);
            show.dialogOwner = nullptr;
            DestroyWindow(backend);
            xaml::Application::Current().Exit();
        });
        window.Content(root);
        refresh();
        window.Activate();
        smokeStage("Activated the WinUI operator.");
    }

    void smokeTest() {
        addSelected();
        if (slides.Items().Size() != 1 || previewIndex() != 0 || !show.editing || show.liveSlide != -1) {
            throw winrt::hresult_error(E_FAIL, L"Adding the first slide should open the editor without going live.");
        }
        draft.Text(L"Created in WinUI");
        editSelected();
        if (preview.Text() != L"Created in WinUI" || show.liveSlide != -1 || !goLive.IsEnabled()) {
            throw winrt::hresult_error(E_FAIL, L"New slide text should stay in preview until Go live.");
        }
        installPresentation(readPresentation(nlohmann::json::parse(R"({
            "name":"Layout test","groups":[{"slides":[{"elements":[
                {"kind":"shape","shape":"rectangle","box":{"x":50,"y":60,"w":500,"h":240},
                 "fill":{"r":0.2,"g":0.8,"b":0.7,"a":1}}
            ]}]}]
        })")), false);
        slides.SelectedIndex(0);
        if (!previewImage.Source() || show.liveSlide != -1) {
            throw winrt::hresult_error(E_FAIL, L"Previewing a positioned slide should render it without sending it live.");
        }
        loadPastedSlides(L"[Welcome]\r\nWelcome to Churchfront\r\nWe’re glad you’re here.\r\n\r\n[Announcement]\r\nService begins shortly.");
        cue(0);
        if (preview.Text() != L"Welcome to Churchfront\nWe’re glad you’re here." ||
            slides.Items().Size() != 2 || slideCount.Text() != L"2 slides" || !edit.IsEnabled() ||
            outputStatus.Text() != L"Output stopped" || emptyHint.Visibility() != xaml::Visibility::Collapsed) {
            throw winrt::hresult_error(E_FAIL, L"The WinUI operator did not render the loaded presentation.");
        }
        slides.SelectedIndex(1);
        if (preview.Text() != L"Service begins shortly." || show.liveSlide != 0 || !goLive.IsEnabled()) {
            throw winrt::hresult_error(E_FAIL, L"Selecting a preview unexpectedly changed live output.");
        }
        editSelected();
        draft.Text(L"Service begins shortly.\r\nPlease take your seats.");
        editSelected();
        if (show.liveSlide != 0) {
            throw winrt::hresult_error(E_FAIL, L"Editing a preview unexpectedly changed live output.");
        }
        if (preview.Text() != L"Service begins shortly.\nPlease take your seats.") {
            throw winrt::hresult_error(E_FAIL, L"The editor did not preserve the preview text and its line break.");
        }
        takeSlide(pendingSlide);
        if (show.liveSlide != 1 || goLive.IsEnabled() ||
            liveText() != L"Service begins shortly.\nPlease take your seats.") {
            throw winrt::hresult_error(E_FAIL, L"Go live did not cue the previewed slide.");
        }
        slides.SelectedIndex(0);
        duplicateSelected();
        if (slides.Items().Size() != 3 || show.liveSlide != 2 || previewIndex() != 1 ||
            liveText() != L"Service begins shortly.\nPlease take your seats." || !goLive.IsEnabled()) {
            throw winrt::hresult_error(E_FAIL, L"Duplicating a preview should select its copy and preserve live output.");
        }
        if (canRemoveSlide(show.liveSlide) || !remove.IsEnabled()) {
            throw winrt::hresult_error(E_FAIL, L"Only a non-live slide should be eligible for removal.");
        }
        if (!moveUp.IsEnabled() || moveDown.IsEnabled()) {
            throw winrt::hresult_error(E_FAIL, L"A duplicate should move within its section only.");
        }
        moveSelected(-1);
        if (previewIndex() != 0 || show.liveSlide != 2 || !moveDown.IsEnabled()) {
            throw winrt::hresult_error(E_FAIL, L"Moving a preview should preserve the live slide and select the new position.");
        }
        removeSelected(0);
        if (slides.Items().Size() != 2 || show.liveSlide != 1 ||
            liveText() != L"Service begins shortly.\nPlease take your seats.") {
            throw winrt::hresult_error(E_FAIL, L"Removing an earlier slide should leave the current slide live.");
        }
        slides.SelectedIndex(0);
        smokeStage("Verified preview, duplication, and safe slide removal.");
        wchar_t capturePath[32768]{};
        const auto length = GetEnvironmentVariableW(L"CUESCREENS_WINUI_CAPTURE", capturePath, 32768);
        if (length == 0) ExitProcess(0);
        if (length >= 32768) throw winrt::hresult_error(E_FAIL, L"The screenshot path is too long.");

        RECT work{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        const int width = std::min(960, static_cast<int>(work.right - work.left));
        const int height = std::min(620, static_cast<int>(work.bottom - work.top));
        if (!SetWindowPos(show.dialogOwner, HWND_TOPMOST, work.left + (work.right - work.left - width) / 2,
                          work.top + (work.bottom - work.top - height) / 2, width, height, SWP_SHOWWINDOW)) {
            winrt::throw_last_error();
        }
        std::ofstream signal{std::filesystem::path(capturePath)};
        signal << reinterpret_cast<uintptr_t>(show.dialogOwner) << '\n';
        signal.close();
        if (!signal) throw winrt::hresult_error(E_FAIL, L"Could not signal that the WinUI window is ready.");
    }

    void queueSmokeTest() {
        if (!window.DispatcherQueue().TryEnqueue([this] {
            try { smokeTest(); }
            catch (winrt::hresult_error const& error) { reportWinUIError(error); }
        })) throw winrt::hresult_error(E_FAIL, L"Could not enqueue the WinUI smoke test.");
    }

    void refresh() {
        refreshing = true;
        if (presentationRevision != show.presentationRevision) {
            presentationRevision = show.presentationRevision;
            pendingSlide = -1;
        }
        if (pendingSlide == show.liveSlide) pendingSlide = -1;
        const auto index = previewIndex();
        syncSlideCards(index);
        syncItems(displays, show.displays, CB_GETCOUNT, CB_GETLBTEXTLEN, CB_GETLBTEXT,
            static_cast<int>(SendMessageW(show.displays, CB_GETCURSEL, 0, 0)));

        const auto words = pendingSlide >= 0 ? wide(show.presentation.slides[pendingSlide].text) : liveText();
        preview.Text(winrt::hstring(words));
        const auto bitmap = pendingSlide >= 0 || !show.blackedOut
            ? renderSlidePreview(index) : xaml::Media::Imaging::WriteableBitmap{nullptr};
        previewImage.Source(bitmap);
        previewImage.Visibility(bitmap ? xaml::Visibility::Visible : xaml::Visibility::Collapsed);
        preview.Visibility(bitmap ? xaml::Visibility::Collapsed : xaml::Visibility::Visible);
        const auto count = show.presentation.slides.size();
        const auto slideCountText = std::to_wstring(count) + (count == 1 ? L" slide" : L" slides");
        slideCount.Text(winrt::hstring(slideCountText));
        emptyHint.Visibility(count == 0 ? xaml::Visibility::Visible : xaml::Visibility::Collapsed);
        std::wstring caption;
        if (pendingSlide >= 0) {
            caption = L"Preview: slide " + std::to_wstring(pendingSlide + 1);
            if (show.blackedOut) caption += L"   |   Output blacked out";
            else if (show.liveSlide >= 0) {
                caption += show.outputWindow ? L"   ·   Live slide " : L"   ·   Cued slide ";
                caption += std::to_wstring(show.liveSlide + 1);
            }
        } else if (show.blackedOut) {
            caption = L"Output blacked out";
        } else if (show.liveSlide >= 0) {
            caption = (show.outputWindow ? L"Live slide " : L"Cued slide ") + std::to_wstring(show.liveSlide + 1);
        } else {
            caption = L"Preview";
        }
        previewCaption.Text(winrt::hstring(caption));
        status.Text(winrt::hstring(controlText(show.status)));
        open.IsEnabled(!show.editing);
        paste.IsEnabled(!show.editing);
        save.IsEnabled(IsWindowEnabled(GetDlgItem(backend, saveButton)));
        previous.IsEnabled(IsWindowEnabled(show.previous));
        next.IsEnabled(IsWindowEnabled(show.next));
        blackout.IsEnabled(IsWindowEnabled(show.blackout));
        blackout.Content(winrt::box_value(show.blackedOut ? L"Restore output" : L"Blackout"));
        output.Content(winrt::box_value(show.outputWindow ? L"Stop output" : L"Start output"));
        outputStatus.Text(show.outputWindow ? L"Output active" : L"Output stopped");
        outputStatus.Foreground(show.outputWindow ? brush(62, 226, 173) : brush(145, 161, 185));
        displays.IsEnabled(!show.outputWindow);
        slides.IsEnabled(!show.editing);
        sections.IsEnabled(!show.editing);
        goLive.IsEnabled(!show.editing && pendingSlide >= 0);
        edit.IsEnabled(show.canSave && index >= 0);
        add.IsEnabled(!show.editing && (show.canSave || show.presentation.slides.empty()));
        duplicate.IsEnabled(!show.editing && show.canSave && index >= 0);
        remove.IsEnabled(canRemoveSlide(index));
        moveUp.IsEnabled(canMoveSlide(index, index - 1));
        moveDown.IsEnabled(canMoveSlide(index, index + 1));
        edit.Content(winrt::box_value(show.editing ? L"Apply text" : L"Edit slide…"));
        cancel.Visibility(show.editing ? xaml::Visibility::Visible : xaml::Visibility::Collapsed);
        draft.Visibility(show.editing ? xaml::Visibility::Visible : xaml::Visibility::Collapsed);
        monitorGrid.Visibility(show.editing ? xaml::Visibility::Collapsed : xaml::Visibility::Visible);
        const int liveIndex = show.detachedLive ? show.detachedIndex : show.liveSlide;
        auto liveBitmap=show.blackedOut ? xaml::Media::Imaging::WriteableBitmap{nullptr} :
            show.detachedLive ? renderSlidePreview(liveIndex,640,360,*show.detachedLive,show.detachedAssets,show.detachedEditable) : renderSlidePreview(liveIndex);
        liveImage.Source(liveBitmap);
        liveImage.Visibility(liveBitmap ? xaml::Visibility::Visible : xaml::Visibility::Collapsed);
        liveWords.Text(winrt::hstring(show.blackedOut ? std::wstring{} : liveText()));
        liveWords.Visibility(liveBitmap ? xaml::Visibility::Collapsed : xaml::Visibility::Visible);
        liveCaption.Text(winrt::hstring(show.blackedOut ? L"Live — blackout" : liveIndex<0 ? L"Live — no slide" : L"Live — slide "+std::to_wstring(liveIndex+1)));
        refreshing = false;
    }

private:
    void syncSlideCards(int selection) {
        auto items=slides.Items();
        if (thumbnailRevision != show.presentationRevision || items.Size()!=show.presentation.slides.size()) {
            items.Clear();
            sections.Items().Clear();
            sectionStarts.clear();
            std::string lastSection;
            for (size_t i=0;i<show.presentation.slides.size();++i) {
                const auto& slide=show.presentation.slides[i];
                if(i==0 || slide.section!=lastSection){
                    sectionStarts.push_back(static_cast<int>(i));
                    sections.Items().Append(winrt::box_value(winrt::hstring(wide(slide.section.empty()?"Untitled section":slide.section))));
                    lastSection=slide.section;
                }
                controls::StackPanel card;
                card.Width(thumbnailWidth);
                card.Spacing(4);
                controls::Border frame;
                frame.Height(thumbnailWidth*9/16);
                frame.Background(brush(0,0,0));
                auto bitmap=renderSlidePreview(static_cast<int>(i),240,135);
                if (bitmap) {
                    controls::Image image;
                    image.Source(bitmap);
                    image.Stretch(xaml::Media::Stretch::Uniform);
                    frame.Child(image);
                } else {
                    controls::TextBlock words;
                    words.Text(winrt::hstring(wide(slide.text)));
                    words.FontSize(12);
                    words.Foreground(brush(255,255,255));
                    words.TextWrapping(xaml::TextWrapping::Wrap);
                    words.TextAlignment(xaml::TextAlignment::Center);
                    words.VerticalAlignment(xaml::VerticalAlignment::Center);
                    words.MaxLines(4);
                    frame.Child(words);
                }
                card.Children().Append(frame);
                controls::TextBlock label;
                label.Text(winrt::hstring(std::to_wstring(i+1)+L". "+wide(slide.label)));
                label.TextTrimming(xaml::TextTrimming::CharacterEllipsis);
                card.Children().Append(label);
                items.Append(card);
            }
            thumbnailRevision=show.presentationRevision;
        }
        for(uint32_t i=0;i<items.Size();++i){
            auto card=items.GetAt(i).as<controls::StackPanel>();
            auto label=card.Children().GetAt(1).as<controls::TextBlock>();
            bool live=static_cast<int>(i)==show.liveSlide;
            label.Text(winrt::hstring((live?L"LIVE — ":L"")+std::to_wstring(i+1)+L". "+wide(show.presentation.slides[i].label)));
            card.Background(live?brush(20,100,65):brush(13,22,36));
        }
        slides.SelectedIndex(selection);
        int section=-1;
        for(size_t i=0;i<sectionStarts.size();++i) if(sectionStarts[i]<=selection) section=static_cast<int>(i);
        sections.SelectedIndex(section);
    }
    std::vector<int> sectionStarts;
    double thumbnailWidth=156;
    size_t thumbnailRevision=static_cast<size_t>(-1);
    int previewIndex() const {
        return pendingSlide >= 0 ? pendingSlide : show.liveSlide;
    }

    void takeSlide(int index) {
        if (index < 0 || index >= static_cast<int>(show.presentation.slides.size()) || show.editing) return;
        pendingSlide = -1;
        cue(index);
    }

    void addSelected() {
        try {
            const int inserted = addBlankSlide(previewIndex());
            if (inserted < 0) return;
            pendingSlide = inserted;
            SetWindowTextW(show.status, L"Blank slide added.");
            updatePlayback();
            editSelected();
        } catch (const std::exception& error) {
            SetWindowTextW(show.status, wide(error.what()).c_str());
            refresh();
        }
    }

    void duplicateSelected() {
        try {
            const int inserted = duplicateSlide(previewIndex());
            if (inserted < 0) return;
            pendingSlide = inserted;
            SetWindowTextW(show.status, L"Duplicated slide ready to edit or send live.");
            updatePlayback();
        } catch (const std::exception& error) {
            SetWindowTextW(show.status, wide(error.what()).c_str());
            refresh();
        }
    }

    void moveSelected(int direction) {
        const int index = previewIndex();
        const int destination = index + direction;
        try {
            if (!moveSlide(index, destination)) return;
            pendingSlide = destination;
            SetWindowTextW(show.status, L"Slide moved.");
            updatePlayback();
        } catch (const std::exception& error) {
            SetWindowTextW(show.status, wide(error.what()).c_str());
            refresh();
        }
    }

    void removeSelected(int index) {
        if (!removeSlide(index)) {
            SetWindowTextW(show.status, L"Select a slide that is off air to remove it.");
            refresh();
            return;
        }
        pendingSlide = std::min(index, static_cast<int>(show.presentation.slides.size()) - 1);
        SetWindowTextW(show.status, L"Slide removed.");
        updatePlayback();
    }

    winrt::fire_and_forget confirmRemoval(int index) {
        if (!canRemoveSlide(index)) co_return;
        const auto revision = show.presentationRevision;
        try {
            controls::ContentDialog dialog;
            dialog.XamlRoot(window.Content().XamlRoot());
            dialog.Title(winrt::box_value(L"Remove slide?"));
            dialog.Content(winrt::box_value(L"The selected slide will be removed from this presentation."));
            dialog.PrimaryButtonText(L"Remove");
            dialog.CloseButtonText(L"Cancel");
            dialog.DefaultButton(controls::ContentDialogButton::Close);
            if (co_await dialog.ShowAsync() == controls::ContentDialogResult::Primary &&
                revision == show.presentationRevision) {
                removeSelected(index);
            }
        } catch (const winrt::hresult_error& error) {
            SetWindowTextW(show.status, error.message().c_str());
            refresh();
        } catch (const std::exception& error) {
            SetWindowTextW(show.status, wide(error.what()).c_str());
            refresh();
        }
    }

    void editSelected() {
        try {
            if (show.editing) SetWindowTextW(show.editor, draft.Text().c_str());
            editSlide(previewIndex());
            if (show.editing) {
                draft.Text(winrt::hstring(controlText(show.editor)));
                draft.Focus(xaml::FocusState::Programmatic);
            }
        } catch (const std::exception& error) {
            SetWindowTextW(show.status, wide(error.what()).c_str());
        }
        refresh();
    }

    static controls::Button button(wchar_t const* label) {
        controls::Button element;
        element.Content(winrt::box_value(label));
        return element;
    }

    static void row(controls::Grid const& grid, xaml::GridUnitType unit) {
        controls::RowDefinition definition;
        definition.Height({1, unit});
        grid.RowDefinitions().Append(definition);
    }

    static void column(controls::Grid const& grid, double width, xaml::GridUnitType unit) {
        controls::ColumnDefinition definition;
        definition.Width({width, unit});
        grid.ColumnDefinitions().Append(definition);
    }

    static void place(controls::Grid const& grid, xaml::FrameworkElement const& element, int r, int c = 0) {
        controls::Grid::SetRow(element, r);
        controls::Grid::SetColumn(element, c);
        grid.Children().Append(element);
    }

    static xaml::Media::SolidColorBrush brush(uint8_t red, uint8_t green, uint8_t blue) {
        return xaml::Media::SolidColorBrush({255, red, green, blue});
    }

    static controls::TextBlock label(wchar_t const* text, double size, bool subdued = false) {
        controls::TextBlock block;
        block.Text(text);
        block.FontSize(size);
        block.Foreground(subdued ? brush(151, 166, 191) : brush(240, 245, 255));
        return block;
    }

    static controls::StackPanel horizontal(double spacing) {
        controls::StackPanel stack;
        stack.Orientation(controls::Orientation::Horizontal);
        stack.Spacing(spacing);
        return stack;
    }

    static controls::Border panel(xaml::UIElement const& content) {
        controls::Border card;
        card.Background(brush(19, 29, 45));
        card.BorderBrush(brush(45, 62, 85));
        card.BorderThickness({1, 1, 1, 1});
        card.CornerRadius({12, 12, 12, 12});
        card.Child(content);
        return card;
    }

    controls::Grid buildLayout() {
        using xaml::GridUnitType;
        controls::Grid root;
        root.Background(brush(12, 19, 31));
        root.RequestedTheme(xaml::ElementTheme::Dark);
        controls::Grid workspace;
        workspace.Margin({22, 18, 22, 12});
        workspace.RowSpacing(14);
        workspace.ColumnSpacing(16);
        row(workspace, GridUnitType::Auto);
        row(workspace, GridUnitType::Star);
        row(workspace, GridUnitType::Auto);
        column(workspace, 248, GridUnitType::Pixel);
        column(workspace, 1, GridUnitType::Star);

        controls::Grid header;
        column(header, 1, GridUnitType::Star);
        column(header, 1, GridUnitType::Auto);
        auto title = label(L"Churchfront Screens", 24);
        title.VerticalAlignment(xaml::VerticalAlignment::Center);
        place(header, title, 0);
        auto files = horizontal(8);
        open = button(L"Open presentation…");
        paste = button(L"Paste slides");
        save = button(L"Save presentation…");
        for (const auto& action : {open, paste, save}) files.Children().Append(action);
        place(header, files, 0, 1);
        controls::Grid::SetColumnSpan(header, 2);
        place(workspace, header, 0);

        controls::Grid sidebar;
        sidebar.Margin({14, 12, 14, 14});
        sidebar.RowSpacing(8);
        row(sidebar, GridUnitType::Auto);
        row(sidebar, GridUnitType::Star);
        row(sidebar, GridUnitType::Auto);
        controls::Grid slideHeader;
        column(slideHeader, 1, GridUnitType::Star);
        column(slideHeader, 1, GridUnitType::Auto);
        place(slideHeader, label(L"Slides", 17), 0);
        slideCount = label(L"", 12, true);
        slideCount.VerticalAlignment(xaml::VerticalAlignment::Center);
        place(slideHeader, slideCount, 0, 1);
        place(sidebar, slideHeader, 0);

        slides = controls::GridView{};
        slides.Background(brush(13, 22, 36));
        controls::Grid slideGrid;
        row(slideGrid, GridUnitType::Auto);
        row(slideGrid, GridUnitType::Star);
        controls::Slider zoom;
        zoom.Minimum(100); zoom.Maximum(260); zoom.Value(thumbnailWidth);
        zoom.Header(winrt::box_value(L"Thumbnail size"));
        zoom.ValueChanged([this](auto&&,auto&& args){
            thumbnailWidth=args.NewValue();
            for(uint32_t i=0;i<slides.Items().Size();++i){
                auto card=slides.Items().GetAt(i).as<controls::StackPanel>();
                card.Width(thumbnailWidth);
                card.Children().GetAt(0).as<controls::Border>().Height(thumbnailWidth*9/16);
            }
        });
        place(slideGrid,zoom,0);
        controls::Grid sectionGrid;
        sectionGrid.ColumnSpacing(6);
        column(sectionGrid,1,GridUnitType::Star);
        column(sectionGrid,2,GridUnitType::Star);
        sections=controls::ListView{};
        sections.Header(winrt::box_value(L"Service sections"));
        sections.SelectionChanged([this](auto&&,auto&&){
            if(refreshing) return;
            int i=sections.SelectedIndex();
            if(i>=0 && static_cast<size_t>(i)<sectionStarts.size()){
                pendingSlide=sectionStarts[i];
                refresh();
                slides.ScrollIntoView(slides.Items().GetAt(sectionStarts[i]));
            }
        });
        controls::StackPanel servicePanel;
        servicePanel.Spacing(4);
        servicePanel.Children().Append(label(L"Service playlist",14));
        serviceItems=controls::ListView{};
        serviceItems.MaxHeight(180);
        serviceItems.CanDragItems(true);
        serviceItems.CanReorderItems(true);
        serviceItems.AllowDrop(true);
        serviceItems.DragItemsStarting([this](auto&&,auto&& args){
            if(show.editing) {args.Cancel(true);return;}
            // Unique tags preserve identity even when presentation titles match.
            for(uint32_t i=0;i<serviceItems.Items().Size();++i){
                auto item=serviceItems.Items().GetAt(i).try_as<controls::ListViewItem>();
                if(item) item.Tag(winrt::box_value(i));
            }
        });
        serviceItems.DragItemsCompleted([this](auto&&,auto&&){
            if(serviceItems.Items().Size()!=playlist.entries.size()) return;
            std::vector<service::Entry> reordered;
            std::vector<bool> seen(playlist.entries.size(),false);
            for(uint32_t i=0;i<serviceItems.Items().Size();++i){
                auto item=serviceItems.Items().GetAt(i).try_as<controls::ListViewItem>();
                if(!item || !item.Tag()) return;
                auto index=winrt::unbox_value<uint32_t>(item.Tag());
                if(index>=seen.size() || seen[index]) return;
                seen[index]=true;
                reordered.push_back(playlist.entries[index]);
            }
            playlist.entries=std::move(reordered);
        });
        servicePanel.Children().Append(serviceItems);
        auto append=button(L"Add presentation…");
        append.Click([this](auto&&,auto&&){
            if(show.editing) return;
            std::wstring path(32768,L'\0');
            OPENFILENAMEW dialog{};
            dialog.lStructSize=sizeof(dialog);
            dialog.hwndOwner=ownerWindow();
            dialog.lpstrFilter=L"Presentations (*.json;*.txt)\0*.json;*.txt\0";
            dialog.lpstrFile=path.data();
            dialog.nMaxFile=static_cast<DWORD>(path.size());
            dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
            if(!GetOpenFileNameW(&dialog)) return;
            auto file=std::filesystem::path(path.c_str());
            playlist.add({file.stem().u8string(),file});
            controls::ListViewItem item;
            item.Content(winrt::box_value(winrt::hstring(file.stem().wstring())));
            serviceItems.Items().Append(item);
        });
        servicePanel.Children().Append(append);
        auto select=button(L"Preview service item");
        select.Click([this](auto&&,auto&&){
            int i=serviceItems.SelectedIndex();
            if(show.editing || i<0 || static_cast<size_t>(i)>=playlist.entries.size()) return;
            try { loadServicePresentation(playlist.entries[i].file); refresh(); }
            catch(const std::exception& e) { MessageBoxW(ownerWindow(),wide(e.what()).c_str(),L"Service item",MB_OK|MB_ICONWARNING); }
        });
        servicePanel.Children().Append(select);
        auto erase=button(L"Remove service item");
        erase.Click([this](auto&&,auto&&){
            int i=serviceItems.SelectedIndex();
            if(show.editing || i<0 || static_cast<size_t>(i)>=playlist.entries.size()) return;
            playlist.remove(static_cast<size_t>(i));
            serviceItems.Items().RemoveAt(static_cast<uint32_t>(i));
        });
        servicePanel.Children().Append(erase);
        auto rebuildService=[this](int selection){
            serviceItems.Items().Clear();
            for(const auto& entry:playlist.entries){
                controls::ListViewItem item;
                item.Content(winrt::box_value(winrt::hstring(wide(entry.title))));
                serviceItems.Items().Append(item);
            }
            serviceItems.SelectedIndex(selection);
        };
        auto reorder=[this,rebuildService](int delta){
            int i=serviceItems.SelectedIndex(), j=i+delta;
            if(show.editing || i<0 || j<0 || static_cast<size_t>(i)>=playlist.entries.size() || static_cast<size_t>(j)>=playlist.entries.size()) return;
            playlist.move(static_cast<size_t>(i),static_cast<size_t>(j));
            rebuildService(j);
        };
        auto earlier=button(L"Service item up");
        earlier.Click([reorder](auto&&,auto&&){reorder(-1);});
        servicePanel.Children().Append(earlier);
        auto later=button(L"Service item down");
        later.Click([reorder](auto&&,auto&&){reorder(1);});
        servicePanel.Children().Append(later);
        auto servicePath=[](bool saving)->std::filesystem::path{
            std::wstring path(32768,L'\0');
            OPENFILENAMEW dialog{};
            dialog.lStructSize=sizeof(dialog);
            dialog.hwndOwner=ownerWindow();
            dialog.lpstrFilter=L"Churchfront service (*.json)\0*.json\0";
            dialog.lpstrFile=path.data();
            dialog.nMaxFile=static_cast<DWORD>(path.size());
            dialog.lpstrDefExt=L"json";
            dialog.Flags=OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|(saving?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
            if(!(saving?GetSaveFileNameW(&dialog):GetOpenFileNameW(&dialog))) return {};
            return std::filesystem::path(path.c_str());
        };
        auto saveService=button(L"Save service…");
        saveService.Click([this,servicePath](auto&&,auto&&){
            try {
                auto path=servicePath(true);
                if(path.empty()) return;
                auto copy=playlist;
                copy.name=path.stem().u8string();
                for(auto& e:copy.entries){
                    auto relative=e.file.lexically_relative(path.parent_path());
                    if(!relative.empty()) e.file=relative;
                }
                auto data=service::encode(copy).dump(2);
                auto temp=path; temp+=L".tmp";
                {std::ofstream out(temp,std::ios::binary|std::ios::trunc);
                 out<<data; out.close(); if(!out) throw std::runtime_error("Cannot write service file");}
                if(!MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
                    throw std::runtime_error("Cannot replace service file");
            } catch(const std::exception& e){MessageBoxW(ownerWindow(),wide(e.what()).c_str(),L"Save service",MB_OK|MB_ICONWARNING);}
        });
        servicePanel.Children().Append(saveService);
        auto openService=button(L"Open service…");
        openService.Click([this,servicePath,rebuildService](auto&&,auto&&){
            if(show.editing) return;
            try {
                auto path=servicePath(false);
                if(path.empty()) return;
                std::ifstream in(path,std::ios::binary);
                if(!in) throw std::runtime_error("Cannot read service file");
                auto loaded=service::decode(nlohmann::json::parse(in));
                for(auto& e:loaded.entries) e.file=(path.parent_path()/e.file).lexically_normal();
                playlist=std::move(loaded);
                rebuildService(-1);
            } catch(const std::exception& e){MessageBoxW(ownerWindow(),wide(e.what()).c_str(),L"Open service",MB_OK|MB_ICONWARNING);}
        });
        servicePanel.Children().Append(openService);
        sections.MaxHeight(180);
        servicePanel.Children().Append(sections);
        controls::ScrollViewer serviceScroll;
        serviceScroll.Content(servicePanel);
        place(sectionGrid,serviceScroll,0);
        place(sectionGrid,slides,0,1);
        place(slideGrid,sectionGrid,1);
        place(sidebar,slideGrid,1);

        controls::Grid slideActions;
        slideActions.RowSpacing(6);
        slideActions.ColumnSpacing(6);
        for (int i = 0; i < 3; ++i) row(slideActions, GridUnitType::Auto);
        column(slideActions, 1, GridUnitType::Star);
        column(slideActions, 1, GridUnitType::Star);
        add = button(L"Add slide");
        duplicate = button(L"Duplicate");
        remove = button(L"Remove slide…");
        moveUp = button(L"Move up");
        moveDown = button(L"Move down");
        for (const auto& action : {add, duplicate, moveUp, moveDown, remove}) {
            action.HorizontalAlignment(xaml::HorizontalAlignment::Stretch);
        }
        place(slideActions, add, 0);
        place(slideActions, duplicate, 0, 1);
        place(slideActions, moveUp, 1);
        place(slideActions, moveDown, 1, 1);
        controls::Grid::SetColumnSpan(remove, 2);
        place(slideActions, remove, 2);
        place(sidebar, slideActions, 2);
        place(workspace, panel(sidebar), 1);

        controls::Grid body;
        body.RowSpacing(12);
        row(body, GridUnitType::Auto);
        row(body, GridUnitType::Star);
        row(body, GridUnitType::Auto);

        controls::Grid outputBar;
        outputBar.Margin({12, 9, 12, 10});
        outputBar.ColumnSpacing(8);
        column(outputBar, 1, GridUnitType::Star);
        column(outputBar, 1, GridUnitType::Auto);
        column(outputBar, 1, GridUnitType::Auto);
        displays = controls::ComboBox{};
        displays.Header(winrt::box_value(L"Output display"));
        displays.HorizontalAlignment(xaml::HorizontalAlignment::Stretch);
        place(outputBar, displays, 0);
        output = button(L"Start output");
        output.VerticalAlignment(xaml::VerticalAlignment::Bottom);
        place(outputBar, output, 0, 1);
        outputStatus = label(L"", 12, true);
        outputStatus.Margin({4, 0, 0, 7});
        outputStatus.VerticalAlignment(xaml::VerticalAlignment::Bottom);
        place(outputBar, outputStatus, 0, 2);
        place(body, panel(outputBar), 0);

        controls::Grid previewLayout;
        previewLayout.Margin({18, 14, 18, 18});
        row(previewLayout, GridUnitType::Auto);
        row(previewLayout, GridUnitType::Star);
        previewCaption = label(L"Preview", 13, true);
        place(previewLayout, previewCaption, 0);
        preview = label(L"", 30);
        preview.TextWrapping(xaml::TextWrapping::Wrap);
        preview.TextAlignment(xaml::TextAlignment::Center);
        preview.VerticalAlignment(xaml::VerticalAlignment::Center);
        controls::ScrollViewer scroll;
        scroll.Content(preview);
        place(previewLayout, scroll, 1);
        previewImage = controls::Image{};
        previewImage.Stretch(xaml::Media::Stretch::Uniform);
        place(previewLayout, previewImage, 1);
        emptyHint = label(L"Open a presentation or add a slide.", 15, true);
        emptyHint.TextAlignment(xaml::TextAlignment::Center);
        emptyHint.TextWrapping(xaml::TextWrapping::Wrap);
        emptyHint.VerticalAlignment(xaml::VerticalAlignment::Center);
        place(previewLayout, emptyHint, 1);
        previewBorder = panel(previewLayout);
        previewBorder.Background(brush(6, 12, 22));
        controls::Grid monitors;
        monitors.RowSpacing(8);
        row(monitors, GridUnitType::Star);
        row(monitors, GridUnitType::Star);
        place(monitors, previewBorder, 0);
        controls::Grid liveLayout;
        liveLayout.Margin({12,8,12,8});
        row(liveLayout, GridUnitType::Auto);
        row(liveLayout, GridUnitType::Star);
        liveCaption=label(L"Live",13,true);
        place(liveLayout,liveCaption,0);
        liveImage=controls::Image{};
        liveImage.Stretch(xaml::Media::Stretch::Uniform);
        place(liveLayout,liveImage,1);
        liveWords=label(L"",22);
        liveWords.TextWrapping(xaml::TextWrapping::Wrap);
        liveWords.TextAlignment(xaml::TextAlignment::Center);
        liveWords.VerticalAlignment(xaml::VerticalAlignment::Center);
        place(liveLayout,liveWords,1);
        auto livePanel=panel(liveLayout);
        livePanel.Background(brush(6,12,22));
        place(monitors,livePanel,1);
        monitorGrid=monitors;
        place(body,monitors,1);

        draft = controls::TextBox{};
        draft.Header(winrt::box_value(L"Slide text"));
        draft.AcceptsReturn(true);
        draft.TextWrapping(xaml::TextWrapping::Wrap);
        place(body, draft, 1);

        controls::Grid transport;
        transport.Margin({10, 9, 10, 9});
        column(transport, 1, GridUnitType::Star);
        column(transport, 1, GridUnitType::Auto);
        auto playback = horizontal(6);
        previous = button(L"Previous");
        next = button(L"Next");
        blackout = button(L"Blackout");
        edit = button(L"Edit slide…");
        cancel = button(L"Cancel");
        for (const auto& action : {previous, next, blackout, edit, cancel}) playback.Children().Append(action);
        place(transport, playback, 0);
        goLive = button(L"Go live");
        goLive.Background(brush(35, 203, 157));
        goLive.Foreground(brush(6, 28, 24));
        goLive.Padding({16, 6, 16, 6});
        place(transport, goLive, 0, 1);
        place(body, panel(transport), 2);
        place(workspace, body, 1, 1);

        status = label(L"", 12, true);
        status.TextWrapping(xaml::TextWrapping::Wrap);
        controls::Grid::SetColumnSpan(status, 2);
        place(workspace, status, 2);
        root.Children().Append(workspace);
        return root;
    }

    template<typename Selector>
    static void syncItems(Selector const& selector, HWND source, UINT countMessage, UINT lengthMessage, UINT textMessage, int selection) {
        auto items = selector.Items();
        const auto count = SendMessageW(source, countMessage, 0, 0);
        bool changed = count < 0 || items.Size() != static_cast<uint32_t>(count);
        std::vector<winrt::hstring> labels;
        for (int index = 0; index < count; ++index) {
            const auto length = SendMessageW(source, lengthMessage, index, 0);
            if (length < 0) break;
            std::wstring label(static_cast<size_t>(length) + 1, L'\0');
            SendMessageW(source, textMessage, index, reinterpret_cast<LPARAM>(label.data()));
            label.resize(length);
            labels.emplace_back(label);
            if (!changed && winrt::unbox_value<winrt::hstring>(items.GetAt(index)) != labels.back()) changed = true;
        }
        if (changed) {
            items.Clear();
            for (const auto& label : labels) items.Append(winrt::box_value(label));
        }
        selector.SelectedIndex(selection);
    }

    xaml::Window window;
    HWND backend{};
    bool refreshing = false;
    size_t presentationRevision = 0;
    int pendingSlide = -1;
    controls::Button open{nullptr}, paste{nullptr}, save{nullptr}, output{nullptr}, previous{nullptr}, next{nullptr};
    controls::Button blackout{nullptr}, edit{nullptr}, cancel{nullptr}, goLive{nullptr}, duplicate{nullptr}, remove{nullptr};
    controls::Button add{nullptr}, moveUp{nullptr}, moveDown{nullptr};
    controls::GridView slides{nullptr};
    controls::ListView sections{nullptr}, serviceItems{nullptr};
    service::Playlist playlist;

    controls::ComboBox displays{nullptr};
    controls::TextBlock preview{nullptr}, previewCaption{nullptr}, status{nullptr};
    controls::TextBlock slideCount{nullptr}, emptyHint{nullptr}, outputStatus{nullptr};
    controls::Border previewBorder{nullptr};
    controls::Image previewImage{nullptr}, liveImage{nullptr};
    controls::TextBlock liveCaption{nullptr}, liveWords{nullptr};
    controls::Grid monitorGrid{nullptr};
    controls::TextBox draft{nullptr};
};

std::unique_ptr<OperatorView> operatorView;

void refreshWinUI() {
    if (operatorView) operatorView->refresh();
}

}

void launchWinUIOperator() {
    try {
        smokeStage("WinUI OnLaunched.");
        if (runningSmokeTest()) {
            xaml::Application::Current().UnhandledException([](auto&&, xaml::UnhandledExceptionEventArgs const& error) {
                const auto message = winrt::to_string(error.Message());
                smokeStage(message.c_str());
                ExitProcess(1);
            });
        }
        operatorView = std::make_unique<OperatorView>(GetModuleHandleW(nullptr));
        if (runningSmokeTest()) operatorView->queueSmokeTest();
    } catch (winrt::hresult_error const& error) {
        reportWinUIError(error);
        ExitProcess(1);
    }
}
