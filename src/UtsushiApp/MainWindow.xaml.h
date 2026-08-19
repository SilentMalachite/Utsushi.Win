#pragma once

#include "MainWindow.g.h"

#include <filesystem>
#include <optional>
#include <stop_token>

#include "utsushi/Batch.h"
#include "utsushi/PdfRenderer.h"
#include "utsushi/Settings.h"
#include "utsushi/ViewModel.h"

namespace winrt::Utsushi::implementation
{
    //
    // CLAUDE.md §4.7 の画面。
    // 判断と文字列生成は utsushi::MainViewModel に置き、ここはコントロールとの
    // 受け渡しとスレッドの出入りだけを行う（§5.2）。
    //
    struct MainWindow : MainWindowT<MainWindow>
    {
        MainWindow();

        // --- XAML から呼ばれるハンドラ ---
        winrt::Windows::Foundation::IAsyncAction OnPickPdf(
            winrt::Windows::Foundation::IInspectable const& sender,
            winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);

        winrt::Windows::Foundation::IAsyncAction OnPickInputFolder(
            winrt::Windows::Foundation::IInspectable const& sender,
            winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);

        void OnPickOutputFolder(winrt::Windows::Foundation::IInspectable const& sender,
                                winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);

        void OnDragOver(winrt::Windows::Foundation::IInspectable const& sender,
                        winrt::Microsoft::UI::Xaml::DragEventArgs const& args);

        winrt::Windows::Foundation::IAsyncAction OnDrop(
            winrt::Windows::Foundation::IInspectable const& sender,
            winrt::Microsoft::UI::Xaml::DragEventArgs const& args);

        void OnScaleModeChanged(
            winrt::Windows::Foundation::IInspectable const& sender,
            winrt::Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const& args);

        void OnRenderOptionChanged(
            winrt::Microsoft::UI::Xaml::Controls::NumberBox const& sender,
            winrt::Microsoft::UI::Xaml::Controls::NumberBoxValueChangedEventArgs const& args);

        void OnNamingNumberChanged(
            winrt::Microsoft::UI::Xaml::Controls::NumberBox const& sender,
            winrt::Microsoft::UI::Xaml::Controls::NumberBoxValueChangedEventArgs const& args);

        void OnToggleChanged(winrt::Windows::Foundation::IInspectable const& sender,
                             winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);

        void OnFormatChanged(
            winrt::Windows::Foundation::IInspectable const& sender,
            winrt::Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const& args);

        void OnPageRangeChanged(
            winrt::Windows::Foundation::IInspectable const& sender,
            winrt::Microsoft::UI::Xaml::Controls::TextChangedEventArgs const& args);

        void OnNamingChanged(
            winrt::Windows::Foundation::IInspectable const& sender,
            winrt::Microsoft::UI::Xaml::Controls::TextChangedEventArgs const& args);

        void OnOverwriteChanged(
            winrt::Windows::Foundation::IInspectable const& sender,
            winrt::Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const& args);

        winrt::Windows::Foundation::IAsyncAction OnConvert(
            winrt::Windows::Foundation::IInspectable const& sender,
            winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);

        void OnCancel(winrt::Windows::Foundation::IInspectable const& sender,
                      winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);

        winrt::Windows::Foundation::IAsyncAction OnOpenOutputFolder(
            winrt::Windows::Foundation::IInspectable const& sender,
            winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);

        void OnClosed(winrt::Windows::Foundation::IInspectable const& sender,
                      winrt::Microsoft::UI::Xaml::WindowEventArgs const& args);

    private:
        // 画面の状態はすべてここに集約する。
        utsushi::MainViewModel model_;
        utsushi::PdfDocument   document_;
        std::stop_source       cancellation_;
        utsushi::ProgressAnnouncer announcer_;
        bool                   converting_ = false;

        // XAML の読み込み中は SelectedIndex などの初期値設定でも変更イベントが飛ぶ。
        // そのときはまだ後続のコントロールが生成されていないので、ハンドラを黙らせる。
        bool                   initialized_ = false;

        // Win32 のコモンアイテムダイアログを出す。取り消し時は std::nullopt（ADR 005）。
        // title は表示する見出し。空なら既定の文言を使う。
        std::optional<std::filesystem::path> showOpenDialog(bool pickFolder,
                                                            const wchar_t* title = nullptr);

        // PDF を複数選ばせる。取り消し時は空（ADR 009）。
        std::vector<std::filesystem::path> showOpenPdfDialog();

        // ファイルとフォルダの並びを受け取り、PDF を集めて画面へ反映する（ADR 009）。
        winrt::Windows::Foundation::IAsyncAction setInputsAsync(
            std::vector<std::filesystem::path> rawInputs);

        // 一括処理の変換。OnConvert から呼ぶ。
        winrt::Windows::Foundation::IAsyncAction convertBatchAsync();

        // PDF が 1 つのときの変換。
        winrt::Windows::Foundation::IAsyncAction convertSingleAsync();

        // コントロールの値を model_ へ吸い上げる。
        void pullOptionsFromControls();

        // model_ の内容を画面へ反映する。UI スレッドから呼ぶこと。
        void refreshUi();

        // 設定の読み書き（ADR 006）。
        void applySettings(utsushi::Settings const& settings);
        utsushi::Settings currentSettings() const;
        void saveCurrentSettings() const;

        // OS の「アニメーションを減らす」設定に従う（§4.7）。
        void applyAnimationPreference();

        void setConverting(bool converting);
        void showMessage(winrt::hstring const& title, winrt::hstring const& body);
    };
}

namespace winrt::Utsushi::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow>
    {
    };
}
