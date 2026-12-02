#pragma once

#include <cstdio>
#include <memory>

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
        loadPastedSlides(L"[Welcome]\r\nWelcome to Churchfront\r\nWe’re glad you’re here.\r\n\r\n[Announcement]\r\nService begins shortly.");
        cue(0);
        if (preview.Text() != L"Welcome to Churchfront\nWe’re glad you’re here." ||
            slides.Items().Size() != 2 || !edit.IsEnabled()) {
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
        syncItems(slides, show.slides, LB_GETCOUNT, LB_GETTEXTLEN, LB_GETTEXT, index);
        syncItems(displays, show.displays, CB_GETCOUNT, CB_GETLBTEXTLEN, CB_GETLBTEXT,
            static_cast<int>(SendMessageW(show.displays, CB_GETCURSEL, 0, 0)));

        const auto words = pendingSlide >= 0 ? wide(show.presentation.slides[pendingSlide].text) : liveText();
        preview.Text(winrt::hstring(words));
        std::wstring caption;
        if (pendingSlide >= 0) {
            caption = L"Preview: slide " + std::to_wstring(pendingSlide + 1);
            if (show.blackedOut) caption += L"   |   Output blacked out";
            else if (show.liveSlide >= 0) caption += L"   |   Live: slide " + std::to_wstring(show.liveSlide + 1);
        } else if (show.blackedOut) {
            caption = L"Output blacked out";
        } else if (show.liveSlide >= 0) {
            caption = L"Live: slide " + std::to_wstring(show.liveSlide + 1);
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
        displays.IsEnabled(!show.outputWindow);
        slides.IsEnabled(!show.editing);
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
        previewBorder.Visibility(show.editing ? xaml::Visibility::Collapsed : xaml::Visibility::Visible);
        refreshing = false;
    }

private:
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

    controls::Grid buildLayout() {
        using xaml::GridUnitType;
        controls::Grid root;
        root.Margin({22, 22, 22, 22});
        root.RowSpacing(14);
        root.ColumnSpacing(22);
        row(root, GridUnitType::Auto);
        row(root, GridUnitType::Star);
        row(root, GridUnitType::Auto);
        column(root, 235, GridUnitType::Pixel);
        column(root, 1, GridUnitType::Star);

        controls::TextBlock title;
        title.Text(L"Churchfront Screens");
        title.FontSize(26);
        controls::Grid::SetColumnSpan(title, 2);
        place(root, title, 0);

        controls::Grid sidebar;
        row(sidebar, GridUnitType::Auto);
        row(sidebar, GridUnitType::Auto);
        row(sidebar, GridUnitType::Star);
        sidebar.RowSpacing(10);
        controls::StackPanel files;
        files.Spacing(6);
        open = button(L"Open presentation…");
        paste = button(L"Paste slides");
        save = button(L"Save presentation…");
        add = button(L"Add slide");
        duplicate = button(L"Duplicate slide");
        remove = button(L"Remove slide…");
        for (const auto& item : {open, paste, save, add, duplicate, remove}) {
            item.HorizontalAlignment(xaml::HorizontalAlignment::Stretch);
            files.Children().Append(item);
        }
        controls::StackPanel reorder;
        reorder.Orientation(controls::Orientation::Horizontal);
        reorder.Spacing(6);
        moveUp = button(L"Move up");
        moveDown = button(L"Move down");
        reorder.Children().Append(moveUp);
        reorder.Children().Append(moveDown);
        files.Children().Append(reorder);
        place(sidebar, files, 0);
        controls::TextBlock slideLabel;
        slideLabel.Text(L"Slides");
        place(sidebar, slideLabel, 1);
        slides = controls::ListView{};
        place(sidebar, slides, 2);
        place(root, sidebar, 1);

        controls::Grid body;
        row(body, GridUnitType::Auto);
        row(body, GridUnitType::Star);
        body.RowSpacing(12);
        controls::StackPanel outputControls;
        outputControls.Orientation(controls::Orientation::Horizontal);
        outputControls.Spacing(10);
        displays = controls::ComboBox{};
        displays.Header(winrt::box_value(L"Output display"));
        displays.MinWidth(230);
        output = button(L"Start output");
        output.VerticalAlignment(xaml::VerticalAlignment::Bottom);
        outputControls.Children().Append(displays);
        outputControls.Children().Append(output);
        goLive = button(L"Go live");
        goLive.VerticalAlignment(xaml::VerticalAlignment::Bottom);
        outputControls.Children().Append(goLive);
        place(body, outputControls, 0);

        preview = controls::TextBlock{};
        preview.Foreground(xaml::Media::SolidColorBrush({255, 255, 255, 255}));
        preview.FontSize(27);
        preview.TextWrapping(xaml::TextWrapping::Wrap);
        preview.TextAlignment(xaml::TextAlignment::Center);
        preview.VerticalAlignment(xaml::VerticalAlignment::Center);
        controls::ScrollViewer scroll;
        scroll.Content(preview);
        controls::Grid previewLayout;
        row(previewLayout, GridUnitType::Auto);
        row(previewLayout, GridUnitType::Star);
        previewCaption = controls::TextBlock{};
        previewCaption.Foreground(xaml::Media::SolidColorBrush({255, 203, 213, 225}));
        place(previewLayout, previewCaption, 0);
        place(previewLayout, scroll, 1);
        previewBorder = controls::Border{};
        previewBorder.Background(xaml::Media::SolidColorBrush({255, 17, 24, 39}));
        previewBorder.Padding({20, 20, 20, 20});
        previewBorder.CornerRadius({8, 8, 8, 8});
        previewBorder.Child(previewLayout);
        place(body, previewBorder, 1);

        draft = controls::TextBox{};
        draft.Header(winrt::box_value(L"Slide text"));
        draft.AcceptsReturn(true);
        draft.TextWrapping(xaml::TextWrapping::Wrap);
        place(body, draft, 1);
        place(root, body, 1, 1);

        status = controls::TextBlock{};
        status.TextWrapping(xaml::TextWrapping::Wrap);
        status.VerticalAlignment(xaml::VerticalAlignment::Center);
        place(root, status, 2);
        controls::StackPanel transport;
        transport.Orientation(controls::Orientation::Horizontal);
        transport.Spacing(8);
        previous = button(L"Previous");
        next = button(L"Next");
        blackout = button(L"Blackout");
        edit = button(L"Edit slide…");
        cancel = button(L"Cancel");
        for (const auto& item : {previous, next, blackout, edit, cancel}) transport.Children().Append(item);
        place(root, transport, 2, 1);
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
    controls::ListView slides{nullptr};
    controls::ComboBox displays{nullptr};
    controls::TextBlock preview{nullptr}, previewCaption{nullptr}, status{nullptr};
    controls::Border previewBorder{nullptr};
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
