#include "pch.h"
#include "MainWindow.xaml.h"
#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif

#include <chrono>
#include <coroutine>
#include <cstdint>
#include <optional>
#include <vector>

#include "utsushi/Errors.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;

namespace winrt::Utsushi::implementation
{
    namespace
    {
        namespace fs      = std::filesystem;

        // UI スレッドへ戻るための待機子（CLAUDE.md §2.3-4）。
        // WIL は未承認の依存なので自前で持つ。
        struct ResumeForeground
        {
            winrt::Microsoft::UI::Dispatching::DispatcherQueue queue{nullptr};

            bool await_ready() const noexcept { return false; }

            void await_suspend(std::coroutine_handle<> handle) const
            {
                if (!queue || !queue.TryEnqueue([handle] { handle.resume(); }))
                {
                    handle.resume();
                }
            }

            void await_resume() const noexcept {}
        };

        winrt::Windows::Foundation::Collections::IObservableVector<winrt::hstring>
        toObservable(std::vector<std::wstring> const& lines)
        {
            auto items = winrt::single_threaded_observable_vector<winrt::hstring>();
            for (auto const& line : lines)
            {
                items.Append(winrt::hstring{line});
            }
            return items;
        }
    }

    // CLAUDE.md §2.2 が指定する Microsoft.Windows.Storage.Pickers は、
    // アンパッケージ + 自己完結の構成では PickSingleFileAsync が返らず
    // ダイアログも出ないことを実測した（ADR 005）。
    // 旧 Windows.Storage.Pickers + IInitializeWithWindow も §2.2 で禁止されているため、
    // Win32 のコモンアイテムダイアログを直接使う。
    std::optional<std::filesystem::path> MainWindow::showOpenDialog(bool pickFolder)
    {
        HWND owner{};
        if (auto native = try_as<::IWindowNative>())
        {
            native->get_WindowHandle(&owner);
        }

        winrt::com_ptr<IFileOpenDialog> dialog;
        if (FAILED(::CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_PPV_ARGS(dialog.put()))))
        {
            return std::nullopt;
        }

        DWORD options = 0;
        dialog->GetOptions(&options);
        dialog->SetOptions(options | FOS_FORCEFILESYSTEM |
                           (pickFolder ? FOS_PICKFOLDERS : 0));

        if (pickFolder)
        {
            dialog->SetTitle(L"出力先フォルダを選択");
            dialog->SetOkButtonLabel(L"このフォルダを使う");
        }
        else
        {
            static const COMDLG_FILTERSPEC filters[] = {{L"PDF ファイル", L"*.pdf"}};
            dialog->SetFileTypes(1, filters);
            dialog->SetTitle(L"PDF を選択");
            dialog->SetOkButtonLabel(L"開く");
        }

        if (FAILED(dialog->Show(owner)))
        {
            return std::nullopt;   // 利用者が取り消した場合もここに来る。
        }

        winrt::com_ptr<IShellItem> item;
        if (FAILED(dialog->GetResult(item.put())))
        {
            return std::nullopt;
        }

