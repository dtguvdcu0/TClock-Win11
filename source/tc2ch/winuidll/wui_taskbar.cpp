// Native vertical taskbar reservation through XAML diagnostics. Subscription is
// gated on the private cache-release capability verified on the native taskbar.
// Each diagnostics session loads a private shadow copy. Diagnostics may retain
// its loader reference after unadvise; the normal renderer DLL remains replaceable.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "wui_taskbar.h"
#include "../common/clock_relayout.h"
#include <ocidl.h>
#include <xamlom.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <memory>
#include <new>
#include <string>
#include <unordered_map>
#include <vector>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Composition.h>
#include <weakreference.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Data.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Media.Imaging.h>
#include <winrt/Windows.Storage.Streams.h>
#include <windows.ui.xaml.hosting.desktopwindowxamlsource.h>
#pragma comment(lib, "windowsapp.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(linker, "/EXPORT:DllGetClassObject,PRIVATE")
#pragma comment(linker, "/EXPORT:DllCanUnloadNow,PRIVATE")
#pragma comment(linker, "/EXPORT:WuiConfigureTaskbar,PRIVATE")

namespace {
using namespace winrt::Windows::UI::Xaml;
using winrt::Windows::UI::Core::CoreDispatcher;
using winrt::Windows::UI::Core::CoreDispatcherPriority;
using Inspectable = winrt::Windows::Foundation::IInspectable;
const CLSID kTaskbar = {0xb54cf279,0x1fd7,0x4262,{0x9e,0x37,0x6a,0x64,0xe6,0x62,0xe0,0x92}};
std::atomic<long> g_objects{0};
SRWLOCK g_configLock = SRWLOCK_INIT;
std::wstring g_sessionData;
bool g_configured = false, g_configClaimed = false;

bool wui_take_config(std::wstring& data) {
    AcquireSRWLockExclusive(&g_configLock);
    if (!g_configured || g_configClaimed) {
        ReleaseSRWLockExclusive(&g_configLock); return false;
    }
    try { data = g_sessionData; g_configClaimed = true; }
    catch (...) { ReleaseSRWLockExclusive(&g_configLock); throw; }
    ReleaseSRWLockExclusive(&g_configLock); return true;
}

struct Log {
    HANDLE file = INVALID_HANDLE_VALUE;
    SRWLOCK lock = SRWLOCK_INIT;
    DWORD bytes = 0;
    ~Log() { if (file != INVALID_HANDLE_VALUE) CloseHandle(file); }
    void Open(const wchar_t* path) {
        file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
            CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            WORD bom = 0xfeff; DWORD count;
            WriteFile(file, &bom, sizeof(bom), &count, nullptr);
        }
    }
    void Write(const wchar_t* format, ...) {
        wchar_t line[1024]; va_list args; va_start(args, format);
        int length = _vsnwprintf_s(line, _countof(line), _TRUNCATE, format, args);
        va_end(args);
        if (length < 0) length = static_cast<int>(wcslen(line));
        AcquireSRWLockExclusive(&lock);
        if (file != INVALID_HANDLE_VALUE && bytes < 262144) {
            DWORD count;
            WriteFile(file, line, static_cast<DWORD>(length * sizeof(wchar_t)), &count, nullptr);
            bytes += count;
        }
        ReleaseSRWLockExclusive(&lock);
    }
};

enum class DockEdge { Unknown, Left, Top, Right, Bottom };
DockEdge wui_get_edge(HWND shell) {
    RECT task{}; MONITORINFO monitor{}; monitor.cbSize = sizeof(monitor);
    if (!GetWindowRect(shell, &task) || !GetMonitorInfoW(
        MonitorFromWindow(shell, MONITOR_DEFAULTTONEAREST), &monitor)) return DockEdge::Unknown;
    if (task.bottom - task.top > task.right - task.left) {
        return static_cast<long long>(task.left) + task.right <
            static_cast<long long>(monitor.rcMonitor.left) + monitor.rcMonitor.right
            ? DockEdge::Left : DockEdge::Right;
    }
    return static_cast<long long>(task.top) + task.bottom <
        static_cast<long long>(monitor.rcMonitor.top) + monitor.rcMonitor.bottom
        ? DockEdge::Top : DockEdge::Bottom;
}

bool wui_check_windows(HWND shell, HWND clock) {
    DWORD shellPid = 0, clockPid = 0;
    if (!IsWindow(shell) || !IsWindow(clock)) return false;
    GetWindowThreadProcessId(shell, &shellPid);
    GetWindowThreadProcessId(clock, &clockPid);
    return shellPid == GetCurrentProcessId() && clockPid == shellPid &&
        GetAncestor(clock, GA_ROOT) == shell;
}
double wui_measure_slot(HWND shell, HWND clock) {
    RECT task{}, area{};
    if (!wui_check_windows(shell, clock) || !IsWindowVisible(shell) || !IsWindowVisible(clock) ||
        !GetWindowRect(shell, &task) || !GetWindowRect(clock, &area)) return 0;
    if (task.bottom - task.top <= task.right - task.left ||
        area.left < task.left - 2 || area.right > task.right + 2 ||
        area.top < task.top || area.bottom > task.bottom || area.bottom <= area.top) return 0;
    return static_cast<double>(area.bottom - area.top);
}

// The lease and all local-value operations belong to the captured UI dispatcher.
// Only a weak element reference survives between operations or tree generations.
template<typename T> struct PropertyLease {
    Inspectable local{nullptr};
    T baseline{}, written{};
    bool owned = false, unset = false;
    bool Changed(FrameworkElement const& element, DependencyProperty const& property) const {
        return element.GetBindingExpression(property) ||
            (owned && winrt::unbox_value<T>(element.GetValue(property)) != written);
    }
    HRESULT Write(FrameworkElement const& element, DependencyProperty const& property, T desired) {
        if (owned && written == desired) return S_OK;
        if (!owned) {
            local = element.ReadLocalValue(property);
            unset = local == DependencyProperty::UnsetValue();
            baseline = winrt::unbox_value<T>(element.GetValue(property));
        }
        written = desired; owned = true;
        element.SetValue(property, winrt::box_value(written));
        return winrt::unbox_value<T>(element.GetValue(property)) == written ? S_OK : E_FAIL;
    }
    HRESULT Restore(FrameworkElement const& element, DependencyProperty const& property) {
        if (!owned) return S_OK;
        if (Changed(element, property)) { Clear(); return S_FALSE; }
        if (unset) element.ClearValue(property); else element.SetValue(property, local);
        if (winrt::unbox_value<T>(element.GetValue(property)) != baseline ||
            (unset && element.ReadLocalValue(property) != DependencyProperty::UnsetValue())) return E_FAIL;
        Clear(); return S_OK;
    }
    void Clear() { local = nullptr; owned = false; }
};
struct Lease {
    winrt::weak_ref<FrameworkElement> target;
    PropertyLease<Thickness> margin;
    HWND shell = nullptr, clock = nullptr, bridge = nullptr, tray = nullptr;
    HANDLE published = nullptr;
    double contentDelta = 0, marginScale = 0;
    bool bottomSlot = false;
    bool baselineKnown = false;
    bool anchorOwned = false, conflict = false, restoring = false;
    DockEdge edge = DockEdge::Unknown;

