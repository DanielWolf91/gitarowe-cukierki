#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include <BinaryData.h>
#include <StudioAssets.h>
#include <cstring>

namespace gc::desktop {

class StudioView final : public juce::WebBrowserComponent {
public:
    using Handler = std::function<void(const juce::var&)>;

    explicit StudioView(Handler handler)
        : WebBrowserComponent(makeOptions().withEventListener("studioCommand", std::move(handler))) {}

    static bool isSupported() { return areOptionsSupported(makeOptions()); }
    void load() { goToURL(getResourceProviderRoot()); }

    bool pageAboutToLoad(const juce::String& url) override {
        return url == getResourceProviderRoot() || url == getResourceProviderRoot() + "chain-editor.html"
               || url == "about:blank";
    }

    void newWindowAttemptingToLoad(const juce::String&) override {}

private:
    static Resource resource(const void* data, int size, const char* mime) {
        std::vector<std::byte> bytes(static_cast<std::size_t>(size));
        std::memcpy(bytes.data(), data, bytes.size());
        return {std::move(bytes), mime};
    }

    static std::optional<Resource> serve(const juce::String& path) {
        if (path == "/") {
            const auto html = juce::String::fromUTF8(StudioAssets::uimockup_html, StudioAssets::uimockup_htmlSize)
                .replace("<script src=\"https://www.gstatic.com/antigravity/web/dev/tailwindcss.min.js\"></script>",
                         "<meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'; script-src 'self' 'unsafe-inline'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; frame-src 'self'\">"
                         "<link rel=\"stylesheet\" href=\"studio.css\">")
                .replace("</body>", "<script src=\"studio-bridge.js\"></script></body>");
            return resource(html.toRawUTF8(), static_cast<int>(html.getNumBytesAsUTF8()), "text/html; charset=utf-8");
        }
        if (path == "/chain-editor.html")
            return resource(StudioAssets::signalchaineditormockup_html, StudioAssets::signalchaineditormockup_htmlSize,
                            "text/html; charset=utf-8");
        if (path == "/studio.css")
            return resource(StudioAssets::studio_css, StudioAssets::studio_cssSize, "text/css");
        if (path == "/studio-bridge.js")
            return resource(StudioAssets::studiobridge_js, StudioAssets::studiobridge_jsSize, "text/javascript");
        if (path == "/assets/gc_effects.png")
            return resource(StudioAssets::gc_effects_png, StudioAssets::gc_effects_pngSize, "image/png");
        if (path == "/assets/gc_speaker_cab.jpg")
            return resource(DesktopArt::gc_speaker_cab_jpg, DesktopArt::gc_speaker_cab_jpgSize, "image/jpeg");
        if (path == "/assets/gc_amp_head.jpg")
            return resource(DesktopArt::gc_amp_head_jpg, DesktopArt::gc_amp_head_jpgSize, "image/jpeg");
        return std::nullopt;
    }

    static Options makeOptions() {
        return Options{}.withBackend(Options::Backend::webview2)
            .withWinWebView2Options(Options::WinWebView2{}
                .withUserDataFolder(juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                    .getChildFile("Gitarowe Cukierki").getChildFile("WebView2"))
                .withStatusBarDisabled().withBuiltInErrorPageDisabled())
            .withKeepPageLoadedWhenBrowserIsHidden()
            .withNativeIntegrationEnabled()
            .withResourceProvider(serve);
    }
};

} // namespace gc::desktop
