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

        const auto root = xaml::Markup::XamlReader::Load(LR"xaml(
<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
      xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Padding="22" RowSpacing="16" ColumnSpacing="22">
  <Grid.RowDefinitions>
    <RowDefinition Height="Auto"/>
    <RowDefinition Height="*"/>
    <RowDefinition Height="Auto"/>
  </Grid.RowDefinitions>
  <Grid.ColumnDefinitions>
    <ColumnDefinition Width="235"/>
    <ColumnDefinition Width="*"/>
  </Grid.ColumnDefinitions>
  <TextBlock Grid.ColumnSpan="2" Text="Churchfront Screens" FontSize="26" FontWeight="SemiBold"/>
  <Grid Grid.Row="1" RowSpacing="10">
    <Grid.RowDefinitions>
      <RowDefinition Height="Auto"/>
      <RowDefinition Height="Auto"/>
      <RowDefinition Height="*"/>
    </Grid.RowDefinitions>
    <StackPanel Spacing="6">
      <Button x:Name="Open" Content="Open presentation…" HorizontalAlignment="Stretch"/>
      <Button x:Name="Paste" Content="Paste slides" HorizontalAlignment="Stretch"/>
      <Button x:Name="Save" Content="Save presentation…" HorizontalAlignment="Stretch"/>
    </StackPanel>
    <TextBlock Grid.Row="1" Text="Slides" FontWeight="SemiBold"/>
    <ListView Grid.Row="2" x:Name="Slides" AutomationProperties.Name="Slides"/>
  </Grid>
  <Grid Grid.Row="1" Grid.Column="1" RowSpacing="12">
    <Grid.RowDefinitions>
      <RowDefinition Height="Auto"/>
      <RowDefinition Height="*"/>
    </Grid.RowDefinitions>
    <StackPanel Orientation="Horizontal" Spacing="10">
      <ComboBox x:Name="Displays" Header="Output display" MinWidth="230"/>
      <Button x:Name="Output" Content="Start output" VerticalAlignment="Bottom"/>
    </StackPanel>
    <Border Grid.Row="1" x:Name="PreviewBorder" Background="#111827" CornerRadius="8" Padding="20">
      <ScrollViewer VerticalScrollBarVisibility="Auto">
        <TextBlock x:Name="Preview" Foreground="White" FontSize="27"
                   TextWrapping="Wrap" TextAlignment="Center" VerticalAlignment="Center"/>
      </ScrollViewer>
    </Border>
    <TextBox Grid.Row="1" x:Name="Draft" Header="Slide text" AcceptsReturn="True"
             TextWrapping="Wrap" Visibility="Collapsed" VerticalAlignment="Stretch"/>
  </Grid>
  <TextBlock Grid.Row="2" x:Name="Status" TextWrapping="Wrap" VerticalAlignment="Center"/>
  <StackPanel Grid.Row="2" Grid.Column="1" Orientation="Horizontal" Spacing="8">
    <Button x:Name="Previous" Content="Previous"/>
    <Button x:Name="Next" Content="Next"/>
    <Button x:Name="Blackout" Content="Blackout"/>
    <Button x:Name="Edit" Content="Edit slide…"/>
    <Button x:Name="Cancel" Content="Cancel" Visibility="Collapsed"/>
  </StackPanel>
</Grid>)xaml").as<xaml::FrameworkElement>();
        smokeStage("Loaded operator XAML.");
        open = root.FindName(L"Open").as<controls::Button>();
        paste = root.FindName(L"Paste").as<controls::Button>();
        save = root.FindName(L"Save").as<controls::Button>();
        output = root.FindName(L"Output").as<controls::Button>();
        previous = root.FindName(L"Previous").as<controls::Button>();
        next = root.FindName(L"Next").as<controls::Button>();
        blackout = root.FindName(L"Blackout").as<controls::Button>();
        edit = root.FindName(L"Edit").as<controls::Button>();
        cancel = root.FindName(L"Cancel").as<controls::Button>();
        slides = root.FindName(L"Slides").as<controls::ListView>();
        displays = root.FindName(L"Displays").as<controls::ComboBox>();
        preview = root.FindName(L"Preview").as<controls::TextBlock>();
        previewBorder = root.FindName(L"PreviewBorder").as<controls::Border>();
        draft = root.FindName(L"Draft").as<controls::TextBox>();
        status = root.FindName(L"Status").as<controls::TextBlock>();

        open.Click([this](auto&&, auto&&) { openPresentation(); refresh(); });
        paste.Click([this](auto&&, auto&&) { pasteSlides(); refresh(); });
        save.Click([this](auto&&, auto&&) { savePresentation(); refresh(); });
        output.Click([this](auto&&, auto&&) { toggleOutput(); refresh(); });
        previous.Click([](auto&&, auto&&) { cue(show.liveSlide - 1); });
        next.Click([](auto&&, auto&&) { cue(show.liveSlide + 1); });
        blackout.Click([](auto&&, auto&&) {
            show.blackedOut = !show.blackedOut;
            updatePlayback();
        });
        edit.Click([this](auto&&, auto&&) {
            try {
                if (show.editing) SetWindowTextW(show.editor, draft.Text().c_str());
                editSlide();
                if (show.editing) {
                    draft.Text(winrt::hstring(controlText(show.editor)));
                    draft.Focus(xaml::FocusState::Programmatic);
                }
            } catch (const std::exception& error) {
                SetWindowTextW(show.status, wide(error.what()).c_str());
            }
            refresh();
        });
        cancel.Click([](auto&&, auto&&) { toggleSlideEditor(false); });
        slides.SelectionChanged([this](auto&&, auto&&) {
            if (!refreshing) cue(slides.SelectedIndex());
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
        loadPastedSlides(L"[Verse]\r\nNative WinUI");
        cue(0);
        if (preview.Text() != L"Native WinUI" || slides.Items().Size() != 1 || !edit.IsEnabled()) {
            throw winrt::hresult_error(E_FAIL, L"The WinUI operator did not render the loaded presentation.");
        }
        smokeStage("Loaded the presentation into the WinUI operator.");
        ExitProcess(0);
    }

    void queueSmokeTest() {
        if (!window.DispatcherQueue().TryEnqueue([this] {
            try { smokeTest(); }
            catch (winrt::hresult_error const& error) { reportWinUIError(error); }
        })) throw winrt::hresult_error(E_FAIL, L"Could not enqueue the WinUI smoke test.");
    }

    void refresh() {
        refreshing = true;
        syncItems(slides, show.slides, LB_GETCOUNT, LB_GETTEXTLEN, LB_GETTEXT, LB_GETCURSEL);
        syncItems(displays, show.displays, CB_GETCOUNT, CB_GETLBTEXTLEN, CB_GETLBTEXT, CB_GETCURSEL);
        preview.Text(winrt::hstring(liveText()));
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
        edit.IsEnabled(IsWindowEnabled(show.edit));
        edit.Content(winrt::box_value(show.editing ? L"Apply text" : L"Edit slide…"));
        cancel.Visibility(show.editing ? xaml::Visibility::Visible : xaml::Visibility::Collapsed);
        draft.Visibility(show.editing ? xaml::Visibility::Visible : xaml::Visibility::Collapsed);
        previewBorder.Visibility(show.editing ? xaml::Visibility::Collapsed : xaml::Visibility::Visible);
        refreshing = false;
    }

private:
    template<typename Selector>
    static void syncItems(Selector const& selector, HWND source, UINT countMessage, UINT lengthMessage, UINT textMessage, UINT selectionMessage) {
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
        selector.SelectedIndex(static_cast<int>(SendMessageW(source, selectionMessage, 0, 0)));
    }

    xaml::Window window;
    HWND backend{};
    bool refreshing = false;
    controls::Button open{nullptr}, paste{nullptr}, save{nullptr}, output{nullptr}, previous{nullptr}, next{nullptr};
    controls::Button blackout{nullptr}, edit{nullptr}, cancel{nullptr};
    controls::ListView slides{nullptr};
    controls::ComboBox displays{nullptr};
    controls::TextBlock preview{nullptr}, status{nullptr};
    controls::Border previewBorder{nullptr};
    controls::TextBox draft{nullptr};
};

