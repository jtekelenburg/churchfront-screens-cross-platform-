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