    bool ContentEdge(FrameworkElement const& element, double& edgeY) {
        RECT task{}, host{}, native{};
        if (!IsWindow(bridge) || !IsWindow(tray) || GetAncestor(bridge, GA_ROOT) != shell ||
            GetAncestor(tray, GA_ROOT) != shell || !GetWindowRect(shell, &task) ||
            !GetWindowRect(bridge, &host) || !GetWindowRect(tray, &native)) return false;
        if (task.bottom - task.top <= task.right - task.left ||
            !element.IsLoaded() || element.Visibility() != Visibility::Visible ||
            element.ActualWidth() <= 0 || element.ActualHeight() <= 0) return false;
        auto root = element.XamlRoot();
        auto parent = Media::VisualTreeHelper::GetParent(element).try_as<FrameworkElement>();
        if (!root || !parent || !parent.IsLoaded() || parent.Visibility() != Visibility::Visible) return false;
        double scale = root.RasterizationScale();
        if (!std::isfinite(scale) || scale <= 0) return false;
        auto size = root.Size();
        if (size.Height <= size.Width ||
            std::abs(size.Width * scale - (host.right - host.left)) > 2 ||
            std::abs(size.Height * scale - (host.bottom - host.top)) > 2) return false;
        auto position = parent.TransformToVisual(nullptr).TransformPoint({0, 0});
        double bottom = (position.Y + parent.ActualHeight()) * scale + host.top;
        if (!std::isfinite(bottom) || std::abs(bottom - native.bottom) > 2 ||
            std::abs(parent.ActualWidth() * scale - (native.right - native.left)) > 2) return false;
        float localY = bottomSlot ? static_cast<float>(element.ActualHeight()) : 0.0f;
        edgeY = element.TransformToVisual(nullptr).TransformPoint({0, localY}).Y * scale + host.top - task.top;
        return std::isfinite(edgeY);
    }
    HRESULT Publish(FrameworkElement const& element, Log& log) {
        if (!wui_check_windows(shell, clock)) return S_FALSE;
        HANDLE current = GetPropW(clock, WUI_TASKBAR_ANCHOR_PROPERTY);
        if ((anchorOwned && current != published) || (!anchorOwned && current)) {
            anchorOwned = false; conflict = true;
            log.Write(L"anchor-conflict\tno-overwrite\r\n"); return S_FALSE;
        }
        double content = 0; RECT task{};
        if (!ContentEdge(element, content) || !GetWindowRect(shell, &task)) return bottomSlot ? S_FALSE : E_PENDING;
        auto root = element.XamlRoot();
        double scale = root ? root.RasterizationScale() : 0;
        if (!std::isfinite(scale) || scale <= 0) return E_FAIL;
        double position = bottomSlot ? task.bottom - task.top : content - contentDelta * scale;
        RECT area{};
        if (!GetWindowRect(clock, &area) || !std::isfinite(position) ||
            position < area.bottom - area.top || position > task.bottom - task.top) return E_PENDING;
        if (bottomSlot && std::lround(content) > position - (area.bottom - area.top)) return S_FALSE;
        HANDLE value = reinterpret_cast<HANDLE>(static_cast<INT_PTR>(std::lround(position)) + 1);
        if (current != value) {
            if (!SetPropW(clock, WUI_TASKBAR_ANCHOR_PROPERTY, value)) return HRESULT_FROM_WIN32(GetLastError());
            PostMessageW(clock, WM_COMMAND, CLOCKM_REQUEST_RECOVERY, CLKR_RELAYOUT_ONLY);
            log.Write(L"anchor-published\ty=%lld\r\n", static_cast<long long>(reinterpret_cast<INT_PTR>(value) - 1));
        }
        published = value; anchorOwned = true; return S_OK;
    }
    HRESULT ReleaseAnchor(Log& log) {
        if (!anchorOwned) return S_OK;
        if (!wui_check_windows(shell, clock)) { anchorOwned = false; return S_OK; }
        if (GetPropW(clock, WUI_TASKBAR_ANCHOR_PROPERTY) != published) {
            anchorOwned = false; conflict = true; return S_FALSE;
        }
        if (RemovePropW(clock, WUI_TASKBAR_ANCHOR_PROPERTY) != published) return E_FAIL;
        if (bottomSlot) PostMessageW(clock, WM_COMMAND, CLOCKM_REQUEST_RECOVERY, CLKR_RELAYOUT_ONLY);
        anchorOwned = false; log.Write(L"anchor-removed\r\n"); return S_OK;
    }
    HRESULT Restore(Log& log, bool settle = true, bool boundary = false) {
        auto element = target.get();
        if (element && !element.Dispatcher().HasThreadAccess()) return RPC_E_WRONG_THREAD;
        restoring = true;
        if (!element) margin.Clear();
        else {
            bool hadLease = margin.owned;
            HRESULT result = margin.Restore(element, FrameworkElement::MarginProperty());
            if (FAILED(result)) return result;
            if (result == S_FALSE) { conflict = true; log.Write(L"restore-external-change\tno-overwrite\r\n"); }
            if (hadLease && result == S_OK) log.Write(L"restored\tmargin=%.3f\ttid=%lu\r\n",
                bottomSlot ? element.Margin().Bottom : element.Margin().Top, GetCurrentThreadId());
        }
        // A horizontal tray cannot settle to a vertical anchor during renderer shutdown.
        DockEdge currentEdge = settle && !bottomSlot ? wui_get_edge(shell) : DockEdge::Unknown;
        bool settleVertical = currentEdge == DockEdge::Left || currentEdge == DockEdge::Right;
        if (settleVertical && (anchorOwned || (boundary && baselineKnown)) && !conflict && element && wui_check_windows(shell, clock) &&
            IsWindow(tray) && IsWindow(bridge)) {
            HRESULT result = Publish(element, log);
            // A transitional XAML placement must never overwrite a valid anchor.
            // The native tray can still finish restoring to the last published value.
            if (FAILED(result) && (result != E_PENDING || !anchorOwned)) return result;
            if (result == S_OK || (result == E_PENDING && anchorOwned)) {
                RECT task{}, native{};
                if (!GetWindowRect(shell, &task) || !GetWindowRect(tray, &native)) return E_FAIL;
                auto anchor = reinterpret_cast<INT_PTR>(published) - 1;
                if (std::abs(static_cast<long long>(native.top - task.top) - anchor) > 1) return E_PENDING;
            }
        }
        HRESULT result = ReleaseAnchor(log);
        if (FAILED(result)) return result;
        restoring = false; return conflict ? S_FALSE : S_OK;
    }
    HRESULT ChangeEdge(DockEdge next, Log& log) {
        if (edge == next) return S_OK;
        // Preserve the unreserved content offset until native layout has consumed
        // the restored margin. A moved tray may still expose the previous lease.
        bool vertical = next == DockEdge::Left || next == DockEdge::Right;
        HRESULT result = Restore(log, vertical, vertical);
        if (FAILED(result)) return result;
        margin.Clear(); conflict = false;
        log.Write(L"edge-change\tprevious=%d\tnext=%d\r\n", static_cast<int>(edge), static_cast<int>(next));
        edge = next; return S_OK;
    }
    HRESULT Update(double pixels, Log& log) {
        auto element = target.get();
        if (!element) return Restore(log);
        if (!element.Dispatcher().HasThreadAccess()) return RPC_E_WRONG_THREAD;
        if (edge != DockEdge::Left && edge != DockEdge::Right) return Restore(log, false);
        if (pixels <= 0 || restoring) return Restore(log);
        if (conflict) return S_FALSE;
        auto property = FrameworkElement::MarginProperty();
        if (margin.Changed(element, property)) {
            bool hadLease = margin.owned;
            HRESULT result = Restore(log);
            if (hadLease) conflict = true;
            return FAILED(result) ? result : S_FALSE;
        }
        auto root = element.XamlRoot(); RECT task{}, native{};
        double scale = root ? root.RasterizationScale() : 0;
        if (!std::isfinite(scale) || scale <= 0 || !std::isfinite(pixels) ||
            !GetWindowRect(shell, &task) || pixels >= task.bottom - task.top) return Restore(log);
        if (margin.owned && scale != marginScale) return Restore(log);
        if (!bottomSlot && !anchorOwned) {
            double content = 0;
            if (!IsWindow(tray) || GetAncestor(tray, GA_ROOT) != shell ||
                !GetWindowRect(tray, &native) || !ContentEdge(element, content)) return S_FALSE;
            contentDelta = (content - (native.top - task.top)) / scale;
            baselineKnown = true;
        }
        if (!bottomSlot) {
            // The middle position tracks the unreserved top of the notification content.
            HRESULT result = Publish(element, log);
            if (result != S_OK) return margin.owned ? Restore(log) : result;
        }
        Thickness desired = margin.owned ? margin.baseline : element.Margin();
        // XAML stores Thickness components as float; retain exact lease ownership after readback.
        double& side = bottomSlot ? desired.Bottom : desired.Top;
        side = static_cast<float>(side + pixels / scale);
        bool unchanged = margin.owned && margin.written == desired;
        HRESULT result = margin.Write(element, property, desired);
        if (FAILED(result)) return result;
        marginScale = scale;
        if (!unchanged) log.Write(L"applied\tpixels=%.3f\tscale=%.6f\tmargin=%.3f\ttid=%lu\r\n",
            pixels, scale, side, GetCurrentThreadId());
        if (bottomSlot) {
            // Publish only after the arranged content leaves the full clock height free.
            result = Publish(element, log);
            if (result == S_FALSE && anchorOwned) {
                HRESULT released = ReleaseAnchor(log);
                if (FAILED(released)) return released;
            }
            return result;
        }
        return S_OK;
    }
    void Clear() {
        target = {}; margin.Clear(); shell = clock = bridge = tray = nullptr;
        published = nullptr; anchorOwned = conflict = restoring = baselineKnown = false;
        contentDelta = marginScale = 0; edge = DockEdge::Unknown;
    }
};
// Diagnostics retain reported objects beyond native-window destruction unless their
// cache references are returned. This private capability is required before Advise.
// ABI reference: https://github.com/ramensoftware/windhawk-mods/blob/main/mods/windows-11-taskbar-styler.wh.cpp
static constexpr GUID kCacheHooks = {0x735941a2,0x3ee3,0x495a,{0x8d,0xa9,0x97,0x26,0x27,0x00,0x30,0x75}};
struct CacheHooks : IUnknown { virtual HRESULT STDMETHODCALLTYPE UnregisterInstance(InstanceHandle) = 0; };
using CacheQueue = winrt::Windows::System::DispatcherQueue;
struct CacheEntry { winrt::weak_ref<Inspectable> weak; Inspectable held{nullptr}; unsigned long long sequence = 0; };
struct CacheThread {
    CacheQueue dispatcher{nullptr};
    std::unordered_map<InstanceHandle, CacheEntry> pending;
    ULONGLONG changed = 0;
    DWORD thread = 0;
    bool queued = false;
};
struct Node { InstanceHandle parent = 0; std::wstring type; winrt::weak_ref<Inspectable> weak; };

// Native clock images handed from the original module to the session's shadow copy.
// Both are copies of this file. The block and its pixels live on the process heap
// and are freed by whichever side releases the last reference. Frame 0 belongs to
// the main taskbar; the others to secondary taskbars, keyed by the taskbar window.
// The secondary count matches the clock module's MAX_SUBSCREEN.
constexpr int kNativeFrames = 1 + 8;
struct NativeFrame {
    HWND taskbar, target;
    unsigned long long serial;
    BYTE* pixels; // Premultiplied BGRA, top-down rows.
    SIZE_T capacity;
    LONG width, height;
};
struct NativeChannel {
    LONG refs;
    SRWLOCK lock;
    HANDLE wake;
    unsigned long long serial; // Last serial given to any frame.
    NativeFrame frames[kNativeFrames];
};
struct NativeSnapshot {
    bool present = false;
    HWND target = nullptr;
    unsigned long long serial = 0;
    LONG width = 0, height = 0;
    std::vector<BYTE> pixels;
};
NativeChannel* wui_create_channel() {
    auto channel = static_cast<NativeChannel*>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(NativeChannel)));
    if (!channel) return nullptr;
    channel->refs = 1; InitializeSRWLock(&channel->lock);
    channel->wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!channel->wake) { HeapFree(GetProcessHeap(), 0, channel); return nullptr; }
    return channel;
}
void wui_release_channel(NativeChannel* channel) {
    if (channel && !InterlockedDecrement(&channel->refs)) {
        for (auto& frame : channel->frames) if (frame.pixels) HeapFree(GetProcessHeap(), 0, frame.pixels);
        CloseHandle(channel->wake); HeapFree(GetProcessHeap(), 0, channel);
    }
}
// The main frame for no taskbar. Pixels are copied only when the serial differs
// from the one already held.
NativeSnapshot wui_read_channel(NativeChannel* channel, HWND taskbar, unsigned long long held) {
    NativeSnapshot snapshot;
    if (!channel) return snapshot;
    AcquireSRWLockShared(&channel->lock);
    try {
        const NativeFrame* frame = taskbar ? nullptr : &channel->frames[0];
        for (int i = 1; taskbar && !frame && i < kNativeFrames; ++i)
            if (channel->frames[i].taskbar == taskbar) frame = &channel->frames[i];
        if (frame && frame->serial) {
            snapshot.present = true; snapshot.target = frame->target; snapshot.serial = frame->serial;
            if (snapshot.serial != held && frame->pixels) {
                snapshot.width = frame->width; snapshot.height = frame->height;
                snapshot.pixels.assign(frame->pixels,
                    frame->pixels + static_cast<SIZE_T>(frame->width) * frame->height * 4);
            }
        }
    } catch (...) { snapshot = NativeSnapshot{}; }
    ReleaseSRWLockShared(&channel->lock);
    return snapshot;
}
// A local value written over the shell's own; restoration returns exactly that local value.
struct LocalLease {
    Inspectable local{nullptr};
    bool owned = false;
    // replaced: the shell set its own value over ours, which becomes the value to restore.
    void Write(FrameworkElement const& element, DependencyProperty const& property, Inspectable const& value,
        bool replaced = false) {
        if (!owned || replaced) { local = element.ReadLocalValue(property); owned = true; }
        element.SetValue(property, value);
    }
    void Restore(FrameworkElement const& element, DependencyProperty const& property) {
        if (!owned) return;
        if (local == DependencyProperty::UnsetValue()) element.ClearValue(property);
        else element.SetValue(property, local);
        local = nullptr; owned = false;
    }
};
struct NativeBlock {
    winrt::weak_ref<FrameworkElement> element;
    int64_t token = 0;
    LocalLease visibility;
};
struct Candidate {
    winrt::weak_ref<FrameworkElement> target;
    CoreDispatcher dispatcher{nullptr};
    HWND bridge = nullptr;
    InstanceHandle handle = 0;
    unsigned long long generation = 0;
};

class Taskbar final : public IObjectWithSite, public IVisualTreeServiceCallback2 {
    std::atomic<ULONG> refs{1};
    std::atomic<bool> stopping{false};
    SRWLOCK treeLock = SRWLOCK_INIT;
    IXamlDiagnostics* diagnostics = nullptr;
    IVisualTreeService* service = nullptr;
    CacheHooks* cacheHooks = nullptr;
    std::unordered_map<DWORD, std::shared_ptr<CacheThread>> cacheThreads;
    unsigned long long cacheSequence = 0, cacheCallbacks = 0;
    std::atomic<unsigned> cacheActions{0};
    std::atomic<bool> cacheFailed{false};
    std::unordered_map<InstanceHandle, Node> nodes;
    Candidate candidate;
    Lease lease;
    CoreDispatcher active{nullptr};
    HANDLE stop = nullptr, done = nullptr, failed = nullptr, ready = nullptr, actionDone = nullptr;
    HWND shell = nullptr, clock = nullptr;
    HMODULE module = nullptr;
    std::atomic<HRESULT> actionResult{E_PENDING};
    bool actionPending = false;
    Log log;
    // Native clock mode, one slot per taskbar: slot 0 is the main taskbar, the others
    // are secondary taskbars. The taskbar, found elements and dispatcher are written
    // under treeLock by the reporting UI thread; blocks, data and published bounds
    // belong to that dispatcher; held serials belong to the worker.
    struct NativeSlot {
        HWND taskbar = nullptr;
        winrt::weak_ref<FrameworkElement> found[2];
        InstanceHandle handles[2] = {};
        CoreDispatcher dispatcher{nullptr};
        HWND bridge = nullptr;
        NativeBlock blocks[2];
        NativeSnapshot data;
        unsigned long long drawn = 0;
        winrt::weak_ref<Controls::Panel> panel;
        Controls::Image image{nullptr};
        Media::Imaging::WriteableBitmap bitmap{nullptr};
        // The frame's last pixel column, stretched over the hover plate left of the bell.
        Controls::Canvas edgeHost{nullptr};
        winrt::weak_ref<Controls::Panel> edgePanel;
        Controls::Image edge{nullptr};
        Media::Imaging::WriteableBitmap edgeBitmap{nullptr};
        HWND rectTarget = nullptr;
        UINT_PTR rect = 0;
        HWND heldTaskbar = nullptr;
        unsigned long long held = 0;
        // Side taskbar: the shell clock button whose minimum height carries the frame height.
        winrt::weak_ref<FrameworkElement> tall;
        LocalLease tallHeight;
        // Side taskbar: the shell row that holds the clock and the bell, stacked while we draw.
        winrt::weak_ref<Controls::StackPanel> row;
        LocalLease rowOrientation;
    };
    bool nativeMode = false;
    NativeChannel* nativeChannel = nullptr;
    NativeSlot nativeSlots[kNativeFrames];
    HANDLE nativeDone = nullptr;
    // Set when the shell clock elements change; the worker then applies at once.
    std::atomic<bool> nativeDirty{false};
    std::atomic<HRESULT> nativeResult{S_OK};
    HRESULT nativeLogged = S_OK;

