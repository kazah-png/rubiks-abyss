// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Native window shell (Win32 + GDI blit of the software-rendered frame).
//
// A Vulkan backend was not possible in the reference environment (no Vulkan SDK),
// so this file deliberately stays small: it owns a window, a device-independent
// bitmap and an event loop, and delegates every other decision to Session.

#include "abyss/visual/session.hpp"

#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <windowsx.h>

#include <algorithm>
#include <chrono>
#include <optional>
#include <string>

namespace abyss::visual {
namespace {

constexpr int kTimerId = 1;
constexpr int kTimerMs = 33;
constexpr int kPlaybackMs = 220;

class Window {
public:
    Window(Session& session, int width, int height) : session_(session), width_(width), height_(height) {}

    bool create(HINSTANCE instance);
    int run();

private:
    static LRESULT CALLBACK dispatch(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    LRESULT handle(UINT message, WPARAM wparam, LPARAM lparam);

    void resize(int width, int height);
    void paint();
    void on_key(WPARAM key);
    void on_timer();

    Session& session_;
    HWND window_ = nullptr;
    HDC memory_dc_ = nullptr;
    HBITMAP bitmap_ = nullptr;
    void* bits_ = nullptr;
    Image image_;
    int width_ = 900;
    int height_ = 680;
    bool dragging_ = false;
    POINT last_mouse_{};
    std::chrono::steady_clock::time_point last_playback_{};
};

bool Window::create(HINSTANCE instance) {
    WNDCLASSA window_class{};
    window_class.style = CS_HREDRAW | CS_VREDRAW;
    window_class.lpfnWndProc = &Window::dispatch;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursor(nullptr, IDC_ARROW);
    window_class.lpszClassName = "AbyssVisualWindow";
    if (RegisterClassA(&window_class) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }
    RECT rect{0, 0, width_, height_};
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
    window_ = CreateWindowExA(0,
                              window_class.lpszClassName,
                              "Rubik's Abyss - visual research environment",
                              WS_OVERLAPPEDWINDOW,
                              CW_USEDEFAULT,
                              CW_USEDEFAULT,
                              rect.right - rect.left,
                              rect.bottom - rect.top,
                              nullptr,
                              nullptr,
                              instance,
                              this);
    if (window_ == nullptr) {
        return false;
    }
    SetTimer(window_, kTimerId, kTimerMs, nullptr);
    ShowWindow(window_, SW_SHOW);
    return true;
}

int Window::run() {
    MSG message{};
    while (GetMessageA(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }
    return static_cast<int>(message.wParam);
}

LRESULT CALLBACK Window::dispatch(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    Window* self = nullptr;
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTA*>(lparam);
        self = static_cast<Window*>(create->lpCreateParams);
        SetWindowLongPtrA(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->window_ = window;
    } else {
        self = reinterpret_cast<Window*>(GetWindowLongPtrA(window, GWLP_USERDATA));
    }
    if (self != nullptr) {
        return self->handle(message, wparam, lparam);
    }
    return DefWindowProcA(window, message, wparam, lparam);
}

LRESULT Window::handle(UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
        case WM_SIZE:
            resize(LOWORD(lparam), HIWORD(lparam));
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT paint_struct{};
            HDC dc = BeginPaint(window_, &paint_struct);
            paint();
            EndPaint(window_, &paint_struct);
            (void)dc;
            return 0;
        }
        case WM_KEYDOWN:
            on_key(wparam);
            return 0;
        case WM_TIMER:
            on_timer();
            return 0;
        case WM_LBUTTONDOWN:
            dragging_ = true;
            last_mouse_ = {GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
            SetCapture(window_);
            return 0;
        case WM_LBUTTONUP:
            dragging_ = false;
            ReleaseCapture();
            return 0;
        case WM_MOUSEMOVE:
            if (dragging_) {
                const POINT current{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
                session_.orbit(static_cast<double>(current.x - last_mouse_.x) * 0.008,
                               static_cast<double>(current.y - last_mouse_.y) * 0.008);
                last_mouse_ = current;
                InvalidateRect(window_, nullptr, FALSE);
            }
            return 0;
        case WM_MOUSEWHEEL:
            session_.zoom(GET_WHEEL_DELTA_WPARAM(wparam) > 0 ? -0.6 : 0.6);
            InvalidateRect(window_, nullptr, FALSE);
            return 0;
        case WM_DESTROY:
            KillTimer(window_, kTimerId);
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcA(window_, message, wparam, lparam);
    }
}

void Window::resize(int width, int height) {
    width = std::max(width, 320);
    height = std::max(height, 240);
    if (width == image_.width && height == image_.height) {
        return;
    }
    width_ = width;
    height_ = height;
    image_ = Image(width, height);

    if (memory_dc_ != nullptr) {
        DeleteDC(memory_dc_);
    }
    if (bitmap_ != nullptr) {
        DeleteObject(bitmap_);
    }
    HDC screen = GetDC(window_);
    memory_dc_ = CreateCompatibleDC(screen);
    ReleaseDC(window_, screen);

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;  // top-down
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    bitmap_ = CreateDIBSection(memory_dc_, &info, DIB_RGB_COLORS, &bits_, nullptr, 0);
    if (bitmap_ != nullptr) {
        (void)SelectObject(memory_dc_, bitmap_);
    }
    InvalidateRect(window_, nullptr, FALSE);
}

void Window::paint() {
    if (image_.width == 0 || image_.height == 0) {
        resize(900, 680);
    }
    HDC dc = GetDC(window_);
    session_.render(image_);
    if (bits_ != nullptr && memory_dc_ != nullptr) {
        std::copy(image_.pixels.begin(), image_.pixels.end(), static_cast<std::uint32_t*>(bits_));
        BitBlt(dc, 0, 0, image_.width, image_.height, memory_dc_, 0, 0, SRCCOPY);
    }
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(206, 212, 224));
    HFONT font = CreateFontA(16,
                             0,
                             0,
                             0,
                             FW_NORMAL,
                             FALSE,
                             FALSE,
                             FALSE,
                             DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY,
                             DEFAULT_PITCH,
                             "Consolas");
    HGDIOBJ previous = SelectObject(dc, font);
    RECT text_area{14, image_.height - 30, image_.width - 14, image_.height - 6};
    DrawTextA(dc, session_.status().c_str(), -1, &text_area, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (!session_.solution().empty()) {
        std::string progress = "solution " + std::to_string(session_.playback_position()) + "/" +
                               std::to_string(session_.solution_length()) + "   " +
                               core::MoveSequence(session_.solution()).to_string();
        RECT second{14, 12, image_.width - 14, 34};
        DrawTextA(dc, progress.c_str(), -1, &second, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    SelectObject(dc, previous);
    DeleteObject(font);
    ReleaseDC(window_, dc);
}

void Window::on_key(WPARAM key) {
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    const auto face_for = [&](char letter) -> std::optional<core::Face> {
        switch (letter) {
            case 'U':
                return core::Face::U;
            case 'R':
                return core::Face::R;
            case 'F':
                return core::Face::F;
            case 'D':
                return core::Face::D;
            case 'L':
                return core::Face::L;
            case 'B':
                return core::Face::B;
            default:
                return std::nullopt;
        }
    };
    const char letter = static_cast<char>(key);
    if (const auto face = face_for(letter); face.has_value()) {
        const int amount = shift ? 3 : 1;
        session_.apply(static_cast<core::Move>(core::to_index(*face) * 3 + (amount - 1)));
        InvalidateRect(window_, nullptr, FALSE);
        return;
    }
    switch (key) {
        case 'Z':
            session_.undo();
            break;
        case 'C': {
            const auto seed = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
            session_.scramble(seed, 20);
            break;
        }
        case 'S':
            session_.solve();
            break;
        case 'P':
            if (session_.playing()) {
                session_.stop_playback();
            } else {
                session_.start_playback();
            }
            break;
        case VK_ESCAPE:
            DestroyWindow(window_);
            return;
        default:
            break;
    }
    if (key == 'A') {
        session_.reset();
    }
    InvalidateRect(window_, nullptr, FALSE);
}

void Window::on_timer() {
    const auto now = std::chrono::steady_clock::now();
    if (session_.playing()) {
        if (now - last_playback_ >= std::chrono::milliseconds(kPlaybackMs)) {
            last_playback_ = now;
            session_.step_playback();
            InvalidateRect(window_, nullptr, FALSE);
        }
    }
    static int frame = 0;
    if (++frame % 30 == 0) {
        InvalidateRect(window_, nullptr, FALSE);
    }
}

}  // namespace

int run_application(Session& session, int width, int height) {
    Window window(session, width, height);
    if (!window.create(GetModuleHandleA(nullptr))) {
        return 1;
    }
    return window.run();
}

}  // namespace abyss::visual

#else  // !_WIN32

#include <cstdio>

namespace abyss::visual {
int run_application(Session&, int, int) {
    std::fprintf(stderr,
                 "the interactive window is currently implemented for Windows; use --render to export images\n");
    return 4;
}
}  // namespace abyss::visual

#endif
