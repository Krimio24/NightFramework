#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincodec.h>
#include <objbase.h>
#include <wrl.h>
#include <WebView2.h>

#include "night_internal.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <atomic>
#include <functional>
#include <new>
#include <utility>
#include <vector>

using Microsoft::WRL::ComPtr;

template <typename Interface>
class CallbackBase : public Interface {
public:
    explicit CallbackBase(REFIID interface_iid) : interface_iid_(interface_iid) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
        if (!object) return E_POINTER;
        *object = nullptr;
        if (IsEqualIID(iid, IID_IUnknown) || IsEqualIID(iid, interface_iid_)) {
            *object = static_cast<Interface*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++references_;
    }

    ULONG STDMETHODCALLTYPE Release() override {
        ULONG remaining = --references_;
        if (!remaining) delete this;
        return remaining;
    }

protected:
    virtual ~CallbackBase() = default;

private:
    std::atomic<ULONG> references_{1};
    IID interface_iid_;
};

class EnvironmentCreatedHandler final
    : public CallbackBase<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler> {
public:
    explicit EnvironmentCreatedHandler(
        std::function<HRESULT(HRESULT, ICoreWebView2Environment*)> callback)
        : CallbackBase(IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler),
          callback_(std::move(callback)) {}

    HRESULT STDMETHODCALLTYPE Invoke(HRESULT result,
                                     ICoreWebView2Environment* environment) override {
        return callback_(result, environment);
    }

private:
    std::function<HRESULT(HRESULT, ICoreWebView2Environment*)> callback_;
};

class ControllerCreatedHandler final
    : public CallbackBase<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler> {
public:
    explicit ControllerCreatedHandler(
        std::function<HRESULT(HRESULT, ICoreWebView2Controller*)> callback)
        : CallbackBase(IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler),
          callback_(std::move(callback)) {}

    HRESULT STDMETHODCALLTYPE Invoke(HRESULT result,
                                     ICoreWebView2Controller* controller) override {
        return callback_(result, controller);
    }

private:
    std::function<HRESULT(HRESULT, ICoreWebView2Controller*)> callback_;
};

class NavigationCompletedHandler
    : public CallbackBase<ICoreWebView2NavigationCompletedEventHandler> {
public:
    explicit NavigationCompletedHandler(
        std::function<HRESULT(ICoreWebView2*,
                              ICoreWebView2NavigationCompletedEventArgs*)> callback)
        : CallbackBase(IID_ICoreWebView2NavigationCompletedEventHandler),
          callback_(std::move(callback)) {}

    HRESULT STDMETHODCALLTYPE Invoke(
        ICoreWebView2* webview,
        ICoreWebView2NavigationCompletedEventArgs* args) override {
        return callback_(webview, args);
    }

private:
    std::function<HRESULT(ICoreWebView2*,
                          ICoreWebView2NavigationCompletedEventArgs*)> callback_;
};

class CaptureCompletedHandler
    : public CallbackBase<ICoreWebView2CapturePreviewCompletedHandler> {
public:
    explicit CaptureCompletedHandler(std::function<HRESULT(HRESULT)> callback)
        : CallbackBase(IID_ICoreWebView2CapturePreviewCompletedHandler),
          callback_(std::move(callback)) {}

    HRESULT STDMETHODCALLTYPE Invoke(HRESULT result) override {
        return callback_(result);
    }

private:
    std::function<HRESULT(HRESULT)> callback_;
};

struct WebViewSpriteState {
    NightSprite* sprite = nullptr;
    ComPtr<ICoreWebView2Environment> environment;
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> webview;
    HMODULE loader = nullptr;
    bool com_initialized = false;
    bool navigation_complete = false;
    bool capture_in_progress = false;
    int32_t bounds_width = 0;
    int32_t bounds_height = 0;
    std::chrono::steady_clock::time_point next_capture{};
};

static WebViewSpriteState g_state;

static void report_hresult(const char* operation, HRESULT result) {
    std::fprintf(stderr, "[WebView2] %s failed (0x%08lX).\n",
                 operation, static_cast<unsigned long>(result));
}

