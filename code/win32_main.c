#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>

#define VK_USE_PLATFORM_WIN32_KHR
#include "volk/volk.h"
#include "volk/volk.c"

#define PLATFORM_VIRTUAL_ALLOC(size) VirtualAlloc(0, size, MEM_RESERVE|MEM_COMMIT, PAGE_READWRITE)
#define PLATFORM_VIRTUAL_RESERVE(size) VirtualAlloc(0, size, MEM_RESERVE, PAGE_READWRITE)
#define PLATFORM_VIRTUAL_COMMIT(ptr, size) VirtualAlloc(ptr, size, MEM_COMMIT, PAGE_READWRITE)
#define PLATFORM_VIRTUAL_FREE(ptr) VirtualFree(ptr, 0, MEM_RELEASE)

#define VK_PLATFORM_SURFACE "VK_KHR_win32_surface"
#include "core.h"
#include "magma.h"


#include "core.c"
#include "magma.c"

static Magma_Context *global_magma;
static bool global_running = true;

static HWND global_window;
static uint32_t global_window_width;
static uint32_t global_window_height;

static HCURSOR global_arrow_cursor;
static RAWINPUTDEVICE global_rid;
static POINT global_mouse_position;
static bool global_mouse_is_hidden;

static Controller global_controller = {0};
static uint64_t global_start_time_us;
static uint64_t global_time_last_frame_us;
static uint64_t global_performance_frequency;
static float global_dt;

static uint64_t win32_time_us() {
    LARGE_INTEGER counter;
    QueryPerformanceCounter(&counter);
    return (counter.QuadPart*1000000)/global_performance_frequency;
}

LRESULT CALLBACK main_callback(HWND window, UINT msg, WPARAM wparam, LPARAM lparam) {
    switch (msg) {

        case WM_SIZE: {
            RECT client_rect;
            GetClientRect(window, &client_rect);
            global_window_width = client_rect.right - client_rect.left;
            global_window_height = client_rect.bottom - client_rect.top;
            if (!magma_resize(global_magma)) {
                PRINT_ERROR("Failed to resize window.");
                ExitProcess(1);
            }
        } break;

        case WM_CLOSE:
        case WM_DESTROY:
        case WM_QUIT: {
            global_running = false;
        } break;

        default:
            return DefWindowProc(window, msg, wparam, lparam);

    }
    return 0;
}

static bool win32_create_window(char *title, int width, int height) {
    HINSTANCE instance = GetModuleHandle(0);

    WNDCLASS window_class = {0};
    window_class.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
    window_class.lpfnWndProc = main_callback;
    window_class.hInstance = instance;
    window_class.hIcon = NULL;
    window_class.hCursor = LoadCursor(NULL, IDC_ARROW);
    window_class.lpszClassName = "Main Window Class";
    RegisterClassA(&window_class);

    global_window = CreateWindowA(
        window_class.lpszClassName,
        title,
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, width, height,
        NULL, NULL, instance, NULL
    );

    if (global_window) {

        RECT client_rect;
        GetClientRect(global_window, &client_rect);
        global_window_width = client_rect.right - client_rect.left;
        global_window_height = client_rect.bottom - client_rect.top;

        timeBeginPeriod(1);

        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);
        global_performance_frequency = frequency.QuadPart;
        global_start_time_us = win32_time_us();

        global_rid = (RAWINPUTDEVICE){
            .usUsagePage = 0x01, // Generic desktop controls
            .usUsage     = 0x02, // Mouse
            .dwFlags     = RIDEV_INPUTSINK, // receive input even when not focused (optional)
            .hwndTarget  = global_window
        };

        RegisterRawInputDevices(&global_rid, 1, sizeof(global_rid));

        global_arrow_cursor = LoadCursor(NULL, IDC_ARROW);

        return true;

    }

    return false;
}

static inline void win32_update_controller(Controller *controller, Input_Key_Code code, bool is_up) {
    controller->keys[code].down = !is_up;
    controller->keys[code].released =  is_up;
    controller->keys[code].pressed = !is_up;
}