    // Called on the reporting UI thread under treeLock. A clock belongs to the main
    // taskbar or to a secondary taskbar by the root window of its XAML island.
    void NativeSelect(int index, InstanceHandle handle) {
        InstanceHandle cursor = handle, root = 0;
        for (unsigned depth = 0; cursor && depth < 48; ++depth) {
            auto found = nodes.find(cursor); if (found == nodes.end()) return;
            if (found->second.type == L"Windows.UI.Xaml.Hosting.DesktopWindowXamlSource") { root = cursor; break; }
            cursor = found->second.parent;
        }
        auto rootObject = root ? nodes[root].weak.get() : nullptr;
        if (!rootObject) return;
        HWND bridge = nullptr;
        winrt::check_hresult(rootObject.as<IDesktopWindowXamlSourceNative>()->get_WindowHandle(&bridge));
        HWND taskbar = GetAncestor(bridge, GA_ROOT);
        int slot = taskbar == shell ? 0 : -1;
        wchar_t name[32];
        if (slot < 0 && taskbar && GetClassNameW(taskbar, name, ARRAYSIZE(name)) &&
            wcscmp(name, L"Shell_SecondaryTrayWnd") == 0) {
            for (int i = 1; slot < 0 && i < kNativeFrames; ++i) if (nativeSlots[i].taskbar == taskbar) slot = i;
            for (int i = 1; slot < 0 && i < kNativeFrames; ++i) if (!nativeSlots[i].taskbar) slot = i;
        }
        if (slot < 0) return;
        auto element = Inspect(handle).as<FrameworkElement>();
        auto& state = nativeSlots[slot];
        state.taskbar = taskbar;
        state.found[index] = winrt::make_weak(element);
        state.handles[index] = handle;
        state.dispatcher = element.Dispatcher();
        state.bridge = bridge;
        nativeDirty = true;
        log.Write(L"native-found\tslot=%d\tindex=%d\thandle=%llu\ttaskbar=0x%p\ttid=%lu\r\n",
            slot, index, handle, taskbar, GetCurrentThreadId());
    }
    void NativeRestore(NativeBlock& block) {
        if (auto element = block.element.get()) {
            if (block.token) element.UnregisterPropertyChangedCallback(UIElement::VisibilityProperty(), block.token);
            block.visibility.Restore(element, UIElement::VisibilityProperty());
        }
        block = NativeBlock{};
    }
    // The shell shows its clock text again on its updates; it is collapsed again at once.
    // A value the shell wrote over ours becomes the value to restore.
    void NativeHide(int slot, int index, FrameworkElement const& element) {
        auto& block = nativeSlots[slot].blocks[index];
        if (!block.token) {
            block.token = element.RegisterPropertyChangedCallback(UIElement::VisibilityProperty(),
                [this, slot, index](DependencyObject const& sender, DependencyProperty const&) {
                    if (!nativeSlots[slot].blocks[index].visibility.owned ||
                        sender.as<UIElement>().Visibility() == Visibility::Collapsed) return;
                    AddRef();
                    try {
                        sender.Dispatcher().RunAsync(CoreDispatcherPriority::High, [this, slot, index] {
                            try {
                                auto& again = nativeSlots[slot].blocks[index];
                                if (auto target = again.element.get(); target && again.visibility.owned)
                                    NativeHide(slot, index, target);
                            } catch (...) {}
                            Release();
                        });
                    } catch (...) { Release(); }
                });
        }
        auto local = element.ReadLocalValue(UIElement::VisibilityProperty());
        bool ours = winrt::unbox_value_or<Visibility>(local, Visibility::Visible) == Visibility::Collapsed;
        if (block.visibility.owned && ours && element.Visibility() == Visibility::Collapsed) return;
        block.visibility.Write(element, UIElement::VisibilityProperty(),
            winrt::box_value(Visibility::Collapsed), block.visibility.owned && !ours);
    }
    // A wide side taskbar shows the notification bell beside the clock, in a centred row.
    // The clock frame is as wide as the taskbar, so the bell is moved below the clock: the
    // row is stacked vertically while the frame is shown. A row that is not a stack panel
    // stays as it is.
    void NativeStack(NativeSlot& state, FrameworkElement const& button) {
        if (state.row.get()) return;
        FrameworkElement own{nullptr};
        DependencyObject child = state.image;
        for (int depth = 0; depth < 16 && child && child != button; ++depth) {
            auto parent = Media::VisualTreeHelper::GetParent(child);
            if (!parent) break;
            auto element = parent.try_as<FrameworkElement>();
            if (own && element) {
                bool beside = false;
                auto self = child.try_as<FrameworkElement>();
                for (int i = 0, count = Media::VisualTreeHelper::GetChildrenCount(parent); self && i < count; ++i) {
                    auto sibling = Media::VisualTreeHelper::GetChild(parent, i);
                    if (sibling == child) continue;
                    auto icon = NativeIcon(sibling);
                    if (!icon) continue;
                    auto point = icon.TransformToVisual(self).TransformPoint({0, 0});
                    double x = point.X + icon.ActualWidth() / 2 - self.ActualWidth() / 2;
                    double y = point.Y + icon.ActualHeight() / 2 - self.ActualHeight() / 2;
                    if (std::abs(x) >= std::abs(y)) beside = true;
                }
                if (auto stack = beside ? element.try_as<Controls::StackPanel>() : nullptr) {
                    state.rowOrientation.Write(stack, Controls::StackPanel::OrientationProperty(),
                        winrt::box_value(Controls::Orientation::Vertical));
                    state.row = winrt::make_weak(stack);
                    log.Write(L"native-stack\tchildren=%d\r\n", static_cast<int>(stack.Children().Size()));
                    break;
                }
                if (beside) break;
            } else if (element && winrt::get_class_name(element) == L"SystemTray.IconView") own = element;
            child = parent;
        }
    }
    // On a side taskbar the shell gives the clock button a fixed height, so a taller clock
    // frame (more text lines, the extended display) would spill over the neighbouring items.
    // The button is asked for the frame height plus whatever it holds besides the clock
    // (the notification bell). A horizontal taskbar needs nothing: the frame has its height.
    void NativeFit(int slot, double height) {
        auto& state = nativeSlots[slot];
        auto button = state.image ? NativeButton(state.image) : nullptr;
        auto root = button ? button.XamlRoot() : nullptr;
        bool side = root && root.Size().Height > root.Size().Width;
        auto held = state.tall.get();
        if (held && (held != button || !side)) {
            state.tallHeight.Restore(held, FrameworkElement::MinHeightProperty());
            state.tall = {}; held = nullptr;
        }
        if (auto row = state.row.get(); row && (!button || !side)) {
            state.rowOrientation.Restore(row, Controls::StackPanel::OrientationProperty());
            state.row = {};
        }
        if (!button || !side || !state.image.IsLoaded() || button.ActualHeight() <= 0) {
            return;
        }
        NativeStack(state, button);
        auto area = NativeArea(state.image, button);
        double extra = (std::max)(0.0, button.ActualHeight() - (area.bottom - area.top));
        double wanted = std::ceil(height + extra);
        if (auto row = state.row.get()) {
            // Stacked row: a stack gives each item its own height (the shell pads the clock
            // item), so the arranged heights add up to what the button must hold.
            double stacked = row.Padding().Top + row.Padding().Bottom;
            for (auto const& item : row.Children())
                if (auto element = item.try_as<FrameworkElement>())
                    stacked += element.ActualHeight() + element.Margin().Top + element.Margin().Bottom;
            wanted = (std::max)(wanted, std::ceil(stacked));
        }
        if (held && std::abs(button.MinHeight() - wanted) < 0.01) return;
        state.tallHeight.Write(button, FrameworkElement::MinHeightProperty(), winrt::box_value(wanted));
        state.tall = winrt::make_weak(button);
        log.Write(L"native-fit\tslot=%d\tbutton=%.1f\tarea=%.1f\textra=%.1f\tmin=%.1f\r\n",
            slot, button.ActualHeight(), area.bottom - area.top, extra, wanted);
    }
    void NativeDetach(NativeSlot& state) {
        if (auto held = state.tall.get()) state.tallHeight.Restore(held, FrameworkElement::MinHeightProperty());
        state.tall = {}; state.tallHeight = LocalLease{};
        if (auto row = state.row.get()) state.rowOrientation.Restore(row, Controls::StackPanel::OrientationProperty());
        state.row = {}; state.rowOrientation = LocalLease{};
        if (auto panel = state.panel.get()) {
            uint32_t index = 0;
            if (state.image && panel.Children().IndexOf(state.image, index)) panel.Children().RemoveAt(index);
        }
        NativeDropEdge(state);
        state.panel = {};
    }
    // Shows TClock's composed clock frame in the shell clock panel, one image pixel per screen pixel.
    void NativeDraw(int slot, Controls::Panel const& panel) {
        auto& state = nativeSlots[slot];
        auto& data = state.data;
        if (data.width <= 0 || data.height <= 0 ||
            data.pixels.size() != static_cast<size_t>(data.width) * data.height * 4) return;
        if (state.panel.get() != panel) NativeDetach(state);
        if (!state.image) {
            state.image = Controls::Image();
            state.image.Stretch(Media::Stretch::Fill);
            state.image.IsHitTestVisible(false);
            state.image.HorizontalAlignment(HorizontalAlignment::Center);
            state.image.VerticalAlignment(VerticalAlignment::Center);
        }
        if (!state.bitmap || state.bitmap.PixelWidth() != data.width || state.bitmap.PixelHeight() != data.height) {
            state.bitmap = Media::Imaging::WriteableBitmap(data.width, data.height);
            state.image.Source(state.bitmap); state.drawn = 0;
        }
        if (state.drawn != data.serial) {
            auto buffer = state.bitmap.PixelBuffer();
            if (buffer.Capacity() < data.pixels.size()) return;
            memcpy(buffer.data(), data.pixels.data(), data.pixels.size());
            state.bitmap.Invalidate(); state.drawn = data.serial;
            if (!state.edge) {
                state.edge = Controls::Image();
                state.edge.Stretch(Media::Stretch::Fill);
                state.edge.IsHitTestVisible(false);
                state.edge.Visibility(Visibility::Collapsed);
                // A canvas takes no room in the shell panel and does not clip the strip.
                state.edgeHost = Controls::Canvas();
                state.edgeHost.Width(0); state.edgeHost.Height(0);
                state.edgeHost.IsHitTestVisible(false);
                state.edgeHost.HorizontalAlignment(HorizontalAlignment::Left);
                state.edgeHost.VerticalAlignment(VerticalAlignment::Top);
                state.edgeHost.Children().Append(state.edge);
            }
            if (!state.edgeBitmap || state.edgeBitmap.PixelHeight() != data.height) {
                state.edgeBitmap = Media::Imaging::WriteableBitmap(1, data.height);
                state.edge.Source(state.edgeBitmap);
            }
            auto column = state.edgeBitmap.PixelBuffer();
            if (column.Capacity() >= static_cast<uint32_t>(data.height) * 4) {
                for (LONG y = 0; y < data.height; ++y)
                    memcpy(column.data() + y * 4, data.pixels.data() + (static_cast<size_t>(y) * data.width + data.width - 1) * 4, 4);
                state.edgeBitmap.Invalidate();
            }
        }
        auto root = panel.XamlRoot();
        double scale = root ? root.RasterizationScale() : 1.0;
        if (!std::isfinite(scale) || scale <= 0) scale = 1.0;
        double width = data.width / scale, height = data.height / scale;
        auto differs = [](double a, double b) { return !(std::abs(a - b) < 0.01); };
        if (differs(state.image.Width(), width) || differs(state.image.Height(), height)) {
            state.image.Width(width); state.image.Height(height);
            log.Write(L"native-image\tslot=%d\tw=%ld\th=%ld\tscale=%.3f\tpanel=%.1f\r\n",
                slot, data.width, data.height, scale, panel.ActualWidth());
        }
        uint32_t index = 0;
        if (!panel.Children().IndexOf(state.image, index)) panel.Children().Append(state.image);
        state.panel = winrt::make_weak(panel);
        NativeFit(slot, height);
        NativeCenter(slot, scale);
        NativeEdge(slot, scale);
    }
    // The shell draws one hover plate behind the clock and the bell. The frame hides it up to
    // its own right edge, which lies in the button padding: more of the plate shows left of the
    // bell than right of it. The strip continues the frame up to the same distance from the bell.
    void NativeEdge(int slot, double scale) {
        auto& state = nativeSlots[slot];
        auto& image = state.image; auto& edge = state.edge; auto& host = state.edgeHost;
        if (!edge || !host) return;
        auto button = NativeButton(image);
        // The date/time panel clips to its own bounds, so the strip lives in the button's root grid.
        Controls::Panel root{nullptr};
        if (button && Media::VisualTreeHelper::GetChildrenCount(button) > 0)
            root = Media::VisualTreeHelper::GetChild(button, 0).try_as<Controls::Panel>();
        if (state.edgePanel.get() != root) {
            NativeDropEdge(state);
            if (root) { root.Children().Append(host); state.edgePanel = winrt::make_weak(root); }
        }
        if (!root) return;
        double width = 0, left = 0, top = 0, area_right_log = 0, icon_log = 0;
        if (button && image.IsLoaded() && image.ActualWidth() > 0 && button.ActualWidth() > 0) {
            auto area = NativeArea(image, button);
            auto origin = image.TransformToVisual(button).TransformPoint({0, 0});
            area_right_log = area.right; icon_log = area.iconEnd;
            if (area.iconEnd > 0) {
                // The plate ends one unit inside the button.
                double gap = (std::max)(0.0, button.ActualWidth() - area.iconEnd - 1);
                left = origin.X + image.ActualWidth(); top = origin.Y;
                width = std::floor((area.right - gap - left) * scale + 0.01) / scale;
            }
        }
        if (!(width > 0.01) || width > 16) {
            if (edge.Visibility() != Visibility::Collapsed) edge.Visibility(Visibility::Collapsed);
            return;
        }
        auto differs = [](double a, double b) { return !(std::abs(a - b) < 0.01); };
        double height = image.ActualHeight();
        if (differs(edge.Width(), width) || differs(edge.Height(), height)) {
            edge.Width(width); edge.Height(height);
            log.Write(L"native-edge\tslot=%d\twidth=%.1f\tleft=%.1f\tarea=%.1f\tbutton=%.1f\ticon=%.1f\r\n",
                slot, width, left, area_right_log, button.ActualWidth(), icon_log);
        }
        if (edge.Visibility() != Visibility::Visible) edge.Visibility(Visibility::Visible);
        if (!host.IsLoaded()) return;
        auto own = host.TransformToVisual(button).TransformPoint({0, 0});
        double x = std::round((left - own.X) * scale) / scale, y = std::round((top - own.Y) * scale) / scale;
        if (differs(Controls::Canvas::GetLeft(edge), x)) Controls::Canvas::SetLeft(edge, x);
        if (differs(Controls::Canvas::GetTop(edge), y)) Controls::Canvas::SetTop(edge, y);
    }
    // The shell panel sits inside the button padding. The image is moved, without
    // changing the layout, to the centre of the clock area on whole physical pixels.
    // The offset truncates like the clock module's integer division, which places
    // detached image clocks against the same frame origin.
    void NativeCenter(int slot, double scale) {
        auto& image = nativeSlots[slot].image;
        auto button = NativeButton(image);
        if (!button || !image.IsLoaded() || image.ActualWidth() <= 0 || button.ActualWidth() <= 0) return;
        auto shift = image.RenderTransform().try_as<Media::TranslateTransform>();
        if (!shift) { shift = Media::TranslateTransform(); image.RenderTransform(shift); }
        auto area = NativeArea(image, button);
        auto origin = image.TransformToVisual(button).TransformPoint({0, 0});
        double baseX = origin.X - shift.X(), baseY = origin.Y - shift.Y();
        auto pixels = [scale](double value) { return std::llround(value * scale); };
        double targetX = static_cast<double>(pixels(area.left) +
            (pixels(area.right) - pixels(area.left) - pixels(image.ActualWidth())) / 2) / scale;
        double targetY = static_cast<double>(pixels(area.top) +
            (pixels(area.bottom) - pixels(area.top) - pixels(image.ActualHeight())) / 2) / scale;
        double x = std::round((targetX - baseX) * scale) / scale;
        double y = std::round((targetY - baseY) * scale) / scale;
        if (!(std::abs(shift.X() - x) < 0.01) || !(std::abs(shift.Y() - y) < 0.01)) {
            shift.X(x); shift.Y(y);
            log.Write(L"native-center\tslot=%d\tbase=%.1f,%.1f\tbutton=%.1fx%.1f\timage=%.1fx%.1f\tshift=%.1f,%.1f\r\n",
                slot, baseX, baseY, button.ActualWidth(), button.ActualHeight(), image.ActualWidth(), image.ActualHeight(), x, y);
        }
    }
    void NativeDropEdge(NativeSlot& state) {
        if (auto panel = state.edgePanel.get()) {
            uint32_t index = 0;
            if (state.edgeHost && panel.Children().IndexOf(state.edgeHost, index)) panel.Children().RemoveAt(index);
        }
        state.edgePanel = {};
    }
    // The shell clock button that holds the given element.
    static FrameworkElement NativeButton(FrameworkElement const& block) {
        FrameworkElement button{nullptr}, fallback{nullptr};
        DependencyObject cursor = block;
        for (int depth = 0; block && depth < 16; ++depth) {
            cursor = Media::VisualTreeHelper::GetParent(cursor);
            auto parent = cursor.try_as<FrameworkElement>(); if (!parent) break;
            auto type = winrt::get_class_name(parent);
            if (type == L"SystemTray.OmniButton") { button = parent; break; }
            if (!fallback && type == L"SystemTray.IconView") fallback = parent;
        }
        return button ? button : fallback;
    }
    // The first shown icon view at or below the given element.
    static FrameworkElement NativeIcon(DependencyObject const& node, int depth = 0) {
        auto element = node.try_as<FrameworkElement>();
        if (element) {
            if (element.Visibility() != Visibility::Visible || element.ActualWidth() <= 0) return nullptr;
            if (winrt::get_class_name(element) == L"SystemTray.IconView") return element;
        }
        if (depth >= 6) return nullptr;
        for (int i = 0, count = Media::VisualTreeHelper::GetChildrenCount(node); i < count; ++i)
            if (auto found = NativeIcon(Media::VisualTreeHelper::GetChild(node, i), depth + 1)) return found;
        return nullptr;
    }
    // The part of the shell clock button that belongs to the clock, in button coordinates.
    // The button also holds the notification bell: beside the clock on a horizontal
    // taskbar, below it on a side taskbar. The bell stays with the shell, so TClock
    // neither covers it nor takes its clicks.
    // iconEnd: the far edge of an icon at the right of the clock, or -1.
    struct NativeSpan { double left, top, right, bottom, iconEnd = -1; };
    static NativeSpan NativeArea(FrameworkElement const& block, FrameworkElement const& button) {
        NativeSpan area{0, 0, button.ActualWidth(), button.ActualHeight()};
        FrameworkElement own{nullptr};
        double ownX = 0, ownY = 0;
        DependencyObject child = block;
        for (int depth = 0; depth < 16 && child && child != button; ++depth) {
            auto parent = Media::VisualTreeHelper::GetParent(child);
            if (!parent) break;
            if (own) {
                for (int i = 0, count = Media::VisualTreeHelper::GetChildrenCount(parent); i < count; ++i) {
                    auto sibling = Media::VisualTreeHelper::GetChild(parent, i);
                    if (sibling == child) continue;
                    auto icon = NativeIcon(sibling);
                    if (!icon) continue;
                    // The icon bounds the clock area on the side where its centre lies.
                    auto point = icon.TransformToVisual(button).TransformPoint({0, 0});
                    double right = point.X + icon.ActualWidth(), bottom = point.Y + icon.ActualHeight();
                    double x = (point.X + right) / 2 - ownX, y = (point.Y + bottom) / 2 - ownY;
                    if (std::abs(x) >= std::abs(y)) {
                        if (x > 0) { area.right = (std::min)(area.right, static_cast<double>(point.X)); area.iconEnd = (std::max)(area.iconEnd, right); }
                        else area.left = (std::max)(area.left, right);
                    } else if (y > 0) area.bottom = (std::min)(area.bottom, static_cast<double>(point.Y));
                    else area.top = (std::max)(area.top, bottom);
                }
            } else if (auto element = parent.try_as<FrameworkElement>();
                element && winrt::get_class_name(element) == L"SystemTray.IconView") {
                own = element;
                auto point = own.TransformToVisual(button).TransformPoint({0, 0});
                ownX = point.X + own.ActualWidth() / 2; ownY = point.Y + own.ActualHeight() / 2;
            }
            child = parent;
        }
        return area;
    }
    // Publishes the bounds of the shell clock's area, relative to its taskbar, on the clock
    // window that covers it: the main clock window, or the secondary clock window that
    // sent the frame. The main clock window then lays out both.
    void NativePublish(int slot, FrameworkElement const& block, HWND bridge) {
        auto& state = nativeSlots[slot];
        HWND target = slot ? state.data.target : clock, taskbar = state.taskbar;
        UINT_PTR value = 0;
        FrameworkElement button = block ? NativeButton(block) : nullptr;
        RECT task{}, host{};
        auto root = button ? button.XamlRoot() : nullptr;
        if (target && root && button.IsLoaded() && button.Visibility() == Visibility::Visible &&
            button.ActualWidth() > 0 && button.ActualHeight() > 0 && IsWindow(bridge) &&
            GetWindowRect(taskbar, &task) && GetWindowRect(bridge, &host)) {
            double scale = root.RasterizationScale();
            auto size = root.Size();
            if (std::isfinite(scale) && scale > 0 &&
                std::abs(size.Width * scale - (host.right - host.left)) <= 2 &&
                std::abs(size.Height * scale - (host.bottom - host.top)) <= 2) {
                auto area = NativeArea(block, button);
                auto point = button.TransformToVisual(nullptr).TransformPoint({0, 0});
                long long left = std::llround(host.left + point.X * scale) + std::llround(area.left * scale) - task.left;
                long long top = std::llround(host.top + point.Y * scale) + std::llround(area.top * scale) - task.top;
                long long width = std::llround(area.right * scale) - std::llround(area.left * scale);
                long long height = std::llround(area.bottom * scale) - std::llround(area.top * scale);
                if (left >= 0 && top >= 0 && width > 0 && height > 0 &&
                    left < 65536 && top < 65536 && width < 65536 && height < 65536)
                    value = static_cast<UINT_PTR>(left) | static_cast<UINT_PTR>(top) << 16 |
                        static_cast<UINT_PTR>(width) << 32 | static_cast<UINT_PTR>(height) << 48;
            }
        }
        // A new clock window starts without bounds; the previous one loses its bounds.
        if (state.rectTarget != target) {
            if (state.rect && IsWindow(state.rectTarget)) RemovePropW(state.rectTarget, WUI_TASKBAR_NATIVE_RECT_PROPERTY);
            state.rectTarget = target; state.rect = 0;
        }
        if (!target || value == state.rect) return;
        if (value) SetPropW(target, WUI_TASKBAR_NATIVE_RECT_PROPERTY, reinterpret_cast<HANDLE>(value));
        else RemovePropW(target, WUI_TASKBAR_NATIVE_RECT_PROPERTY);
        state.rect = value;
        PostMessageW(clock, WM_COMMAND, CLOCKM_REQUEST_RECOVERY, CLKR_RELAYOUT_ONLY);
        log.Write(L"native-rect\tslot=%d\tx=%u\ty=%u\tw=%u\th=%u\r\n", slot, static_cast<unsigned>(value & 0xFFFF),
            static_cast<unsigned>(value >> 16 & 0xFFFF), static_cast<unsigned>(value >> 32 & 0xFFFF),
            static_cast<unsigned>(value >> 48 & 0xFFFF));
    }
    // Runs on the slot's dispatcher: takes the worker's snapshot of the slot's frame.
    static void NativeTake(NativeSlot& state, NativeSnapshot& snapshot) {
        if (!snapshot.present) { state.data = NativeSnapshot{}; return; }
        if (!snapshot.pixels.empty() && snapshot.serial != state.data.serial) state.data = std::move(snapshot);
        else { state.data.present = true; state.data.target = snapshot.target; }
    }
    // Runs on the slot's dispatcher: a destroyed secondary taskbar frees its slot.
    void NativeForget(int slot, HWND taskbar) {
        auto& state = nativeSlots[slot];
        AcquireSRWLockExclusive(&treeLock);
        if (state.taskbar == taskbar) {
            for (int i = 0; i < 2; ++i) { state.found[i] = {}; state.handles[i] = 0; }
            state.taskbar = nullptr; state.dispatcher = nullptr; state.bridge = nullptr;
        }
        ReleaseSRWLockExclusive(&treeLock);
        state.data = NativeSnapshot{}; state.rectTarget = nullptr; state.rect = 0;
        log.Write(L"native-forget\tslot=%d\ttaskbar=0x%p\r\n", slot, taskbar);
    }
    // Runs on the slot's dispatcher.
    HRESULT NativeApply(int slot, bool clear) {
        auto& state = nativeSlots[slot];
        FrameworkElement found[2]{nullptr, nullptr}; HWND bridge, taskbar;
        AcquireSRWLockShared(&treeLock);
        for (int i = 0; i < 2; ++i) found[i] = state.found[i].get();
        bridge = state.bridge; taskbar = state.taskbar;
        ReleaseSRWLockShared(&treeLock);
        // A secondary clock returns to the shell while TClock sends no frame for it.
        if (slot && !state.data.present) clear = true;
        for (int i = 0; i < 2; ++i) {
            if (clear || state.blocks[i].element.get() != found[i]) {
                NativeRestore(state.blocks[i]);
                if (!clear && found[i]) state.blocks[i].element = winrt::make_weak(found[i]);
            }
        }
        Controls::Panel panel{nullptr};
        if (!clear && found[0]) {
            if (auto parent = Media::VisualTreeHelper::GetParent(found[0])) panel = parent.try_as<Controls::Panel>();
        }
        if (clear || !panel || state.panel.get() != panel) NativeDetach(state);
        if (clear) { NativeDropEdge(state); state.image = nullptr; state.bitmap = nullptr; state.edge = nullptr; state.edgeHost = nullptr; state.edgeBitmap = nullptr; state.drawn = 0; }
        if (clear || !found[0] || !found[1] || !panel) {
            NativePublish(slot, nullptr, bridge);
            if (slot && taskbar && !IsWindow(taskbar)) NativeForget(slot, taskbar);
            return S_OK;
        }
        // The shell clock stays as it is until the first frame arrives. A secondary
        // clock window covers the shell clock only while TClock's frame is shown there.
        if (state.data.width > 0) {
            NativeHide(slot, 0, found[0]); NativeHide(slot, 1, found[1]);
            NativeDraw(slot, panel);
        }
        NativePublish(slot, slot && state.data.width <= 0 ? nullptr : found[0], bridge);
        return S_OK;
    }
    // Worker thread: one synchronous step on each native clock dispatcher. Slots that
    // share a dispatcher are applied in one dispatch.
    bool NativeRun(bool clear) {
        struct Work { int slot; std::shared_ptr<NativeSnapshot> snapshot; };
        struct Batch { CoreDispatcher dispatcher{nullptr}; std::vector<Work> work; };
        std::vector<Batch> batches;
        HWND taskbars[kNativeFrames]{};
        std::vector<CoreDispatcher> dispatchers(kNativeFrames, CoreDispatcher{nullptr});
        AcquireSRWLockShared(&treeLock);
        for (int i = 0; i < kNativeFrames; ++i) {
            taskbars[i] = nativeSlots[i].taskbar; dispatchers[i] = nativeSlots[i].dispatcher;
        }
        ReleaseSRWLockShared(&treeLock);
        for (int i = 0; i < kNativeFrames; ++i) {
            if (!dispatchers[i]) continue;
            auto& state = nativeSlots[i];
            if (state.heldTaskbar != taskbars[i]) { state.heldTaskbar = taskbars[i]; state.held = 0; }
            auto snapshot = std::make_shared<NativeSnapshot>();
            if (!clear) {
                *snapshot = wui_read_channel(nativeChannel, i ? taskbars[i] : nullptr, state.held);
                if (!snapshot->present) state.held = 0;
                else if (!snapshot->pixels.empty()) state.held = snapshot->serial;
            }
            Batch* batch = nullptr;
            for (auto& item : batches) if (item.dispatcher == dispatchers[i]) { batch = &item; break; }
            if (!batch) { batches.push_back(Batch{dispatchers[i], {}}); batch = &batches.back(); }
            batch->work.push_back({i, snapshot});
        }
        bool restored = true;
        for (auto& batch : batches) {
            ResetEvent(nativeDone); nativeResult = E_PENDING;
            AddRef();
            try {
                batch.dispatcher.RunAsync(CoreDispatcherPriority::Normal, [this, clear, work = batch.work] {
                    HRESULT result = S_OK;
                    for (auto const& item : work) {
                        HRESULT step = S_OK;
                        try {
                            if (!clear) NativeTake(nativeSlots[item.slot], *item.snapshot);
                            step = NativeApply(item.slot, clear);
                        } catch (...) { step = winrt::to_hresult(); }
                        if (FAILED(step) && SUCCEEDED(result)) result = step;
                    }
                    nativeResult = result; SetEvent(nativeDone); Release();
                });
            } catch (...) {
                Release(); log.Write(L"native-dispatch-error\thr=0x%08X\r\n", static_cast<unsigned>(winrt::to_hresult()));
                if (clear) restored = false;
                continue;
            }
            if (WaitForSingleObject(nativeDone, 5000) != WAIT_OBJECT_0) {
                log.Write(L"native-timeout\tclear=%d\r\n", clear ? 1 : 0); return false;
            }
            HRESULT result = nativeResult.load();
            if (FAILED(result) && result != nativeLogged) {
                nativeLogged = result; log.Write(L"native-failed\tclear=%d\thr=0x%08X\r\n", clear ? 1 : 0, static_cast<unsigned>(result));
            }
            if (clear && FAILED(result)) restored = false;
        }
        // An apply error leaves the shell clock usable; a failed restoration keeps the shadow alive.
        return clear ? restored : true;
    }

