#include "Report.h"

#include <windows.h>

#include "utsushi/Errors.h"

namespace utsushi::cli {
namespace {

void appendJsonString(std::string& out, std::string_view value) {
    out += '"';
    for (const char c : value) {
        switch (c) {
        case '"':  out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b";  break;
        case '\f': out += "\\f";  break;
        case '\n': out += "\\n";  break;
        case '\r': out += "\\r";  break;
        case '\t': out += "\\t";  break;
        default:
            if (static_cast<unsigned char>(c) < 0x20) {
                char buffer[7]{};
                std::snprintf(buffer, sizeof(buffer), "\\u%04X", static_cast<unsigned>(c));
                out += buffer;
            } else {
                out += c;
            }
            break;
        }
    }
    out += '"';
}

} // namespace

std::string toUtf8(std::wstring_view text) {
    if (text.empty()) {
        return std::string{};
    }

    const int required = ::WideCharToMultiByte(CP_UTF8, 0, text.data(),
                                               static_cast<int>(text.size()),
                                               nullptr, 0, nullptr, nullptr);
    if (required <= 0) {
        return std::string{};
    }

    std::string result(static_cast<std::size_t>(required), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                          result.data(), required, nullptr, nullptr);
    return result;
}

std::string errorName(ErrorCode code) {
    switch (code) {
    case ErrorCode::None:              return "None";
    case ErrorCode::FileNotFound:      return "FileNotFound";
    case ErrorCode::NotAPdf:           return "NotAPdf";
    case ErrorCode::PasswordRequired:  return "PasswordRequired";
    case ErrorCode::WrongPassword:     return "WrongPassword";
    case ErrorCode::PageOutOfRange:    return "PageOutOfRange";
    case ErrorCode::OutputNotWritable: return "OutputNotWritable";
    case ErrorCode::DimensionTooLarge: return "DimensionTooLarge";
    case ErrorCode::OutOfMemory:       return "OutOfMemory";
    case ErrorCode::Canceled:          return "Canceled";
    case ErrorCode::RenderFailed:      return "RenderFailed";
    case ErrorCode::Unknown:
    default:                           return "Unknown";
    }
}

std::string formatJson(const RenderReport& report) {
    std::string json;
    json += "{\n";
    json += "  \"requested\": " + std::to_string(report.requested) + ",\n";
    json += "  \"succeeded\": " + std::to_string(report.succeeded) + ",\n";
    json += "  \"failed\": " + std::to_string(report.failed) + ",\n";
    json += "  \"canceled\": ";
    json += report.canceled ? "true" : "false";
    json += ",\n  \"pages\": [";

    bool first = true;
    for (const PageResult& page : report.pages) {
        json += first ? "\n" : ",\n";
        first = false;

        json += "    {\"pageNumber\": " + std::to_string(page.pageNumber);
        json += ", \"output\": ";
        appendJsonString(json, toUtf8(page.output.wstring()));
        json += ", \"width\": " + std::to_string(page.size.width);
        json += ", \"height\": " + std::to_string(page.size.height);
        json += ", \"error\": ";
        appendJsonString(json, errorName(page.error));
        json += ", \"hr\": " + std::to_string(page.hr);
        json += "}";
    }

    json += first ? "]\n}\n" : "\n  ]\n}\n";
    return json;
}

std::wstring formatSummary(const RenderReport& report) {
    std::wstring text;
    text += L"成功 " + std::to_wstring(report.succeeded);
    text += L" / 失敗 " + std::to_wstring(report.failed);
    text += L" / 要求 " + std::to_wstring(report.requested) + L" ページ";
    if (report.canceled) {
        text += L"（中止しました）";
    }
    text += L"\n";

    for (const PageResult& page : report.pages) {
        if (page.error == ErrorCode::None) {
            continue;
        }
        text += L"  " + std::to_wstring(page.pageNumber) + L" ページ: ";
        text += messageFor(page.error) + L"\n";
    }

    return text;
}

int exitCodeFor(const RenderReport& report) {
    if (report.canceled) {
        return exitCanceled;
    }
    return report.failed > 0u ? exitSomeFailed : exitAllSucceeded;
}

// --- 複数 PDF（ADR 009）------------------------------------------------------

std::string formatBatchJson(const BatchReport& report) {
    std::string json;
    json += "{\n";
    json += "  \"files\": " + std::to_string(report.files) + ",\n";
    json += "  \"succeededFiles\": " + std::to_string(report.succeededFiles) + ",\n";
    json += "  \"failedFiles\": " + std::to_string(report.failedFiles) + ",\n";
    json += "  \"requested\": " + std::to_string(report.requested) + ",\n";
    json += "  \"succeeded\": " + std::to_string(report.succeeded) + ",\n";
    json += "  \"failed\": " + std::to_string(report.failed) + ",\n";
    json += "  \"canceled\": ";
    json += report.canceled ? "true" : "false";
    json += ",\n  \"results\": [";

    bool first = true;
    for (const BatchFileResult& file : report.results) {
        json += first ? "\n" : ",\n";
        first = false;

        json += "    {\"input\": ";
        appendJsonString(json, toUtf8(file.input.wstring()));
        json += ", \"error\": ";
        appendJsonString(json, errorName(file.openError));
        json += ", \"hr\": " + std::to_string(file.hr);
        json += ", \"report\": " + formatJson(file.report);
        json += "}";
    }

    json += first ? "]\n}\n" : "\n  ]\n}\n";
    return json;
}

std::wstring formatBatchSummary(const BatchReport& report) {
    std::wstring text;
    text += L"ファイル " + std::to_wstring(report.succeededFiles) + L" 成功 / ";
    text += std::to_wstring(report.failedFiles) + L" 失敗 / 全 ";
    text += std::to_wstring(report.files) + L" 件\n";
    text += L"ページ 成功 " + std::to_wstring(report.succeeded);
    text += L" / 失敗 " + std::to_wstring(report.failed);
    text += L" / 要求 " + std::to_wstring(report.requested) + L" ページ";
    if (report.canceled) {
        text += L"（中止しました）";
    }
    text += L"\n";

    for (const BatchFileResult& file : report.results) {
        if (file.openError != ErrorCode::None) {
            text += L"  " + file.input.filename().wstring() + L": " +
                    messageFor(file.openError) + L"\n";
            continue;
        }
        for (const PageResult& page : file.report.pages) {
            if (page.error == ErrorCode::None) {
                continue;
            }
            text += L"  " + file.input.filename().wstring() + L" の " +
                    std::to_wstring(page.pageNumber) + L" ページ: " +
                    messageFor(page.error) + L"\n";
        }
    }

    return text;
}

int exitCodeFor(const BatchReport& report) {
    if (report.canceled) {
        return exitCanceled;
    }
    return (report.failed > 0u || report.failedFiles > 0u) ? exitSomeFailed : exitAllSucceeded;
}

} // namespace utsushi::cli
