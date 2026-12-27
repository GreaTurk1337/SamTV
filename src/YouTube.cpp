#include "YouTube.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <functional>
#include <objbase.h>
#include <windows.h>
#include <WebView2.h>

static const wchar_t WindowClass[] = L"" APP_NAME "YouTube";

YouTube::YouTube(const QString &folder, QObject *parent) : QObject(parent), m_folder(folder) { connect(&m_process, &QProcess::stateChanged, this, &YouTube::activeChanged); }

YouTube::~YouTube()
{
    m_process.disconnect(this);
    if (active()) {
        close();
        if (!m_process.waitForFinished(3000))
            m_process.kill();
    }
}

void YouTube::open()
{
    if (const HWND window = active() ? FindWindowW(WindowClass, nullptr) : nullptr)
        SetForegroundWindow(window);
    else if (!active())
        m_process.start(QCoreApplication::applicationFilePath(), { "--youtube", m_folder });
}

// Must be the same everywhere; YouTube shows its TV page only to browsers that say they are a TV.
static const wchar_t Agent[] = L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) Cobalt/27.lts.3.1040976-gold (unlike Gecko) v8/13.8.258.54-jit gles Starboard/18, TVBox_DESKTOP_x8664_2026/1.0 (TVBox, Windows) tvbox/1.0";
static const wchar_t Page[] = L"https://www.youtube.com/tv";
static const wchar_t Failed[] = L"<body style='background:#0E2A33;color:#F3F6EE;font:5vh Bahnschrift;margin:12vh 8vw'><h1>YouTube could not be opened</h1>Check the internet connection. Press Esc to go back.";

static HWND s_window;
static ICoreWebView2Controller *s_controller;
static ICoreWebView2 *s_view;
static bool s_failed;

template <class I, class... A> class Callback final : public I
{
public:
    Callback(const IID &iid, std::function<void(A...)> f) : m_iid(iid), m_call(std::move(f)) { }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **out) override
    {
        const bool ok = IsEqualIID(iid, IID_IUnknown) || IsEqualIID(iid, m_iid);
        *out = ok ? this : nullptr;
        if (ok) AddRef();
        return ok ? S_OK : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refs; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG left = --m_refs;
        if (!left) delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE Invoke(A... a) override { m_call(a...); return S_OK; }
private:
    virtual ~Callback() = default;
    ULONG m_refs = 0;  // everything runs on the interface thread
    const IID &m_iid;
    std::function<void(A...)> m_call;
};
#define CALLBACK_FOR(Name, ...) new Callback<ICoreWebView2##Name, __VA_ARGS__>(IID_ICoreWebView2##Name, 

static void quit()
{
    if (s_controller)
        s_controller->Close();  // saves the cookies and ends the browser processes
    s_controller = nullptr;
    QCoreApplication::quit();
}

static void fit()
{
    RECT r;
    GetClientRect(s_window, &r);
    if (s_controller)
        s_controller->put_Bounds(r);
}

static LRESULT CALLBACK proc(HWND window, UINT message, WPARAM w, LPARAM l)
{
    switch (message) {
    case WM_CLOSE: quit(); return 0;
    case WM_SIZE: fit(); return 0;
    case WM_SETFOCUS: if (s_controller) s_controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC); return 0;
    case WM_KEYDOWN: if (w == VK_ESCAPE) quit(); return 0;  // the page is not open yet
    case WM_DISPLAYCHANGE: SetWindowPos(window, nullptr, 0, 0, LOWORD(l), HIWORD(l), SWP_NOZORDER); return 0;
    }
    return DefWindowProcW(window, message, w, l);
}