    Inspectable Inspect(InstanceHandle handle) {
        Inspectable value{nullptr};
        winrt::check_hresult(diagnostics->GetIInspectableFromHandle(handle,
            reinterpret_cast<::IInspectable**>(winrt::put_abi(value))));
        return value;
    }
    // Called on the reporting UI thread under treeLock; never unregister here.
    winrt::weak_ref<Inspectable> Observe(InstanceHandle handle) {
        if (!handle) return {};
        Inspectable value{nullptr};
        HRESULT result = diagnostics->GetIInspectableFromHandle(handle,
            reinterpret_cast<::IInspectable**>(winrt::put_abi(value)));
        if (FAILED(result) || !value) return {};
        auto weakSource = value.try_as<::IWeakReferenceSource>();
        // The verified native composition visuals do not expose weak references.
        // Keep only that typed capability alive until its reporting UI drains it.
        // Every other non-weak object remains unsupported rather than released blindly.
        Inspectable held{nullptr}; winrt::weak_ref<Inspectable> weak;
        if (weakSource) weak = winrt::make_weak(value);
        else if (value.try_as<winrt::Windows::UI::Composition::Visual>()) held = value;
        else {
            log.Write(L"cache-unsupported\thandle=%llu\ttype=%s\ttid=%lu\r\n", handle, winrt::get_class_name(value).c_str(), GetCurrentThreadId());
            cacheFailed = true; return {};
        }
        DWORD thread = GetCurrentThreadId();
        auto& state = cacheThreads[thread];
        if (!state) {
            state = std::make_shared<CacheThread>(); state->thread = thread;
            state->dispatcher = CacheQueue::GetForCurrentThread();
            if (!state->dispatcher) { cacheFailed = true; return weak; }
            log.Write(L"cache-ui\ttid=%lu\r\n", thread);
        }
        state->pending[handle] = {weak, held, ++cacheSequence};
        state->changed = GetTickCount64();
        return weak;
    }
    void ReleaseCache(const std::shared_ptr<CacheThread>& state) {
        if (GetCurrentThreadId() != state->thread) {
            cacheFailed = true; log.Write(L"cache-wrong-thread\texpected=%lu\tactual=%lu\r\n", state->thread, GetCurrentThreadId());
            return;
        }
        std::unordered_map<InstanceHandle, CacheEntry> batch;
        AcquireSRWLockExclusive(&treeLock);
        if (GetTickCount64() - state->changed >= 100) batch.swap(state->pending);
        ReleaseSRWLockExclusive(&treeLock);
        unsigned released = 0, expired = 0, skipped = 0, weakExpired = 0, lookupMissing = 0, changedIdentity = 0;
        for (auto& record : batch) {
            bool matches = false;
            try {
                // Both strong references leave scope BEFORE unregister. Weak identity
                // prevents a queued record releasing an object reusing the same handle.
                {
                    auto expected = record.second.held ? record.second.held : record.second.weak.get();
                    Inspectable current{nullptr};
                    HRESULT hr = diagnostics->GetIInspectableFromHandle(record.first,
                        reinterpret_cast<::IInspectable**>(winrt::put_abi(current)));
                    if (!expected) ++weakExpired;
                    if (FAILED(hr) || !current) ++lookupMissing;
                    matches = expected && SUCCEEDED(hr) && current &&
                        expected.as<::IUnknown>().get() == current.as<::IUnknown>().get();
                    if (expected && SUCCEEDED(hr) && current && !matches) ++changedIdentity;
                }
                // Release the queued composition reference on this UI before the cache reference.
                record.second.held = nullptr;
                if (!matches) { ++skipped; continue; }
                HRESULT hr = cacheHooks->UnregisterInstance(record.first);
                if (FAILED(hr)) {
                    log.Write(L"cache-release-error\thandle=%llu\tsequence=%llu\thr=0x%08X\ttid=%lu\r\n",
                        record.first, record.second.sequence, static_cast<unsigned>(hr), GetCurrentThreadId());
                    cacheFailed = true;
                } else { ++released; if (record.second.weak && !record.second.weak.get()) ++expired; }
            } catch (...) { cacheFailed = true; }
        }
        AcquireSRWLockExclusive(&treeLock); state->queued = false; ReleaseSRWLockExclusive(&treeLock);
        if (!batch.empty()) log.Write(L"cache-batch\tcount=%zu\treleased=%u\texpired=%u\tidentity-skipped=%u\tweakExpired=%u\tlookupMissing=%u\tchangedIdentity=%u\ttid=%lu\r\n",
            batch.size(), released, expired, skipped, weakExpired, lookupMissing, changedIdentity, GetCurrentThreadId());
    }
    void FlushCache() {
        std::vector<std::shared_ptr<CacheThread>> readyStates;
        AcquireSRWLockExclusive(&treeLock);
        for (auto& item : cacheThreads) {
            auto state = item.second;
            if (!state->queued && !state->pending.empty() && GetTickCount64() - state->changed >= 100) {
                state->queued = true; readyStates.push_back(state);
            }
        }
        ReleaseSRWLockExclusive(&treeLock);
        for (auto& state : readyStates) {
            AddRef(); ++cacheActions;
            bool queued = false;
            try { queued = state->dispatcher && state->dispatcher.TryEnqueue(
                winrt::Windows::System::DispatcherQueuePriority::Low, [this, state] {
                    try { ReleaseCache(state); } catch (...) { cacheFailed = true; }
                    --cacheActions; Release();
                }); } catch (...) { cacheFailed = true; }
            if (!queued) {
                cacheFailed = true; --cacheActions; Release();
                AcquireSRWLockExclusive(&treeLock); state->queued = false; ReleaseSRWLockExclusive(&treeLock);
            }
        }
    }
    bool DrainCache() {
        ULONGLONG started = GetTickCount64();
        do {
            FlushCache(); size_t pending = 0;
            AcquireSRWLockShared(&treeLock);
            for (auto& item : cacheThreads) pending += item.second->pending.size();
            ReleaseSRWLockShared(&treeLock);
            if (!pending && !cacheActions.load()) {
                log.Write(L"cache-drained\tcallbacks=%llu\tobserved=%llu\tfailed=%u\r\n",
                    cacheCallbacks, cacheSequence, cacheFailed.load() ? 1U : 0U);
                return !cacheFailed;
            }
            Sleep(25);
        } while (GetTickCount64() - started < 5000);
        log.Write(L"cache-drain-timeout\r\n"); return false;
    }
    void Select(InstanceHandle handle) {
        bool frame = false; InstanceHandle root = 0, cursor = handle;
        for (unsigned depth = 0; cursor && depth < 32; ++depth) {
            auto found = nodes.find(cursor); if (found == nodes.end()) return;
            if (found->second.type == L"SystemTray.SystemTrayFrame") frame = true;
            if (found->second.type == L"Windows.UI.Xaml.Hosting.DesktopWindowXamlSource") {
                root = cursor; break;
            }
            cursor = found->second.parent;
        }
        if (!frame || !root) return;
        auto rootObject = nodes[root].weak.get();
        if (!rootObject) return;
        auto native = rootObject.as<IDesktopWindowXamlSourceNative>();
        HWND bridge = nullptr;
        winrt::check_hresult(native->get_WindowHandle(&bridge));
        if (GetAncestor(bridge, GA_ROOT) != shell) return;
        auto element = Inspect(handle).as<FrameworkElement>();
        candidate.bridge = bridge;
        candidate.target = winrt::make_weak(element);
        candidate.dispatcher = element.Dispatcher();
        candidate.handle = handle; ++candidate.generation;
        log.Write(L"selected\telement=%llu\tshell=0x%p\tgeneration=%llu\ttid=%lu\r\n",
            handle, shell, candidate.generation, GetCurrentThreadId());
    }
    // No property write happens in a visual-tree callback or while holding treeLock.
    bool Run(const Candidate* replacement, bool clear) {
        if (!active) return true;
        ULONGLONG started = GetTickCount64();
        for (;;) {
        ResetEvent(actionDone); actionResult = E_PENDING; actionPending = true;
        Candidate next; if (replacement) next = *replacement;
        bool replace = replacement != nullptr;
        AddRef();
        try {
            active.RunAsync(CoreDispatcherPriority::Normal, [this, next, replace, clear] {
                HRESULT result = S_OK;
                try {
                    if (clear) {
                        // A new placement session validates its own slot after the old margin is released.
                        bool requestedBottom = GetPropW(clock, WUI_TASKBAR_BOTTOM_PROPERTY) != nullptr;
                        result = lease.Restore(log, requestedBottom == lease.bottomSlot);
                        if (SUCCEEDED(result)) lease.Clear();
                    } else {
                        if (replace) {
                            lease.target = next.target; lease.shell = shell; lease.clock = clock;
                            lease.bridge = next.bridge;
                            lease.tray = FindWindowExW(shell, nullptr, L"TrayNotifyWnd", nullptr);
                        }
                        result = lease.ChangeEdge(wui_get_edge(shell), log);
                        if (SUCCEEDED(result))
                            result = lease.Update(stopping || nativeMode ? 0 : wui_measure_slot(shell, clock), log);
                    }
                } catch (...) { result = winrt::to_hresult(); }
                actionResult = result; SetEvent(actionDone); Release();
            });
        } catch (...) {
            actionPending = false; Release(); log.Write(L"dispatcher-error\thr=0x%08X\r\n",
                static_cast<unsigned>(winrt::to_hresult())); return false;
        }
        DWORD wait = WaitForSingleObject(actionDone, 5000);
        actionPending = wait != WAIT_OBJECT_0;
        if (wait == WAIT_OBJECT_0 && actionResult.load() == E_PENDING && GetTickCount64() - started < 10000) {
            Sleep(50); continue;
        }
        if (wait != WAIT_OBJECT_0 || FAILED(actionResult.load())) {
            log.Write(L"action-failed\twait=%lu\thr=0x%08X\r\n", wait,
                static_cast<unsigned>(actionResult.load())); return false;
        }
        return true;
        }
    }
    bool StopCallback(bool restored) {
        // Restoration and subscription ownership are independent. Even an
        // unresponsive lease must stop reporting new diagnostics-cache objects.
        log.Write(L"unadvise-start\r\n");
        HRESULT result = service->UnadviseVisualTreeChange(this);
        log.Write(L"unadvise-end\thr=0x%08X\r\n", static_cast<unsigned>(result));
        if (FAILED(result)) {
            log.Write(L"cleanup-maintenance\tcallback-still-subscribed\r\n");
            SetEvent(failed);
            ULONGLONG retryAt = GetTickCount64() + 5000;
            do {
                // No lease writes or new connection attempts occur here. Keep the
                // shadow worker alive to return references while removal is pending.
                FlushCache(); Sleep(250);
                if (GetTickCount64() >= retryAt) {
                    result = service->UnadviseVisualTreeChange(this);
                    log.Write(L"unadvise-retry\thr=0x%08X\r\n", static_cast<unsigned>(result));
                    retryAt = GetTickCount64() + 5000;
                }
            } while (FAILED(result));
        }
        bool drained = DrainCache();
        return restored && drained;
    }
    // Out-of-context location notifications are delivered on the subscribing worker.
    inline static thread_local Taskbar* locationOwner = nullptr;
    bool locationChanged = false;
    HWND notificationTray = nullptr;
    static void CALLBACK LocationChanged(HWINEVENTHOOK, DWORD, HWND window, LONG object,
        LONG child, DWORD, DWORD) {
        auto owner = locationOwner;
        if (owner && object == OBJID_WINDOW && child == CHILDID_SELF &&
            (window == owner->shell || window == owner->clock || window == owner->notificationTray))
            owner->locationChanged = true;
    }
    static DWORD WINAPI Worker(void* parameter) {
        auto self = static_cast<Taskbar*>(parameter);
        HRESULT apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        HMODULE owned = self->module;
        self->log.Write(L"advise-start\ttid=%lu\r\n", GetCurrentThreadId());
        HRESULT advise = self->service->AdviseVisualTreeChange(self);
        self->log.Write(L"advise-end\thr=0x%08X\r\n", static_cast<unsigned>(advise));
        bool safe = true; unsigned long long generation = 0;
        if (SUCCEEDED(advise)) {
            locationOwner = self;
            HWINEVENTHOOK hook = self->lease.bottomSlot ? SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE,
                nullptr, LocationChanged, GetCurrentProcessId(), 0, WINEVENT_OUTOFCONTEXT) : nullptr;
            ULONGLONG settleUntil = 0;
            if (self->lease.bottomSlot && !hook) {
                self->log.Write(L"location-hook-unavailable\terror=%lu\tfallback=middle\r\n", GetLastError());
                self->lease.bottomSlot = false;
            }
            SetEvent(self->ready);
            HANDLE waits[2] = {self->stop, self->nativeMode ? self->nativeChannel->wake : nullptr};
            DWORD waitCount = waits[1] ? 2 : 1;
            ULONGLONG nativeLast = 0;
            while (wui_check_windows(self->shell, self->clock)) {
                DWORD wait = hook
                    ? MsgWaitForMultipleObjectsEx(waitCount, waits, 250, QS_ALLINPUT, MWMO_INPUTAVAILABLE)
                    : WaitForMultipleObjects(waitCount, waits, FALSE, 250);
                if (wait == WAIT_OBJECT_0 || wait == WAIT_FAILED) break;
                MSG msg;
                while (hook && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
                self->FlushCache();
                if (self->cacheFailed) break;
                // The native clock is applied for a new frame or changed shell elements. A
                // check once a second keeps the button bounds and the image in place.
                if (self->nativeMode && (wait == WAIT_OBJECT_0 + 1 || self->nativeDirty.exchange(false) ||
                    GetTickCount64() - nativeLast >= 1000)) {
                    // Animated frames are applied at most about 30 times a second.
                    ULONGLONG elapsed = GetTickCount64() - nativeLast;
                    if (elapsed < 33 && WaitForSingleObject(self->stop, static_cast<DWORD>(33 - elapsed)) == WAIT_OBJECT_0) break;
                    nativeLast = GetTickCount64();
                    if (!self->NativeRun(false)) { safe = false; break; }
                }
                Candidate next;
                AcquireSRWLockShared(&self->treeLock); next = self->candidate;
                ReleaseSRWLockShared(&self->treeLock);
                bool replace = next.generation != generation;
                bool moved = self->locationChanged;
                self->locationChanged = false;
                if (replace || moved) settleUntil = GetTickCount64() + 1500;
                if (hook && !replace && !moved && (!settleUntil || GetTickCount64() > settleUntil)) continue;
                if (replace) {
                    self->notificationTray = FindWindowExW(self->shell, nullptr, L"TrayNotifyWnd", nullptr);
                    if (!self->Run(nullptr, true)) { safe = false; break; }
                    self->active = next.dispatcher; generation = next.generation;
                    if (next.target && !self->Run(&next, false)) { safe = false; break; }
                } else if (!self->Run(nullptr, false)) { safe = false; break; }
                if (self->actionResult.load() == S_OK) settleUntil = 0;
            }
            locationOwner = nullptr;
            if (hook) UnhookWinEvent(hook);
        }
        self->stopping = true;
        // Drain a previously queued action before reusing its completion event.
        // A completed property error still needs restoration: a write may already
        // have succeeded. An unresponsive dispatcher keeps the shadow references.
        if (self->actionPending) {
            safe = WaitForSingleObject(self->actionDone, 5000) == WAIT_OBJECT_0;
            if (safe) self->actionPending = false;
        } else safe = true;
        if (safe && self->nativeMode) safe = self->NativeRun(true);
        if (safe) safe = self->Run(nullptr, true);
        // Attempt removal even when Advise or restoration failed. A failed
        // Unadvise keeps this shadow worker maintaining the still-active cache.
        safe = self->StopCallback(safe);
        if (!safe) {
            self->log.Write(L"cleanup-incomplete\tshadow-references-retained\r\n");
            SetEvent(self->failed);
            if (SUCCEEDED(apartment)) CoUninitialize();
            return 1;
        }
        AcquireSRWLockExclusive(&self->treeLock);
        self->candidate = {}; self->nodes.clear(); self->active = nullptr;
        self->cacheThreads.clear();
        self->cacheHooks->Release(); self->cacheHooks = nullptr;
        self->service->Release(); self->service = nullptr;
        wui_release_channel(self->nativeChannel); self->nativeChannel = nullptr;
        self->diagnostics->Release(); self->diagnostics = nullptr;
        ReleaseSRWLockExclusive(&self->treeLock);
        self->log.Write(L"detached\tadvise=0x%08X\r\n", static_cast<unsigned>(advise));
        HANDLE completed = SUCCEEDED(advise) ? self->done : self->failed;
        if (SUCCEEDED(advise)) self->done = nullptr; else self->failed = nullptr;
        self->Release();
        SetEvent(completed); CloseHandle(completed);
        if (SUCCEEDED(apartment)) CoUninitialize();
        FreeLibraryAndExitThread(owned, SUCCEEDED(advise) ? 0 : 1);
    }
public:
    Taskbar() { ++g_objects; }
    ~Taskbar() {
        if (cacheHooks) cacheHooks->Release();
        if (service) service->Release(); if (diagnostics) diagnostics->Release();
        wui_release_channel(nativeChannel);
        for (HANDLE handle : {stop, done, failed, ready, actionDone, nativeDone}) if (handle) CloseHandle(handle);
        --g_objects;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out) return E_POINTER; *out = nullptr;
        if (id == IID_IUnknown || id == IID_IObjectWithSite) *out = static_cast<IObjectWithSite*>(this);
        else if (id == __uuidof(IVisualTreeServiceCallback) || id == __uuidof(IVisualTreeServiceCallback2))
            *out = static_cast<IVisualTreeServiceCallback2*>(this);
        else return E_NOINTERFACE;
        AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG count = --refs; if (!count) delete this; return count; }
    HRESULT STDMETHODCALLTYPE GetSite(REFIID id, void** out) override {
        if (!out) return E_POINTER; *out = nullptr;
        return diagnostics ? diagnostics->QueryInterface(id, out) : E_FAIL;
    }
    HRESULT STDMETHODCALLTYPE SetSite(IUnknown* site) override {
        if (!site) { if (stop) SetEvent(stop); return S_OK; }
        try {
            if (service) return E_UNEXPECTED;
            winrt::check_hresult(site->QueryInterface(__uuidof(IXamlDiagnostics), reinterpret_cast<void**>(&diagnostics)));
            winrt::check_hresult(site->QueryInterface(__uuidof(IVisualTreeService), reinterpret_cast<void**>(&service)));
            // The exact shadow owns its immutable configuration. The verified UWP
            // diagnostics implementation returned empty initialization data.
            std::wstring data;
            if (!wui_take_config(data)) return E_UNEXPECTED;
            std::vector<std::wstring> parts; size_t begin = 0, end;
            while ((end = data.find(L'|', begin)) != std::wstring::npos) {
                parts.push_back(data.substr(begin, end - begin)); begin = end + 1;
            }
            parts.push_back(data.substr(begin));
            if (parts.size() != 10 || parts[0] != L"4" || (parts[7] != L"0" && parts[7] != L"1") ||
                (parts[8] != L"0" && parts[8] != L"1")) return E_INVALIDARG;
            // The session owns the channel reference added by the coordinator.
            nativeChannel = reinterpret_cast<NativeChannel*>(static_cast<UINT_PTR>(_wcstoui64(parts[9].c_str(), nullptr, 10)));
            nativeMode = parts[8] == L"1";
            if (nativeMode && !nativeChannel) return E_INVALIDARG;
            // The native clock keeps the shell layout: no reservation and no location settling.
            lease.bottomSlot = parts[7] == L"1" && !nativeMode;
            shell = reinterpret_cast<HWND>(_wcstoui64(parts[1].c_str(), nullptr, 10));
            clock = reinterpret_cast<HWND>(_wcstoui64(parts[2].c_str(), nullptr, 10));
            wchar_t type[64] = {};
            GetClassNameW(shell, type, _countof(type));
            if (!wui_check_windows(shell, clock) || (wcscmp(type, L"Shell_TrayWnd") &&
                wcscmp(type, L"Shell_SecondaryTrayWnd"))) return E_INVALIDARG;
            stop = OpenEventW(SYNCHRONIZE | EVENT_MODIFY_STATE, FALSE, parts[3].c_str());
            done = OpenEventW(EVENT_MODIFY_STATE, FALSE, parts[4].c_str());
            failed = OpenEventW(EVENT_MODIFY_STATE, FALSE, parts[5].c_str());
            ready = OpenEventW(EVENT_MODIFY_STATE, FALSE, (parts[3] + L"-ready").c_str());
            actionDone = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            nativeDone = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            if (!stop || !done || !failed || !ready || !actionDone || !nativeDone) return E_FAIL;
            log.Open(parts[6].c_str());
            HRESULT capability = diagnostics->QueryInterface(kCacheHooks, reinterpret_cast<void**>(&cacheHooks));
            log.Write(L"cache-capability\thr=0x%08X\ttid=%lu\r\n", static_cast<unsigned>(capability), GetCurrentThreadId());
            if (FAILED(capability)) { SetEvent(failed); return capability; }
            if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                reinterpret_cast<LPCWSTR>(&Worker), &module)) return HRESULT_FROM_WIN32(GetLastError());
            log.Write(L"site\tpid=%lu\tshell=0x%p\tclock=0x%p\ttid=%lu\r\n",
                GetCurrentProcessId(), shell, clock, GetCurrentThreadId());
            AddRef(); HANDLE thread = CreateThread(nullptr, 0, Worker, this, 0, nullptr);
            if (!thread) { Release(); FreeLibrary(module); module = nullptr; return E_FAIL; }
            CloseHandle(thread); return S_OK;
        } catch (...) { return winrt::to_hresult(); }
    }
    HRESULT STDMETHODCALLTYPE OnVisualTreeChange(ParentChildRelation relation, VisualElement element,
        VisualMutationType mutation) override {
        AcquireSRWLockExclusive(&treeLock);
        try {
            ++cacheCallbacks;
            auto weak = Observe(element.Handle);
            if (mutation == VisualMutationType::Add) Observe(relation.Parent);
            if (!stopping) {
                if (mutation == VisualMutationType::Add) {
                    nodes[element.Handle] = {relation.Parent, element.Type ? element.Type : L"", weak};
                    if (element.Name && wcscmp(element.Name, L"SystemTrayFrameGrid") == 0 &&
                        element.Type && wcscmp(element.Type, L"Windows.UI.Xaml.Controls.StackPanel") == 0)
                        Select(element.Handle);
                    if (nativeMode && element.Name && element.Type &&
                        wcscmp(element.Type, L"Windows.UI.Xaml.Controls.TextBlock") == 0) {
                        int index = wcscmp(element.Name, L"TimeInnerTextBlock") == 0 ? 0 :
                            wcscmp(element.Name, L"DateInnerTextBlock") == 0 ? 1 : -1;
                        if (index >= 0) NativeSelect(index, element.Handle);
                    }
                } else {
                    nodes.erase(element.Handle);
                    for (auto& state : nativeSlots) for (int i = 0; i < 2; ++i) if (state.handles[i] == element.Handle) {
                        state.found[i] = {}; state.handles[i] = 0; nativeDirty = true;
                    }
                    if (candidate.handle == element.Handle) {
                        candidate.target = {}; candidate.dispatcher = nullptr;
                        candidate.handle = 0; ++candidate.generation;
                    }
                }
            }
        } catch (...) { log.Write(L"selection-error\thr=0x%08X\r\n", static_cast<unsigned>(winrt::to_hresult())); }
        ReleaseSRWLockExclusive(&treeLock); return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnElementStateChanged(InstanceHandle, VisualElementState, LPCWSTR) override { return S_OK; }
};