void win32_process_events() {

    MSG msg;
    while (PeekMessageA(&msg, global_window, 0, 0, PM_REMOVE)) {
        switch (msg.message) {
            case WM_KEYDOWN:
            case WM_KEYUP: {
                bool was_down = ((msg.lParam & (1 << 30)) == 0);
                bool is_up    = ((msg.lParam & (1 << 31)) != 0);
                if (was_down != is_up) {

                    if (msg.wParam == 'W') {
                        win32_update_controller(&global_controller, Input_Key_Code_W, is_up);
                    } else if (msg.wParam == 'A') {
                        win32_update_controller(&global_controller, Input_Key_Code_A, is_up);
                    } else if (msg.wParam == 'S') {
                        win32_update_controller(&global_controller, Input_Key_Code_S, is_up);
                    } else if (msg.wParam == 'D') {
                        win32_update_controller(&global_controller, Input_Key_Code_D, is_up);

                    } else if (msg.wParam == VK_UP) {
                        win32_update_controller(&global_controller, Input_Key_Code_Arrow_Up, is_up);
                    } else if (msg.wParam == VK_LEFT) {
                        win32_update_controller(&global_controller, Input_Key_Code_Arrow_Left, is_up);
                    } else if (msg.wParam == VK_DOWN) {
                        win32_update_controller(&global_controller, Input_Key_Code_Arrow_Down, is_up);
                    } else if (msg.wParam == VK_RIGHT) {
                        win32_update_controller(&global_controller, Input_Key_Code_Arrow_Right, is_up);

                    } else if (msg.wParam == VK_SPACE) {
                        win32_update_controller(&global_controller, Input_Key_Code_Space, is_up);
                    } else if (msg.wParam == VK_ESCAPE) {
                        win32_update_controller(&global_controller, Input_Key_Code_Escape, is_up);
                    } else if (msg.wParam == VK_RETURN) {
                        win32_update_controller(&global_controller, Input_Key_Code_Return, is_up);

                    } else if (msg.wParam == VK_SHIFT) {
                        win32_update_controller(&global_controller, Input_Key_Code_Shift, is_up);
                    } else if (msg.wParam == VK_LCONTROL || msg.wParam == VK_RCONTROL) {
                        win32_update_controller(&global_controller, Input_Key_Code_Control, is_up);
                    } else if (msg.wParam == VK_LMENU || msg.wParam == VK_RMENU) {
                        win32_update_controller(&global_controller, Input_Key_Code_Alt, is_up);

                    } else if (msg.wParam == VK_F1) {
                        win32_update_controller(&global_controller, Input_Key_Code_F1, is_up);
                    } else if (msg.wParam == VK_F2) {
                        win32_update_controller(&global_controller, Input_Key_Code_F2, is_up);
                    } else if (msg.wParam == VK_F3) {
                        win32_update_controller(&global_controller, Input_Key_Code_F3, is_up);
                    } else if (msg.wParam == VK_F4) {
                        win32_update_controller(&global_controller, Input_Key_Code_F4, is_up);
                    } else if (msg.wParam == VK_F5) {
                        win32_update_controller(&global_controller, Input_Key_Code_F5, is_up);
                    } else if (msg.wParam == VK_F6) {
                        win32_update_controller(&global_controller, Input_Key_Code_F6, is_up);
                    } else if (msg.wParam == VK_F7) {
                        win32_update_controller(&global_controller, Input_Key_Code_F7, is_up);
                    } else if (msg.wParam == VK_F8) {
                        win32_update_controller(&global_controller, Input_Key_Code_F8, is_up);
                    } else if (msg.wParam == VK_F9) {
                        win32_update_controller(&global_controller, Input_Key_Code_F9, is_up);
                    } else if (msg.wParam == VK_F10) {
                        win32_update_controller(&global_controller, Input_Key_Code_F10, is_up);
                    } else if (msg.wParam == VK_F11) {
                        win32_update_controller(&global_controller, Input_Key_Code_F11, is_up);
                    } else if (msg.wParam == VK_F12) {
                        win32_update_controller(&global_controller, Input_Key_Code_F12, is_up);
                    }
                }
            } break;

            case WM_LBUTTONDOWN: {
                win32_update_controller(&global_controller, Input_Key_Code_Mouse_Left, false);
            } break;
            case WM_LBUTTONUP: {
                win32_update_controller(&global_controller, Input_Key_Code_Mouse_Left, true);
            } break;
            case WM_RBUTTONDOWN: {
                win32_update_controller(&global_controller, Input_Key_Code_Mouse_Right, false);
            } break;
            case WM_RBUTTONUP: {
                win32_update_controller(&global_controller, Input_Key_Code_Mouse_Right, true);
            } break;

            case WM_INPUT: {
                UINT size;
                GetRawInputData((HRAWINPUT)msg.lParam,
                                RID_INPUT,
                                NULL,
                                &size,
                                sizeof(RAWINPUTHEADER));

                RAWINPUT *raw = (RAWINPUT *)_alloca(size);

                GetRawInputData((HRAWINPUT)msg.lParam,
                                RID_INPUT,
                                raw,
                                &size,
                                sizeof(RAWINPUTHEADER));

                if (raw->header.dwType == RIM_TYPEMOUSE) {
                    LONG dx = raw->data.mouse.lLastX;
                    LONG dy = raw->data.mouse.lLastY;

                    float norm_sqrt = sqrtf((float)dx*dx + (float)dy*dy);
                    float norm_factor = norm_sqrt > 0.0001f ? 1.0f/norm_sqrt : 0.0f;
                    global_controller.right_axis.x = (float)dx*norm_factor;
                    global_controller.right_axis.y = -(float)dy*norm_factor;
                }
            } break;

            case WM_SETCURSOR: {
                if (!global_mouse_is_hidden && LOWORD(msg.lParam) == HTCLIENT) {
                    SetCursor(global_arrow_cursor);
                }
            } break;

            default: {
                TranslateMessage(&msg);
                DispatchMessageA(&msg);
            }
        }
    }
}