static bool update_sprite_from_stream(IStream* stream) {
    LARGE_INTEGER start = {};
    HRESULT hr = stream->Seek(start, STREAM_SEEK_SET, nullptr);
    if (FAILED(hr)) {
        report_hresult("rewind captured PNG", hr);
        return false;
    }

    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converter;
    hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                          IID_PPV_ARGS(&factory));
    if (SUCCEEDED(hr)) {
        hr = factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnLoad,
                                              &decoder);
    }
    if (SUCCEEDED(hr)) hr = decoder->GetFrame(0, &frame);

    UINT width = 0;
    UINT height = 0;
    if (SUCCEEDED(hr)) hr = frame->GetSize(&width, &height);
    if (SUCCEEDED(hr)) hr = factory->CreateFormatConverter(&converter);
    if (SUCCEEDED(hr)) {
        hr = converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA,
                                   WICBitmapDitherTypeNone, nullptr, 0.0,
                                   WICBitmapPaletteTypeCustom);
    }
    if (FAILED(hr)) {
        report_hresult("decode captured PNG", hr);
        return false;
    }
    if (!width || !height || width > INT32_MAX || height > INT32_MAX ||
        static_cast<size_t>(width) > SIZE_MAX / static_cast<size_t>(height) / 4u) {
        std::fprintf(stderr, "[WebView2] Captured image dimensions are invalid.\n");
        return false;
    }
    size_t byte_count = static_cast<size_t>(width) * height * 4u;
    if (byte_count > UINT_MAX) {
        std::fprintf(stderr, "[WebView2] Captured image is too large.\n");
        return false;
    }
    std::vector<uint8_t> pixels;
    try {
        pixels.resize(byte_count);
    } catch (const std::bad_alloc&) {
        std::fprintf(stderr, "[WebView2] Could not allocate the captured image buffer.\n");
        return false;
    }
    hr = converter->CopyPixels(nullptr, width * 4u, static_cast<UINT>(byte_count),
                               pixels.data());
    if (FAILED(hr)) {
        report_hresult("copy captured pixels", hr);
        return false;
    }
    if (!night_sprite_set_pixels(g_state.sprite, pixels.data(),
                                 static_cast<int32_t>(width),
                                 static_cast<int32_t>(height))) {
        std::fprintf(stderr, "[WebView2] Could not update the NightSprite pixels.\n");
        return false;
    }
    return true;
}

static void capture_preview() {
    ComPtr<IStream> stream;
    HRESULT hr = CreateStreamOnHGlobal(nullptr, TRUE, &stream);
    if (FAILED(hr)) {
        report_hresult("create capture stream", hr);
        return;
    }
    g_state.capture_in_progress = true;
    auto* completed = new CaptureCompletedHandler(
        [stream](HRESULT result) -> HRESULT {
            g_state.capture_in_progress = false;
            if (FAILED(result)) {
                report_hresult("capture preview", result);
                return S_OK;
            }
            update_sprite_from_stream(stream.Get());
            return S_OK;
        });
    hr = g_state.webview->CapturePreview(
        COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG, stream.Get(), completed);
    completed->Release();
    if (FAILED(hr)) {
        g_state.capture_in_progress = false;
        report_hresult("start capture preview", hr);
    }
}

static void set_webview_bounds() {
    if (!g_state.controller) return;
    int32_t width = std::max(1, night_get_width() * 55 / 100);
    int32_t height = std::max(1, night_get_height());
    if (width == g_state.bounds_width && height == g_state.bounds_height) return;
    RECT bounds = {};
    bounds.right = width;
    bounds.bottom = height;
    HRESULT hr = g_state.controller->put_Bounds(bounds);
    if (FAILED(hr)) {
        report_hresult("resize WebView", hr);
        return;
    }
    g_state.bounds_width = width;
    g_state.bounds_height = height;
}