class Factory final : public IClassFactory {
    std::atomic<ULONG> refs{1};
public:
    Factory() { ++g_objects; } ~Factory() { --g_objects; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out) return E_POINTER; *out = nullptr;
        if (id != IID_IUnknown && id != IID_IClassFactory) return E_NOINTERFACE;
        *out = static_cast<IClassFactory*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG count = --refs; if (!count) delete this; return count; }
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer, REFIID id, void** out) override {
        if (!out) return E_POINTER; *out = nullptr;
        if (outer) return CLASS_E_NOAGGREGATION;
        auto object = new(std::nothrow) Taskbar; if (!object) return E_OUTOFMEMORY;
        HRESULT hr = object->QueryInterface(id, out); object->Release(); return hr;
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL lock) override { if (lock) ++g_objects; else --g_objects; return S_OK; }
};

// Original-module coordinator: one session at a time, including restoration.
struct Request { HWND shell = nullptr, clock = nullptr; unsigned long long epoch = 0; bool bottomSlot = false, native = false; };
SRWLOCK g_requestLock = SRWLOCK_INIT;
Request g_request;
NativeChannel* g_nativeChannel = nullptr;
NativeChannel* wui_get_channel() {
    AcquireSRWLockExclusive(&g_requestLock);
    if (!g_nativeChannel) g_nativeChannel = wui_create_channel();
    NativeChannel* channel = g_nativeChannel;
    ReleaseSRWLockExclusive(&g_requestLock);
    return channel;
}
HANDLE g_wake = nullptr;
bool g_running = false;
unsigned long long g_failedEpoch = 0;