        PWSTR raw = nullptr;
        if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &raw)) || raw == nullptr)
        {
            return std::nullopt;
        }

        std::filesystem::path result{raw};
        ::CoTaskMemFree(raw);
        return result;
    }

    MainWindow::MainWindow()
    {
        InitializeComponent();

        applySettings(utsushi::loadSettings(utsushi::defaultSettingsPath()));
        applyAnimationPreference();
        Closed({this, &MainWindow::OnClosed});

        // ここから先はコントロールが揃っているので、変更ハンドラを動かしてよい。
        initialized_ = true;
        pullOptionsFromControls();
        refreshUi();
    }

    void MainWindow::OnClosed(winrt::Windows::Foundation::IInspectable const&,
                              WindowEventArgs const&)
    {
        saveCurrentSettings();
    }

    void MainWindow::applySettings(utsushi::Settings const& settings)
    {
        using utsushi::OverwritePolicy;
        using utsushi::ScaleMode;

        model_.outputDirectory = settings.outputDirectory;
        model_.render.dpi                   = settings.dpi;
        model_.render.longestEdgePx         = settings.longestEdgePx;
        model_.render.scale                 = settings.scale;
        model_.render.transparentBackground = settings.transparentBackground;
        model_.render.mode                  = settings.mode;
        model_.render.format                = settings.format;
        model_.render.jpegQuality           = settings.jpegQuality;
        model_.naming.separator             = settings.separator;
        model_.naming.minDigits             = settings.minDigits;
        model_.naming.startIndex            = settings.startIndex;
        model_.overwrite                    = settings.overwrite;

        // コントロールにも反映する。initialized_ が false の間なので変更イベントは無視される。
        switch (settings.mode)
        {
        case ScaleMode::LongestEdge: ScaleModeRadios().SelectedIndex(1); break;
        case ScaleMode::Scale:       ScaleModeRadios().SelectedIndex(2); break;
        case ScaleMode::Dpi:
        default:                     ScaleModeRadios().SelectedIndex(0); break;
        }
        DpiBox().Value(settings.dpi);
        LongestEdgeBox().Value(static_cast<double>(settings.longestEdgePx));
        ScaleBox().Value(settings.scale);
        TransparentCheck().IsChecked(settings.transparentBackground);
        FormatCombo().SelectedIndex(settings.format == utsushi::OutputFormat::Jpeg ? 1 : 0);
        QualityBox().Value(static_cast<double>(settings.jpegQuality));
        DigitsBox().Value(static_cast<double>(settings.minDigits));
        StartIndexBox().Value(static_cast<double>(settings.startIndex));

        switch (settings.overwrite)
        {
        case OverwritePolicy::Replace: OverwriteCombo().SelectedIndex(1); break;
        case OverwritePolicy::Rename:  OverwriteCombo().SelectedIndex(2); break;
        case OverwritePolicy::Skip:
        default:                       OverwriteCombo().SelectedIndex(0); break;
        }
    }

    utsushi::Settings MainWindow::currentSettings() const
    {
        utsushi::Settings settings{};
        settings.outputDirectory       = model_.outputDirectory.wstring();
        settings.mode                  = model_.render.mode;
        settings.dpi                   = model_.render.dpi;
        settings.longestEdgePx         = model_.render.longestEdgePx;
        settings.scale                 = model_.render.scale;
        settings.transparentBackground = model_.render.transparentBackground;
        settings.format                = model_.render.format;
        settings.jpegQuality           = model_.render.jpegQuality;
        settings.separator             = model_.naming.separator;
        settings.minDigits             = model_.naming.minDigits;
        settings.startIndex            = model_.naming.startIndex;
        settings.overwrite             = model_.overwrite;
        return settings;
    }

    void MainWindow::saveCurrentSettings() const
    {
        // 保存に失敗しても利用者の操作を妨げない（次回は既定値で起動するだけ）。
        utsushi::saveSettings(currentSettings(), utsushi::defaultSettingsPath());
    }

    void MainWindow::applyAnimationPreference()
    {
        // OS の「アニメーションを減らす」が有効なら遷移アニメーションを外す（§4.7）。
        try
        {
            const winrt::Windows::UI::ViewManagement::UISettings settings;
            if (!settings.AnimationsEnabled())
            {
                RootGrid().Transitions(nullptr);
                ResultPanel().Transitions(nullptr);
                FailureList().Transitions(nullptr);
            }
        }
        catch (winrt::hresult_error const&)
        {
            // 設定を読めない環境ではアニメーションはそのままにする。
        }
    }

    // --- 入力 -----------------------------------------------------------------

    winrt::Windows::Foundation::IAsyncAction MainWindow::OnPickPdf(
        winrt::Windows::Foundation::IInspectable const&, RoutedEventArgs const&)
    {
        auto lifetime = get_strong();

        const auto picked = showOpenDialog(false);
        if (!picked)
        {
            co_return;
        }

        co_await loadDocumentAsync(*picked);
    }

    void MainWindow::OnDragOver(winrt::Windows::Foundation::IInspectable const&,
                                DragEventArgs const& args)
    {
        if (args.DataView().Contains(winrt::Windows::ApplicationModel::DataTransfer::StandardDataFormats::StorageItems()))
        {
            args.AcceptedOperation(winrt::Windows::ApplicationModel::DataTransfer::DataPackageOperation::Copy);
            args.DragUIOverride().Caption(L"PDF を開く");
        }
    }

    winrt::Windows::Foundation::IAsyncAction MainWindow::OnDrop(
        winrt::Windows::Foundation::IInspectable const&, DragEventArgs const& args)
    {
        auto lifetime = get_strong();

        if (!args.DataView().Contains(winrt::Windows::ApplicationModel::DataTransfer::StandardDataFormats::StorageItems()))
        {
            co_return;
        }

        const auto items = co_await args.DataView().GetStorageItemsAsync();
        if (items.Size() == 0)
        {
            co_return;
        }

        const fs::path dropped{std::wstring{items.GetAt(0).Path()}};
        if (dropped.extension() != L".pdf" && dropped.extension() != L".PDF")
        {
            showMessage(L"開けません", L"PDF ファイルを指定してください。");
            co_return;
        }

        co_await loadDocumentAsync(dropped);
    }

    winrt::Windows::Foundation::IAsyncAction MainWindow::loadDocumentAsync(fs::path path)
    {
        auto lifetime = get_strong();
        const auto dispatcher = DispatcherQueue();

        // openPdf は内部で WinRT の非同期を .get() で待つので UI スレッドから呼べない（ADR 003）。
        co_await winrt::resume_background();
        auto opened = utsushi::openPdf(path, L"");

        co_await ResumeForeground{dispatcher};

        if (opened.error == utsushi::ErrorCode::PasswordRequired ||
            opened.error == utsushi::ErrorCode::WrongPassword)
        {
            // ADR 006: GUI ではパスワード付き PDF を扱わない。理由と結果の両方を伝える。
            showMessage(L"パスワード付き PDF は変換できません",
                        L"この PDF はパスワードで保護されているため、Utsushi では変換できません。"
                        L"保護を解除した PDF をご用意ください。");
            co_return;
        }
        if (opened.error != utsushi::ErrorCode::None)
        {
            showMessage(L"開けません", winrt::hstring{utsushi::messageFor(opened.error)});
            co_return;
        }

        document_             = std::move(opened.document);
        model_.inputPath      = std::move(path);
        model_.pageCount      = document_.pageCount();
        model_.firstPageSize  = document_.pageSize(1u);
        model_.documentLoaded = true;

        // 既定の出力先は入力 PDF と同じフォルダ（§4.7-2）。
        if (model_.outputDirectory.empty())
        {
            model_.outputDirectory = model_.inputPath.parent_path();
        }

        ResultPanel().Visibility(Visibility::Collapsed);
        refreshUi();
    }

    // --- 出力先 ---------------------------------------------------------------

    void MainWindow::OnPickOutputFolder(winrt::Windows::Foundation::IInspectable const&,
                                        RoutedEventArgs const&)
    {
        const auto picked = showOpenDialog(true);
        if (!picked)
        {
            return;
        }

        model_.outputDirectory = *picked;
        refreshUi();
    }

    // --- 設定の変更 -----------------------------------------------------------

    void MainWindow::OnScaleModeChanged(winrt::Windows::Foundation::IInspectable const&,
                                        SelectionChangedEventArgs const&)
    {
        if (!initialized_)
        {
            return;
        }

        pullOptionsFromControls();
        refreshUi();
    }

    void MainWindow::OnRenderOptionChanged(NumberBox const&, NumberBoxValueChangedEventArgs const&)
    {
        if (!initialized_)
        {
            return;
        }

        pullOptionsFromControls();
        refreshUi();
    }

    void MainWindow::OnNamingNumberChanged(NumberBox const&, NumberBoxValueChangedEventArgs const&)
    {
        if (!initialized_)
        {
            return;
        }

        pullOptionsFromControls();
        refreshUi();
    }

    void MainWindow::OnToggleChanged(winrt::Windows::Foundation::IInspectable const&,
                                     RoutedEventArgs const&)
    {
        if (!initialized_)
        {
            return;
        }

        pullOptionsFromControls();
        refreshUi();
    }

    void MainWindow::OnFormatChanged(winrt::Windows::Foundation::IInspectable const&,
                                     SelectionChangedEventArgs const&)
    {
        if (!initialized_)
        {
            return;
        }

        pullOptionsFromControls();
        refreshUi();
    }

    void MainWindow::OnPageRangeChanged(winrt::Windows::Foundation::IInspectable const&,
                                        TextChangedEventArgs const&)
    {
        if (!initialized_)
        {
            return;
        }

        pullOptionsFromControls();
        refreshUi();
    }

    void MainWindow::OnNamingChanged(winrt::Windows::Foundation::IInspectable const&,
                                     TextChangedEventArgs const&)
    {
        if (!initialized_)
        {
            return;
        }

        pullOptionsFromControls();
        refreshUi();
    }

    void MainWindow::OnOverwriteChanged(winrt::Windows::Foundation::IInspectable const&,
                                        SelectionChangedEventArgs const&)
    {
        if (!initialized_)
        {
            return;
        }

        pullOptionsFromControls();
        refreshUi();
    }

    void MainWindow::pullOptionsFromControls()
    {
        using utsushi::OverwritePolicy;
        using utsushi::ScaleMode;

        switch (ScaleModeRadios().SelectedIndex())
        {
        case 1:  model_.render.mode = ScaleMode::LongestEdge; break;
        case 2:  model_.render.mode = ScaleMode::Scale; break;
        default: model_.render.mode = ScaleMode::Dpi; break;
        }

        const auto readNumber = [](NumberBox const& box, double fallback) {
            const double value = box.Value();
            return std::isnan(value) ? fallback : value;
        };

        model_.render.dpi           = readNumber(DpiBox(), 150.0);
        model_.render.longestEdgePx = static_cast<std::uint32_t>(readNumber(LongestEdgeBox(), 2000.0));
        model_.render.scale         = readNumber(ScaleBox(), 1.0);

        // 出力形式（ADR 008）。JPEG に透明度は無いので、透過は PNG のときだけ効かせる。
        model_.render.format = FormatCombo().SelectedIndex() == 1 ? utsushi::OutputFormat::Jpeg
                                                                  : utsushi::OutputFormat::Png;
        model_.render.jpegQuality = static_cast<std::uint32_t>(readNumber(QualityBox(), 90.0));

        const auto transparent = TransparentCheck().IsChecked();
        model_.render.transparentBackground =
            transparent && transparent.Value() && model_.render.format == utsushi::OutputFormat::Png;

        model_.pageSpec         = PageRangeBox().Text();
        model_.naming.stem      = StemBox().Text();
        model_.naming.minDigits = static_cast<std::uint32_t>(readNumber(DigitsBox(), 0.0));
        model_.naming.startIndex = static_cast<std::uint32_t>(readNumber(StartIndexBox(), 1.0));

        switch (OverwriteCombo().SelectedIndex())
        {
        case 1:  model_.overwrite = OverwritePolicy::Replace; break;
        case 2:  model_.overwrite = OverwritePolicy::Rename; break;
        default: model_.overwrite = OverwritePolicy::Skip; break;
        }
    }

    void MainWindow::refreshUi()
    {
        InputPathText().Text(model_.documentLoaded
                                 ? winrt::hstring{model_.inputPath.wstring()}
                                 : winrt::hstring{L"未選択です。この画面に PDF をドラッグしても開けます。"});
        OutputPathText().Text(model_.outputDirectory.empty()
                                  ? winrt::hstring{L"未選択です。既定では入力 PDF と同じフォルダになります。"}
                                  : winrt::hstring{model_.outputDirectory.wstring()});

        DocumentSummaryText().Text(winrt::hstring{model_.documentSummary()});
        OutputSizeText().Text(winrt::hstring{model_.outputSizePreview()});
        FileNameExampleText().Text(winrt::hstring{model_.fileNameExample()});

        // 選択中のモードの数値入力だけを有効にする（§4.7-3）。
        const auto mode = model_.render.mode;
        DpiBox().IsEnabled(mode == utsushi::ScaleMode::Dpi);
        LongestEdgeBox().IsEnabled(mode == utsushi::ScaleMode::LongestEdge);
        ScaleBox().IsEnabled(mode == utsushi::ScaleMode::Scale);

        // 画質は JPEG のときだけ、透過は PNG のときだけ触れるようにする（ADR 008）。
        const bool isJpeg = model_.render.format == utsushi::OutputFormat::Jpeg;
        QualityBox().IsEnabled(isJpeg);
        TransparentCheck().IsEnabled(!isJpeg);

        const auto pageError = model_.pageRangeError();
        PageRangeErrorText().Text(winrt::hstring{pageError});
        PageRangeErrorPanel().Visibility(pageError.empty() ? Visibility::Collapsed
                                                           : Visibility::Visible);

        ConvertButton().IsEnabled(model_.canConvert() && !converting_);
    }

    // --- 変換 -----------------------------------------------------------------

    void MainWindow::setConverting(bool converting)
    {
        converting_ = converting;

        PickPdfButton().IsEnabled(!converting);
        PickFolderButton().IsEnabled(!converting);
        ConvertButton().IsEnabled(!converting && model_.canConvert());
        CancelButton().IsEnabled(converting);

        const auto visibility = converting ? Visibility::Visible : Visibility::Collapsed;
        ConvertProgress().Visibility(visibility);
        ProgressText().Visibility(visibility);
    }

    winrt::Windows::Foundation::IAsyncAction MainWindow::OnConvert(
        winrt::Windows::Foundation::IInspectable const&, RoutedEventArgs const&)
    {
        auto lifetime = get_strong();

        if (converting_ || !model_.canConvert())
        {
            co_return;
        }

        cancellation_ = std::stop_source{};
        setConverting(true);
        ResultPanel().Visibility(Visibility::Collapsed);
        ConvertProgress().Value(0.0);
        ProgressText().Text(L"準備しています…");

        const auto dispatcher = DispatcherQueue();
        const auto pages      = model_.resolvedPages();
        auto       options    = model_.render;
        const auto overwrite  = model_.overwrite;
        const auto outputDir  = model_.outputDirectory;

        // ワーカ数は自動にする（ADR 007）。画面には出さない設定なので、ここで決める。
        options.workers = 0u;

        utsushi::NamingOptions naming = model_.naming;
        naming.stem = model_.effectiveStem();

        // 進捗は描画スレッドから来るので、UI へは必ずディスパッチャ経由で渡す。
        announcer_.reset();
        const auto started = std::chrono::steady_clock::now();

        const utsushi::ProgressCallback onProgress =
            [lifetime, dispatcher, started](utsushi::RenderProgress const& progress) {
                const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                                         std::chrono::steady_clock::now() - started)
                                         .count();
                dispatcher.TryEnqueue([lifetime, progress, elapsed] {
                    lifetime->ConvertProgress().Value(utsushi::progressPercent(progress));

                    // ProgressText は LiveSetting=Polite なので、書き換えるたびに読み上げられる。
                    // 1 ページごとに読み上げないよう間引く（§4.7）。
                    if (lifetime->announcer_.shouldAnnounce(progress,
                                                            static_cast<std::uint64_t>(elapsed)))
                    {
                        lifetime->ProgressText().Text(
                            winrt::hstring{utsushi::formatProgressText(progress)});
                    }
                });
            };

        // ここから先は UI スレッドを離れる（§2.3-4）。ウィンドウは応答したままになる。
        co_await winrt::resume_background();
        auto report = utsushi::renderPages(document_, pages, outputDir, options, naming,
                                           overwrite, cancellation_.get_token(), onProgress);

        co_await ResumeForeground{dispatcher};

        setConverting(false);
        ResultHeadlineText().Text(winrt::hstring{utsushi::formatResultHeadline(report)});
        FailureList().ItemsSource(toObservable(utsushi::formatFailureList(report)));
        ResultPanel().Visibility(Visibility::Visible);
        refreshUi();
    }

    void MainWindow::OnCancel(winrt::Windows::Foundation::IInspectable const&,
                              RoutedEventArgs const&)
    {
        cancellation_.request_stop();
        CancelButton().IsEnabled(false);
        ProgressText().Text(L"中止しています…");
    }

    winrt::Windows::Foundation::IAsyncAction MainWindow::OnOpenOutputFolder(
        winrt::Windows::Foundation::IInspectable const&, RoutedEventArgs const&)
    {
        auto lifetime = get_strong();

        if (model_.outputDirectory.empty())
        {
            co_return;
        }

        co_await winrt::Windows::System::Launcher::LaunchFolderPathAsync(
            winrt::hstring{model_.outputDirectory.wstring()});
    }

    // --- 通知 -----------------------------------------------------------------

    void MainWindow::showMessage(winrt::hstring const& title, winrt::hstring const& body)
    {
        ContentDialog dialog;
        dialog.XamlRoot(Content().XamlRoot());
        dialog.Title(winrt::box_value(title));
        dialog.Content(winrt::box_value(body));
        dialog.CloseButtonText(L"閉じる");
        dialog.DefaultButton(ContentDialogButton::Close);
        dialog.ShowAsync();
    }
}
