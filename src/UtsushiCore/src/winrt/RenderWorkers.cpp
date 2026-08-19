//
// 並列描画（ADR 007）。WinRT に触れてよい場所（§4.4 / ADR 003）。
//
// ワーカごとに PdfDocument を開き直す（§2.3-3: PdfDocument はスレッドセーフではない）。
// 段取り（planJobs）は呼び出し側で済んでいるので、ここでは出力名の取り合いが起きない。
// 進捗と結果はページ番号の昇順に揃えて返す（ADR 007 の決定 3）。
//
#include "Internal.h"

#include <atomic>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace utsushi::winrt_detail {
namespace {

// 完了したページを昇順に均して通知する。並列でも進捗が飛んだり戻ったりしない。
class OrderedProgress {
public:
    OrderedProgress(const std::vector<PageJob>& jobs, const ProgressCallback& onProgress)
        : jobs_(jobs), onProgress_(onProgress), results_(jobs.size()), done_(jobs.size(), false) {}

    // 1 ページ分の結果を預ける。通知はここから同期的に呼ばれる（呼び出しスレッドは一定でない）。
    void complete(std::size_t index, PageResult result) {
        const std::lock_guard<std::mutex> lock{guard_};

        results_[index]  = std::move(result);
        done_[index]     = true;

        while (cursor_ < done_.size() && done_[cursor_]) {
            ++completed_;
            if (onProgress_) {
                onProgress_(RenderProgress{completed_, static_cast<std::uint32_t>(jobs_.size()),
                                           jobs_[cursor_].pageNumber});
            }
            ++cursor_;
        }
    }

    // 走り切ったあとに呼ぶ。処理したページだけを昇順に取り出す。
    std::vector<PageResult> take() {
        std::vector<PageResult> ordered;
        for (std::size_t i = 0; i < done_.size() && done_[i]; ++i) {
            ordered.push_back(std::move(results_[i]));
        }
        return ordered;
    }

private:
    const std::vector<PageJob>&                    jobs_;
    const ProgressCallback&                        onProgress_;
    std::mutex                                     guard_;
    std::vector<PageResult>                        results_;
    std::vector<bool>                              done_;
    std::size_t                                    cursor_    = 0;
    std::uint32_t                                  completed_ = 0;
};

// ワーカ 1 本分の仕事。自分の PdfDocument で、空いているページを順に取っていく。
void runWorker(const wpdf::PdfDocument& document, const std::vector<PageJob>& jobs,
               const RenderOptions& options, std::atomic<std::size_t>& nextIndex,
               std::stop_token stop, std::atomic<bool>& canceled, OrderedProgress& progress) {
    // ディスプレイ拡大率の学習値はワーカごとに持つ（ADR 004）。共有すると競合する。
    double scaleHint = 0.0;

    for (;;) {
        if (stop.stop_requested()) {
            canceled.store(true);
            return;
        }

        const std::size_t index = nextIndex.fetch_add(1u);
        if (index >= jobs.size()) {
            return;
        }

        // 一時ファイル名に混ぜる番号。同じ出力先を狙うワーカがいてもぶつからない。
        const auto nonce = static_cast<std::uint32_t>(index + 1u);
        progress.complete(index, renderPlannedPage(document, jobs[index], options, scaleHint, nonce));
    }
}

} // namespace

std::optional<wpdf::PdfDocument> reopenForWorker(const PdfDocument& document) {
    if (!document.isOpen()) {
        return std::nullopt;
    }

    // openPdf をそのまま使う。失敗の分類はここでは要らない（開けなければワーカを立てないだけ）。
    OpenResult opened = openPdf(document.impl()->path(), document.impl()->password());
    if (opened.error != ErrorCode::None || !opened.document.isOpen()) {
        return std::nullopt;
    }
    return opened.document.impl()->document();
}

RenderReport renderJobsInParallel(const PdfDocument& document, const std::vector<PageJob>& jobs,
                                  const RenderOptions& options, std::uint32_t workers,
                                  std::stop_token stop, const ProgressCallback& onProgress) {
    // ワーカの文書は先に開いておく。1 本も開けなければ直列に落とす（変換自体は続ける）。
    std::vector<wpdf::PdfDocument> documents;
    documents.reserve(workers);
    for (std::uint32_t i = 0; i < workers; ++i) {
        if (auto reopened = reopenForWorker(document)) {
            documents.push_back(std::move(*reopened));
        }
    }
    if (documents.size() < 2u) {
        return renderJobsSerially(document, jobs, options, stop, onProgress);
    }

    std::atomic<std::size_t> nextIndex{0};
    std::atomic<bool>        canceled{false};
    OrderedProgress          progress{jobs, onProgress};

    std::vector<std::thread> threads;
    threads.reserve(documents.size());

    for (auto& worker : documents) {
        threads.emplace_back([&worker, &jobs, &options, &nextIndex, stop, &canceled, &progress] {
            // ワーカスレッドは自分で MTA を初期化する（§2.3-4）。
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            runWorker(worker, jobs, options, nextIndex, stop, canceled, progress);
            winrt::uninit_apartment();
        });
    }
    for (auto& thread : threads) {
        thread.join();
    }

    RenderReport report{};
    report.requested = static_cast<std::uint32_t>(jobs.size());
    report.canceled  = canceled.load();
    report.pages     = progress.take();

    for (const auto& page : report.pages) {
        if (page.error == ErrorCode::None) {
            ++report.succeeded;
        } else {
            ++report.failed;
        }
    }
    return report;
}

} // namespace utsushi::winrt_detail