struct Session {
    Log control;
    HANDLE stop = nullptr, done = nullptr, failed = nullptr, ready = nullptr;
    HMODULE shadow = nullptr;
    bool activationStarted = false, completed = false;
    std::wstring path;
    ~Session() {
        for (HANDLE handle : {stop, done, failed, ready}) if (handle) CloseHandle(handle);
        // Initialize can return before factory activation. Keep this exact image's
        // configuration alive until completion; a timeout retains only the shadow.
        if (shadow && (!activationStarted || completed)) FreeLibrary(shadow);
        else if (shadow) control.Write(L"shadow-retained\tactivation-or-cleanup-unconfirmed\r\n");
        // Only this session's exact copy is eligible for cleanup. Diagnostics may
        // retain it until Explorer exits; never force an unload or sweep user files.
        if (!path.empty()) DeleteFileW(path.c_str());
    }
};
// The taskbar has no diagnostics endpoint yet, which happens while Explorer is still starting.
constexpr HRESULT kEndpointMissing = static_cast<HRESULT>(0x80070490);
constexpr int kEndpointTries = 30;
constexpr DWORD kEndpointWait = 2000;
using Configure = HRESULT(WINAPI*)(LPCWSTR);
using Initializer = HRESULT(WINAPI*)(LPCWSTR, DWORD, LPCWSTR, LPCWSTR, CLSID, LPCWSTR);
HRESULT wui_begin_session(HMODULE original, const Request& request, Session& session) {
    wchar_t originalPath[32768], temp[32768], guidText[64], system[32768]; GUID guid{};
    DWORD length = GetModuleFileNameW(original, originalPath, _countof(originalPath));
    if (!length || length >= _countof(originalPath)) return E_FAIL;
    length = GetTempPathW(_countof(temp), temp);
    if (!length || length >= _countof(temp)) return E_FAIL;
    winrt::check_hresult(CoCreateGuid(&guid)); StringFromGUID2(guid, guidText, _countof(guidText));
    std::wstring stem = std::wstring(L"TClockTaskbar-") + guidText;
    session.control.Open((std::wstring(temp) + stem + L".control.log").c_str());
    session.control.Write(L"coordinator-start\tpid=%lu\ttid=%lu\r\n", GetCurrentProcessId(), GetCurrentThreadId());
    session.path = std::wstring(temp) + stem + L".dll";
    if (!CopyFileW(originalPath, session.path.c_str(), TRUE)) { session.path.clear(); return HRESULT_FROM_WIN32(GetLastError()); }
    std::wstring stopName = L"Local\\" + stem + L"-stop";
    std::wstring doneName = L"Local\\" + stem + L"-done";
    std::wstring failName = L"Local\\" + stem + L"-failed";
    session.stop = CreateEventW(nullptr, TRUE, FALSE, stopName.c_str());
    session.done = CreateEventW(nullptr, TRUE, FALSE, doneName.c_str());
    session.failed = CreateEventW(nullptr, TRUE, FALSE, failName.c_str());
    session.ready = CreateEventW(nullptr, TRUE, FALSE, (stopName + L"-ready").c_str());
    if (!session.stop || !session.done || !session.failed || !session.ready) return E_FAIL;
    std::wstring logPath = std::wstring(temp) + stem + L".log";
    NativeChannel* channel = request.native ? wui_get_channel() : nullptr;
    if (request.native && !channel) return E_OUTOFMEMORY;
    std::wstring data = L"4|" + std::to_wstring(reinterpret_cast<UINT_PTR>(request.shell)) + L"|" +
        std::to_wstring(reinterpret_cast<UINT_PTR>(request.clock)) + L"|" + stopName + L"|" + doneName + L"|" + failName + L"|" + logPath +
        (request.bottomSlot ? L"|1" : L"|0") + (request.native ? L"|1|" : L"|0|") + std::to_wstring(reinterpret_cast<UINT_PTR>(channel));
    session.shadow = LoadLibraryExW(session.path.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!session.shadow) return HRESULT_FROM_WIN32(GetLastError());
    auto configure = reinterpret_cast<Configure>(GetProcAddress(session.shadow, "WuiConfigureTaskbar"));
    // The shadow releases this reference when its session ends.
    if (channel) InterlockedIncrement(&channel->refs);
    HRESULT configured = configure ? configure(data.c_str()) : E_NOINTERFACE;
    if (FAILED(configured)) wui_release_channel(channel);
    session.control.Write(L"shadow-configured\thr=0x%08X\r\n", static_cast<unsigned>(configured));
    if (FAILED(configured)) return configured;
    length = GetSystemDirectoryW(system, _countof(system));
    if (!length || length >= _countof(system)) return E_FAIL;
    std::wstring runtimePath = std::wstring(system) + L"\\Windows.UI.Xaml.dll";
    HMODULE runtime = LoadLibraryExW(runtimePath.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!runtime) return HRESULT_FROM_WIN32(GetLastError());
    auto initialize = reinterpret_cast<Initializer>(GetProcAddress(runtime, "InitializeXamlDiagnosticsEx"));
    HRESULT result = E_NOINTERFACE;
    if (initialize) {
        // XAML diagnostics endpoints are per process. The public UWP endpoint is
        // named VisualDiagConnection1 on the verified native Windows taskbar.
        session.activationStarted = true;
        session.control.Write(L"initialize-start\r\n");
        result = initialize(L"VisualDiagConnection1", GetCurrentProcessId(), runtimePath.c_str(),
            session.path.c_str(), kTaskbar, data.c_str());
        session.control.Write(L"initialize-end\thr=0x%08X\r\n", static_cast<unsigned>(result));
        if (result == kEndpointMissing) {
            // Nothing was activated: the copy and its channel reference can go.
            session.activationStarted = false;
            wui_release_channel(channel);
        }
    }
    FreeLibrary(runtime);
    OutputDebugStringW((L"[TClock taskbar] diagnostics log: " + logPath + L"\r\n").c_str());
    return result;
}
DWORD WINAPI wui_run_coordinator(void* parameter) {
    HMODULE module = static_cast<HMODULE>(parameter);
    HRESULT apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    unsigned long long triedEpoch = 0;
    int tries = 0;
    for (;;) {
        Request request;
        AcquireSRWLockExclusive(&g_requestLock);
        request = g_request;
        if (!request.clock || request.epoch == g_failedEpoch || !wui_check_windows(request.shell, request.clock)) {
            g_running = false; HANDLE wake = g_wake; g_wake = nullptr;
            ReleaseSRWLockExclusive(&g_requestLock);
            if (wake) CloseHandle(wake); break;
        }
        ReleaseSRWLockExclusive(&g_requestLock);
        Session session; HRESULT result = E_FAIL;
        try { result = wui_begin_session(module, request, session); }
        catch (...) { result = winrt::to_hresult(); }
        if (request.epoch != triedEpoch) { triedEpoch = request.epoch; tries = 0; }
        if (result == kEndpointMissing && ++tries < kEndpointTries) {
            // A new request or the release wakes the wait early.
            WaitForSingleObject(g_wake, kEndpointWait);
            continue;
        }
        bool cleanup = false;
        if (SUCCEEDED(result)) {
            ULONGLONG stopAt = 0, startedAt = GetTickCount64();
            bool ready = false;
            for (;;) {
                HANDLE events[] = {session.done, session.failed, g_wake};
                DWORD wait = WaitForMultipleObjects(_countof(events), events, FALSE, 250);
                if (wait == WAIT_OBJECT_0) { cleanup = true; session.completed = true; break; }
                if (wait == WAIT_OBJECT_0 + 1) { session.completed = true; break; }
                if (wait == WAIT_FAILED) break;
                if (!ready && WaitForSingleObject(session.ready, 0) == WAIT_OBJECT_0) {
                    ready = true; session.control.Write(L"shadow-ready\r\n");
                }
                AcquireSRWLockShared(&g_requestLock);
                bool changed = g_request.epoch != request.epoch;
                ReleaseSRWLockShared(&g_requestLock);
                bool startupTimeout = !ready && GetTickCount64() - startedAt > 10000;
                if (changed || startupTimeout || !wui_check_windows(request.shell, request.clock)) {
                    SetEvent(session.stop);
                    if (!stopAt) {
                        stopAt = GetTickCount64();
                        session.control.Write(startupTimeout ? L"startup-timeout\r\n" : L"stop-requested\r\n");
                    }
                }
                if (stopAt && GetTickCount64() - stopAt > 15000) break;
            }
        } else if (session.stop) SetEvent(session.stop);
        if (!cleanup) {
            OutputDebugStringW(L"[TClock taskbar] diagnostics unavailable or detach incomplete; session disabled.\r\n");
            AcquireSRWLockExclusive(&g_requestLock); g_failedEpoch = g_request.epoch;
            ReleaseSRWLockExclusive(&g_requestLock);
        }
        // The shadow contains all callbacks and queued UI actions. Once the
        // initializer returns, no pending diagnostics operation calls this copy.
    }
    if (SUCCEEDED(apartment)) CoUninitialize();
    FreeLibraryAndExitThread(module, 0);
}
} // namespace

