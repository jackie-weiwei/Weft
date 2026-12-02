#pragma once

#include "../../weft.h"

#if !defined(_WIN32)
#error "Weft DirectWrite support requires Windows."
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dwrite_3.h>
#include <wrl/client.h>

#include <cmath>
#include <filesystem>
#include <limits>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#pragma comment(lib, "dwrite.lib")

namespace deuiDirect2DDetail
{
[[nodiscard]] inline std::wstring utf8ToWide(const std::string& text)
{
    if (text.empty() || text.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)()))
    {
        return {};
    }

    const int inputLength = static_cast<int>(text.size());
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), inputLength, nullptr, 0);
    if (length <= 0)
    {
        return {};
    }

    std::wstring result(static_cast<std::size_t>(length), L'\0');
    if (MultiByteToWideChar(CP_UTF8, 0, text.data(), inputLength, result.data(), length) != length)
    {
        return {};
    }
    return result;
}

[[nodiscard]] inline std::filesystem::path executableDirectory()
{
    std::vector<wchar_t> buffer(MAX_PATH);
    for (;;)
    {
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0)
        {
            return {};
        }
        if (length < buffer.size())
        {
            return std::filesystem::path(std::wstring(buffer.data(), length)).parent_path();
        }
        buffer.resize(buffer.size() * 2);
    }
}

[[nodiscard]] inline std::filesystem::path resolveApplicationFilePath(const std::string& path)
{
    const std::wstring widePath = utf8ToWide(path);
    if (widePath.empty() || widePath.find(L'\0') != std::wstring::npos)
    {
        return {};
    }

    const std::filesystem::path filePath(widePath);
    if (filePath.is_absolute())
    {
        return filePath;
    }

    const auto exePath = executableDirectory() / filePath;
    std::error_code error;
    if (std::filesystem::is_regular_file(exePath, error))
    {
        return exePath;
    }

    const auto absolutePath = std::filesystem::absolute(filePath, error);
    return error ? filePath : absolutePath;
}

[[nodiscard]] inline bool containsFontFamily(
    IDWriteFontCollection* collection,
    const std::wstring& name) noexcept
{
    UINT32 index {};
    BOOL found {};
    return collection != nullptr && !name.empty() && name.find(L'\0') == std::wstring::npos &&
        SUCCEEDED(collection->FindFamilyName(name.c_str(), &index, &found)) && found;
}
}

class DWriteFontRegistry final : public FontRegistry
{
public:
    DWriteFontRegistry();

    bool registerFontFile(const std::string& path) override;
    [[nodiscard]] bool hasFamily(const std::string& family) const noexcept override;
    [[nodiscard]] Microsoft::WRL::ComPtr<IDWriteTextLayout> createLayout(
        const std::string& text,
        float fontSize,
        const std::string& family,
        FontWeight fontWeight = FontWeight::Normal) const;

    [[nodiscard]] std::size_t revision() const noexcept { return m_revision; }

private:
    struct FormatEntry
    {
        std::string family;
        float size;
        FontWeight weight;
        Microsoft::WRL::ComPtr<IDWriteTextFormat> format;
    };

    [[nodiscard]] IDWriteTextFormat* formatFor(
        float fontSize, const std::string& family, FontWeight fontWeight) const;

    Microsoft::WRL::ComPtr<IDWriteFactory> m_factory;
    Microsoft::WRL::ComPtr<IDWriteFontCollection> m_systemFonts;
    Microsoft::WRL::ComPtr<IDWriteFontSet> m_privateSet;
    Microsoft::WRL::ComPtr<IDWriteFontCollection1> m_privateFonts;
    std::vector<std::filesystem::path> m_registeredPaths;
    std::wstring m_locale {L"en-US"};
    mutable std::vector<FormatEntry> m_formats;
    std::size_t m_revision {};
};

inline DWriteFontRegistry::DWriteFontRegistry()
{
    HRESULT status = DWriteCreateFactory(
        DWRITE_FACTORY_TYPE_SHARED,
        __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(m_factory.GetAddressOf()));
    if (SUCCEEDED(status))
    {
        status = m_factory->GetSystemFontCollection(m_systemFonts.GetAddressOf());
    }
    if (FAILED(status))
    {
        throw std::system_error(static_cast<int>(status), std::system_category(), "Initialize DirectWrite");
    }

    wchar_t locale[LOCALE_NAME_MAX_LENGTH] {};
    if (GetUserDefaultLocaleName(locale, LOCALE_NAME_MAX_LENGTH) > 0)
    {
        m_locale = locale;
    }
}