int main(void) {

    uint32_t window_width = 1920, window_height = 1080;

    if (!win32_create_window("Game", window_width, window_height))  {
        PRINT_ERROR("Failed to create window.");
        return 1; 
    }

    if (!magma_init(&global_magma)) {
        PRINT_ERROR("Failed to initialize renderer.");
        return 1;
    }

    while (global_running) {
        win32_process_events();

        if (!magma_update(global_magma, &global_controller, global_dt)) return 1;

        if (!magma_render(global_magma, global_dt)) return 1;

        uint64_t old_us = global_time_last_frame_us;
        uint64_t us = win32_time_us();
        global_time_last_frame_us = us - global_start_time_us;
        global_dt = (global_time_last_frame_us - old_us)*0.000001f;

        char title[256] = {};
        sprintf(title, "Magma Demo | fps: %.0f", 1.0f/global_dt);
        SetWindowText(global_window, title);

        Controller temp;
        memcpy(&temp, &global_controller, sizeof(temp));
        global_controller = (Controller){0};
        for (uint32_t i = 0; i < Input_Key_Code_Count; ++i) {
            global_controller.keys[i].down = temp.keys[i].down;
        }
    }

    return 0;
}

bool platform_vulkan_create_surface(VkInstance instance, VkSurfaceKHR *surface_out) {
    VkWin32SurfaceCreateInfoKHR info = {0};
    info.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
    info.hwnd = global_window;
    info.hinstance = GetModuleHandle(0);
    if (vkCreateWin32SurfaceKHR(instance, &info, 0, surface_out) != VK_SUCCESS) {
        PRINT_ERROR("vkCreateWin32SurfaceKHR Failed.");
        return false;
    }
    return true;
}

void platform_hide_mouse(Controller *controller, bool should_hide) {
    if (global_mouse_is_hidden && !should_hide) {
        ShowCursor(TRUE);
        global_mouse_is_hidden = false;
        ClipCursor(NULL);
        SetCursorPos(global_mouse_position.x, global_mouse_position.y);
    } else if (!global_mouse_is_hidden && should_hide) {
        while (ShowCursor(FALSE) >= 0) {}
        global_mouse_is_hidden = true;
        RECT rect;
        GetClientRect(global_window, &rect);
        ClientToScreen(global_window, (POINT *)&rect.left);
        ClientToScreen(global_window, (POINT *)&rect.right);
        ClipCursor(&rect);
        GetCursorPos(&global_mouse_position);
    }
}

void platform_get_window_extent(uint32_t *width_out, uint32_t *height_out) {
    RECT client_rect;
    GetClientRect(global_window, &client_rect);
    global_window_width = client_rect.right - client_rect.left;
    global_window_height = client_rect.bottom - client_rect.top;
    *width_out = global_window_width;
    *height_out = global_window_height;
}