void wui_reserve_taskbar(HWND taskbar, HWND clock) {
    if (!wui_check_windows(taskbar, clock)) return;
    AcquireSRWLockExclusive(&g_requestLock);
    bool bottomSlot = GetPropW(clock, WUI_TASKBAR_BOTTOM_PROPERTY) != nullptr;
    bool native = GetPropW(clock, WUI_TASKBAR_NATIVE_PROPERTY) != nullptr;
    bool changed = g_request.shell != taskbar || g_request.clock != clock ||
        g_request.bottomSlot != bottomSlot || g_request.native != native;
    if (changed) {
        g_request.shell = taskbar; g_request.clock = clock; g_request.bottomSlot = bottomSlot;
        g_request.native = native; ++g_request.epoch;
    }
    // The native clock is modified on any edge; the reservation only on side taskbars.
    if (!g_running && g_request.epoch != g_failedEpoch && (native || wui_measure_slot(taskbar, clock) > 0)) {
        HMODULE module = nullptr;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
            reinterpret_cast<LPCWSTR>(&wui_run_coordinator), &module)) {
            g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            HANDLE thread = g_wake ? CreateThread(nullptr, 0, wui_run_coordinator, module, 0, nullptr) : nullptr;
            if (thread) { g_running = true; CloseHandle(thread); }
            else { if (g_wake) CloseHandle(g_wake); g_wake = nullptr; FreeLibrary(module); }
        }
    }
    if (changed && g_wake) SetEvent(g_wake);
    ReleaseSRWLockExclusive(&g_requestLock);
}
void wui_release_taskbar(void) {
    AcquireSRWLockExclusive(&g_requestLock);
    g_request.shell = nullptr; g_request.clock = nullptr; ++g_request.epoch;
    if (g_wake) SetEvent(g_wake);
    ReleaseSRWLockExclusive(&g_requestLock);
}
namespace {
bool wui_check_frame(const BYTE* pixels, LONG width, LONG height) {
    return pixels && width > 0 && height > 0 && width <= 8192 && height <= 8192;
}
// Under the channel's exclusive lock. Returns whether the frame changed.
bool wui_write_frame(NativeChannel* channel, NativeFrame& frame, const BYTE* pixels, LONG width, LONG height) {
    SIZE_T bytes = static_cast<SIZE_T>(width) * height * 4;
    if (frame.serial && frame.pixels && frame.width == width && frame.height == height &&
        memcmp(frame.pixels, pixels, bytes) == 0) return false;
    if (bytes > frame.capacity) {
        auto next = static_cast<BYTE*>(HeapAlloc(GetProcessHeap(), 0, bytes));
        if (!next) return false;
        if (frame.pixels) HeapFree(GetProcessHeap(), 0, frame.pixels);
        frame.pixels = next; frame.capacity = bytes;
    }
    memcpy(frame.pixels, pixels, bytes);
    frame.width = width; frame.height = height; frame.serial = ++channel->serial;
    return true;
}
} // namespace
void wui_set_native(const BYTE* pixels, LONG width, LONG height) {
    NativeChannel* channel = wui_get_channel();
    if (!channel || !wui_check_frame(pixels, width, height)) return;
    AcquireSRWLockExclusive(&channel->lock);
    bool changed = wui_write_frame(channel, channel->frames[0], pixels, width, height);
    ReleaseSRWLockExclusive(&channel->lock);
    if (changed) SetEvent(channel->wake);
}
void wui_set_native_sub(HWND taskbar, HWND target, const BYTE* pixels, LONG width, LONG height) {
    NativeChannel* channel = wui_get_channel();
    if (!channel || !taskbar || !target || !wui_check_frame(pixels, width, height)) return;
    bool changed = false;
    AcquireSRWLockExclusive(&channel->lock);
    NativeFrame* frame = nullptr;
    for (int i = 1; !frame && i < kNativeFrames; ++i) if (channel->frames[i].taskbar == taskbar) frame = &channel->frames[i];
    for (int i = 1; !frame && i < kNativeFrames; ++i) if (!channel->frames[i].taskbar) frame = &channel->frames[i];
    if (frame) {
        // A new owner always publishes its first frame.
        if (frame->taskbar != taskbar || frame->target != target) {
            frame->taskbar = taskbar; frame->target = target; frame->serial = 0;
        }
        changed = wui_write_frame(channel, *frame, pixels, width, height);
    }
    ReleaseSRWLockExclusive(&channel->lock);
    if (changed) SetEvent(channel->wake);
}
void wui_clear_native_sub(HWND taskbar) {
    NativeChannel* channel = taskbar ? wui_get_channel() : nullptr;
    if (!channel) return;
    bool changed = false;
    AcquireSRWLockExclusive(&channel->lock);
    for (int i = 1; i < kNativeFrames; ++i) {
        auto& frame = channel->frames[i];
        if (frame.taskbar != taskbar) continue;
        if (frame.pixels) HeapFree(GetProcessHeap(), 0, frame.pixels);
        frame = NativeFrame{}; changed = true;
    }
    ReleaseSRWLockExclusive(&channel->lock);
    if (changed) SetEvent(channel->wake);
}
// Only the coordinator's explicitly loaded, uniquely named shadow calls this.
// The string is copied before publication; no original-module pointer is retained.
extern "C" HRESULT WINAPI WuiConfigureTaskbar(LPCWSTR data) {
    if (!data || !*data || wcslen(data) > 65535) return E_INVALIDARG;
    try {
        std::wstring copy(data);
        AcquireSRWLockExclusive(&g_configLock);
        if (g_configured || g_configClaimed) {
            ReleaseSRWLockExclusive(&g_configLock); return E_UNEXPECTED;
        }
        g_sessionData.swap(copy); g_configured = true;
        ReleaseSRWLockExclusive(&g_configLock);
        return S_OK;
    } catch (...) { return winrt::to_hresult(); }
}
STDAPI DllGetClassObject(REFCLSID id, REFIID iid, void** out) {
    if (!out) return E_POINTER; *out = nullptr;
    if (id != kTaskbar) return CLASS_E_CLASSNOTAVAILABLE;
    auto factory = new(std::nothrow) Factory; if (!factory) return E_OUTOFMEMORY;
    HRESULT hr = factory->QueryInterface(iid, out); factory->Release(); return hr;
}
STDAPI DllCanUnloadNow(void) { return g_objects.load() ? S_FALSE : S_OK; }