inline bool DWriteFontRegistry::registerFontFile(const std::string& path)
{
    const auto filePath = deuiDirect2DDetail::resolveApplicationFilePath(path);
    std::error_code error;
    if (!std::filesystem::is_regular_file(filePath, error))
    {
        warnResourceLoadFailureOnce("font", path, "file not found");
        return false;
    }

    const auto normalizedPath = std::filesystem::canonical(filePath, error);
    const auto& fontPath = error ? filePath : normalizedPath;
    for (const auto& registeredPath : m_registeredPaths)
    {
        if (CompareStringOrdinal(registeredPath.c_str(), -1, fontPath.c_str(), -1, TRUE) == CSTR_EQUAL)
        {
            return true;
        }
    }

    Microsoft::WRL::ComPtr<IDWriteFactory5> fileFactory;
    if (FAILED(m_factory.As(&fileFactory)))
    {
        warnResourceLoadFailureOnce("font", path, "DirectWrite font sets require Windows 10 version 1703 or later");
        return false;
    }

    Microsoft::WRL::ComPtr<IDWriteFontSetBuilder1> builder;
    Microsoft::WRL::ComPtr<IDWriteFontFile> fontFile;
    Microsoft::WRL::ComPtr<IDWriteFontSet> fontSet;
    Microsoft::WRL::ComPtr<IDWriteFontCollection1> fontCollection;
    if (FAILED(fileFactory->CreateFontSetBuilder(builder.GetAddressOf())) ||
        (m_privateSet && FAILED(builder->AddFontSet(m_privateSet.Get()))) ||
        FAILED(fileFactory->CreateFontFileReference(fontPath.c_str(), nullptr, fontFile.GetAddressOf())) ||
        FAILED(builder->AddFontFile(fontFile.Get())) ||
        FAILED(builder->CreateFontSet(fontSet.GetAddressOf())) ||
        FAILED(fileFactory->CreateFontCollectionFromFontSet(fontSet.Get(), fontCollection.GetAddressOf())))
    {
        warnResourceLoadFailureOnce("font", path, "DirectWrite rejected the font file");
        return false;
    }

    m_registeredPaths.push_back(fontPath);
    m_privateSet = std::move(fontSet);
    m_privateFonts = std::move(fontCollection);
    m_formats.clear();
    ++m_revision;
    return true;
}

inline bool DWriteFontRegistry::hasFamily(const std::string& family) const noexcept
{
    try
    {
        const auto name = deuiDirect2DDetail::utf8ToWide(family);
        return deuiDirect2DDetail::containsFontFamily(m_privateFonts.Get(), name) ||
            deuiDirect2DDetail::containsFontFamily(m_systemFonts.Get(), name);
    }
    catch (...)
    {
        return false;
    }
}

inline IDWriteTextFormat* DWriteFontRegistry::formatFor(
    float fontSize, const std::string& family, FontWeight fontWeight) const
{
    for (const FormatEntry& entry : m_formats)
    {
        if (entry.size == fontSize && entry.family == family && entry.weight == fontWeight)
        {
            return entry.format.Get();
        }
    }

    std::wstring name = deuiDirect2DDetail::utf8ToWide(family);
    IDWriteFontCollection* collection = m_systemFonts.Get();
    if (deuiDirect2DDetail::containsFontFamily(m_privateFonts.Get(), name))
    {
        collection = m_privateFonts.Get();
    }
    else if (!deuiDirect2DDetail::containsFontFamily(collection, name))
    {
        name = L"Segoe UI";
    }

    Microsoft::WRL::ComPtr<IDWriteTextFormat> format;
    if (FAILED(m_factory->CreateTextFormat(
            name.c_str(),
            collection,
            fontWeight == FontWeight::Bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            fontSize,
            m_locale.c_str(),
            format.GetAddressOf())) ||
        FAILED(format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP)))
    {
        return nullptr;
    }

    constexpr std::size_t maxCachedFormats = 64;
    if (m_formats.size() >= maxCachedFormats)
    {
        m_formats.erase(m_formats.begin());
    }
    m_formats.push_back({family, fontSize, fontWeight, std::move(format)});
    return m_formats.back().format.Get();
}

inline Microsoft::WRL::ComPtr<IDWriteTextLayout> DWriteFontRegistry::createLayout(
    const std::string& text,
    float fontSize,
    const std::string& family,
    FontWeight fontWeight) const
{
    if (!std::isfinite(fontSize) || fontSize <= 0.0f)
    {
        return {};
    }

    const auto wideText = deuiDirect2DDetail::utf8ToWide(text);
    if (wideText.empty())
    {
        return {};
    }

    IDWriteTextFormat* format = formatFor(fontSize, family, fontWeight);
    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
    constexpr float unbounded = (std::numeric_limits<float>::max)();
    if (format == nullptr || FAILED(m_factory->CreateTextLayout(
            wideText.data(),
            static_cast<UINT32>(wideText.size()),
            format,
            unbounded,
            unbounded,
            layout.GetAddressOf())))
    {
        return {};
    }
    return layout;
}
