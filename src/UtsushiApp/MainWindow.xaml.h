#pragma once

#include "MainWindow.g.h"

namespace winrt::Utsushi::implementation
{
    struct MainWindow : MainWindowT<MainWindow>
    {
        MainWindow()
        {
            // XAML オブジェクトはコンストラクタで InitializeComponent を呼んではいけない。
        }
    };
}

namespace winrt::Utsushi::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow>
    {
    };
}