static void on_init(void*) {
    g_state.sprite = night_sprite_create();
    if (!g_state.sprite) {
        std::fprintf(stderr, "[WebView2] Could not create the NightSprite.\n");
        night_request_close();
        return;
    }

    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr)) {
        report_hresult("initialize COM", hr);
        night_request_close();
        return;
    }
    g_state.com_initialized = true;

    g_state.loader = LoadLibraryW(L"WebView2Loader.dll");
    if (!g_state.loader) {
        report_hresult("load WebView2Loader.dll", HRESULT_FROM_WIN32(GetLastError()));
        night_request_close();
        return;
    }
    using CreateEnvironmentFunction = HRESULT (STDAPICALLTYPE*)(
        PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions*,
        ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*);
    auto create_environment = reinterpret_cast<CreateEnvironmentFunction>(
        GetProcAddress(g_state.loader, "CreateCoreWebView2EnvironmentWithOptions"));
    if (!create_environment) {
        report_hresult("find WebView2 environment entry point",
                       HRESULT_FROM_WIN32(GetLastError()));
        night_request_close();
        return;
    }

    auto* environment_created = new EnvironmentCreatedHandler(
        [](HRESULT result, ICoreWebView2Environment* environment) -> HRESULT {
            if (FAILED(result)) {
                report_hresult("create environment", result);
                night_request_close();
                return S_OK;
            }
            g_state.environment = environment;
            HWND parent = static_cast<HWND>(g_night.native_window);
            auto* controller_created = new ControllerCreatedHandler(
                [](HRESULT controller_result,
                   ICoreWebView2Controller* controller) -> HRESULT {
                    if (FAILED(controller_result)) {
                        report_hresult("create controller", controller_result);
                        night_request_close();
                        return S_OK;
                    }
                    g_state.controller = controller;
                    HRESULT result = g_state.controller->get_CoreWebView2(
                        &g_state.webview);
                    if (FAILED(result)) {
                        report_hresult("get WebView", result);
                        night_request_close();
                        return S_OK;
                    }
                    set_webview_bounds();
                    result = g_state.controller->put_IsVisible(TRUE);
                    if (FAILED(result)) {
                        report_hresult("show WebView", result);
                        night_request_close();
                        return S_OK;
                    }
                    auto* navigation_completed = new NavigationCompletedHandler(
                        [](ICoreWebView2*,
                           ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
                            BOOL succeeded = FALSE;
                            HRESULT result = args->get_IsSuccess(&succeeded);
                            if (FAILED(result)) {
                                report_hresult("read navigation result", result);
                                return S_OK;
                            }
                            if (!succeeded) {
                                std::fprintf(stderr,
                                    "[WebView2] Navigation to Google did not complete successfully.\n");
                                return S_OK;
                            }
                            g_state.navigation_complete = true;
                            g_state.next_capture = std::chrono::steady_clock::now();
                            return S_OK;
                        });
                    result = g_state.webview->add_NavigationCompleted(
                        navigation_completed, nullptr);
                    navigation_completed->Release();
                    if (FAILED(result)) {
                        report_hresult("register navigation callback", result);
                        night_request_close();
                        return S_OK;
                    }
                    result = g_state.webview->Navigate(L"https://www.google.com");
                    if (FAILED(result)) {
                        report_hresult("navigate to Google", result);
                        night_request_close();
                    }
                    return S_OK;
                });
            HRESULT create_result =
                g_state.environment->CreateCoreWebView2Controller(parent, controller_created);
            controller_created->Release();
            if (FAILED(create_result)) {
                report_hresult("start controller creation", create_result);
                night_request_close();
            }
            return S_OK;
        });
    hr = create_environment(
        nullptr, nullptr, nullptr, environment_created);
    environment_created->Release();
    if (FAILED(hr)) {
        report_hresult("start environment creation", hr);
        night_request_close();
    }
}

static void on_update(float, void*) {
    set_webview_bounds();
    if (!g_state.navigation_complete || g_state.capture_in_progress ||
        std::chrono::steady_clock::now() < g_state.next_capture) {
        return;
    }
    g_state.next_capture = std::chrono::steady_clock::now() +
                           std::chrono::milliseconds(500);
    capture_preview();
}

static void on_render(void*) {
    night_app_clear(night_rgba(24, 28, 38, 255));
    if (!g_state.sprite || g_state.sprite->width <= 0 || g_state.sprite->height <= 0) return;
    int32_t webview_width = night_get_width() * 55 / 100;
    int32_t preview_width = night_get_width() - webview_width - 24;
    int32_t preview_height = night_get_height() - 24;
    if (preview_width <= 0 || preview_height <= 0) return;
    float scale_x = static_cast<float>(preview_width) / g_state.sprite->width;
    float scale_y = static_cast<float>(preview_height) / g_state.sprite->height;
    float scale = std::min(scale_x, scale_y);
    night_sprite_set_scale(g_state.sprite, scale, scale);
    night_sprite_set_position(g_state.sprite, static_cast<float>(webview_width + 12), 12.0f);
    night_sprite_draw(g_state.sprite);
}

static void on_shutdown(void*) {
    g_state.controller.Reset();
    g_state.webview.Reset();
    g_state.environment.Reset();
    if (g_state.loader) {
        FreeLibrary(g_state.loader);
        g_state.loader = nullptr;
    }
    night_sprite_destroy(g_state.sprite);
    g_state.sprite = nullptr;
    if (g_state.com_initialized) {
        CoUninitialize();
        g_state.com_initialized = false;
    }
}

int main() {
    NightConfig config = night_default_config();
    config.title = "NightFramework - WebView Sprite (Windows)";
    config.width = 1200;
    config.height = 720;
    NightGameCallbacks callbacks = {};
    callbacks.on_init = on_init;
    callbacks.on_update = on_update;
    callbacks.on_render = on_render;
    callbacks.on_shutdown = on_shutdown;
    return night_run_game(&config, &callbacks);
}
