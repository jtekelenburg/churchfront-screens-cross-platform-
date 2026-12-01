#include <winrt/Microsoft.UI.Xaml.h>

#include "App.xaml.h"

void launchWinUIOperator();

namespace winrt::ChurchfrontScreens::implementation {
App::App() {
    InitializeComponent();
}

void App::OnLaunched(Microsoft::UI::Xaml::LaunchActivatedEventArgs const&) {
    launchWinUIOperator();
}
}

// The XAML designer probes these hooks even though the executable exposes no WinRT factories.
std::int32_t __stdcall WINRT_CanUnloadNow() noexcept {
    return S_FALSE;
}

std::int32_t __stdcall WINRT_GetActivationFactory(void*, void** factory) noexcept {
    *factory = nullptr;
    return CLASS_E_CLASSNOTAVAILABLE;
}