static void prepare()
{
    ICoreWebView2Settings *settings = nullptr;
    s_view->get_Settings(&settings);
    settings->put_AreDefaultContextMenusEnabled(FALSE);
    settings->put_IsStatusBarEnabled(FALSE);
    settings->put_AreDevToolsEnabled(FALSE);
    settings->put_IsZoomControlEnabled(FALSE);
    ICoreWebView2Settings3 *more = nullptr;
    if (SUCCEEDED(settings->QueryInterface(IID_ICoreWebView2Settings3, reinterpret_cast<void **>(&more)))) {
        more->put_AreBrowserAcceleratorKeysEnabled(FALSE);
        more->put_UserAgent(Agent);
        more->Release();
    }
    settings->Release();

    EventRegistrationToken token;
    s_view->add_WebMessageReceived(CALLBACK_FOR(WebMessageReceivedEventHandler, ICoreWebView2 *, ICoreWebView2WebMessageReceivedEventArgs *)
        [](ICoreWebView2 *, ICoreWebView2WebMessageReceivedEventArgs *) { PostMessageW(s_window, WM_CLOSE, 0, 0); }), &token);  // the only message is "exit"
    s_view->add_NewWindowRequested(CALLBACK_FOR(NewWindowRequestedEventHandler, ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *)
        [](ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *e) { e->put_Handled(TRUE); }), &token);
    s_view->add_ProcessFailed(CALLBACK_FOR(ProcessFailedEventHandler, ICoreWebView2 *, ICoreWebView2ProcessFailedEventArgs *)
        [](ICoreWebView2 *, ICoreWebView2ProcessFailedEventArgs *e) {
            COREWEBVIEW2_PROCESS_FAILED_KIND kind;
            if (SUCCEEDED(e->get_ProcessFailedKind(&kind)) && kind <= COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_UNRESPONSIVE)
                PostMessageW(s_window, WM_CLOSE, 0, 0);
        }), &token);
    s_view->add_NavigationCompleted(CALLBACK_FOR(NavigationCompletedEventHandler, ICoreWebView2 *, ICoreWebView2NavigationCompletedEventArgs *)
        [](ICoreWebView2 *view, ICoreWebView2NavigationCompletedEventArgs *e) {
            BOOL ok = TRUE;
            e->get_IsSuccess(&ok);
            if (!ok && !s_failed) {
                s_failed = true;
                view->NavigateToString(Failed);
            }
        }), &token);
    // The page handles the back key. Holding Esc leaves even when the page does not respond.
    s_controller->add_AcceleratorKeyPressed(CALLBACK_FOR(AcceleratorKeyPressedEventHandler, ICoreWebView2Controller *, ICoreWebView2AcceleratorKeyPressedEventArgs *)
        [](ICoreWebView2Controller *, ICoreWebView2AcceleratorKeyPressedEventArgs *e) {
            static ULONGLONG since;
            UINT key = 0;
            COREWEBVIEW2_KEY_EVENT_KIND kind;
            COREWEBVIEW2_PHYSICAL_KEY_STATUS status;
            e->get_VirtualKey(&key);
            e->get_KeyEventKind(&kind);
            e->get_PhysicalKeyStatus(&status);
            if (key != VK_ESCAPE || kind != COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN)
                return;
            if (!status.WasKeyDown)
                since = GetTickCount64();
            if (s_failed || (status.WasKeyDown && GetTickCount64() - since > 1500))
                PostMessageW(s_window, WM_CLOSE, 0, 0);
        }), &token);

    QFile file(":/qt/qml/TvApp/assets/youtube.js");
    if (!file.open(QIODevice::ReadOnly))
        qFatal("youtube.js is missing");
    const std::wstring script = QString::fromUtf8(file.readAll()).toStdWString();
    // The script has to be registered before the page opens.
    s_view->AddScriptToExecuteOnDocumentCreated(script.c_str(), CALLBACK_FOR(AddScriptToExecuteOnDocumentCreatedCompletedHandler, HRESULT, LPCWSTR)
        [](HRESULT, LPCWSTR) {
            const std::wstring identity = L"{\"userAgent\":\"" + std::wstring(Agent) + L"\",\"userAgentMetadata\":{\"brands\":[{\"brand\":\"TVBox\",\"version\":\"27\"}],"
                L"\"platform\":\"Starboard\",\"platformVersion\":\"18\",\"architecture\":\"x86\",\"model\":\"\",\"mobile\":false}}";
            s_view->CallDevToolsProtocolMethod(L"Emulation.setUserAgentOverride", identity.c_str(), CALLBACK_FOR(CallDevToolsProtocolMethodCompletedHandler, HRESULT, LPCWSTR)
                [](HRESULT result, LPCWSTR) {
                    if (FAILED(result)) qWarning("Could not set the browser identity: %lx", result);
                    if (s_controller) s_view->Navigate(Page);
                }));
        }));
}

int YouTube::run(int argc, char *argv[])
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    QCoreApplication app(argc, argv);
    if (argc < 3)
        return 1;
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW c {};
    c.lpfnWndProc = proc;
    c.hInstance = instance;
    c.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    c.lpszClassName = WindowClass;
    RegisterClassW(&c);
    s_window = CreateWindowExW(0, c.lpszClassName, L"YouTube", WS_POPUP | WS_VISIBLE, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), nullptr, nullptr, instance, nullptr);
    SetForegroundWindow(s_window);
    ShowCursor(FALSE);

    auto fail = [] {
        MessageBoxW(s_window, L"YouTube needs the Microsoft Edge WebView2 Runtime, which was not found.\n\nInstall it with: winget install Microsoft.EdgeWebView2Runtime", L"YouTube", MB_OK);
        return 1;
    };
    using Create = HRESULT(STDAPICALLTYPE *)(PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions *, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *);
    const HMODULE loader = LoadLibraryW(L"WebView2Loader.dll");
    const auto create = loader ? reinterpret_cast<Create>(reinterpret_cast<void *>(GetProcAddress(loader, "CreateCoreWebView2EnvironmentWithOptions"))) : nullptr;
    if (!create)
        return fail();
    if (!GetEnvironmentVariableW(L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", nullptr, 0))
        SetEnvironmentVariableW(L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", L"--autoplay-policy=no-user-gesture-required");
    const std::wstring folder = QDir::toNativeSeparators(app.arguments().at(2)).toStdWString();
    const HRESULT started = create(nullptr, folder.c_str(), nullptr, CALLBACK_FOR(CreateCoreWebView2EnvironmentCompletedHandler, HRESULT, ICoreWebView2Environment *)
        [](HRESULT result, ICoreWebView2Environment *environment) {
            if (FAILED(result)) { qWarning("WebView2 did not start: %lx", result); QCoreApplication::exit(1); return; }
            environment->CreateCoreWebView2Controller(s_window, CALLBACK_FOR(CreateCoreWebView2ControllerCompletedHandler, HRESULT, ICoreWebView2Controller *)
                [](HRESULT result, ICoreWebView2Controller *controller) {
                    if (FAILED(result)) { qWarning("The WebView2 window did not open: %lx", result); QCoreApplication::exit(1); return; }
                    s_controller = controller;
                    s_controller->AddRef();
                    s_controller->get_CoreWebView2(&s_view);
                    ICoreWebView2Controller2 *color = nullptr;
                    if (SUCCEEDED(controller->QueryInterface(IID_ICoreWebView2Controller2, reinterpret_cast<void **>(&color)))) {
                        color->put_DefaultBackgroundColor({ 255, 0, 0, 0 });
                        color->Release();
                    }
                    fit();
                    prepare();
                    s_controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
                }));
        }));
    if (FAILED(started))
        return fail();
    return app.exec();
}