std::unique_ptr<OperatorView> operatorView;

void refreshWinUI() {
    if (operatorView) operatorView->refresh();
}

struct ScreensApplication : xaml::ApplicationT<ScreensApplication> {
    ScreensApplication() {
        smokeStage("Initializing WinUI control resources.");
        xaml::ResourceDictionary resources;
        resources.MergedDictionaries().Append(controls::XamlControlsResources());
        Resources(resources);
    }

    void OnLaunched(xaml::LaunchActivatedEventArgs const&) {
        try {
            smokeStage("WinUI OnLaunched.");
            operatorView = std::make_unique<OperatorView>(GetModuleHandleW(nullptr));
            if (runningSmokeTest()) operatorView->queueSmokeTest();
        } catch (winrt::hresult_error const& error) {
            reportWinUIError(error);
            ExitProcess(1);
        }
    }
};
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    try {
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        smokeStage("Starting WinUI.");
        xaml::Application::Start([](auto&&) {
            smokeStage("Creating WinUI application.");
            try { winrt::make<ScreensApplication>(); }
            catch (winrt::hresult_error const& error) { reportWinUIError(error); ExitProcess(1); }
        });
    } catch (winrt::hresult_error const& error) {
        reportWinUIError(error);
        return 1;
    }
    return 0;
}
